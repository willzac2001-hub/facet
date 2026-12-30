// Windows: drawn over the finished scene. They darken what is behind them a little and mirror the surroundings.
#ifdef VS
layout(location = 0) in vec3 aPos; layout(location = 1) in vec4 aNormal; layout(location = 2) in vec4 aColor; layout(location = 3) in vec4 aMat;
layout(location = 4) in vec4 iR0; layout(location = 5) in vec4 iR1; layout(location = 6) in vec4 iR2; layout(location = 7) in vec4 iTint;
out vec3 vP; out vec3 vN; out vec4 vC; out vec4 vB;
#include bend
void main() { vec4 l = vec4(aPos, 1); vec3 n = aNormal.xyz + (aMat.rgb - 0.5) * 4.0 / 511.0; vP = vec3(dot(iR0, l), dot(iR1, l), dot(iR2, l)); vN = vec3(dot(iR0.xyz, n), dot(iR1.xyz, n), dot(iR2.xyz, n)); vC = vec4(aColor.rgb, 1) * iTint; vB = vec4(0); if (uBend == 1) bend(vP, vN, vB); gl_Position = uVP * vec4(vP, 1); }
#endif
#ifdef FS
in vec3 vP; in vec3 vN; in vec4 vC; in vec4 vB; out vec4 o;
#include bend
 uniform sampler2D tDepth, tSky;
#include shadow
void main() {
    if (gl_FragCoord.z > texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r) discard;
    float crack = 0.0; if (uBend == 1 && vB.w > 0.06) { // laminated screens craze all over, side windows fall out
        float k = smoothstep(0.06, 0.35, vB.w); if (abs(dot(vN, uCarX.xyz)) > 0.6 && k > 0.55) discard; vec3 q = vB.xyz * vec3(17.0, 21.0, 17.0); float a = abs(2.0 * vnoise(q) - 1.0), b = abs(2.0 * vnoise(q * 2.1 + 9.0) - 1.0); crack = max(smoothstep(0.10 * k, 0.0, a), 0.7 * smoothstep(0.12 * k, 0.0, b)) * k; }
    vec3 N = normalize(vN), V = normalize(uCam.xyz - vP); float nv = max(dot(N, V), 1e-3), F = fresnel(vec3(0.05), nv).x;
    vec3 c = around(tSky, vP, reflect(-V, N), 0.03) * F;
    if (uSun.w > 0.5 && uRoom[0].w < 0.5) c += brdf(N, V, uSun.xyz, vec3(0), vec3(0.05), 0.07) * uSunCol.rgb * sunVisibility(vP, N, linearZ(gl_FragCoord.z), 1, 0.0);
    c += crack * 0.35 * (ambientSH(vec3(0, 1, 0)) + (uRoom[0].w > 0.5 ? uRoom[6].rgb * 0.02 : vec3(0)));
    o = vec4(c * vC.a, mix(1.0, sqrt(vC.g) * (1.0 - F), vC.a)); // alpha: how much of what is behind gets through
}
#endif
