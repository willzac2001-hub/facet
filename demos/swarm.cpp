// Swarm: up to a quarter of a million little cubes that keep rebuilding themselves into new shapes.
#include "engine.h"
#include "font.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
using namespace facet;

class Swarm : public Demo {
    static constexpr int Shapes = 7;
    int count = 60000, shape = 0; float since = 0; bool automatic = true, calm = false;
    std::vector<vec3> pos, vel; std::vector<Instance> inst; std::vector<vec2> letters; MeshRef cube, floor; vec3 poke; float pokeFor = 0, face = 0;
    static const char* name(int i) { static const char* n[] = {"Sphere", "Knot", "Galaxy", "Double helix", "Facet", "Waves", "Hopf rings"}; return n[i]; }

    vec3 target(int i, int s, float t) const { // where cube i belongs in shape s
        Rng r(uint32_t(i) * 7 + 1); float a = r.f(), b = r.f(), c = r.f(), u = float(i) / float(count);
        switch (s) {
        case 0: { float z = 1 - 2 * u, p = float(i) * 2.399963f, q = std::sqrt(std::max(0.f, 1 - z * z)); vec3 d(q * std::cos(p + t * 0.2f), z, q * std::sin(p + t * 0.2f)); return d * (5.2f + 0.7f * noise(d * 2.2f + vec3(0, t * 0.5f, 0)) - (c < 0.25f ? 2.4f : 0)) + vec3(0, 6.5f, 0); }
        case 1: { auto k = [](float q) { return vec3(std::sin(q) + 2 * std::sin(2 * q), std::cos(q) - 2 * std::cos(2 * q), -std::sin(3 * q)) * 1.75f; }; float q = u * 2 * PI + t * 0.08f; vec3 p = k(q), d = normalize(k(q + 0.01f) - p), x = normalize(cross(d, {0.1f, 0.2f, 1})), y = cross(d, x); float w = a * 2 * PI + q * 9, rad = 0.72f * std::sqrt(0.55f + 0.45f * b); return p + (x * std::cos(w) + y * std::sin(w)) * rad + vec3(0, 6.5f, 0); }
        case 2: { float d = 0.5f + 11 * std::pow(a, 0.75f), arm = std::floor(b * 3) * 2.0944f, w = arm + 5.5f / (0.6f + d * 0.22f) + (c - 0.5f) * (0.5f + 1.2f * b) - t * 1.5f / (1.5f + d * 0.4f); float h = (r.f() - 0.5f) * 2.6f * std::exp(-d * 0.35f) + (r.f() - 0.5f) * 0.3f; return {std::cos(w) * d, 5.5f + h + 0.18f * std::cos(w) * d, std::sin(w) * d}; }
        case 3: { float h = (u - 0.5f) * 13, w = h * 0.95f + t * 0.6f; if (i % 5 == 0) { h = std::round(h * 1.6f) / 1.6f; w = h * 0.95f + t * 0.6f; float q = a * 2 - 1; return {std::cos(w) * 2.6f * q, h + 7, std::sin(w) * 2.6f * q}; } if (i & 1) w += PI; float e = b * 2 * PI, g = 0.42f * std::sqrt(c); return {std::cos(w) * 2.6f + std::cos(e) * g, h + 7 + (r.f() - 0.5f) * 0.4f, std::sin(w) * 2.6f + std::sin(e) * g}; }
        case 4: { vec2 l = letters[size_t(i) % letters.size()]; return sdf::rotY({(l.x + a - 0.5f) * 0.205f, 6.6f - (l.y + b - 0.5f) * 0.205f, (c - 0.5f) * 1.5f}, face); }
        case 5: { int n = int(std::sqrt(float(count))); float x = (float(i % n) / float(n) - 0.5f) * 24, z = (float(i / n) / float(n) - 0.5f) * 24, d = length(x, z); return {x, 3.2f + 1.3f * std::sin(d * 1.1f - t * 2.4f) * std::exp(-d * 0.07f) + 0.8f * noise({x * 0.3f, t * 0.4f, z * 0.3f}), z}; }
        default: { float eta = std::acos(1 - 2 * (std::floor(a * 9) + 0.5f) / 9) * 0.5f, xi = std::floor(b * 40) / 40 * 2 * PI, q = c * 2 * PI + t * 0.3f; float x = std::cos(q + xi) * std::sin(eta), y = std::sin(q + xi) * std::sin(eta), z = std::cos(q) * std::cos(eta), w = std::sin(q) * std::cos(eta), k = 2.3f / (1.12f - w); return {x * k, z * k + 6.5f, y * k}; }
        }
    }
    void resize(int n) { count = n; Rng r(3); size_t was = pos.size(); pos.resize(size_t(n)); vel.resize(size_t(n)); inst.resize(size_t(n)); for (size_t i = was; i < pos.size(); i++) pos[i] = r.dir() * r.range(6, 14) + vec3(0, 8, 0); }

public:
    void init(Engine& e) override {
        Environment& v = e.env; v.sky = SkyMode::Gradient; v.zenith = {0.008f, 0.011f, 0.028f}; v.horizon = {0.05f, 0.05f, 0.10f}; v.cloudSeed = 2; v.sunElevation = 50; v.sunAzimuth = 200; v.sunIntensity = 0.10f; v.sunTint = {0.6f, 0.75f, 1};
        v.fogDensity = 0.010f; v.fogFalloff = 0.12f; v.exposure = 1.25f; v.bloom = 0.10f; v.vignette = 0.55f; v.shadowDistance = 60; e.camera.fov = 50; e.moveSpeed = 10;
        Material m; m.color = vec3(1); m.rough = 0.35f; m.emissive = 0.42f; cube = e.renderer.createMesh(makeBox({0.036f, 0.036f, 0.036f}, m)); Material f; f.color = {0.03f, 0.032f, 0.04f}; f.rough = 0.16f; floor = e.renderer.createMesh(makePlane(150, 4, f));
        const char* w = "FACET"; for (int l = 0; l < 5; l++) { int g = w[l] - 32, gx = g % 16 * 18, gy = g / 16 * 36; for (int y = 0; y < 36; y++) for (int x = 0; x < 18; x++) { char ch = kFontHex2[(gy + y) * 288 + gx + x]; if (ch > '7') letters.push_back({float(l * 18 + x) - 45, float(y) - 18}); } }
        resize(count); if (e.shotTime >= 0) { shape = int(e.shotTime / 9) % Shapes; face = e.shotTime * 0.09f; for (size_t i = 0; i < pos.size(); i++) pos[i] = target(int(i), shape, e.shotTime); since = 5; }
    }
    bool tour(Engine&, float t, Camera& c) override { c.pos = {std::sin(t * 0.09f) * 19, 6.5f + 2.5f * std::sin(t * 0.13f), std::cos(t * 0.09f) * 19}; c.lookAtPoint({0, 5.8f, 0}); return true; }
    std::string help() override { return "1-7 shape   Click scatter   -/= fewer/more"; }
    void update(Engine& e, float dt) override {
        Input& in = e.input; float t = e.time; since += dt; if (automatic && since > 9) { since = 0; shape = (shape + 1) % Shapes; }
        for (int i = 0; i < Shapes; i++) if (in.pressed(GLFW_KEY_1 + i)) { shape = i; since = 0; automatic = false; }
        if (in.pressed(GLFW_KEY_EQUAL) && count < 240000) resize(count * 2); if (in.pressed(GLFW_KEY_MINUS) && count > 8000) resize(count / 2);
        if (in.click[0]) { vec3 o = e.camera.pos, d = e.mouseRay(); poke = o + d * std::max(4.f, dot(vec3(0, 6, 0) - o, d)); pokeFor = 0.25f; } pokeFor -= dt;
        static const vec3 warm[] = {{0.15f, 0.6f, 1}, {1, 0.25f, 0.45f}, {0.7f, 0.45f, 1}, {0.2f, 1, 0.6f}, {1, 0.6f, 0.15f}, {0.1f, 0.8f, 1}, {1, 0.35f, 0.9f}}, cool[] = {{0.05f, 0.15f, 0.8f}, {0.5f, 0.08f, 0.8f}, {1, 0.55f, 0.25f}, {0.1f, 0.35f, 0.9f}, {1, 0.15f, 0.1f}, {0.1f, 0.2f, 0.7f}, {0.2f, 0.3f, 1}};
        face = std::atan2(e.camera.pos.x, e.camera.pos.z); // the word always faces you
        vec3 a = warm[shape], b = cool[shape]; int s = shape; float h = std::min(dt, 0.033f), join = smoothstep(0, 2.5f, since);
        Jobs::get().parallelFor(count, 2048, [&](int i) {
            vec3 &p = pos[size_t(i)], &v = vel[size_t(i)], to = target(i, s, t) - p; float d = length(to); v += to * (h * mix(2.5f, 14, join)); if (join < 0.98f) { vec3 q = p * 0.22f + vec3(0, t * 0.15f, 0); v += vec3(noise(q), noise(q + vec3(31, 0, 0)), noise(q + vec3(0, 47, 0))) * (h * 42 * (1 - join)); }
            if (pokeFor > 0) { vec3 o = p - poke; float l = length(o); if (l < 4.5f) v += o / std::max(l, 0.2f) * (h * 190 * (1 - l / 4.5f)); } v *= std::exp(-h * mix(2.2f, 6.5f, join)); p += v * h; if (p.y < 0.05f) { p.y = 0.05f; v.y = std::fabs(v.y) * 0.4f; }
            float sp = length(v); vec3 f = sp > 0.3f ? v / sp : vec3(0, 0, 1), x = normalize(cross({0.01f, 1, 0}, f)), y = cross(f, x); float k = 0.7f + 0.6f * float(hash32(uint32_t(i)) & 255) / 255, st = 1 + std::min(sp * 0.22f, 3.f); vec3 c = mix(b, a, saturate(0.5f + 0.09f * (p.y - 6) + 0.10f * sp + 0.4f * noise(p * 0.5f)));
            inst[size_t(i)] = Instance::make(p, x * k, y * k, f * (k * st), c, saturate(0.45f + 0.05f * sp + 0.12f * std::min(d, 3.f)));
        });
        e.renderer.draw(floor, Instance{}, false); e.renderer.draw(cube, inst.data(), inst.size()); e.renderer.light({{0, 6, 0}, 22, a * 30.f, 0.01f}); e.renderer.light({{5, 2, 4}, 14, b * 20.f, 0});
        char q[96]; snprintf(q, sizeof q, "%s   %d cubes, every one moved each frame", name(shape), count); e.hud(q, {1, 1, 1, 1});
    }
};
FACET_DEMO(Swarm, "swarm", "Swarm", 5)
