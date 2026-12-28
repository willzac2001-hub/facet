// Half resolution ray march through height fog. Sampling the shadow map gives the light shafts.
#ifdef FS
in vec2 vUV; out vec4 o;
uniform sampler2D tDepth;
#include shadow
float fogDensity(float y) { return uFog.x * exp(-max(y - uFog.z, -20.0) * uFog.y); }
void main() {
    float d = textureLod(tDepth, vUV, 0.0).r; vec3 P = worldAt(vUV, d), ray = P - uCam.xyz; float len = length(ray); ray /= len;
    if (d >= 1.0) len = 1e5;
    if (uWater.y > 0.5 && ray.y < 0.0 && uCam.y > uWater.x) len = min(len, (uWater.x - uCam.y) / ray.y);
    float far = min(len, uFogCol.w), g = uFog.w, mu = dot(ray, uSun.xyz), T = 1.0; int n = int(uQuality.z);
    float ph = mix((1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5), 1.0, 0.3) / (4.0 * PI);
    vec3 amb = (uSH[0].rgb + uSH[1].rgb * 0.3) * 1.0, L = vec3(0); float j = dither(gl_FragCoord.xy), prev = 0.0;
    vec3 fwd = -vec3(uView[0][2], uView[1][2], uView[2][2]); float cosv = dot(ray, fwd);
    for (int i = 0; i < n; i++) {
        float e = far * sq((float(i) + 1.0) / float(n)), dt = e - prev, t = prev + dt * j; prev = e;
        vec3 p = uCam.xyz + ray * t; float k = fogDensity(p.y); if (k < 1e-7) continue;
        float a = 1.0 - exp(-k * dt), s = sunVisibility(p, vec3(0), t * cosv, 1, 0.0);
        L += T * a * (uSunCol.rgb * ph * s + amb); T *= 1.0 - a;
    }
    if (len > far) { // everything past the march, without shadows
        float y = uCam.y + ray.y * far, rest = min(len, 2e4) - far, f = uFog.y * ray.y;
        float od = fogDensity(y) * (abs(f * rest) > 1e-4 ? (1.0 - exp(-clamp(f * rest, -30.0, 60.0))) / f : rest), a = 1.0 - exp(-max(od, 0.0));
        L += T * a * (uSunCol.rgb * ph * 0.8 + amb); T *= 1.0 - a;
    }
    o = vec4(L * uFogCol.rgb, T);
}
#endif
