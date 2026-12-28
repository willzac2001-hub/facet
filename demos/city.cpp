// Neon Rain: voxel towers from the greedy mesher, hundreds of lights, wet streets.
#include "engine.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
using namespace facet;
using namespace facet::sdf;

class City : public Demo {
    static constexpr int G = 17;            // blocks per side
    static constexpr float P = 30;          // spacing
    std::vector<MeshRef> towers;
    std::vector<std::vector<Instance>> placed;
    MeshRef ground, car, drop, lamp, strip;
    std::vector<Instance> strips, lamps, cars, rain;
    std::vector<PointLight> fixed;
    struct Car { float lane, y, speed, offset; bool alongX; vec3 color; };
    std::vector<Car> fleet;
    size_t voxelTris = 0;

    static vec3 neon(uint32_t h) {
        static const vec3 c[] = {{1, 0.05f, 0.35f}, {0.05f, 0.75f, 1}, {0.55f, 0.12f, 1}, {1, 0.35f, 0.04f}, {0.05f, 1, 0.55f}, {1, 0.1f, 0.75f}};
        return c[h % 6];
    }
    static MeshData tower(int seed) {
        Rng r(uint32_t(seed) * 77 + 5);
        struct Part { vec3 c, h; };
        std::vector<Part> parts;
        float w = r.range(7, 10), d = r.range(7, 10), y = 0, top = r.range(24, 95) * (seed % 5 == 0 ? 1.35f : 1);
        while (y < top) { // stacked, shrinking blocks
            float h = std::max(8.f, r.range(0.3f, 0.65f) * top);
            parts.push_back({{r.range(-1, 1), y + h / 2, r.range(-1, 1)}, {w, h / 2, d}});
            y += h; w *= r.range(0.6f, 0.9f); d *= r.range(0.6f, 0.9f);
            if (w < 3 || d < 3) break;
        }
        float height = y;
        parts.push_back({{r.range(-2, 2), y + 5, r.range(-2, 2)}, {0.4f, 5.5f, 0.4f}});
        vec3 wall = mix(vec3(0.035f, 0.04f, 0.055f), vec3(0.09f, 0.075f, 0.08f), r.f()), glow = neon(r.next()), sign = neon(r.next());
        vec3 lit = r.f() < 0.6f ? vec3(1, 0.62f, 0.28f) : vec3(0.55f, 0.8f, 1);
        int style = int(r.next() % 3); float signX = r.range(-3, 3), signY = r.range(9, std::max(10.f, height * 0.5f));
        Field f;
        f.dist = [=](vec3 p) {
            float dd = 1e9f;
            for (auto& k : parts) dd = std::min(dd, box(p - k.c, k.h));
            float fy = p.y - 4.5f * std::floor(p.y / 4.5f);
            if (style == 1 && fy < 0.6f) dd += 0.55f;                       // floor grooves
            if (style == 2 && std::fmod(std::fabs(p.x + p.z) + 1000, 4.f) < 1) dd += 0.5f; // vertical ribs
            return std::min(dd, box(p - vec3(signX, signY, parts[0].h.z + parts[0].c.z + 0.8f), {1.0f, 5.5f, 0.6f}));
        };
        f.material = [=](vec3 p, vec3 n) {
            Material m; m.color = wall; m.rough = 0.45f; m.metal = 0;
            if (std::fabs(p.x - signX) < 1.1f && p.z > parts[0].h.z + parts[0].c.z + 0.2f && std::fabs(p.y - signY) < 5.6f) { // sign with a made-up script
                bool on = (hash3i(int(std::floor(p.x)), int(std::floor(p.y)), seed) & 3) != 0;
                m.color = sign; m.emissive = on ? 0.42f : 0.10f; return m;
            }
            if (p.y > height) { m.color = {1, 0.04f, 0.03f}; m.emissive = p.y > height + 9.5f ? 0.9f : 0; if (!m.emissive) m.color = wall; return m; }
            if (std::fabs(n.y) > 0.5f) return m;
            float u = std::fabs(n.x) > 0.5f ? p.z : p.x; int bay = int(std::floor(u / 2.f)), fl = int(std::floor(p.y / 3.f));
            float fu = u / 2.f - bay, fv = p.y / 3.f - fl;
            for (auto& k : parts) if (std::fabs(p.y - (k.c.y + k.h.y)) < 0.6f && k.h.y > 5.6f) { m.color = glow; m.emissive = 0.38f; return m; } // neon rim on each step
            if (fu > 0.24f && fv > 0.3f) {
                uint32_t h = hash3i(bay, fl, seed + (n.x > 0.5f ? 9 : n.x < -0.5f ? 19 : n.z > 0 ? 29 : 39));
                if (h % 100 < 34) { m.color = (h >> 8) % 9 == 0 ? glow : lit; m.emissive = 0.10f + 0.20f * float(h >> 16 & 255) / 255; }
                else { m.color = {0.02f, 0.025f, 0.035f}; m.rough = 0.12f; }
            }
            return m;
        };
        float top2 = height + 12;
        return polygonize(f, {-12, -0.5f, -12}, {48, int(top2 * 2) + 2, 48}, 0.5f, {Mesher::GreedyVoxels});
    }

public:
    void init(Engine& en) override {
        Environment& v = en.env;
        v.sky = SkyMode::Gradient; v.zenith = {0.010f, 0.012f, 0.032f}; v.horizon = {0.16f, 0.055f, 0.15f}; v.cloudSeed = 5;
        v.sunElevation = 42; v.sunAzimuth = 300; v.sunIntensity = 0.018f; v.sunTint = {0.5f, 0.65f, 1};
        v.fogDensity = 0.0055f; v.fogFalloff = 0.022f; v.fogDistance = 350; v.fogTint = {0.85f, 0.8f, 1};
        v.wetness = 0.85f; v.exposure = 1.7f; v.bloom = 0.11f; v.vignette = 0.5f; v.shadowDistance = 200; v.saturation = 1.12f;
        en.moveSpeed = 25; en.camera.fov = 62;
        constexpr int kinds = 14;
        std::vector<MeshData> md(kinds);
        Jobs::get().parallelFor(kinds, 1, [&](int i) { md[i] = tower(i + 1); });
        for (auto& m : md) { towers.push_back(en.renderer.createMesh(m)); voxelTris += m.triangles(); }
        placed.resize(kinds);
        Rng r(42);
        for (int z = 0; z < G; z++) for (int x = 0; x < G; x++) {
            vec3 p((float(x) - G / 2) * P, 0, (float(z) - G / 2) * P);
            if (x == G / 2) continue; // main avenue
            int k = int(r.next() % kinds);
            placed[k].push_back(Instance::make(p, 1, float(r.next() % 4) * PI / 2, vec3(r.range(0.8f, 1)), 1));
            fixed.push_back({p + vec3(r.range(-10, 10), r.range(5, 14), r.f() < 0.5f ? 12.f : -12.f), 24, neon(r.next()) * 22.f, 0.012f});
        }
        Material asphalt; asphalt.color = {0.045f, 0.047f, 0.055f}; asphalt.rough = 0.6f;
        ground = en.renderer.createMesh(makePlane(700, 60, asphalt));
        MeshData l; Material pole; pole.color = {0.03f, 0.03f, 0.035f}; pole.rough = 0.4f; pole.metal = 1;
        l.append(makeBox({0.08f, 3.2f, 0.08f}, pole), lookAt({0, 0, 0}, {0, 0, -1}, {0, 1, 0}));
        for (auto& q : l.vertices) q.p.y += 3.2f;
        Material bulb; bulb.color = {1, 0.55f, 0.22f}; bulb.emissive = 0.55f;
        MeshData b = makeBox({0.8f, 0.07f, 0.14f}, bulb); for (auto& q : b.vertices) q.p = q.p + vec3(0.7f, 6.4f, 0);
        l.append(b, mat4());
        lamp = en.renderer.createMesh(l);
        for (int z = -G; z < G; z++) for (int s = -1; s <= 1; s += 2) {
            vec3 p(float(s) * 13.5f, 0, float(z) * 15 + 7);
            lamps.push_back(Instance::make(p, 1, s > 0 ? PI : 0));
            fixed.push_back({p + vec3(-float(s) * 0.7f, 6.1f, 0), 26, vec3(1, 0.5f, 0.2f) * 6.f, 0.016f});
        }
        Material sm; sm.color = {1, 1, 1}; sm.emissive = 0.3f;
        strip = en.renderer.createMesh(makeBox({0.12f, 0.03f, 2.2f}, sm)); // light strips set into the road
        for (int z = -60; z < 60; z++) for (int s = -1; s <= 1; s++) strips.push_back(Instance::make({float(s) * 6.5f, 0.02f, float(z) * 6}, 1, 0, s ? vec3(0.05f, 0.75f, 1) : vec3(1, 0.12f, 0.5f)));
        Field c; // a flying car
        c.dist = [](vec3 p) { float d = smoothUnite(box(p, {0.9f, 0.28f, 2.1f}, 0.2f), box(p - vec3(0, 0.35f, 0.2f), {0.65f, 0.28f, 1.0f}, 0.24f), 0.2f); p.x = std::fabs(p.x); return unite(d, box(p - vec3(1.0f, -0.08f, 1.3f), {0.2f, 0.2f, 0.55f}, 0.05f)); };
        c.material = [](vec3 p, vec3 n) { Material m; m.color = {0.55f, 0.55f, 0.6f}; m.metal = 0.9f; m.rough = 0.25f;
            if (n.z < -0.8f && std::fabs(p.x) > 0.35f && p.y < 0.15f) { m.color = {1, 0.95f, 0.85f}; m.emissive = 1; m.metal = 0; }
            if (n.z > 0.8f && p.y < 0.2f) { m.color = {1, 0.03f, 0.02f}; m.emissive = 0.9f; m.metal = 0; }
            if (p.y > 0.42f && std::fabs(n.y) < 0.8f) { m.color = {0.01f, 0.01f, 0.015f}; m.metal = 0; m.rough = 0.08f; } return m; };
        MeshData cl[3]; int cr[3] = {64, 28, 12};
        for (int i = 0; i < 3; i++) cl[i] = polygonize(c, AABB{{-1.3f, -0.35f, -2.2f}, {1.3f, 0.75f, 2.2f}}, cr[i], {Mesher::DualContouring, i ? 0.f : 0.05f});
        car = en.renderer.createMesh({&cl[0], &cl[1], &cl[2]});
        for (int i = 0; i < 260; i++) {
            bool ax = r.f() < 0.45f; float side = r.f() < 0.5f ? -1.f : 1.f;
            float lane = i < 70 && !ax ? side * r.range(3.5f, 8) : (float(int(r.next() % G)) - G / 2 + 0.5f) * P + side * 2.5f;
            fleet.push_back({lane, i < 70 && !ax ? r.range(1.2f, 16) : r.range(12, 60), side * r.range(9, 24), r.range(0, 600), ax, neon(r.next())});
        }
        Material rm; rm.color = {0.5f, 0.6f, 0.8f}; rm.emissive = 0.17f;
        drop = en.renderer.createMesh(makeBox({0.006f, 0.35f, 0.006f}, rm));
        rain.resize(2600);
    }
    bool tour(Engine&, float t, Camera& c) override {
        float z = 190 - std::fmod(t * 5, 330.f);
        c.pos = {4 * std::sin(t * 0.13f), 4.2f + 2.5f * (1 - std::cos(t * 0.17f)), z};
        c.lookAtPoint({7 * std::sin(t * 0.09f + 1), 10.5f + 3 * std::sin(t * 0.11f), z - 50});
        return true;
    }
    std::string help() override { return "F wires  R rain"; }
    void update(Engine& en, float) override {
        if (en.input.pressed(GLFW_KEY_F)) en.renderer.wireframe = !en.renderer.wireframe;
        if (en.input.pressed(GLFW_KEY_R)) en.env.wetness = en.env.wetness > 0 ? 0 : 0.85f;
        auto& R = en.renderer;
        R.draw(ground, Instance{}, false);
        for (size_t i = 0; i < towers.size(); i++) R.draw(towers[i], placed[i].data(), placed[i].size());
        R.draw(strip, strips.data(), strips.size(), false);
        R.draw(lamp, lamps.data(), lamps.size());
        for (auto& l : fixed) R.light(l);
        cars.clear();
        for (auto& f : fleet) {
            float s = std::fmod(f.offset + en.time * std::fabs(f.speed), 600.f) - 300, dir = f.speed > 0 ? 1.f : -1.f;
            vec3 p = f.alongX ? vec3(s * dir, f.y, f.lane) : vec3(f.lane, f.y, s * dir);
            p.y += 0.15f * std::sin(en.time * 2 + f.offset);
            float yaw = f.alongX ? (dir > 0 ? -PI / 2 : PI / 2) : (dir > 0 ? PI : 0);
            cars.push_back(Instance::make(p, 1, yaw, vec3(0.3f) + f.color * 0.7f));
            vec3 fw = f.alongX ? vec3(dir, 0, 0) : vec3(0, 0, dir);
            R.light({p + fw * 3.5f, 15, vec3(0.9f, 0.95f, 1) * 7.f, 0.02f});
            R.light({p - vec3(0, 0.7f, 0) - fw * 1.6f, 9, f.color * 8.f, 0.03f});
        }
        R.draw(car, cars.data(), cars.size());
        if (en.env.wetness > 0) { // rain lives in a box that follows the camera
            Rng r(9); vec3 c = en.camera.pos;
            auto wrap = [](float v, float o, float s) { return o + (v - o) - s * std::floor((v - o) / s + 0.5f); };
            for (auto& d : rain) {
                vec3 p(r.range(0, 40), r.range(0, 24) - en.time * r.range(19, 25), r.range(0, 40));
                d = Instance::make({wrap(p.x, c.x, 40), wrap(p.y, c.y, 24), wrap(p.z, c.z, 40)}, 1, 0);
            }
            R.draw(drop, rain.data(), rain.size(), false);
        }
        char b[128]; snprintf(b, sizeof b, "%zu lights   all 14 tower designs together: %zu triangles (greedy voxels)", fixed.size() + fleet.size() * 2, voxelTris);
        en.hud(b, {1, 1, 1, 1});
    }
};
FACET_DEMO(City, "city", "Neon Rain", 3)
