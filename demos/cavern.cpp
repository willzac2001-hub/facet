// Crystal Cavern: a flight through a cave carved out of solid rock by a distance function, lit only by what grows in it.
#include "engine.h"
#include <map>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
using namespace facet;
using namespace facet::sdf;

namespace {
constexpr float Loop = 96; // the cave is a closed ring, so the flight never ends
vec3 path(float a) { return {std::cos(a) * (Loop + 9 * std::sin(a * 3)), 5 * std::sin(a * 2) + 2.5f * std::sin(a * 5), std::sin(a) * (Loop + 9 * std::sin(a * 3))}; }
float cave(vec3 p) { // negative = rock
    float a = std::atan2(p.z, p.x), w = 5.6f + 2.6f * std::sin(a * 7 + 1) + 1.8f * std::sin(a * 13); vec3 c = path(a); float r = length(p.x, p.z) - length(c.x, c.z), d = length(r * 0.85f, p.y - c.y) - w;
    if (std::fabs(d) < 7) { d += 2.3f * noise(p * 0.16f) + 1.1f * noise(p * 0.37f); float spike = noise({p.x * 0.55f, p.y * 0.07f, p.z * 0.55f}); d += 2.6f * std::max(0.f, spike - 0.18f) * smoothstep(-2, 3, std::fabs(p.y - c.y)) * 2; d += 0.25f * noise(p * 1.1f); }
    return -d * 0.6f;
}
constexpr int N = 40; constexpr float H = 0.62f, S = N * H;
} // namespace

class Cavern : public Demo {
    struct Done { MeshData m; }; struct Shared { std::mutex m; std::vector<Done> done; std::atomic<int> left{0}; std::atomic<bool> stop{false}; }; std::shared_ptr<Shared> sh = std::make_shared<Shared>();
    std::vector<MeshRef> rock; MeshRef crystal, shroom; std::vector<Instance> crystals[3], shrooms; std::vector<PointLight> glow; int total = 0; bool lamp = false;
    static vec3 colour(float a) { static const vec3 c[] = {{0.12f, 0.75f, 1}, {0.55f, 0.2f, 1}, {1, 0.3f, 0.55f}, {0.2f, 1, 0.6f}, {1, 0.55f, 0.15f}}; float f = (a / (2 * PI) + 1) * 5; int i = int(f); return mix(c[i % 5], c[(i + 1) % 5], smoothstep(0.3f, 0.7f, f - float(i))); }

public:
    ~Cavern() override { sh->stop = true; while (sh->left > 0) std::this_thread::yield(); }
    void init(Engine& e) override {
        Environment& v = e.env; v.sky = SkyMode::Gradient; v.zenith = {0.004f, 0.006f, 0.012f}; v.horizon = {0.010f, 0.014f, 0.024f}; v.sunIntensity = 0; v.shadows = false; v.water = true; v.waterHeight = -5.6f; v.waves = 0.10f; v.waterClarity = 5; v.waterColor = {0.02f, 0.22f, 0.30f}; v.fogDensity = 0.014f; v.fogFalloff = 0.05f; v.fogBase = -6; v.fogDistance = 90; v.exposure = 1.6f; v.saturation = 1.2f; v.bloom = 0.10f; v.vignette = 0.6f; e.camera.fov = 68; e.moveSpeed = 9;
        std::map<int, bool> need; for (int i = 0; i < 900; i++) { vec3 c = path(float(i) * 2 * PI / 900); for (int k = 0; k < 27; k++) { vec3 p = c + vec3(float(k % 3 - 1), float(k / 3 % 3 - 1), float(k / 9 - 1)) * 11; int x = int(std::floor(p.x / S)) + 8, y = int(std::floor(p.y / S)) + 8, z = int(std::floor(p.z / S)) + 8; need[x + 16 * (y + 16 * z)] = true; } }
        total = int(need.size()); sh->left = total;
        for (auto& [k, b] : need) { (void)b; vec3 o(float(k % 16 - 8) * S, float(k / 16 % 16 - 8) * S, float(k / 256 - 8) * S); Jobs::get().async([s = sh, o] {
            if (!s->stop) { Field f; f.lipschitz = 2.6f; f.dist = cave; f.material = [](vec3 p, vec3 n) { Material m; m.detail = 1; float w = smoothstep(-3.5f, -5.6f, p.y), t = 0.5f + 0.5f * noise(p * 0.3f); m.color = mix(vec3(0.10f, 0.085f, 0.09f), vec3(0.30f, 0.25f, 0.23f), t) * (1 - 0.4f * w); m.rough = mix(0.72f, 0.25f, std::max(w, 0.6f * smoothstep(0.1f, 0.5f, noise(p * 0.12f)))); if (n.y > 0.7f && p.y < 0) m.color = mix(m.color, {0.05f, 0.09f, 0.05f}, 0.6f * t); return m; };
                MeshSettings q; q.mesher = Mesher::SurfaceNets; q.parallel = false; MeshData m = polygonize(f, o, {N, N, N}, H, q); std::lock_guard l(s->m); s->done.push_back({std::move(m)}); }
            s->left--; }); }
        Field c; c.dist = [](vec3 p) { float d = 1e9f; Rng r(3); for (int i = 0; i < 8; i++) { vec3 a = normalize(r.dir() * 0.62f + vec3(0, 1, 0)), x = normalize(cross(a, {0.2f, 0.1f, 0.9f})), z = cross(x, a); float len = r.range(0.6f, 1.7f), w = r.range(0.09f, 0.20f); vec3 q(dot(p, x), dot(p, a), dot(p, z)); float hx = std::max(std::fabs(q.x) * 0.866f + std::fabs(q.z) * 0.5f, std::fabs(q.z)) - w; d = std::min(d, std::max(std::max(hx, hx * 0.5f + (q.y - len) * 0.6f + w * 0.3f), -q.y - 0.25f)); } return d; };
        c.material = [](vec3 p, vec3) { Material m; m.color = vec3(1); m.rough = 0.10f; m.emissive = 0.10f + 0.16f * saturate(1 - length(p) * 0.6f); return m; }; crystal = e.renderer.createMesh(polygonize(c, AABB{{-1.4f, -0.3f, -1.4f}, {1.4f, 1.9f, 1.4f}}, 88, {Mesher::DualContouring, 0.06f, 20}));
        Field s; s.dist = [](vec3 p) { float d = 1e9f; for (int i = 0; i < 4; i++) { float a = float(i) * 1.7f, h = 0.32f + 0.2f * float(i % 3), r = 0.16f + 0.05f * float(i % 2); vec3 q = p - vec3(std::sin(a) * 0.3f * float(i > 0), 0, std::cos(a) * 0.3f * float(i > 0)); d = std::min(d, capsule(q, {0, -0.1f, 0}, {0.03f, h, 0}, 0.03f)); d = std::min(d, std::max(sphere((q - vec3(0.03f, h, 0)) * vec3(1, 1.5f, 1), r), -(q.y - h)) * 0.8f); } return d; };
        s.material = [](vec3 p, vec3 n) { Material m; bool cap = p.y > 0.3f && (n.y > 0.1f || n.y < -0.5f); m.color = cap ? vec3(1) : vec3(0.3f); m.rough = 0.5f; m.emissive = cap ? (n.y < -0.5f ? 0.34f : 0.15f) : 0; return m; }; shroom = e.renderer.createMesh(polygonize(s, AABB{{-0.6f, -0.15f, -0.6f}, {0.6f, 0.95f, 0.6f}}, 60, {Mesher::DualContouring, 0.05f}));
        Field f; f.dist = cave; Rng r(12); // walk out from the path until rock is hit, and plant something there
        for (int i = 0; i < 1500; i++) { float a = r.range(0, 2 * PI); vec3 p = path(a), d = r.dir(); bool hit = false; for (int k = 0; k < 90; k++) { float q = cave(p); if (q < 0.03f) { hit = true; break; } p += d * std::max(0.05f, q); } if (!hit || p.y < -5.4f) continue; vec3 n = f.gradient(p, 0.4f), x = normalize(cross(n, {0.31f, 0.2f, 0.93f})), z = cross(x, n);
            if (i % 5 < 2) { if (n.y > 0.55f) { float k = r.range(0.6f, 1.7f); shrooms.push_back(Instance::make(p, x * k, normalize(n + vec3(0, 1, 0)) * k, z * k, mix(vec3(0.3f, 0.9f, 1), colour(a + 1), 0.5f))); if (i % 10 < 2) glow.push_back({p + n * 0.5f, 5, vec3(0.3f, 0.9f, 1) * 3.f, 0}); } }
            else { float k = r.f(); k = 0.35f + 2.2f * k * k * k; vec3 col = colour(a); crystals[i % 3].push_back(Instance::make(p, x * k, n * k, z * k, col)); if (k > 0.62f) glow.push_back({p + n * k, 5 + 6 * k, col * (9 * k), 0.012f}); } }
    }
    bool ready() override { std::lock_guard l(sh->m); return sh->left == 0 && sh->done.empty(); }
    bool tour(Engine&, float t, Camera& c) override { float a = t * 0.042f + 0.4f; c.pos = path(a); c.pos.y = std::max(c.pos.y, -4.2f) + 0.5f * std::sin(t * 0.5f); vec3 q = path(a + 0.11f); q.y = std::max(q.y, -4.0f); c.lookAtPoint(q); return true; }
    std::string help() override { return "L lamp   F wires"; }
    void update(Engine& e, float) override {
        if (e.input.pressed(GLFW_KEY_F)) e.renderer.wireframe = !e.renderer.wireframe; if (e.input.pressed(GLFW_KEY_L)) lamp = !lamp;
        { std::vector<Done> d; { std::lock_guard l(sh->m); size_t n = std::min<size_t>(6, sh->done.size()); for (size_t i = 0; i < n; i++) d.push_back(std::move(sh->done[i])); sh->done.erase(sh->done.begin(), sh->done.begin() + long(n)); } for (auto& k : d) if (auto m = e.renderer.createMesh(k.m)) rock.push_back(m); }
        for (auto& m : rock) e.renderer.draw(m, Instance{}, false); for (auto& c : crystals) e.renderer.draw(crystal, c.data(), c.size(), false); e.renderer.draw(shroom, shrooms.data(), shrooms.size(), false);
        for (size_t i = 0; i < glow.size(); i++) if (length(glow[i].pos - e.camera.pos) < 85) { PointLight l = glow[i]; l.color = l.color * (0.85f + 0.15f * std::sin(e.time * 1.3f + float(i))); e.renderer.light(l); } if (lamp) e.renderer.light({e.camera.pos + e.camera.forward() * 1.5f, 26, vec3(1, 0.85f, 0.65f) * 34.f, 0});
        for (int i = 0; i < 90; i++) { Rng r{uint32_t(i) + 50}; vec3 o(r.range(0, 26), r.range(0, 14), r.range(0, 26)); o += vec3(std::sin(e.time * 0.3f + float(i)), std::sin(e.time * 0.5f + float(i) * 2), std::cos(e.time * 0.27f + float(i))) * 1.3f; vec3 c = e.camera.pos; auto w = [](float v, float m, float s) { return m + (v - m) - s * std::floor((v - m) / s + 0.5f); }; vec3 p(w(o.x, c.x, 26), w(o.y, c.y, 14), w(o.z, c.z, 26)); float b = 0.5f + 0.5f * std::sin(e.time * 1.7f + float(i) * 1.9f); e.renderer.glowSprite(p, 0.05f, vec3(0.7f, 1.6f, 0.6f) * (1.5f * b * b), c); }
        char b[96]; snprintf(b, sizeof b, "%zu crystals, %zu lights%s", crystals[0].size() + crystals[1].size() + crystals[2].size(), glow.size(), sh->left ? "   carving..." : ""); e.hud(b, {1, 1, 1, 1});
    }
};
FACET_DEMO(Cavern, "cavern", "Crystal Cavern", 6)
