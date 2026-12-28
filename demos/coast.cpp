// Sunset Coast: a diggable island world. Terrain is a maths function turned into polygons in
// the background, chunk by chunk, with whichever mesher you pick.
#include "engine.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
using namespace facet;
using namespace facet::sdf;

namespace {
struct Edit { vec3 p; float r; bool add; };

float islandHeight(float x, float z) {
    static const float isl[][4] = {{0, -60, 150, 62}, {-150, 60, 80, 34}, {135, 75, 70, 40}, {40, 150, 46, 22}, {-60, -190, 60, 30}, {175, -110, 52, 30}};
    float wx = x + 26 * noise({x * 0.013f, 3.3f, z * 0.013f}), wz = z + 26 * noise({x * 0.013f, 9.1f, z * 0.013f});
    float m = 0, peak = 0;
    for (auto& i : isl) { float d = length(wx - i[0], wz - i[1]) / i[2]; float k = smoothstep(1.05f, 0.1f, d); if (k > m) m = k; peak += k * i[3]; }
    float ridge = ridged({x * 0.0085f, 0.5f, z * 0.0085f}, 5), roll = fbm({x * 0.03f, 7, z * 0.03f}, 4);
    float h = -17 + smoothstep(0, 0.2f, m) * 20.5f + peak * (0.12f + 1.05f * ridge * ridge) * smoothstep(0.12f, 0.75f, m) + roll * 5 * m;
    float step = 9, s = h / step, fr = s - std::floor(s); // terraces: flat ledges, steep faces
    float t = (std::floor(s) + smoothstep(0.25f, 0.8f, fr)) * step;
    return h > 4 ? mix(h, t, 0.55f * smoothstep(4, 12, h)) : h;
}
float terrain(vec3 p, const std::vector<Edit>& edits) {
    float d = (p.y - islandHeight(p.x, p.z)) * 0.62f;
    float near = smoothstep(16, 10, std::fabs(d)); // only bother with detail close to the surface
    if (near > 0) d += near * (2.6f * noise(p * 0.075f) + 1.3f * noise(p * 0.16f) + 0.45f * noise(p * 0.42f)); // overhangs
    // sea stacks and an arch
    static const float st[][4] = {{70, 58, 9, 34}, {92, 38, 6, 24}, {52, 84, 5, 17}, {-78, 108, 8, 27}, {-100, 130, 5, 19}};
    for (auto& s : st) {
        float r = length(p.x - s[0], p.z - s[1]);
        if (r < s[2] * 3 + 8) d = smoothUnite(d, std::max(r - s[2] * (1.0f - 0.35f * saturate(p.y / s[3])) - 2.4f * noise({p.x * 0.14f, p.y * 0.22f, p.z * 0.14f}), p.y - s[3]) * 0.75f, 4);
    }
    vec3 q = p - vec3(-6, 0, 82);
    if (dot(q, q) < 70 * 70) {
        vec3 a = rotY(q, 0.5f); a.y *= 0.92f;
        float arch = length(length(a.x, a.y) - 25, a.z * 0.8f) - (6.2f + 2.6f * noise(p * 0.12f) + 1.1f * noise(p * 0.3f));
        d = smoothUnite(d, arch * 0.75f, 5);
    }
    for (auto& e : edits) { float s = length(p - e.p) - e.r; d = e.add ? smoothUnite(d, s, 1.5f) : smoothSubtract(d, s, 1.5f); }
    return d;
}
Material terrainMaterial(vec3 p, vec3 n) {
    Material m; m.detail = 0.8f; m.rough = 0.82f;
    float v = fbm(p * 0.09f, 3), strata = 0.5f + 0.5f * std::sin(p.y * 1.15f + 3.2f * noise(p * 0.05f) + 1.2f * noise(p * 0.3f));
    vec3 rock = mix(vec3(0.20f, 0.145f, 0.11f), vec3(0.46f, 0.335f, 0.235f), strata * 0.65f + v * 0.5f);
    vec3 grass = mix(vec3(0.075f, 0.13f, 0.025f), vec3(0.22f, 0.24f, 0.05f), saturate(0.5f + v * 1.6f));
    vec3 sand(0.66f, 0.51f, 0.33f);
    float g = smoothstep(0.62f, 0.80f, n.y + v * 0.2f) * smoothstep(3.0f, 5.5f, p.y + v * 3), s = smoothstep(0.55f, 0.8f, n.y) * smoothstep(5.0f, 2.4f, p.y + v * 3);
    m.color = mix(mix(rock, grass, g), sand, s);
    float wet = smoothstep(1.3f, 0.2f, p.y);
    m.color = m.color * (1 - 0.5f * wet); m.rough = mix(m.rough, 0.3f, wet * 0.8f);
    if (s > 0.5f) m.detail = 0.25f;
    return m;
}
constexpr int N = 48, CX = 10, CY = 3, CZ = 10;
constexpr float H = 1.0f;
const vec3 kOrigin(-240, -26, -240);
} // namespace

class Coast : public Demo {
    struct Done { int chunk, version; MeshData mesh; float ms; };
    struct Shared { std::mutex m; std::vector<Done> done; std::atomic<bool> cancel{false}; std::atomic<int> pending{0}; };
    std::shared_ptr<Shared> sh = std::make_shared<Shared>();
    struct Chunk { MeshRef mesh; int version = 0; };
    std::vector<Chunk> chunks{CX * CY * CZ};
    std::shared_ptr<const std::vector<Edit>> edits = std::make_shared<std::vector<Edit>>();
    Mesher mesher = Mesher::SurfaceNets;
    MeshRef tree, grass, rock;
    std::vector<Instance> trees, tufts, rocks;
    bool planted = false;
    float chunkMs = 0, brushWait = 0;
    std::atomic<bool> plantDone{false};
    std::vector<Instance> nt, ng, nr;

    vec3 chunkPos(int i) const { return kOrigin + vec3(float(i % CX), float(i / CX % CY), float(i / (CX * CY))) * (N * H); }
    void remesh(int i) {
        int ver = ++chunks[i].version;
        sh->pending++;
        Jobs::get().async([s = sh, i, ver, e = edits, o = chunkPos(i), me = mesher] {
            if (!s->cancel) {
                Field f; f.lipschitz = 2.2f; // measured: anything from 2.0 up gives the same mesh as sampling everything
                f.dist = [&](vec3 p) { return terrain(p, *e); };
                f.material = terrainMaterial;
                MeshSettings ms; ms.mesher = me; ms.parallel = false; // chunks already run in parallel
                MeshStats st;
                Done d{i, ver, polygonize(f, o, {N, N, N}, H, ms, &st), st.totalMs()};
                std::lock_guard l(s->m); s->done.push_back(std::move(d));
            }
            s->pending--;
        });
    }
    void remeshAll() { for (int i = 0; i < int(chunks.size()); i++) remesh(i); }
    static bool castRay(vec3 o, vec3 d, float maxT, const std::vector<Edit>& e, vec3& hit) {
        for (float t = 0; t < maxT;) { vec3 p = o + d * t; float s = terrain(p, e); if (s < 0.05f) { hit = p; return true; } t += std::max(0.1f, s * 0.6f); }
        return false;
    }
    void dig(vec3 at, float r, bool add) {
        auto n = std::make_shared<std::vector<Edit>>(*edits); n->push_back({at, r, add}); edits = n;
        float m = r + 4;
        for (int i = 0; i < int(chunks.size()); i++) {
            vec3 lo = chunkPos(i), hi = lo + vec3(N * H);
            if (at.x + m > lo.x && at.y + m > lo.y && at.z + m > lo.z && at.x - m < hi.x && at.y - m < hi.y && at.z - m < hi.z) remesh(i);
        }
        for (auto* v : {&trees, &tufts, &rocks}) v->erase(std::remove_if(v->begin(), v->end(), [&](const Instance& k) { return length(vec3(k.r0.w, k.r1.w, k.r2.w) - at) < r + 1.5f; }), v->end());
    }
    void makeProps(Engine& en) {
        Field t; t.lipschitz = 1.5f; // a wind-bent pine
        t.dist = [](vec3 p) {
            float d = capsule(p, {0, -0.6f, 0}, {0.15f, 7.0f, 0}, 0.2f - 0.018f * std::max(0.f, p.y));
            for (int i = 0; i < 6; i++) {
                float y = 2.0f + i * 1.02f, r = 2.0f - i * 0.30f; vec3 q = p - vec3(0.02f * y, y, 0);
                float a = std::atan2(q.z, q.x), rr = length(q.x, q.z);
                float cone = (rr + (q.y - 0.75f) * 1.25f - r * 0.55f - 0.16f * std::sin(a * (7 + i % 3) + i * 1.7f) * rr) * 0.56f;
                d = unite(d, std::max(cone, -q.y - 0.3f + rr * 0.18f));
            }
            return d;
        };
        t.material = [](vec3 p, vec3 n) {
            Material m; m.rough = 0.85f; m.detail = 0.6f;
            bool trunk = length(p.x - 0.02f * p.y, p.z) < 0.27f;
            m.color = trunk ? vec3(0.12f, 0.07f, 0.04f) : mix(vec3(0.018f, 0.045f, 0.018f), vec3(0.07f, 0.12f, 0.03f), saturate(n.y * 0.7f + 0.3f + noise(p * 2) * 0.5f));
            m.sway = saturate(p.y / 9) * 0.25f;
            return m;
        };
        MeshData l[4]; int res[4] = {72, 40, 22, 12};
        for (int i = 0; i < 4; i++) l[i] = polygonize(t, AABB{{-2.5f, -0.6f, -2.5f}, {2.5f, 8.6f, 2.5f}}, res[i], {i < 2 ? Mesher::DualContouring : Mesher::SurfaceNets, i == 0 ? 0.08f : 0.f});
        tree = en.renderer.createMesh({&l[0], &l[1], &l[2], &l[3]});

        MeshData g[2]; Rng r(5); // grass tufts, built by hand: tapered double sided blades
        for (int k = 0; k < 2; k++) for (int i = 0; i < (k ? 6 : 26); i++) {
            float a = r.range(0, 2 * PI), h = r.range(0.25f, 0.62f), w = k ? 0.05f : 0.017f; vec3 b(r.range(-0.55f, 0.55f), -0.1f, r.range(-0.55f, 0.55f)), side(std::cos(a) * w, 0, std::sin(a) * w), lean(std::sin(a) * h * 0.4f, 0, -std::cos(a) * h * 0.4f);
            Material lo, hi; lo.color = {0.05f, 0.09f, 0.018f}; hi.color = mix(vec3(0.24f, 0.28f, 0.06f), vec3(0.42f, 0.36f, 0.12f), r.f()); hi.sway = 0.35f; lo.rough = hi.rough = 0.8f;
            uint32_t v = uint32_t(g[k].vertices.size()); vec3 n = normalize(vec3(0, 1, 0) + lean * 0.4f);
            g[k].vertices.push_back(makeVertex(b - side, n, lo)); g[k].vertices.push_back(makeVertex(b + side, n, lo)); g[k].vertices.push_back(makeVertex(b + lean + vec3(0, h, 0), n, hi));
            for (uint32_t q : {0, 1, 2, 0, 2, 1}) g[k].indices.push_back(v + q);
        }
        grass = en.renderer.createMesh({&g[0], &g[1]});

        Field b; b.lipschitz = 1.4f;
        b.dist = [](vec3 p) { return box(p, {0.8f, 0.55f, 0.7f}, 0.3f) - 0.32f * noise(p * 1.7f) - 0.12f * noise(p * 4.1f); };
        b.material = [](vec3 p, vec3) { Material m; m.color = mix(vec3(0.17f, 0.13f, 0.1f), vec3(0.4f, 0.31f, 0.23f), saturate(0.5f + noise(p * 3))); m.rough = 0.85f; m.detail = 1; return m; };
        MeshData rk[3]; int rr[3] = {30, 14, 7};
        for (int i = 0; i < 3; i++) rk[i] = polygonize(b, AABB{{-1.25f, -1, -1.2f}, {1.25f, 1, 1.2f}}, rr[i], {Mesher::SurfaceNets});
        rock = en.renderer.createMesh({&rk[0], &rk[1], &rk[2]});
    }
    void plant() { // find spots by dropping rays onto the terrain function, off the main thread
        sh->pending++;
        Jobs::get().async([this, s = sh] {
            Rng r(11); const std::vector<Edit> none;
            auto drop = [&](vec3& p, vec3& n) {
                p = {r.range(-215, 215), 72, r.range(-215, 215)};
                if (islandHeight(p.x, p.z) < 0.5f) return false;
                p.y = islandHeight(p.x, p.z) + 7;
                if (!castRay(p, {0, -1, 0}, 30, none, p)) return false;
                Field f; f.dist = [&](vec3 q) { return terrain(q, none); };
                n = f.gradient(p, 0.6f); return true;
            };
            for (int i = 0; i < 30000 && !s->cancel; i++) {
                vec3 p, n; if (!drop(p, n)) continue;
                float forest = fbm({p.x * 0.018f, 2, p.z * 0.018f}, 3);
                if (n.y > 0.74f && p.y > 5.5f && forest > -0.02f && r.f() < 0.62f) nt.push_back(Instance::make(p, r.range(0.65f, 1.4f), r.range(0, 6.28f), vec3(r.range(0.7f, 1), 1, r.range(0.7f, 0.95f))));
                else if (r.f() < 0.07f && p.y < 30) nr.push_back(Instance::make(p, r.range(0.4f, 2.0f), r.range(0, 6.28f)));
                if (n.y > 0.78f && p.y > 4.6f) for (int k = 0; k < 9; k++) {
                    vec3 q = p + vec3(r.range(-2.5f, 2.5f), 2.5f, r.range(-2.5f, 2.5f));
                    if (castRay(q, {0, -1, 0}, 6, none, q)) ng.push_back(Instance::make(q, r.range(0.7f, 1.5f), r.range(0, 6.28f), vec3(r.range(0.7f, 1), r.range(0.8f, 1), 0.8f)));
                }
            }
            plantDone = true;
            s->pending--;
        });
    }

public:
    ~Coast() override { sh->cancel = true; while (sh->pending > 0) std::this_thread::yield(); }
    void init(Engine& en) override {
        Environment& v = en.env;
        v.sunElevation = 9.5f; v.sunAzimuth = 18; v.sunIntensity = 1.35f; v.clouds = 0.52f; v.cloudSeed = 2;
        v.water = true; v.waves = 0.85f; v.waterClarity = 7; v.waterColor = {0.02f, 0.26f, 0.28f};
        v.fogDensity = 0.0011f; v.fogFalloff = 0.028f; v.fogForward = 0.76f; v.fogDistance = 420;
        v.shadowDistance = 330; v.exposure = 1.0f; v.bloom = 0.06f;
        en.moveSpeed = 22; en.camera.fov = 58;
        makeProps(en);
        remeshAll();
        plant();
    }
    bool ready() override { std::lock_guard l(sh->m); return sh->pending == 0 && sh->done.empty() && planted; }
    bool tour(Engine&, float t, Camera& c) override {
        float a = 3.55f - 0.022f * t, r = 185 + 15 * std::sin(t * 0.05f); // circle the islands, just above the sea
        c.pos = {std::sin(a) * r * 0.8f, 10 + 5 * std::sin(t * 0.07f), 30 - std::cos(a) * r};
        c.pos.y = std::max(c.pos.y, islandHeight(c.pos.x, c.pos.z) + 7);
        c.lookAtPoint({-4 + 14 * std::sin(t * 0.04f), 15, 10});
        return true;
    }
    std::string help() override { return "Left click dig  Shift+click build  1-5 mesher  T/Y sun  F wires"; }
    void update(Engine& en, float dt) override {
        Input& in = en.input;
        for (int i = 0; i < int(Mesher::Count); i++) if (in.pressed(GLFW_KEY_1 + i)) { mesher = Mesher(i); remeshAll(); }
        if (in.pressed(GLFW_KEY_F)) en.renderer.wireframe = !en.renderer.wireframe;
        if (in.pressed(GLFW_KEY_T)) en.env.sunElevation = std::min(80.f, en.env.sunElevation + 4);
        if (in.pressed(GLFW_KEY_Y)) en.env.sunElevation = std::max(-8.f, en.env.sunElevation - 4);
        brushWait -= dt;
        if (in.mouse[0] && brushWait <= 0) {
            vec3 hit;
            if (castRay(en.camera.pos, en.mouseRay(), 400, *edits, hit)) { dig(hit, 5, in.key(GLFW_KEY_LEFT_SHIFT)); brushWait = 0.12f; }
        }
        std::vector<Done> done;
        { std::lock_guard l(sh->m); size_t n = std::min<size_t>(sh->done.size(), 12); for (size_t i = 0; i < n; i++) done.push_back(std::move(sh->done[i])); sh->done.erase(sh->done.begin(), sh->done.begin() + long(n)); }
        for (auto& d : done) if (d.version == chunks[d.chunk].version) { chunks[d.chunk].mesh = en.renderer.createMesh(d.mesh); chunkMs += (d.ms - chunkMs) * 0.1f; }
        if (!planted && plantDone) { trees.swap(nt); tufts.swap(ng); rocks.swap(nr); planted = true; }

        for (auto& c : chunks) en.renderer.draw(c.mesh);
        en.renderer.draw(tree, trees.data(), trees.size());
        en.renderer.draw(rock, rocks.data(), rocks.size());
        en.renderer.draw(grass, tufts.data(), tufts.size(), false);
        char b[160];
        snprintf(b, sizeof b, "Terrain: %s, %.1f ms per chunk%s", mesherName(mesher), chunkMs, sh->pending ? "  (building...)" : "");
        en.hud(b, {1, 1, 1, 1});
    }
};
FACET_DEMO(Coast, "coast", "Sunset Coast", 1)
