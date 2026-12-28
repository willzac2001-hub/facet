// PASS 0: half resolution ambient occlusion. PASS 1: depth aware blur.
#ifdef FS
in vec2 vUV; out vec4 o;
uniform sampler2D tDepth, tB, tAO; uniform vec2 uProjScale;
void main() {
    float d = textureLod(tDepth, vUV, 0.0).r;
    if (d >= 1.0) { o = vec4(1); return; }
    float z = linearZ(d);
    if (PASS == 1) {
        vec2 px = 1.0 / vec2(textureSize(tAO, 0)); float s = 0.0, w = 0.0;
        for (int y = -2; y < 2; y++) for (int x = -2; x < 2; x++) {
            vec2 uv = vUV + (vec2(x, y) + 0.5) * px; float k = max(0.0, 1.0 - abs(linearZ(textureLod(tDepth, uv, 0.0).r) - z) / (0.04 * z)) + 1e-4;
            s += textureLod(tAO, uv, 0.0).r * k; w += k;
        }
        o = vec4(s / w); return;
    }
    vec3 P = worldAt(vUV, d), N = unpackNormal(textureLod(tB, vUV, 0.0).rgb);
    float R = clamp(z * 0.06, 0.35, 6.0), occ = 0.0; int n = int(uQuality.w);
    vec2 ext = uProjScale * R / z; float rnd = dither(gl_FragCoord.xy) * 6.28318;
    for (int i = 0; i < n; i++) {
        float t = (float(i) + 0.5) / float(n), a = rnd + float(i) * 2.39996;
        vec2 uv = vUV + vec2(cos(a), sin(a)) * ext * t;
        vec3 v = worldAt(uv, textureLod(tDepth, uv, 0.0).r) - P; float l2 = dot(v, v);
        occ += max(0.0, dot(v, N) - 0.015 * z * 0.2) / (l2 + 0.02 * R) * sq(max(0.0, 1.0 - l2 / (R * R)));
    }
    o = vec4(pow(clamp(1.0 - occ * 1.9 * R / float(n), 0.0, 1.0), 1.4));
}
#endif
