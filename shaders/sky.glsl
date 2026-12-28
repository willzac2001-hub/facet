// PASS 0: atmosphere lookup (small). PASS 1: full panorama with ray marched clouds.
// Both are baked only when the environment changes, so the sky costs one texture read per frame.
#ifdef FS
in vec2 vUV; out vec4 o;
uniform sampler2D tAtmo; uniform int uCloudSteps;
const float Rg = 6371e3, Rt = 6471e3;
const vec3 bR = vec3(5.5, 13.0, 22.4) * 1e-6, bO = vec3(0.65, 1.88, 0.085) * 1e-6;
const float bM = 6e-6;
vec2 sphereHit(vec3 o, vec3 d, float r) { float b = dot(o, d), h = b * b - dot(o, o) + r * r; if (h < 0.0) return vec2(-1); h = sqrt(h); return vec2(-b - h, -b + h); }
vec3 sunThrough(vec3 p, vec3 s) { // light left after crossing the air towards the sun
    if (sphereHit(p, s, Rg).x > 0.0) return vec3(0);
    float t = sphereHit(p, s, Rt).y / 8.0; vec3 od = vec3(0);
    for (int i = 0; i < 8; i++) { float h = length(p + s * t * (float(i) + 0.5)) - Rg; od += vec3(exp(-h / 8000.0), exp(-h / 1200.0), max(0.0, 1.0 - abs(h - 25e3) / 15e3)) * t; }
    return exp(-(bR * od.x + bM * 1.1 * od.y + bO * od.z));
}
vec3 atmosphere(vec3 d) {
    vec3 p = vec3(0, Rg + 60.0, 0);
    d.y = max(d.y, 0.002); d = normalize(d);
    float t = sphereHit(p, d, Rt).y, g = 0.78, mu = dot(d, uSun.xyz);
    float pr = 3.0 / (16.0 * PI) * (1.0 + mu * mu), pm = 3.0 / (8.0 * PI) * (1.0 - g * g) * (1.0 + mu * mu) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * mu, 1.5));
    vec3 L = vec3(0), od = vec3(0); float prev = 0.0;
    for (int i = 0; i < 24; i++) {
        float e = t * sq((float(i) + 1.0) / 24.0), dt = e - prev; vec3 q = p + d * (prev + dt * 0.5); prev = e;
        float h = length(q) - Rg; vec3 k = vec3(exp(-h / 8000.0), exp(-h / 1200.0), max(0.0, 1.0 - abs(h - 25e3) / 15e3));
        od += k * dt;
        vec3 T = exp(-(bR * od.x + bM * 1.1 * od.y + bO * od.z)) * sunThrough(q, uSun.xyz);
        L += dt * (T * (bR * k.x * pr + bM * k.y * pm) + bR * k.x * exp(-(bR * od.x + bO * od.z)) * 0.012 * smoothstep(-0.2, 0.3, uSun.y)); // small multiple scattering stand-in
    }
    return L * 22.0;
}
float cloudAt(vec3 p) {
    float h = (p.y - 1400.0) / 1500.0;
    vec3 q = p * 0.00042 + vec3(uSkyA.z * 13.7, 0, uSkyA.z * 5.3);
    float base = vfbm(q, 4) + 0.5 * (vnoise(q * 0.31) - 0.5);
    float d = base - (1.02 - uSkyA.y * 0.78) + 0.22 * (1.0 - h) * smoothstep(0.0, 0.12, h) - 0.25 * h * h;
    if (d <= 0.0) return 0.0;
    return clamp(d * 3.5 - 0.35 * vfbm(q * 9.0, 3) * (1.0 - clamp(d * 2.0, 0.0, 1.0)), 0.0, 1.0);
}
void main() {
    vec3 d = uvToDir(vUV);
    if (PASS == 0) { o = vec4(atmosphere(d), 1); return; }
    vec3 c;
    if (uSkyA.x > 1.5) { // painted gradient with a glowing haze
        float h = max(d.y, 0.0);
        c = mix(uHorizon.rgb, uZenith.rgb, pow(h, 0.45)) * (0.75 + 0.7 * vfbm(vec3(d.xz / (0.25 + h), uSkyA.z) * 2.2, 5));
        if (d.y < 0.0) c = uHorizon.rgb * 0.5 * exp(d.y * 3.0);
    } else if (uSkyA.x > 0.5) { // space: nebula
        float a = vfbm(d * 2.1 + uSkyA.z, 6), b = vfbm(d * 3.7 + 4.0 * a + uSkyA.z * 2.0, 6);
        float band = exp(-sq(dot(d, normalize(vec3(0.3, 0.9, 0.25))) * 2.2));
        c = (uZenith.rgb * pow(a * 1.35, 5.0) + uHorizon.rgb * pow(b * 1.35, 6.0)) * (0.25 + band * 1.7) * (1.0 - 0.75 * smoothstep(0.5, 0.75, vfbm(d * 5.0 + 9.0 + a, 5)) * band) + 0.0015;
    } else {
        c = texture(tAtmo, dirToUV(normalize(vec3(d.x, max(d.y, 0.004), d.z)))).rgb;
        if (d.y > 0.015 && uSkyA.y > 0.0) {
            vec3 sunL = sunThrough(vec3(0, Rg + 2000.0, 0), uSun.xyz) * 22.0, amb = texture(tAtmo, vec2(0.5, 0.02)).rgb * 1.3 + texture(tAtmo, dirToUV(normalize(vec3(-uSun.x, 0.12, -uSun.z)))).rgb * 0.35;
            // planar slab, bent down towards the horizon
            float up = sqrt(d.y * d.y + 0.003), t0 = 1400.0 / up, t1 = min(2900.0 / up, t0 + 9000.0), dt = (t1 - t0) / float(uCloudSteps);
            float T = 1.0, mu = dot(d, uSun.xyz), jit = dither(gl_FragCoord.xy); vec3 L = vec3(0);
            float ph = mix((1.0 - 0.64) / pow(1.64 - 1.6 * mu, 1.5), (1.0 - 0.04) / pow(1.04 + 0.4 * mu, 1.5), 0.55) / (4.0 * PI);
            for (int i = 0; i < uCloudSteps && T > 0.02; i++) {
                float t = t0 + dt * (float(i) + jit); vec3 p = vec3(d.x, up, d.z) * t;
                float den = cloudAt(p); if (den <= 0.0) continue;
                float od = 0.0; vec3 sd = normalize(uSun.xyz + vec3(0, 0.08, 0));
                for (int j = 0; j < 5; j++) od += cloudAt(p + sd * (60.0 + 150.0 * float(j) * (1.0 + 0.4 * float(j)))) * (90.0 + 90.0 * float(j));
                float beer = exp(-od * 0.011) + 0.28 * exp(-od * 0.0026), h = clamp((p.y - 1400.0) / 1500.0, 0.0, 1.0);
                vec3 S = sunL * beer * ph * 2.6 * (1.0 - 0.55 * exp(-den * 9.0)) + amb * (0.35 + 0.65 * h) * 0.55;
                float a = 1.0 - exp(-den * dt * 0.011);
                L += T * a * S; T *= 1.0 - a;
            }
            float fade = exp(-t0 * 0.00006) * smoothstep(0.015, 0.08, d.y);
            c = mix(c, c * T + L, fade);
        }
        if (d.y < 0.0) c = mix(c, c * vec3(0.32, 0.36, 0.4), smoothstep(0.0, -0.15, d.y));
        c *= uSkyA.w;
    }
    o = vec4(min(c, vec3(200)), 1);
}
#endif
