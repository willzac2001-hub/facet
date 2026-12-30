// Full screen: sunlight, ambient light and sky reflection on everything the geometry pass wrote.
// Pixels with no geometry get the sky plus the parts of it that need to be razor sharp.
#ifdef FS
in vec2 vUV; out vec4 o;
uniform sampler2D tDepth, tA, tB, tSky, tAO;
#include shadow
vec3 stars(vec3 d) {
    vec3 p = d * 190.0; ivec3 c = ivec3(floor(p)); float h = hash13(c);
    if (h < 0.982) return vec3(0);
    vec3 s = vec3(c) + 0.25 + 0.5 * vec3(hash13(c + 11), hash13(c + 23), hash13(c + 37));
    float r = length(cross(d, normalize(s))) * 190.0, b = pow((h - 0.982) / 0.018, 7.0) * 3.0 + 0.06;
    return mix(vec3(1.0, 0.75, 0.55), vec3(0.6, 0.78, 1.0), hash13(c + 71)) * b * smoothstep(0.17, 0.0, r) * (0.8 + 0.2 * sin(uCam.w * 3.0 + h * 9e3));
}
vec4 planet(vec3 d) { // banded gas giant with rings, evaluated per pixel so it is never blurry
    vec3 c = uPlanet.xyz; float R = sin(uPlanet.w), b = dot(d, c), h = b * b - 1.0 + R * R; vec4 r = vec4(0);
    vec3 axis = normalize(vec3(0.35, 0.9, -0.25));
    if (h > 0.0) {
        float t = b - sqrt(h); vec3 n = (d * t - c) / R; float lat = dot(n, axis);
        vec3 e = normalize(cross(axis, vec3(0, 0, 1))), f = cross(axis, e); float lon = atan(dot(n, e), dot(n, f));
        float w = vfbm(vec3(cos(lon) * 2.0, lat * 7.0, sin(lon) * 2.0), 6), bands = vfbm(vec3(1.7, lat * 9.0 + (w - 0.5) * 1.6, 3.0), 5);
        vec3 col = mix(vec3(0.50, 0.27, 0.15), vec3(0.92, 0.74, 0.52), smoothstep(0.28, 0.66, bands)); col = mix(col, vec3(0.30, 0.38, 0.5), smoothstep(0.6, 1.0, abs(lat)) * 0.7);
        float nl = dot(n, uSun.xyz), rim = pow(1.0 - max(dot(n, -d), 0.0), 3.0);
        float ringT = dot(n * R, axis) / max(1e-4, dot(uSun.xyz, axis)); vec3 rp = n - uSun.xyz * ringT / R; float rr = length(rp);
        float sh = ringT < 0.0 && rr > 1.35 && rr < 2.3 ? 0.35 + 0.4 * vnoise(vec3(rr * 22.0, 0, 0)) : 1.0;
        r = vec4(uSunCol.rgb * 0.11 * (col * smoothstep(-0.08, 0.5, nl) * sh + vec3(0.35, 0.55, 1.0) * rim * smoothstep(-0.25, 0.4, nl) * 0.7), smoothstep(0.0, 0.0008, h));
        r.rgb *= r.a;
    }
    float t = dot(c, axis) / dot(d, axis);
    if (t > 0.0) {
        vec3 q = (d * t - c) / R; float rr = length(q);
        if (rr > 1.35 && rr < 2.3 && !(h > 0.0 && t > b)) {
            float a = (0.25 + 0.75 * vfbm(vec3(rr * 17.0, 0, 0), 4)) * smoothstep(1.35, 1.42, rr) * smoothstep(2.3, 2.22, rr) * smoothstep(0.0, 0.03, abs(rr - 1.93));
            float l = dot(q, uSun.xyz), shadow = l < 0.0 && length(q - uSun.xyz * l) < 1.0 ? 0.03 : 1.0;
            vec3 rc = uSunCol.rgb * vec3(0.85, 0.72, 0.58) * 0.06 * shadow;
            r = vec4(rc * a + r.rgb * (1.0 - a), a + r.a * (1.0 - a));
        }
    }
    return r;
}
void main() {
    float d = texture(tDepth, vUV).r;
    vec3 P = worldAt(vUV, d), V = normalize(uCam.xyz - P);
    if (d >= 1.0) {
        vec3 dir = -V, c = textureLod(tSky, dirToUV(dir), 0.0).rgb;
        float mu = dot(dir, uSun.xyz), night = uSkyA.x > 0.5 ? (uSkyA.x < 1.5 ? 1.0 : 0.0) : max(smoothstep(0.02, -0.12, uSun.y), smoothstep(0.3, 0.08, uSkyA.w));
        if (night > 0.0 && dir.y > -0.02 - uSkyA.x) c += stars(dir) * night;
        if (uSkyA.x < 1.5) {
            float clear = uSkyA.x > 0.5 ? 1.0 : exp(-max(0.0, dot(c, vec3(0.33)) - 6.0) * 0.1);
            c += uSunCol.rgb * (smoothstep(0.99994, 0.99997, mu) * 60.0 + (uSkyA.x > 0.5 ? pow(max(mu, 0.0), 3000.0) * 3.0 + pow(max(mu, 0.0), 200.0) * 0.12 : 0.0)) * clear * step(0.0, dir.y + uSkyA.x);
        }
        if (uPlanet.w > 0.0) { vec4 p = planet(dir); c = c * (1.0 - p.a) + p.rgb; }
        o = vec4(c, 1); return;
    }
    vec4 a = texture(tA, vUV), b = texture(tB, vUV);
    vec3 N = unpackNormal(b.rgb), albedo = a.rgb * a.rgb;
    float rough = b.a, metal = a.a < 0.5 ? a.a / 0.49 : 0.0, em = a.a > 0.5 ? (a.a - 0.51) / 0.49 : 0.0;
    bool paint = isPaint(metal), indoors = uRoom[0].w > 0.5;
    vec3 f0 = mix(vec3(0.04), albedo, metal), diff = albedo * (1.0 - metal);
    if (paint) { f0 = albedo * 0.55 + 0.015; diff = albedo * 0.62; rough = 0.42; }
    float z = linearZ(d), ao = texture(tAO, vUV).r, nv = max(dot(N, V), 1e-3);
    float vis = dot(N, uSun.xyz) > (indoors ? -0.4 : 0.0) ? sunVisibility(P, N, z, int(uQuality.x), dither(gl_FragCoord.xy)) : 0.0;
    vec3 c = brdf(N, V, uSun.xyz, diff, f0, rough) * uSunCol.rgb * vis;
    vec3 aoc = mix(vec3(ao), vec3(1), (1.0 - ao) * diff * 0.6); // bright surfaces bounce light back into creases
    c += diff * ambientSH(N) * aoc;
    float open = 1.0;
    if (indoors) { open = mix(1.0, vis, smoothstep(-0.2, 0.5, N.y)); c += diff / PI * stripDiffuse(P, N) * mix(vec3(0.16), vec3(1), open) * mix(vec3(1), aoc, 0.6); open = 0.35 + 0.65 * open; }
    vec3 R = reflect(-V, N);
    float so = clamp(pow(nv + ao, exp2(-16.0 * rough - 1.0)) - 1.0 + ao, 0.0, 1.0);
    if (paint) { // light passes through the lacquer twice, and the lacquer itself is a clear mirror
        vec3 F = fresnel(vec3(0.045), nv); float ho = clamp(ao * 1.6 - 0.1, 0.0, 1.0);
        c += around(tSky, P, R, rough) * envBRDF(f0, rough, nv) * so; c *= 1.0 - F;
        c += around(tSky, P, R, 0.05) * F * ho + brdf(N, V, uSun.xyz, vec3(0), vec3(0.045), 0.10) * uSunCol.rgb * vis;
    } else c += (indoors ? roomLight(P, R, rough) * open : textureLod(tSky, dirToUV(R), sqrt(rough) * 7.5).rgb * smoothstep(-0.3, 0.1, R.y + uSkyA.x)) * envBRDF(f0, rough, nv) * so;
    // light bounced up from sunlit ground nearby, a cheap stand-in for global illumination
    c += diff * uSunCol.rgb * max(uSun.y, 0.0) * 0.022 * (0.5 - 0.5 * N.y) * ao * uSun.w;
    c += albedo * em * em * 26.0;
    o = vec4(c, 1);
}
#endif
