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
#ifdef VS_FULLSCREEN
out vec2 vUV;
void main() { vUV = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(vUV * 2.0 - 1.0, 0, 1); }
#endif
