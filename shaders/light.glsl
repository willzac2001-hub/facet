// One instanced sphere per point light: only pixels it can reach are shaded.
#ifdef VS
layout(location = 0) in vec3 aPos; layout(location = 4) in vec4 iPosR; layout(location = 5) in vec4 iCol;
flat out vec4 vPosR; flat out vec4 vCol;
void main() { vPosR = iPosR; vCol = iCol; gl_Position = uVP * vec4(iPosR.xyz + aPos * iPosR.w * 1.06, 1); }
#endif
#ifdef FS
flat in vec4 vPosR; flat in vec4 vCol; out vec4 o;
uniform sampler2D tDepth, tA, tB;
void main() {
    vec2 uv = gl_FragCoord.xy * uRes.zw; float d = texture(tDepth, uv).r;
    vec3 P = worldAt(uv, d), ray = P - uCam.xyz; float dist = length(ray); ray /= dist; if (d >= 1.0) dist = 1e6;
    vec3 c = vec3(0), L = vPosR.xyz - P; float l2 = dot(L, L), r2 = vPosR.w * vPosR.w;
    if (d < 1.0 && l2 < r2) {
        vec4 a = texture(tA, uv), b = texture(tB, uv); vec3 albedo = a.rgb * a.rgb; float metal = a.a < 0.5 ? a.a / 0.49 : 0.0;
        c = brdf(unpackNormal(b.rgb), -ray, L * inversesqrt(l2), albedo * (1.0 - metal), mix(vec3(0.04), albedo, metal), max(b.a, 0.08)) * sq(clamp(1.0 - sq(l2 / r2), 0.0, 1.0)) / (l2 + 0.06);
    }
    if (vCol.a > 0.0) { // glow of the light in misty air, solved exactly along the view ray
        vec3 q = uCam.xyz - vPosR.xyz; float b = dot(ray, q), s = inversesqrt(max(dot(q, q) - b * b, 0.02));
        float h = sqrt(max(0.0, r2 - 1.0 / (s * s))), t0 = max(-b - h, 0.0), t1 = min(-b + h, dist);
        if (t1 > t0) c += vec3(s * (atan((t1 + b) * s) - atan((t0 + b) * s)) * vCol.a * sq(1.0 - clamp(1.0 / (s * s * r2), 0.0, 1.0)));
    }
    o = vec4(c * vCol.rgb, 1);
}
#endif
