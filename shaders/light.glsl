// One instanced sphere per point light: only pixels it can reach are shaded.
#ifdef VS
layout(location = 0) in vec3 aPos; layout(location = 4) in vec4 iPosR; layout(location = 5) in vec4 iCol; layout(location = 6) in vec4 iDir;
flat out vec4 vPosR; flat out vec4 vCol; flat out vec4 vDir;
void main() { vPosR = iPosR; vCol = iCol; vDir = iDir; gl_Position = uVP * vec4(iPosR.xyz + aPos * iPosR.w * 1.06, 1); }
#endif
#ifdef FS
flat in vec4 vPosR; flat in vec4 vCol; flat in vec4 vDir; out vec4 o;
uniform sampler2D tDepth, tA, tB;
// Lamps that point somewhere. 1: dipped beam with its cut-off, kicked up towards the kerb. 2: main beam. 3: a street lamp
float beam(vec3 toPoint) {
    vec3 D = normalize(toPoint), F = vDir.xyz; float c = dot(D, F); if (vDir.w > 2.5) return smoothstep(0.15, 0.75, c); if (c < 0.05) return 0.0;
    vec3 R = normalize(cross(F, vec3(0, 1, 0))), U = cross(R, F); float h = dot(D, R) / c, v = dot(D, U) / c;
    if (vDir.w > 1.5) return exp(-sq(h / 0.17) - sq(v / 0.085)) + 0.22 * exp(-sq(h / 0.45) - sq(v / 0.20));
    float cut = -0.011 + clamp(-h * 0.22, 0.0, 0.035); return smoothstep(cut + 0.010, cut - 0.010, v) * exp(-sq(h / 0.45)) * (0.16 * exp(-sq(v / 0.30)) + exp(-sq((v + 0.022) / 0.040))) + 0.004 * exp(-sq(h / 0.6) - sq(v / 0.3));
}
float seen(vec3 P, vec3 L, float len) { // does anything on the screen stand between here and the lamp?
    float j = dither(gl_FragCoord.xy), s = min(len * 0.92, 14.0); for (int i = 0; i < 12; i++) { float t = (float(i) + j + 0.3) / 12.0; vec4 q = uVP * vec4(P + L * (t * t * s + 0.05), 1.0); if (q.w <= 0.0) break; vec2 uv = q.xy / q.w * 0.5 + 0.5; if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) break; float z = linearZ(texture(tDepth, uv).r); if (z < q.w - 0.12 - 0.01 * q.w && z > q.w - 2.5) return 0.0; } return 1.0;
}
void main() {
    vec2 uv = gl_FragCoord.xy * uRes.zw; float d = texture(tDepth, uv).r;
    vec3 P = worldAt(uv, d), ray = P - uCam.xyz; float dist = length(ray); ray /= dist; if (d >= 1.0) dist = 1e6;
    vec3 c = vec3(0), L = vPosR.xyz - P; float l2 = dot(L, L), r2 = vPosR.w * vPosR.w;
    if (d < 1.0 && l2 < r2) {
        vec4 a = texture(tA, uv), b = texture(tB, uv); vec3 albedo = a.rgb * a.rgb; float metal = a.a < 0.5 ? a.a / 0.49 : 0.0;
        c = brdf(unpackNormal(b.rgb), -ray, L * inversesqrt(l2), albedo * (1.0 - metal), mix(vec3(0.04), albedo, metal), max(b.a, 0.08)) * sq(clamp(1.0 - sq(l2 / r2), 0.0, 1.0)) / (l2 + 0.06);
    }
    if (vDir.w > 0.0 && dot(c, vec3(1)) > 0.0) { float b = beam(-L); if (b > 0.002 && vDir.w < 2.5) b *= seen(P, L * inversesqrt(l2), sqrt(l2)); c *= b; }
    if (vCol.a > 0.0) { // glow of the light in misty air, solved exactly along the view ray
        vec3 q = uCam.xyz - vPosR.xyz; float b = dot(ray, q), s = inversesqrt(max(dot(q, q) - b * b, 0.02));
        float h = sqrt(max(0.0, r2 - 1.0 / (s * s))), t0 = max(-b - h, 0.0), t1 = min(-b + h, dist);
        if (t1 > t0) c += vec3(s * (atan((t1 + b) * s) - atan((t0 + b) * s)) * vCol.a * sq(1.0 - clamp(1.0 / (s * s * r2), 0.0, 1.0)));
    }
    o = vec4(c * vCol.rgb, 1);
}
#endif
