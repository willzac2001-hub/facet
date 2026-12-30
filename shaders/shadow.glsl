// Include-style helper: sunlight visibility from the cascaded shadow maps.
uniform sampler2DArrayShadow tShadow;
int cascadeFor(float z) { return z < uSplits.x ? 0 : z < uSplits.y ? 1 : z < uSplits.z ? 2 : z < uSplits.w ? 3 : 4; }
float sunVisibility(vec3 p, vec3 n, float z, int taps, float rnd) {
    if (uSun.w < 0.5) return 1.0;
    int c = cascadeFor(z + rnd * z * 0.04); // jitter hides the seam between cascades
    if (c > 3) return 1.0;
    p += n * uTexel[c] * 1.8;
    vec3 s = (uShadow[c] * vec4(p, 1)).xyz * 0.5 + 0.5;
    if (s.z > 1.0) return 1.0;
    if (taps <= 1) return texture(tShadow, vec4(s.xy, float(c), s.z - 0.0004));
    float r = 0.0, px = 1.0 / float(textureSize(tShadow, 0).x) * max(c == 0 ? 2.4 : 1.7, min(uSunCol.w / uTexel[c], 90.0)); if (uSunCol.w > 0.0) taps = min(taps * 2, 40);
    for (int i = 0; i < taps; i++) {
        float a = float(i) * 2.39996 + rnd * 6.28318, d = sqrt((float(i) + 0.5) / float(taps));
        r += texture(tShadow, vec4(s.xy + vec2(cos(a), sin(a)) * d * px, float(c), s.z - 0.0004));
    }
    return r / float(taps);
}
