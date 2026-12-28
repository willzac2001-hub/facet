// Light that adds to the picture: sword blades, trails, sparks, bolts. Fades out softly where it meets a surface.
#ifdef VS
layout(location = 0) in vec3 aPos; layout(location = 1) in vec2 aUV; layout(location = 2) in vec3 aCol;
out vec2 vU; out vec3 vC; out float vW;
void main() { vU = aUV; vC = aCol; gl_Position = uVP * vec4(aPos, 1); vW = gl_Position.w; }
#endif
#ifdef FS
in vec2 vU; in vec3 vC; in float vW; out vec4 o; uniform sampler2D tDepth;
void main() {
    float d = linearZ(texture(tDepth, gl_FragCoord.xy * uRes.zw).r), soft = clamp((d - vW) / 0.12 + 0.35, 0.0, 1.0);
    o = vec4(vC * sq(max(0.0, 1.0 - dot(vU, vU))) * soft, 1);
}
#endif
