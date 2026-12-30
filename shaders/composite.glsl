// PASS 0: half resolution screen space reflections. PASS 1: water, reflections and fog over the lit scene.
#ifdef FS
in vec2 vUV; out vec4 o;
uniform sampler2D tHDR, tDepth, tA, tB, tSky, tFog, tRefl;
#include shadow
// March the reflected ray across the screen. Returns the hit position and how far to trust it.
vec3 trace(vec3 P, vec3 R, float jit) {
    vec4 h0 = uVP * vec4(P, 1); float reach = 40.0 + h0.w * 3.0;
    vec3 fwd = -vec3(uView[0][2], uView[1][2], uView[2][2]); float dz = dot(R, fwd);
    if (dz < 0.0) reach = min(reach, (h0.w - uClip.x * 2.0) / -dz);
    if (reach <= 0.0) return vec3(0);
    vec4 h1 = uVP * vec4(P + R * reach, 1);
    float k0 = 1.0 / h0.w, k1 = 1.0 / h1.w; vec2 a = h0.xy * k0 * 0.5 + 0.5, b = h1.xy * k1 * 0.5 + 0.5, dl = b - a;
    float s = 1.0; // stop at the screen edge
    if (dl.x != 0.0) s = min(s, ((dl.x > 0.0 ? 1.0 : 0.0) - a.x) / dl.x);
    if (dl.y != 0.0) s = min(s, ((dl.y > 0.0 ? 1.0 : 0.0) - a.y) / dl.y);
    s = clamp(s, 0.0, 1.0);
    int n = int(uQuality.y); float prev = 0.0, pz = h0.w;
    for (int i = 0; i < n; i++) {
        float t = s * pow((float(i) + 0.3 + jit) / float(n), 1.4); vec2 uv = a + dl * t; float w = 1.0 / mix(k0, k1, t);
        float sc = linearZ(textureLod(tDepth, uv, 0.0).r), diff = w - sc;
        if (diff > 0.012 * w && diff < max(abs(w - pz) * 1.6, 0.03 * w)) {
            float lo = prev, hi = t;
            for (int k = 0; k < 6; k++) { float m = (lo + hi) * 0.5; vec2 q = a + dl * m; if (1.0 / mix(k0, k1, m) > linearZ(textureLod(tDepth, q, 0.0).r)) hi = m; else lo = m; }
            uv = a + dl * hi;
            if (textureLod(tDepth, uv, 0.0).r >= 1.0) return vec3(0);
            vec2 e = smoothstep(vec2(0), vec2(0.08), min(uv, 1.0 - uv));
            return vec3(uv, e.x * e.y);
        }
        prev = t; pz = w;
    }
    return vec3(0);
}
vec3 waveNormal(vec2 p, float dist) {
    vec2 g = vec2(0); float a = 1.0, f = 0.16, ang = 0.7, fade = uWater.z;
    for (int i = 0; i < 11; i++) {
        vec2 dir = vec2(cos(ang), sin(ang)); float x = dot(p, dir) * f + uCam.w * sqrt(9.8 * f) * 0.75;
        float w = exp(sin(x) - 1.0), keep = clamp(260.0 / (dist * f * 2.2), 0.0, 1.0);
        g += dir * w * cos(x) * a * f * keep; p -= dir * w * cos(x) * a * 0.35;
        a *= 0.79; f *= 1.31; ang += 2.4; a *= i > 6 ? 0.8 : 1.0;
    }
    return normalize(vec3(-g.x * fade * 0.42, 1, -g.y * fade * 0.42));
}
void main() {
    float d = textureLod(tDepth, vUV, 0.0).r; vec3 c = textureLod(tHDR, vUV, 0.0).rgb;
    vec3 P = worldAt(vUV, d), ray = P - uCam.xyz; float len = length(ray); ray /= len; if (d >= 1.0) len = 1e6;
    float jit = dither(gl_FragCoord.xy);
    if (PASS == 0) {
        o = vec4(0); vec4 b = textureLod(tB, vUV, 0.0); float me = textureLod(tA, vUV, 0.0).a; bool paint = me < 0.5 && isPaint(me / 0.49); if (paint) b.a = 0.04;
        if (d >= 1.0 || b.a >= 0.38) return;
        vec3 N = unpackNormal(b.rgb), J = vec3(hash13(ivec3(gl_FragCoord.xy, 1)), hash13(ivec3(gl_FragCoord.xy, 2)), hash13(ivec3(gl_FragCoord.xy, 3))) - 0.5;
        vec3 h = trace(P + N * 0.002 * linearZ(d), normalize(reflect(ray, N) + J * b.a * b.a * 0.7), jit);
        if (h.z > 0.0 && uRoom[0].w > 0.5) { // the bare walls and lamps are already in roomLight(), and smoother there
            vec3 H = worldAt(h.xy, textureLod(tDepth, h.xy, 0.0).r), e = min(H - uRoom[0].xyz, uRoom[1].xyz - H); if (min(e.x, e.z) < 0.12 || uRoom[1].y - H.y < 0.6) { o = vec4(0); return; }
        }
        vec3 hit = textureLod(tHDR, h.xy, 0.0).rgb; hit /= 1.0 + max(hit.r, max(hit.g, hit.b)) * 0.04;
        o = vec4(hit, 1) * h.z; return;
    }
    float hitW = uWater.y > 0.5 && ray.y < -1e-4 && uCam.y > uWater.x ? (uWater.x - uCam.y) / ray.y : 1e9;
    if (hitW < len && hitW < 3e4) {
        vec3 S = uCam.xyz + ray * hitW, N = waveNormal(S.xz, hitW); float z = dot(S - uCam.xyz, -vec3(uView[0][2], uView[1][2], uView[2][2]));
        // refraction: look at the lit scene through the wobbling surface
        vec2 uv = vUV + N.xz * vec2(0.06) * clamp((len - hitW) * 0.3, 0.0, 1.0) / (1.0 + hitW * 0.03);
        float rd = textureLod(tDepth, uv, 0.0).r; vec3 Q = worldAt(uv, rd); if (Q.y > uWater.x) { uv = vUV; rd = d; Q = P; }
        float path = rd >= 1.0 ? 1e3 : length(Q - S), depth = rd >= 1.0 ? 1e3 : uWater.x - Q.y;
        vec3 ext = (vec3(1.05) - uWaterCol.rgb) * 2.3 / uWater.w, T = exp(-ext * (path + max(depth, 0.0)));
        vec3 body = uWaterCol.rgb * (uSunCol.rgb * max(uSun.y, 0.04) * 0.12 + ambientSH(vec3(0, 1, 0)) * 0.35);
        vec3 under = (rd >= 1.0 ? vec3(0) : textureLod(tHDR, uv, 0.0).rgb) * T + body * (1.0 - T);
        float nv = max(dot(N, -ray), 0.02), F = 0.02 + 0.98 * pow(1.0 - nv, 5.0) * (1.0 - 0.4 * clamp(hitW / 900.0, 0.0, 1.0));
        vec3 R = reflect(ray, N); R.y = abs(R.y) + 0.004; R = normalize(R);
        vec3 refl = textureLod(tSky, dirToUV(R), clamp(hitW / 350.0, 0.0, 3.0)).rgb;
        vec3 h = trace(S, R, jit); if (h.z > 0.0) refl = mix(refl, textureLod(tHDR, h.xy, 0.0).rgb, h.z);
        float vis = sunVisibility(S, vec3(0, 1, 0), z, 1, 0.0), rough = 0.09 + 0.16 * clamp(hitW / 500.0, 0.0, 1.0);
        vec3 H = normalize(uSun.xyz - ray); float spec = ggx(max(dot(N, H), 0.0), rough * rough * 2.0) * 0.25 / max(nv, 0.12);
        c = mix(under, refl, F) + min(uSunCol.rgb * spec * vis * (0.02 + 0.98 * pow(1.0 - max(dot(H, -ray), 0.0), 5.0)) * max(uSun.y * 3.0, 0.15), vec3(60));
        // foam where the water gets shallow, and on steep crests
        float n1 = vfbm(vec3(S.xz * 0.9 + N.xz * 3.0, uCam.w * 0.25), 4), shore = smoothstep(1.1, 0.0, depth + sin(uCam.w * 0.8 + n1 * 7.0) * 0.18);
        float foam = clamp(shore * smoothstep(0.35, 0.62, n1 + shore * 0.25), 0.0, 1.0) * step(depth, 900.0);
        c = mix(c, (uSunCol.rgb * vis * max(uSun.y, 0.0) / PI + ambientSH(vec3(0, 1, 0))) * 0.85, foam * 0.85);
    } else if (d < 1.0 && uQuality.y > 0.0) {
        vec4 b = textureLod(tB, vUV, 0.0); float me = textureLod(tA, vUV, 0.0).a; bool paint = me < 0.5 && isPaint(me / 0.49); if (paint) b.a = 0.05;
        if (b.a < 0.38) { // blend in the reflection pass, blurred more on rougher surfaces
            vec4 a = textureLod(tA, vUV, 0.0), r = vec4(0); vec3 N = unpackNormal(b.rgb), alb = a.rgb * a.rgb, f0 = mix(vec3(0.04), alb, a.a < 0.5 ? a.a / 0.49 : 0.0); if (paint) f0 = vec3(0.045);
            vec2 px = (0.35 + b.a * 9.0) / vec2(textureSize(tRefl, 0)); float z = linearZ(d), sum = 0.0;
            for (int i = 0; i < 12; i++) {
                float t = float(i) * 2.39996, m = sqrt(float(i) / 12.0) * 1.6; vec2 uv = vUV + vec2(cos(t), sin(t) * 1.6) * m * px;
                float w = exp(-m) * step(abs(linearZ(textureLod(tDepth, uv, 0.0).r) - z), 0.06 * z); r += textureLod(tRefl, uv, 0.0) * w; sum += w;
            }
            r /= max(sum, 1e-3);
            vec3 E = envBRDF(f0, b.a, max(dot(N, -ray), 1e-3)) * smoothstep(0.38, 0.26, b.a);
            vec3 R = reflect(ray, N), was = paint || uRoom[0].w > 0.5 ? around(tSky, P, R, b.a) : textureLod(tSky, dirToUV(R), sqrt(b.a) * 7.5).rgb * 0.8;
            c = max(c + (r.rgb - was * r.a) * E, c * 0.25);
        }
    }
    vec4 f = vec4(0); vec2 px = 1.0 / vec2(textureSize(tFog, 0)); // small blur hides the dithering
    for (int i = 0; i < 4; i++) f += textureLod(tFog, vUV + (vec2(i & 1, i >> 1) * 2.0 - 1.0) * px, 0.0) * 0.25;
    if (uWater.y > 0.5 && uCam.y < uWater.x) c = mix(uWaterCol.rgb * 0.25 * uSunCol.rgb * 0.1, c, exp(-(vec3(1.05) - uWaterCol.rgb) * min(len, 1e3) / uWater.w));
    o = vec4(c * f.a + f.rgb, 1);
}
#endif
