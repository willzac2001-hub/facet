// Prepended to every shader. The Frame block is filled once per frame by the renderer.
#define PI 3.14159265
layout(std140) uniform Frame {
    mat4 uView, uProj, uVP, uInvVP;
    mat4 uShadow[4];
    vec4 uSplits;      // view distance where each shadow cascade ends
    vec4 uTexel;       // world size of a shadow texel per cascade
    vec4 uCam;         // xyz, w = time
    vec4 uSun;         // xyz direction to the sun, w = 1 if it casts shadows
    vec4 uSunCol;
    vec4 uFog;         // density, height falloff, base height, forward scattering
    vec4 uFogCol;      // tint, w = march distance
    vec4 uWater;       // height, enabled, wave strength, depth visibility in metres
    vec4 uWaterCol;
    vec4 uRes;         // w, h, 1/w, 1/h
    vec4 uClip;        // near, far, wetness, frame index
    vec4 uQuality;     // shadow taps, reflection steps, fog steps, ao samples
    vec4 uSkyA;        // mode (0 atmosphere, 1 space, 2 gradient), cloud cover, cloud seed, brightness
    vec4 uZenith, uHorizon;
    vec4 uPlanet;      // xyz direction, w = angular radius (0 = none)
    vec4 uPost;        // exposure, bloom, saturation, vignette
    vec4 uRoom[7];     // see Environment::Room; [0].w = 1 indoors
    vec4 uSH[9];
};
float sq(float x) { return x * x; }
uint hashu(uint x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; return x ^ (x >> 16); }
float hash13(ivec3 p) { return float(hashu(uint(p.x) * 73856093U ^ uint(p.y) * 19349663U ^ uint(p.z) * 83492791U) >> 8) / 16777216.0; }
float vnoise(vec3 p) {
    vec3 f = fract(p); ivec3 i = ivec3(floor(p));
    f = f * f * (3.0 - 2.0 * f);
    vec4 a = vec4(hash13(i), hash13(i + ivec3(1, 0, 0)), hash13(i + ivec3(0, 1, 0)), hash13(i + ivec3(1, 1, 0)));
    vec4 b = vec4(hash13(i + ivec3(0, 0, 1)), hash13(i + ivec3(1, 0, 1)), hash13(i + ivec3(0, 1, 1)), hash13(i + ivec3(1, 1, 1)));
    vec4 c = mix(a, b, f.z);
    return mix(mix(c.x, c.y, f.x), mix(c.z, c.w, f.x), f.y);
}
float vfbm(vec3 p, int oct) { float s = 0.0, a = 0.5; for (int i = 0; i < oct; i++) { s += a * vnoise(p); p = p * 2.02 + 7.1; a *= 0.5; } return s; }
float dither(vec2 px) { return fract(52.9829189 * fract(dot(px + 5.588238 * mod(uClip.w, 64.0) * 0.0, vec2(0.06711056, 0.00583715)))); }
float linearZ(float d) { float n = uClip.x, f = uClip.y; return 2.0 * n * f / (f + n - (2.0 * d - 1.0) * (f - n)); }
vec3 worldAt(vec2 uv, float d) { vec4 p = uInvVP * vec4(vec3(uv, d) * 2.0 - 1.0, 1.0); return p.xyz / p.w; }
vec2 octWrap(vec2 v) { return (1.0 - abs(v.yx)) * vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0); }
vec3 packNormal(vec3 n) { // octahedral, 12 bits per axis in RGB8
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    vec2 e = (n.z >= 0.0 ? n.xy : octWrap(n.xy)) * 0.5 + 0.5;
    uvec2 q = uvec2(round(e * 4095.0));
    return vec3(q.x >> 4, (q.x & 15u) << 4 | q.y >> 8, q.y & 255u) / 255.0;
}
vec3 unpackNormal(vec3 c) {
    uvec3 b = uvec3(round(c * 255.0));
    vec2 e = vec2(b.x << 4 | b.y >> 4, (b.y & 15u) << 8 | b.z) / 4095.0 * 2.0 - 1.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = octWrap(n.xy);
    return normalize(n);
}
vec2 dirToUV(vec3 d) { return vec2(atan(d.z, d.x) / (2.0 * PI) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI); }
vec3 uvToDir(vec2 uv) { float a = (uv.x - 0.5) * 2.0 * PI, t = uv.y * PI; return vec3(cos(a) * sin(t), cos(t), sin(a) * sin(t)); }
vec3 ambientSH(vec3 n) {
    return max(vec3(0), uSH[0].rgb + uSH[1].rgb * n.y + uSH[2].rgb * n.z + uSH[3].rgb * n.x + uSH[4].rgb * n.x * n.y + uSH[5].rgb * n.y * n.z
        + uSH[6].rgb * (3.0 * n.z * n.z - 1.0) + uSH[7].rgb * n.x * n.z + uSH[8].rgb * (n.x * n.x - n.y * n.y));
}
float ggx(float nh, float a) { float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
vec3 fresnel(vec3 f0, float c) { return f0 + (1.0 - f0) * pow(1.0 - c, 5.0); }
vec3 brdf(vec3 n, vec3 v, vec3 l, vec3 albedo, vec3 f0, float rough) { // includes the n.l term
    float nl = max(dot(n, l), 0.0); if (nl <= 0.0) return vec3(0);
    vec3 h = normalize(v + l);
    float nv = max(dot(n, v), 1e-3), a = max(rough * rough, 0.002), k = a * 0.5;
    float vis = 0.25 / ((nl * (1.0 - k) + k) * (nv * (1.0 - k) + k));
    vec3 F = fresnel(f0, max(dot(h, v), 0.0));
    return (albedo / PI * (1.0 - F) + F * ggx(max(dot(n, h), 0.0), a) * vis) * nl;
}
vec3 envBRDF(vec3 f0, float rough, float nv) { // Karis' fit
    vec4 r = rough * vec4(-1, -0.0275, -0.572, 0.022) + vec4(1, 0.0425, 1.04, -0.04);
    float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a + r.zw;
    return f0 * ab.x + ab.y;
}
float over(float x, float half_, float w) { return (clamp(x + half_, -w, w) - clamp(x - half_, -w, w)) / (2.0 * w); } // share of a blurred spot that falls on a strip
vec3 roomLight(vec3 P, vec3 R, float rough) { // what a reflected ray sees indoors: walls, floor, and strip lights with exactly the right position
    vec3 iv = 1.0 / (R + vec3(equal(R, vec3(0))) * 1e-5), t3 = max((uRoom[0].xyz - P) * iv, (uRoom[1].xyz - P) * iv); float t = max(min(t3.x, min(t3.y, t3.z)), 0.0);
    vec3 H = P + R * t; float a = rough * rough, w = t * a * 1.5 + 0.02; vec3 c;
    float lampY = mod(uRoom[6].w + 5000.0, 100.0), mid = floor((uRoom[6].w + 5000.0) / 100.0) * 0.1 - 5.0;
    vec3 side = mix(uRoom[3].rgb, uRoom[2].rgb, smoothstep(-w, w, H.y - uRoom[1].w)); side *= 0.75 + 0.5 * smoothstep(0.0, lampY, H.y);
    float up = smoothstep(-w - 0.02, w + 0.02, H.y - uRoom[1].y + 0.05 + w), dn = smoothstep(w + 0.02, -w - 0.02, H.y - uRoom[0].y - 0.05 - w);
    c = mix(mix(side, uRoom[5].rgb, up), uRoom[4].rgb, dn);
    if (R.y > 0.0 && P.y < lampY) {
        float s = (lampY - P.y) / R.y; vec2 q = P.xz + R.xz * s; float ww = s * a * 1.5 / max(R.y, 0.2) + 0.02, z = over(q.y - mid, uRoom[5].w, ww), n = uRoom[2].w, sum = 0.0;
        if (z > 0.0) for (float i = 0.0; i < n; i++) sum += over(q.x - (i - (n - 1.0) * 0.5) * uRoom[3].w, uRoom[4].w, ww);
        c += uRoom[6].rgb * sum * z * smoothstep(0.0, 0.05, R.y);
    }
    return c;
}
vec3 stripDiffuse(vec3 P, vec3 N) { // light arriving from the strips, each solved exactly as a line
    float lampY = mod(uRoom[6].w + 5000.0, 100.0), mid = floor((uRoom[6].w + 5000.0) / 100.0) * 0.1 - 5.0, n = uRoom[2].w, sum = 0.0;
    for (float i = 0.0; i < n; i++) {
        vec3 D = vec3((i - (n - 1.0) * 0.5) * uRoom[3].w - P.x, lampY - P.y, 0.0); if (D.y < 0.02) continue; float h2 = dot(D, D), a = mid - uRoom[5].w - P.z, b = mid + uRoom[5].w - P.z, ra = inversesqrt(h2 + a * a), rb = inversesqrt(h2 + b * b);
        sum += max(dot(N, D) * (b * rb - a * ra) / h2 + N.z * (ra - rb), 0.0) * D.y / sqrt(h2);
    }
    return uRoom[6].rgb * sum * uRoom[4].w * 2.0;
}
vec3 around(sampler2D sky, vec3 P, vec3 R, float rough) { // surroundings as seen in lacquer and glass
    if (uRoom[0].w > 0.5) return roomLight(P, R, rough);
    vec3 s = textureLod(sky, dirToUV(vec3(R.x, max(R.y, 0.015), R.z)), sqrt(rough) * 6.0).rgb, light = uSunCol.rgb * max(uSun.y, 0.0) / PI + ambientSH(vec3(0, 1, 0));
    if (uRoom[3].w <= 0.0) return s * smoothstep(-0.3, 0.1, R.y + uSkyA.x);
    float az = atan(R.z, R.x), h = uRoom[3].w * (0.55 + 0.65 * vnoise(vec3(az * 7.0, P.x * 0.09, P.z * 0.09)) + 0.25 * vnoise(vec3(az * 31.0, P.x * 0.3, P.z * 0.3))), w = 0.02 + rough;
    return mix(mix(light * vec3(0.055, 0.056, 0.058), light * uRoom[3].rgb, smoothstep(-0.05 - w, 0.02, R.y)), s, smoothstep(h - w, h + w, R.y));
}
bool isPaint(float metal) { return abs(metal - 0.12) < 0.006; } // car paint is marked by this exact metal value: colour underneath, clear lacquer on top
#ifdef VS_FULLSCREEN
out vec2 vUV;
void main() { vUV = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(vUV * 2.0 - 1.0, 0, 1); }
#endif
