// Asteroid Belt: tens of thousands of tumbling rocks, each culled and given its own detail level every frame.
#include "engine.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
using namespace facet;
using namespace facet::sdf;

class Belt : public Demo {
    static constexpr int Kinds = 6;
    MeshRef rocks[Kinds], crystal, ship;
    struct Rock { vec3 pos, axis; float size, speed, phase; vec3 tint; };
    std::vector<Rock> data[Kinds];
    std::vector<Instance> inst[Kinds], crystals;
    std::vector<PointLight> glow;
    int count = 40000;

    static Field rockField(int k) {
        Field f; f.lipschitz = 1.7f; vec3 o(k * 7.3f, k * 3.1f, k * 11.9f);
        f.dist = [=](vec3 p) {
            float d = length(p * vec3(1, 1.15f + 0.1f * k, 0.9f)) - 0.80f;
            d -= 0.34f * noise(p * 1.3f + o) + 0.13f * noise(p * 3.1f + o) - 0.10f * ridged(p * 1.1f + o, 4);
            Rng r(uint32_t(k) + 3);
            for (int i = 0; i < 9; i++) d = smoothSubtract(d, sphere(p - r.dir() * r.range(0.85f, 1.1f), r.range(0.14f, 0.42f)), 0.07f); // craters
            return d * 0.86f;
        };
        f.material = [=](vec3 p, vec3) {
            Material m; m.rough = 0.9f; m.detail = 1; float v = fbm(p * 2.6f + o, 4);
            m.color = mix(vec3(0.10f, 0.085f, 0.075f), vec3(0.36f, 0.29f, 0.235f), saturate(0.45f + v * 1.3f));
            if (ridged(p * 1.7f + o, 3) > 0.70f) { m.color = {0.40f, 0.42f, 0.45f}; m.metal = 0.6f; m.rough = 0.45f; }
            return m;
        };
        return f;
    }
    void scatter() {
        Rng r(4);
        for (auto& d : data) d.clear();
        for (int i = 0; i < count; i++) {
            float a = r.range(-1.9f, 1.9f), t = r.range(-1, 1), rad = 900 + t * std::fabs(t) * 330;
            Rock k; k.pos = {std::sin(a) * rad, (r.f() + r.f() - 1) * 42 * (1.2f - std::fabs(t) * 0.7f), -std::cos(a) * rad + 900};
            float s = r.f(); k.size = 0.35f + 1.5f * s * s + (r.f() < 0.012f ? r.range(6, 19) : 0);
            if (length(vec3(k.pos.x, k.pos.y - 3, 0)) < k.size * 1.4f + 7 && std::fabs(k.pos.z) < 500) continue; // keep the flight path clear
            k.axis = r.dir(); k.speed = r.range(-0.5f, 0.5f) / (0.4f + k.size); k.phase = r.range(0, 6.28f); k.tint = vec3(r.range(0.65f, 1), r.range(0.65f, 0.95f), r.range(0.6f, 0.95f));
            data[i % Kinds].push_back(k);
        }
        for (int i = 0; i < Kinds; i++) inst[i].resize(data[i].size());
        crystals.clear(); glow.clear();
        for (int i = 0; i < 90; i++) {
            float a = r.range(-0.5f, 0.5f), rad = 900 + r.range(-90, 90);
            vec3 p(std::sin(a) * rad, r.range(-16, 18), -std::cos(a) * rad + 900); if (length(vec3(p.x, p.y - 3, 0)) < 11) continue;
            vec3 c = r.f() < 0.6f ? vec3(0.1f, 0.65f, 1) : vec3(0.85f, 0.2f, 1), y = r.dir(), x = normalize(cross(y, {0.3f, 0.9f, 0.1f})), z = cross(x, y); float s = r.range(0.9f, 2.6f);
            crystals.push_back(Instance::make(p, x * s, y * s, z * s, c));
            glow.push_back({p, 20 + s * 9, c * (22 * s), 0.008f});
        }
    }

public:
    void init(Engine& en) override {
        Environment& v = en.env;
        v.sky = SkyMode::Space; v.zenith = {0.05f, 0.13f, 0.34f}; v.horizon = {0.42f, 0.10f, 0.12f}; v.cloudSeed = 4;
        v.sunElevation = 14; v.sunAzimuth = 62; v.sunIntensity = 0.95f; v.sunTint = {1, 0.9f, 0.78f};
        v.planetDir = {-0.42f, 0.17f, -1}; v.planetSize = 15;
        v.fogDensity = 0; v.exposure = 1.0f; v.bloom = 0.05f; v.shadowDistance = 260; v.vignette = 0.5f;
        en.moveSpeed = 30; en.camera.fov = 55;
        std::vector<MeshData> lods(Kinds * 4);
        const int res[4] = {64, 28, 13, 6};
        Jobs::get().parallelFor(Kinds * 4, 1, [&](int i) { lods[i] = polygonize(rockField(i / 4), AABB{{-1.35f, -1.35f, -1.35f}, {1.35f, 1.35f, 1.35f}}, res[i % 4], {Mesher::SurfaceNets, i % 4 == 0 ? 0.04f : 0.f}); });
        for (int k = 0; k < Kinds; k++) rocks[k] = en.renderer.createMesh({&lods[k * 4], &lods[k * 4 + 1], &lods[k * 4 + 2], &lods[k * 4 + 3]});
        Field c; // crystal cluster: only dual contouring keeps these facets crisp
        c.dist = [](vec3 p) {
            float d = 1e9f; Rng r(8);
            for (int i = 0; i < 7; i++) {
                vec3 a = normalize(r.dir() * 0.75f + vec3(0, 0.9f, 0)), x = normalize(cross(a, {0.2f, 0.1f, 0.9f})), z = cross(x, a); float len = r.range(0.7f, 1.45f), w = r.range(0.13f, 0.25f);
                vec3 q(dot(p, x), dot(p, a), dot(p, z)); float hx = std::max(std::fabs(q.x) * 0.866f + std::fabs(q.z) * 0.5f, std::fabs(q.z)) - w;
                d = std::min(d, std::max(std::max(hx, hx * 0.5f + (q.y - len) * 0.6f + w * 0.3f), -q.y - 0.2f));
            }
            return d;
        };
        c.material = [](vec3 p, vec3) { Material m; m.color = vec3(1); m.rough = 0.12f; m.emissive = 0.12f + 0.22f * saturate(1 - length(p) * 0.6f); return m; };
        crystal = en.renderer.createMesh(polygonize(c, AABB{{-1.5f, -0.6f, -1.5f}, {1.5f, 1.7f, 1.5f}}, 90, {Mesher::DualContouring, 0.06f, 20}));
        Field s; // a small survey ship
        s.dist = [](vec3 p) {
            vec3 q = p; q.x = std::fabs(q.x);
            float d = smoothUnite(capsule(p * vec3(1, 1.25f, 1), {0, 0, -2.6f}, {0, 0, 1.6f}, 0.52f), box(p - vec3(0, 0.1f, 0.9f), {0.75f, 0.42f, 1.3f}, 0.15f), 0.35f) * 0.85f;
            vec3 w = q - vec3(1.7f, -0.12f, 0.9f + (q.x - 1.7f) * 0.45f); d = unite(d, box(w, {1.35f, 0.06f, 0.75f - 0.2f * q.x * 0.5f}, 0.02f) * 0.8f);
            vec3 e = rotX(q - vec3(1.35f, 0.02f, 1.7f), PI / 2); d = unite(d, subtract(cylinder(e, 0.36f, 0.85f), cylinder(e - vec3(0, -0.8f, 0), 0.27f, 0.3f))); d = subtract(d, cylinder(e - vec3(0, 0.95f, 0), 0.27f, 0.3f));
            d = unite(d, box(q - vec3(0.55f, 0.72f, 1.8f), {0.04f, 0.5f, 0.45f}, 0.02f));
            return subtract(d, box(p - vec3(0, 0.05f, 0.1f), {2, 0.025f, 1.1f}));
        };
        s.material = [](vec3 p, vec3 n) {
            Material m; m.color = {0.72f, 0.73f, 0.75f}; m.rough = 0.35f; m.metal = 0.25f; float ax = std::fabs(p.x);
            if (p.z < -1.3f && p.y > 0.13f && ax < 0.4f && p.z > -2.7f) { m.color = {0.02f, 0.03f, 0.05f}; m.rough = 0.05f; m.metal = 0; }
            if (std::fabs(ax - 1.35f) < 0.29f && p.z > 2.15f && std::fabs(p.y) < 0.3f && std::fabs(n.z) > 0.5f) { m.color = {0.2f, 0.6f, 1}; m.emissive = 0.6f; }
            else if (ax > 2.5f || (ax < 0.75f && p.y > 0.95f)) { m.color = {0.9f, 0.22f, 0.04f}; m.metal = 0; }
            else if (p.z > 1.9f || (hash3i(int(std::floor(p.x * 3)), int(std::floor(p.y * 5)), int(std::floor(p.z * 2.2f))) & 7) == 0) m.color = m.color * 0.55f;
            return m;
        };
        ship = en.renderer.createMesh(polygonize(s, AABB{{-3.2f, -0.7f, -3.2f}, {3.2f, 1.3f, 2.7f}}, 170, {Mesher::DualContouring, 0.05f}));
        scatter();
    }
    bool tour(Engine&, float t, Camera& c) override {
        vec3 s = shipPos(t);
        float a = 0.45f + 0.35f * std::sin(t * 0.11f);
        c.pos = s + vec3(std::sin(a) * 11, 2.4f + 1.4f * std::sin(t * 0.17f), std::cos(a) * 12);
        c.lookAtPoint(s + vec3(-3.2f, 1.9f, -9));
        return true;
    }
    static vec3 shipPos(float t) { return {2.2f * std::sin(t * 0.3f), 3 + 1.2f * std::sin(t * 0.43f), 260 - std::fmod(t * 9, 480.f)}; }
    std::string help() override { return "-/= fewer/more rocks  F wires"; }
    void update(Engine& en, float) override {
        if (en.input.pressed(GLFW_KEY_F)) en.renderer.wireframe = !en.renderer.wireframe;
        if (en.input.pressed(GLFW_KEY_EQUAL) && count < 640000) { count *= 2; scatter(); }
        if (en.input.pressed(GLFW_KEY_MINUS) && count > 5000) { count /= 2; scatter(); }
        float t = en.time;
        for (int k = 0; k < Kinds; k++) {
            Jobs::get().parallelFor(int(data[k].size()), 1024, [&, k](int i) {
                const Rock& r = data[k][i]; float a = r.phase + t * r.speed, c = std::cos(a), s = std::sin(a), q = 1 - c; vec3 u = r.axis;
                inst[k][i] = Instance::make(r.pos, vec3(c + u.x * u.x * q, u.y * u.x * q + u.z * s, u.z * u.x * q - u.y * s) * r.size,
                                            vec3(u.x * u.y * q - u.z * s, c + u.y * u.y * q, u.z * u.y * q + u.x * s) * r.size,
                                            vec3(u.x * u.z * q + u.y * s, u.y * u.z * q - u.x * s, c + u.z * u.z * q) * r.size, r.tint);
            });
            en.renderer.draw(rocks[k], inst[k].data(), inst[k].size());
        }
        en.renderer.draw(crystal, crystals.data(), crystals.size(), false);
        for (auto& l : glow) en.renderer.light(l);
        vec3 p = shipPos(t); float roll = -0.35f * std::cos(t * 0.3f);
        en.renderer.draw(ship, Instance::make(p, {std::cos(roll), std::sin(roll), 0}, {-std::sin(roll), std::cos(roll), 0}, {0, 0, 1}));
        for (int s = -1; s <= 1; s += 2) en.renderer.light({p + vec3(1.35f * s * std::cos(roll), 1.35f * s * std::sin(roll), 3.0f), 9, vec3(0.25f, 0.6f, 1) * 5.f, 0.035f});
        char b[96]; snprintf(b, sizeof b, "%d asteroids", count); en.hud(b, {1, 1, 1, 1});
    }
};
FACET_DEMO(Belt, "belt", "Asteroid Belt", 3)
