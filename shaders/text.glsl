// 2D overlay: letters, plus boxes, lines and circles drawn as smooth rounded rectangles.
#ifdef VS
layout(location = 0) in vec4 aPosUV; layout(location = 1) in vec4 aColor; layout(location = 2) in vec4 aBox;
out vec2 vT; out vec4 vC; flat out vec4 vB; uniform vec2 uScreen;
void main() { vT = aPosUV.zw; vC = aColor; vB = aBox; gl_Position = vec4(aPosUV.xy / uScreen * vec2(2, -2) + vec2(-1, 1), 0, 1); }
#endif
#ifdef FS
in vec2 vT; in vec4 vC; flat in vec4 vB; out vec4 o; uniform sampler2D tFont;
void main() {
    if (vB.x <= 0.0) { o = vec4(vC.rgb, vC.a * texture(tFont, vT).r); return; }
    vec2 q = abs(vT) - vB.xy + vB.z; // distance to a rounded box: half size xy, corner radius z, softness w
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vB.z;
    o = vec4(vC.rgb, vC.a * clamp(0.5 - d / vB.w, 0.0, 1.0));
}
#endif
