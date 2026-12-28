// Geometry Lab: one shape, every polygon generator, measured side by side.
#include "engine.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
using namespace facet;
using namespace facet::sdf;

struct LabShape { const char* name; Field field; AABB box; };

static std::vector<LabShape> labShapes() {
    std::vector<LabShape> s;
    { // hard surface: crisp edges are the test here
        Field f;
        f.dist = [](vec3 p) {
            p = rotX(p, PI / 2); // stand it upright
            float r = length(p.x, p.z), a = std::atan2(p.z, p.x), sector = 2 * PI / 14;
            float k = a - sector * std::round(a / sector);
            vec3 q(r * std::cos(k), p.y, r * std::sin(k));
            float d = cylinder(p, 1.0f, 0.22f);
            d = unite(d, box(q - vec3(1.08f, 0, 0), {0.17f, 0.22f, 0.105f}));
            d = subtract(d, subtract(cylinder(p - vec3(0, 0.27f, 0), 0.82f, 0.14f), cylinder(p, 0.42f, 1)));
            d = subtract(d, subtract(cylinder(p + vec3(0, 0.27f, 0), 0.82f, 0.14f), cylinder(p, 0.42f, 1)));
            float s6 = 2 * PI / 6, k6 = a - s6 * std::round(a / s6);
            d = subtract(d, cylinder(vec3(r * std::cos(k6) - 0.62f, p.y, r * std::sin(k6)), 0.135f, 1));
            d = unite(d, cylinder(p, 0.32f, 0.42f));
            d = subtract(d, unite(cylinder(p, 0.2f, 1), box(p - vec3(0.2f, 0, 0), {0.07f, 1, 0.05f})));
            return d;
        };
        f.material = [](vec3 p, vec3) {
            Material m; m.metal = 1;
            bool hub = length(p.x, p.y) < 0.43f;
            m.color = hub ? vec3(0.95f, 0.62f, 0.28f) : vec3(0.62f, 0.66f, 0.72f); m.rough = hub ? 0.22f : 0.34f;
            return m;
        };
        s.push_back({"Gear (sharp edges)", f, {{-1.3f, -1.3f, -0.45f}, {1.3f, 1.3f, 0.45f}}});
    }
    { // thin and curved everywhere
        Field f;
        f.dist = [](vec3 p) { return unite(intersect(std::fabs(sphere(p, 0.95f)) - 0.09f, gyroid(p, 8.5f, 0.05f)), sphere(p, 0.42f)); };
        f.material = [](vec3 p, vec3) {
            Material m; float r = length(p);
            if (r < 0.6f) { m.color = {1.0f, 0.42f, 0.08f}; m.emissive = 0.5f; return m; }
            m.color = mix(vec3(0.02f, 0.35f, 0.42f), vec3(0.75f, 0.85f, 0.8f), smoothstep(0.88f, 1.03f, r)); m.rough = 0.25f;
            return m;
        };
        s.push_back({"Gyroid lantern (thin walls)", f, {{-1.06f, -1.06f, -1.06f}, {1.06f, 1.06f, 1.06f}}});
    }
    { // organic noise
        Field f;
        f.lipschitz = 1.6f;
        f.dist = [](vec3 p) {
            float d = smoothUnite(sphere(p - vec3(0, -0.15f, 0), 0.72f), sphere(p - vec3(0.35f, 0.45f, 0.1f), 0.42f), 0.35f);
            d = smoothUnite(d, sphere(p - vec3(-0.5f, 0.25f, -0.1f), 0.32f), 0.3f);
            d = smoothSubtract(d, sphere(p - vec3(-0.1f, 0.1f, 0.75f), 0.42f), 0.18f);
            return d - 0.13f * ridged(p * 1.9f, 4) + 0.05f;
        };
        f.material = [](vec3 p, vec3 n) {
            Material m; float t = saturate(ridged(p * 1.9f, 4) * 1.4f - 0.25f);
            m.color = mix(vec3(0.10f, 0.05f, 0.04f), vec3(0.62f, 0.34f, 0.22f), t); m.rough = 0.75f; m.detail = 0.5f;
            if (n.y > 0.55f) m.color = mix(m.color, vec3(0.16f, 0.26f, 0.05f), smoothstep(0.55f, 0.85f, n.y));
            return m;
        };
        s.push_back({"Eroded rock (organic)", f, {{-1.05f, -1.05f, -1.05f}, {1.05f, 1.15f, 1.05f}}});
    }
    { // bends and corners together
        Field f;
        f.lipschitz = 1.8f;
        f.dist = [](vec3 p) {
            vec3 q = rotY(p, p.y * 1.5f);
            float d = box(q, {0.52f, 0.92f, 0.52f}, 0.02f);
            d = subtract(d, box(q, {0.34f, 0.8f, 2}, 0)); d = subtract(d, box(q, {2, 0.8f, 0.34f}, 0));
            d = unite(d, unite(box(p - vec3(0, 0.97f, 0), {0.72f, 0.08f, 0.72f}), box(p + vec3(0, 0.97f, 0), {0.72f, 0.08f, 0.72f})));
            return unite(d, sphere(p, 0.3f));
        };
        f.material = [](vec3 p, vec3) {
            Material m;
            if (length(p) < 0.32f) { m.color = {0.25f, 0.7f, 1}; m.emissive = 0.55f; return m; }
            m.color = {0.82f, 0.79f, 0.74f}; m.rough = 0.4f;
            return m;
        };
        s.push_back({"Twisted tower (both)", f, {{-0.76f, -1.08f, -0.76f}, {0.76f, 1.08f, 0.76f}}});
    }
    return s;
}

class Lab : public Demo {
    std::vector<LabShape> shapes = labShapes();
    int shape = 0, only = -1, res = 56; // only = -1: show all five
    bool simplify = false, dirty = true;
    Goal goal = Goal::Balanced;
    struct Entry { MeshRef mesh; MeshStats st; size_t tris = 0; MeshQuality q; };
    Entry e[int(Mesher::Count)];
    MeshRef floor, plinth;
    std::vector<std::string> table;

    void rebuild(Engine& en) {
        dirty = false; table.clear();
        for (int i = 0; i < int(Mesher::Count); i++) {
            if (only >= 0 && i != only) continue;
            MeshSettings s; s.mesher = Mesher(i); s.simplify = simplify ? 0.05f : 0;
            MeshData m = polygonize(shapes[shape].field, shapes[shape].box, res, s, &e[i].st);
            e[i].tris = m.triangles();
            vec3 ext = shapes[shape].box.hi - shapes[shape].box.lo;
            e[i].q = measure(m, shapes[shape].field, std::max(ext.x, std::max(ext.y, ext.z)) / float(res));
            e[i].mesh = en.renderer.createMesh(m);
        }
    }

public:
    void init(Engine& en) override {
        Environment& v = en.env;
        v.sky = SkyMode::Gradient; v.zenith = {0.012f, 0.02f, 0.045f}; v.horizon = {0.10f, 0.13f, 0.19f}; v.cloudSeed = 3;
        v.sunElevation = 48; v.sunAzimuth = 215; v.sunIntensity = 0.42f; v.sunTint = {1, 0.93f, 0.84f};
        v.fogDensity = 0.012f; v.fogFalloff = 0.25f; v.fogBase = -1; v.shadowDistance = 40; v.exposure = 1.15f; v.vignette = 0.6f;
        en.moveSpeed = 4; en.camera.fov = 32;
        Material fm; fm.color = {0.05f, 0.055f, 0.065f}; fm.rough = 0.24f;
        floor = en.renderer.createMesh(makePlane(60, 4, fm));
        Field p; // the plinth itself comes out of the dual contouring mesher, simplified
        p.dist = [](vec3 q) { return unite(cylinder(q, 1.25f, 0.18f), cylinder(q + vec3(0, 0.1f, 0), 1.4f, 0.08f)); };
        p.material = [](vec3, vec3) { Material m; m.color = {0.02f, 0.022f, 0.026f}; m.rough = 0.35f; return m; };
        plinth = en.renderer.createMesh(polygonize(p, AABB{{-1.42f, -0.2f, -1.42f}, {1.42f, 0.2f, 1.42f}}, 72, {Mesher::DualContouring, 0.05f}));
    }
    bool tour(Engine&, float t, Camera& c) override {
        float a = std::sin(t * 0.12f) * 0.35f;
        float d = only < 0 ? 17.5f : 7.4f;
        c.pos = {std::sin(a) * d, only < 0 ? 3.4f : 2.9f, std::cos(a) * d};
        c.lookAtPoint({0, only < 0 ? 1.55f : 1.75f, 0});
        return true;
    }
    std::string help() override { return "1-5 method  0 all  G shape  -/= detail  X simplify  F wires  V goal  B pick best"; }
    void update(Engine& en, float) override {
        Input& in = en.input;
        for (int i = 0; i < int(Mesher::Count); i++) if (in.pressed(GLFW_KEY_1 + i)) { only = i; dirty = true; }
        if (in.pressed(GLFW_KEY_0)) { only = -1; dirty = true; }
        if (in.pressed(GLFW_KEY_G)) { shape = (shape + 1) % int(shapes.size()); dirty = true; }
        if (in.pressed(GLFW_KEY_X)) { simplify = !simplify; dirty = true; }
        if (in.pressed(GLFW_KEY_F)) en.renderer.wireframe = !en.renderer.wireframe;
        if (in.pressed(GLFW_KEY_V)) { goal = Goal((int(goal) + 1) % int(Goal::Count)); if (!table.empty()) in.hit[GLFW_KEY_B] = true; }
        if (in.pressed(GLFW_KEY_EQUAL) && res < 256) { res = res * 5 / 4; dirty = true; }
        if (in.pressed(GLFW_KEY_MINUS) && res > 12) { res = res * 4 / 5; dirty = true; }
        if (dirty) rebuild(en);
        if (in.pressed(GLFW_KEY_B)) {
            int best = 0;
            auto rows = benchmark(shapes[shape].field, shapes[shape].box, res, goal, &best);
            char b[160]; table.clear();
            snprintf(b, sizeof b, "  %-27s %7s %9s %10s %6s", "method", "ms", "triangles", "mean error", "score"); table.push_back(b);
            for (size_t i = 0; i < rows.size(); i++) {
                snprintf(b, sizeof b, "%c %-27s %7.1f %9zu %9.3f%% %6.2f", int(i) == best ? '>' : ' ', rows[i].name.c_str(), rows[i].stats.totalMs(), rows[i].tris, rows[i].quality.meanError * 50, rows[i].score);
                table.push_back(b);
            }
        }
        char b[200];
        snprintf(b, sizeof b, "%s   %d cells across   simplify %s   goal: %s", shapes[shape].name, res, simplify ? "on" : "off", goalName(goal));
        en.hud(b, {1, 1, 1, 1});
        for (size_t i = 0; i < table.size(); i++) en.hud(table[i], table[i][0] == '>' ? vec4(0.5f, 1, 0.6f, 1) : vec4(0.8f, 0.85f, 0.9f, 1));

        en.renderer.draw(floor);
        float lift = 0.42f - shapes[shape].box.lo.y;
        for (int i = 0; i < int(Mesher::Count); i++) {
            if (only >= 0 && i != only) continue;
            float x = only < 0 ? (float(i) - 2) * 3.2f : 0;
            en.renderer.draw(plinth, Instance::make({x, 0.18f, 0}));
            en.renderer.draw(e[i].mesh, Instance::make({x, lift, 0}, 1, 0.45f + std::sin(en.time * 0.3f) * 0.5f));
            float sx, sy;
            if (en.showHud && en.project({x, 0.02f, 1.55f}, sx, sy)) {
                const char* n = mesherName(Mesher(i));
                en.renderer.text(sx - float(strlen(n)) * 4.5f, sy + 8, n, {1, 0.85f, 0.55f, 1});
                snprintf(b, sizeof b, "%zu tris  %.1f ms", e[i].tris, e[i].st.totalMs());
                en.renderer.text(sx - float(strlen(b)) * 4.5f, sy + 27, b, {0.75f, 0.82f, 0.9f, 1});
                snprintf(b, sizeof b, "error %.3f%%", e[i].q.meanError * 50); // of the shape's ~2 unit size
                en.renderer.text(sx - float(strlen(b)) * 4.5f, sy + 46, b, {0.75f, 0.82f, 0.9f, 1});
            }
            en.renderer.light({{x + 1.6f, 3.6f, -1.8f}, 8, vec3(0.15f, 0.5f, 1) * 22.f, 0});
            en.renderer.light({{x - 1.7f, 3.2f, 2.6f}, 7, vec3(1, 0.5f, 0.22f) * 9.f, 0});
        }
    }
};
FACET_DEMO(Lab, "lab", "Geometry Lab", 7)
