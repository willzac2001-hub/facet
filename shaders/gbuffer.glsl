// Geometry pass. Writes 8 bytes of surface data per pixel; also used for shadows (DEPTH_ONLY).
#ifdef VS
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec4 aMat;
layout(location = 4) in vec4 iR0;
layout(location = 5) in vec4 iR1;
layout(location = 6) in vec4 iR2;
layout(location = 7) in vec4 iTint;
layout(location = 8) in float iPhase;
uniform mat4 uPassVP;
#include bend
#ifdef FADE
flat out float vFade;
#endif
#ifdef WIRE
#define OUT(x) g##x
#else
#define OUT(x) v##x
#endif
out vec4 OUT(Bend); out vec3 OUT(World); out vec3 OUT(Local); out vec3 OUT(Normal); out vec4 OUT(Color); out vec4 OUT(Mat);
void main() {
    vec4 l = vec4(aPos, 1);
    vec3 w = vec3(dot(iR0, l), dot(iR1, l), dot(iR2, l));
    if (aColor.a > 0.0) { // wind
        float t = uCam.w * 1.6 + fract(iPhase) * 6.28 + dot(w.xz, vec2(0.11, 0.07));
        w.xz += (vec2(sin(t), cos(t * 0.8)) * 0.6 + sin(t * 2.7) * 0.2) * aColor.a * 0.55;
    }
    vec3 n = vec3(dot(iR0.xyz, aNormal.xyz), dot(iR1.xyz, aNormal.xyz), dot(iR2.xyz, aNormal.xyz)); OUT(Bend) = vec4(0); if (uBend > 0) bend(w, n, OUT(Bend));
    gl_Position = uPassVP * vec4(w, 1);
#ifdef FADE
    vFade = floor(iPhase);
#endif
#ifndef DEPTH_ONLY
    OUT(World) = w; OUT(Local) = aPos;
    OUT(Normal) = n;
    OUT(Color) = vec4(aColor.rgb * iTint.rgb, iTint.a);
    OUT(Mat) = aMat;
#endif
}
#endif
#ifdef GS
layout(triangles) in; layout(triangle_strip, max_vertices = 3) out;
in vec3 gWorld[]; in vec3 gLocal[]; in vec3 gNormal[]; in vec4 gColor[]; in vec4 gMat[]; in vec4 gBend[];
out vec4 vBend; out vec3 vWorld; out vec3 vLocal; out vec3 vNormal; out vec4 vColor; out vec4 vMat; noperspective out vec3 vBary;
void main() {
    for (int i = 0; i < 3; i++) {
        gl_Position = gl_in[i].gl_Position;
        vWorld = gWorld[i]; vLocal = gLocal[i]; vNormal = gNormal[i]; vColor = gColor[i]; vMat = gMat[i]; vBend = gBend[i];
        vBary = vec3(i == 0, i == 1, i == 2);
        EmitVertex();
    }
}
#endif
#ifdef FS
#ifdef DEPTH_ONLY
void main() {}
#else
in vec3 vWorld; in vec3 vLocal; in vec3 vNormal; in vec4 vColor; in vec4 vMat; in vec4 vBend;
#include bend
#ifdef FADE
flat in float vFade;
#endif
#ifdef WIRE
noperspective in vec3 vBary;
#endif
layout(location = 0) out vec4 oA; layout(location = 1) out vec4 oB;
float bump(vec3 p) { return vnoise(p) * 0.6 + vnoise(p * 2.7) * 0.3 + vnoise(p * 7.1) * 0.13; }
void main() {
#ifdef FADE // one level of detail dissolves into the next: 1..31 keeps that share of the pixels, 33..63 keeps the others
    float f = mod(vFade, 32.0) / 32.0, d = dither(gl_FragCoord.xy);
    if (vFade > 32.0 ? d < f : vFade > 0.0 && d >= f) discard;
#endif
    vec3 n = normalize(gl_FrontFacing ? vNormal : -vNormal), albedo = vColor.rgb;
    float rough = vMat.r, dist = length(vWorld - uCam.xyz);
    if (vMat.a > 0.0) { // procedural detail, faded out before it turns into shimmer
        float k = vMat.a * smoothstep(90.0, 10.0, dist);
        float b = bump(vLocal * 2.3);
        albedo *= mix(1.0, 0.8 + 0.4 * b, vMat.a);
        if (k > 0.01) {
            const float e = 0.03;
            vec3 g = vec3(bump((vLocal + vec3(e, 0, 0)) * 2.3), bump((vLocal + vec3(0, e, 0)) * 2.3), bump((vLocal + vec3(0, 0, e)) * 2.3)) - b;
            n = normalize(n - (g - n * dot(g, n)) / e * 0.22 * k);
        }
        float near = smoothstep(14.0, 2.0, dist); if (near > 0.0) albedo *= 1.0 + (vnoise(vLocal * 95.0) - 0.5) * 0.9 * near * min(vMat.a * 2.5, 1.0); // grit you can see up close
        rough = clamp(rough + (b - 0.5) * 0.25 * vMat.a, 0.05, 1.0);
    }
    float metal = vMat.g;
    if (uBend == 1 && vBend.w > 0.03) { // creases too fine for the model, and paint cracked off along them
        float k = vBend.w; vec3 p = vBend.xyz * 11.0; const float e = 0.12; float h = fold(p) + 0.5 * fold(p * 2.3); vec3 g = vec3(fold(p + vec3(e, 0, 0)) + 0.5 * fold((p + vec3(e, 0, 0)) * 2.3), fold(p + vec3(0, e, 0)) + 0.5 * fold((p + vec3(0, e, 0)) * 2.3), fold(p + vec3(0, 0, e)) + 0.5 * fold((p + vec3(0, 0, e)) * 2.3)) - h;
        g = (uCarX.xyz * g.x + uCarY.xyz * g.y + uCarZ.xyz * g.z) / e; n = normalize(n - (g - n * dot(g, n)) * 0.20 * smoothstep(0.03, 0.8, k)); float bare = smoothstep(1.32, 1.46, h) * smoothstep(0.35, 0.8, k); albedo = mix(albedo, vec3(0.17, 0.165, 0.16), bare); rough = mix(rough, 0.6, bare); metal = bare > 0.5 ? 0.45 : metal; }
    if (uBend == 2) { vec3 c = vBend.xyz + vec3(dot(uCarX.xyz, n), dot(uCarY.xyz, n), dot(uCarZ.xyz, n)) * 0.09; float cp = bendAt(c).w; albedo = cp > 0.0 ? mix(vec3(0.10, 0.42, 0.16), cp < 0.5 ? vec3(0.75, 0.62, 0.05) : vec3(0.75, 0.08, 0.03), cp < 0.5 ? cp * 2.0 : clamp(cp * 2.0 - 1.0, 0.0, 1.0)) : mix(vec3(0.10, 0.42, 0.16), vec3(0.03, 0.10, 0.62), clamp(-cp * 1.3, 0.0, 1.0)); if (cp > 0.0 && cp < 0.5) albedo = mix(vec3(0.10, 0.42, 0.16), vec3(0.75, 0.62, 0.05), cp * 2.0); else if (cp >= 0.5) albedo = mix(vec3(0.75, 0.62, 0.05), vec3(0.75, 0.08, 0.03), clamp(cp * 2.0 - 1.0, 0.0, 1.0)); rough = 0.55; metal = 0.0; }
    if (uClip.z > 0.0 && n.y > 0.8) { // rain: puddles collect in noise shaped dips on flat ground
        float p = smoothstep(0.62 - uClip.z * 0.4, 0.72 - uClip.z * 0.4, vfbm(vWorld * vec3(0.16, 0.0, 0.16), 4));
        rough = mix(mix(rough, 0.32, uClip.z), 0.04, p);
        albedo *= mix(0.75, 0.45, p);
        n = normalize(mix(n, vec3(0, 1, 0), p));
        vec2 q = vWorld.xz * 3.0; // rain ripples
        if (p > 0.1 && dist < 40.0) for (int i = 0; i < 2; i++) {
            ivec3 c = ivec3(floor(q.x), i, floor(q.y));
            float h = hash13(c), t = fract(uCam.w * 0.9 + h);
            vec2 o = fract(q) - (0.3 + 0.4 * vec2(h, hash13(c + 57)));
            float r = length(o), w = sin((r - t * 0.45) * 60.0) * smoothstep(0.08, 0.0, abs(r - t * 0.45)) * (1.0 - t);
            n = normalize(n + vec3(o.x, 0, o.y) / max(r, 0.01) * w * 0.08);
            q = q * 1.3 + 4.7;
        }
    }
    float em = vMat.b * vColor.a;
#ifdef WIRE
    vec3 bw = fwidth(vBary), bs = smoothstep(vec3(0), bw * 1.3, vBary);
    float line = (1.0 - min(bs.x, min(bs.y, bs.z))) * clamp(0.7 / max(bw.x, max(bw.y, bw.z)) * 0.25, 0.0, 1.0);
    albedo = mix(albedo, vec3(0.02, 0.05, 0.08), line); rough = mix(rough, 0.9, line);
#endif
    oA = vec4(albedo, em > 0.004 ? 0.51 + 0.49 * em : metal * 0.49);
    oB = vec4(packNormal(n), rough);
}
#endif
#endif
