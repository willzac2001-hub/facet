// PASS 0: bloom mix, filmic tone curve, grading. PASS 1: FXAA edge smoothing.
#ifdef FS
in vec2 vUV; out vec4 o;
uniform sampler2D tHDR, tBloom; uniform float uSharp;
vec3 crisp(vec3 c, vec2 p) { // when the picture is enlarged to the window, bring edges back without halos
    if (uSharp <= 0.0) return c; vec3 a = texture(tHDR, vUV + vec2(p.x, 0)).rgb, b = texture(tHDR, vUV - vec2(p.x, 0)).rgb, d = texture(tHDR, vUV + vec2(0, p.y)).rgb, e = texture(tHDR, vUV - vec2(0, p.y)).rgb;
    vec3 lo = min(c, min(min(a, b), min(d, e))), hi = max(c, max(max(a, b), max(d, e))); return clamp(c + (c - (a + b + d + e) * 0.25) * uSharp, lo, hi);
}
vec3 aces(vec3 c) { // Stephen Hill's fit
    c = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777) * c;
    c = (c * (c + 0.0245786) - 0.000090537) / (c * (0.983729 * c + 0.4329510) + 0.238081);
    return clamp(mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602) * c, 0.0, 1.0);
}
void main() {
    if (PASS == 0) {
        vec3 c = mix(texture(tHDR, vUV).rgb, texture(tBloom, vUV).rgb, uPost.y) * uPost.x;
        vec2 q = vUV - 0.5; c *= 1.0 - uPost.w * smoothstep(0.15, 0.75, dot(q, q) * 1.5);
        c = aces(c); float l = dot(c, vec3(0.2126, 0.7152, 0.0722)); c = max(mix(vec3(l), c, uPost.z), 0.0);
        c = mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
        c += (hash13(ivec3(gl_FragCoord.xy, int(uClip.w) & 255)) - 0.5) * 0.012;
        o = vec4(c, dot(c, vec3(0.299, 0.587, 0.114))); return;
    }
    vec2 p = 1.0 / vec2(textureSize(tHDR, 0)); vec4 m = texture(tHDR, vUV);
    float nw = texture(tHDR, vUV + vec2(-1, -1) * p).a, ne = texture(tHDR, vUV + vec2(1, -1) * p).a, sw = texture(tHDR, vUV + vec2(-1, 1) * p).a, se = texture(tHDR, vUV + vec2(1, 1) * p).a;
    float lo = min(m.a, min(min(nw, ne), min(sw, se))), hi = max(m.a, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.04, hi * 0.1)) { o = vec4(crisp(m.rgb, p), 1); return; }
    vec2 dir = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + max((nw + ne + sw + se) * 0.03125, 0.0078)), -8.0, 8.0) * p;
    vec4 a = 0.5 * (texture(tHDR, vUV + dir * (1.0 / 3.0 - 0.5)) + texture(tHDR, vUV + dir * (2.0 / 3.0 - 0.5)));
    vec4 b = a * 0.5 + 0.25 * (texture(tHDR, vUV - dir * 0.5) + texture(tHDR, vUV + dir * 0.5));
    o = vec4(crisp(b.a < lo || b.a > hi ? a.rgb : b.rgb, p), 1);
}
#endif
