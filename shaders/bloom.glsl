// PASS 0: shrink (13 taps). PASS 1: grow and add.
#ifdef FS
in vec2 vUV; out vec4 o;
uniform sampler2D tIn; uniform float uFirst;
vec3 s(vec2 p) { vec3 c = textureLod(tIn, vUV + p / vec2(textureSize(tIn, 0)), 0.0).rgb; return c; }
vec3 k(vec3 c) { return uFirst > 0.5 ? c / (1.0 + max(c.r, max(c.g, c.b)) * 0.08) : c; } // tame single very bright pixels
void main() {
    if (PASS == 0) {
        vec3 c = (k(s(vec2(-1, -1))) + k(s(vec2(1, -1))) + k(s(vec2(-1, 1))) + k(s(vec2(1, 1)))) * 0.125;
        c += (k(s(vec2(-2, -2))) + k(s(vec2(2, -2))) + k(s(vec2(-2, 2))) + k(s(vec2(2, 2)))) * 0.03125;
        c += (k(s(vec2(0, -2))) + k(s(vec2(-2, 0))) + k(s(vec2(2, 0))) + k(s(vec2(0, 2)))) * 0.0625 + k(s(vec2(0))) * 0.125;
        o = vec4(max(c, vec3(0)), 1);
    } else {
        vec3 c = s(vec2(0)) * 4.0 + (s(vec2(1, 0)) + s(vec2(-1, 0)) + s(vec2(0, 1)) + s(vec2(0, -1))) * 2.0 + s(vec2(1, 1)) + s(vec2(-1, 1)) + s(vec2(1, -1)) + s(vec2(-1, -1));
        o = vec4(c / 16.0, 1);
    }
}
#endif
