// A body that has been bent, or painted with the air pressure on it. The game fills a box of numbers around the car:
// how far each spot has moved (xyz) and how badly it is folded (w).
uniform int uBend; // 0 off, 1 bent, 2 coloured by pressure
uniform sampler3D tBend; uniform vec4 uCarX, uCarY, uCarZ; uniform vec3 uBendLo, uBendHi;
vec3 toCar(vec3 w) { return vec3(dot(uCarX.xyz, w) + uCarX.w, dot(uCarY.xyz, w) + uCarY.w, dot(uCarZ.xyz, w) + uCarZ.w); }
vec4 bendAt(vec3 c) { vec3 n = vec3(textureSize(tBend, 0)); return textureLod(tBend, (clamp((c - uBendLo) / (uBendHi - uBendLo), 0.0, 1.0) * (n - 1.0) + 0.5) / n, 0.0); }
float fold(vec3 p) { return 1.0 - abs(2.0 * vnoise(p) - 1.0); } // sharp ridges, as creased steel has
vec3 bent(vec3 c, out float bad) { vec4 d = bendAt(c); bad = d.w; vec3 q = c * vec3(6.0, 5.0, 8.0); return d.xyz + (vec3(vnoise(q), vnoise(q + 17.0), vnoise(q + 31.0)) - 0.5) * 0.16 * d.w * d.w; }
void bend(inout vec3 w, inout vec3 n, out vec4 info) { // moves a point and turns its surface to match
    vec3 c = toCar(w); info = vec4(c, 0.0); if (uBend != 1) return;
    float bad, x; vec3 d = bent(c, bad); info.w = bad; vec3 nc = vec3(dot(uCarX.xyz, n), dot(uCarY.xyz, n), dot(uCarZ.xyz, n)); vec3 a = normalize(abs(nc.y) < 0.9 ? cross(nc, vec3(0, 1, 0)) : cross(nc, vec3(1, 0, 0))), b = cross(nc, a); const float e = 0.03;
    vec3 ta = a * e + bent(c + a * e, x) - d, tb = b * e + bent(c + b * e, x) - d, m = cross(ta, tb); float l = length(m); if (l > 1e-7) nc = m / l;
    w += uCarX.xyz * d.x + uCarY.xyz * d.y + uCarZ.xyz * d.z; n = uCarX.xyz * nc.x + uCarY.xyz * nc.y + uCarZ.xyz * nc.z; }
