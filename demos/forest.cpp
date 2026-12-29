// Old Growth: about 17 square kilometres of forest with millions of trees. Trees near you are drawn one by one.
// Beyond that, whole patches of forest are merged into single voxel solids, built in the background as you move.
// The idea comes from Toni Macaroni's Chlorophyll Engine; this is our own, simpler way of doing it.
#include "engine.h"
#include "landscape.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
using namespace facet;

namespace {
constexpr float Size = 4096, Gap = 1.3f;
float hills(float x, float z) {
    float wx = x + 90 * noise({x * 0.0016f, 3, z * 0.0016f}), wz = z + 90 * noise({x * 0.0016f, 8, z * 0.0016f}), big = fbm({wx * 0.0011f, 1, wz * 0.0011f}, 4), r = ridged({wx * 0.0012f, 5, wz * 0.0012f}, 4);
    float h = 34 + 150 * big + 120 * r * r * smoothstep(-0.1f, 0.35f, big) + 7 * fbm({x * 0.012f, 2, z * 0.012f}, 3), river = std::fabs(noise({wx * 0.0012f + 4, 20, wz * 0.0012f})) * 260;
    return mix(-5, h, smoothstep(2, 34 + std::max(0.f, h) * 0.55f, river)) + 0.5f * noise({x * 0.07f, 9, z * 0.07f});
}
float openness(float x, float z) { return noise({x * 0.006f, 40, z * 0.006f}) + 0.45f * noise({x * 0.021f, 41, z * 0.021f}); } // high in meadows
Material ground(vec3 p, vec3 n) {
    float v = fbm(p * 0.06f, 3), steep = smoothstep(0.80f, 0.62f, n.y + v * 0.12f), open = smoothstep(0.24f, 0.42f, openness(p.x, p.z)); Material m; m.rough = 0.93f; m.detail = 0.8f;
    vec3 floor_ = mix(vec3(0.045f, 0.050f, 0.018f), vec3(0.095f, 0.075f, 0.035f), saturate(0.5f + v * 2)), meadow = mix(vec3(0.085f, 0.125f, 0.024f), vec3(0.17f, 0.18f, 0.045f), saturate(0.5f + v * 2)), rock = mix(vec3(0.17f, 0.165f, 0.155f), vec3(0.34f, 0.32f, 0.29f), saturate(0.5f + 0.5f * std::sin(p.y * 0.7f + v * 8)));
    m.color = mix(mix(floor_, meadow, open), rock, steep); m.color = mix(m.color, vec3(0.30f, 0.26f, 0.19f), smoothstep(1.8f, 0.4f, p.y) * (1 - steep)); return m;
}
// Which trees stand in this square? The same answer every time, worked out from where they are, so none are stored.
void plant(float x0, float z0, float size, int every, std::vector<Tree>& out) {
    int step = 1; while (step * step < every) step++; float gap = Gap * float(step); int n = int(std::ceil(size / gap)), ox = int(std::floor((x0 + Size / 2) / gap)), oz = int(std::floor((z0 + Size / 2) / gap));
    for (int j = 0; j <= n; j++) for (int i = 0; i <= n; i++) {
        uint32_t h = hash3i(ox + i, step * 7919, oz + j); auto part = [&](int k) { return float(hash32(h + uint32_t(k) * 7717u) & 0xffff) / 65536.f; }; float x = (float(ox + i) + part(1)) * gap - Size / 2, z = (float(oz + j) + part(2)) * gap - Size / 2; if (x < x0 || z < z0 || x >= x0 + size || z >= z0 + size) continue;
        float kind = part(3), open = openness(x, z), small = every > 1 ? 0.36f : 1; if (kind > small) continue; if (open > 0.30f && !(kind > 0.30f && part(9) < 0.10f) && part(9) > 0.012f) continue; float y = hills(x, z); if (y < 1.4f) continue; float e = 1.5f, sx = hills(x + e, z) - y, sz = hills(x, z + e) - y; if (sx * sx + sz * sz > sq(e * 1.05f)) continue;
        bool pine = y + 45 * noise({x * 0.004f, 30, z * 0.004f}) > 62; Tree t; t.pos = {x, y - 0.1f, z}; t.yaw = part(4) * 6.283f; float tone = 0.8f + 0.4f * part(5), warm = noise({x * 0.01f, 33, z * 0.01f}); t.tint = vec3(tone * (1 + 0.35f * std::max(0.f, warm)), tone, tone * (1 - 0.2f * part(6)));
        if (kind < 0.10f) { t.kind = pine ? 2 + int(h % 2) : int(h % 2); t.scale = 0.85f + 0.5f * part(7); } else if (kind < 0.24f) { t.kind = pine ? 2 + int(h % 2) : int(h % 2); t.scale = 0.42f + 0.32f * part(7); } else { t.kind = part(8) < 0.6f ? 4 : pine ? 2 : 0; t.scale = t.kind == 4 ? 0.5f + 0.9f * part(7) : 0.10f + 0.10f * part(7); if (every > 1 && kind > 0.3f) continue; } out.push_back(t);
    }
}
} // namespace

class OldGrowth : public Demo {
    Landscape land; Forest wood, meadow; double total = 0; float detail = 1; bool still = false;
public:
    void init(Engine& e) override {
        Renderer& r = e.renderer; Environment& v = e.env; v.sunElevation = 24; v.sunAzimuth = 62; v.sunIntensity = 1.1f; v.clouds = 0.42f; v.cloudSeed = 11; v.fogDensity = 0.00042f; v.fogFalloff = 0.012f; v.fogDistance = 1400; v.fogTint = {0.92f, 0.98f, 1.06f}; v.water = true; v.waterHeight = 0; v.waves = 0.35f; v.waterClarity = 5; v.waterColor = {0.02f, 0.10f, 0.08f}; v.shadowDistance = 230; v.exposure = 1.12f; v.saturation = 1.06f; v.bloom = 0.04f; v.vignette = 0.3f;
        land.start({hills, ground, Size, 1.5f, 48}); Forest::Settings f; f.kinds = {makeBroadleaf(r, 1, 17, {0.062f, 0.105f, 0.020f}, {0.11f, 0.085f, 0.06f}), makeBroadleaf(r, 2, 14, {0.082f, 0.112f, 0.022f}, {0.16f, 0.14f, 0.12f}), makePine(r, 3, 21, {0.026f, 0.060f, 0.024f}, {0.12f, 0.075f, 0.05f}), makePine(r, 4, 17, {0.034f, 0.068f, 0.025f}, {0.12f, 0.08f, 0.055f}), makeBush(r, 5, 1.3f, {0.056f, 0.095f, 0.018f})}; f.plant = plant; f.size = Size; wood.start(f);
        Forest::Settings g; g.merge = false; g.shadows = false; g.tile = 16; g.reach = 58; g.size = Size; g.kinds = {{makeGrass(r, 1, 0.5f, {0.20f, 0.19f, 0.06f}, {0.085f, 0.14f, 0.026f}), 0.4f, 0.5f, 0, false, {}}, {makeGrass(r, 2, 0.8f, {0.27f, 0.23f, 0.09f}, {0.11f, 0.15f, 0.03f}), 0.4f, 0.8f, 0, false, {}}};
        g.plant = [](float x0, float z0, float s, int, std::vector<Tree>& out) { int n = int(s / 0.62f); for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) { uint32_t h = hash3i(int(x0) * 53 + i, 991, int(z0) * 57 + j); auto p = [&](int k) { return float(hash32(h + uint32_t(k) * 911u) & 0xffff) / 65536.f; }; float x = x0 + (float(i) + p(1)) * 0.62f, z = z0 + (float(j) + p(2)) * 0.62f, open = smoothstep(0.05f, 0.35f, openness(x, z)); if (p(3) > 0.25f + 0.75f * open) continue; float y = hills(x, z); if (y < 1.2f) continue; out.push_back({{x, y, z}, 0.6f + 0.8f * p(4), p(5) * 6.28f, p(6) < 0.7f ? 0 : 1, vec3(0.8f + 0.4f * p(7))}); } }; meadow.start(g);
        std::vector<Tree> q; int n = 0; Rng rr(3); for (int i = 0; i < 40; i++) { q.clear(); plant(std::floor(rr.range(-32, 32)) * 64, std::floor(rr.range(-32, 32)) * 64, 64, 1, q); n += int(q.size()); } total = double(n) / 40 * sq(Size / 64) / 1e6;
        e.camera.pos = {-140, hills(-140, 260) + 9, 260}; e.camera.yaw = 25; e.camera.pitch = -4; e.camera.fov = 62; e.camera.zNear = 0.2f; e.camera.zFar = 6000; e.moveSpeed = 24;
    }
    bool ready() override { return land.ready() && wood.ready() && meadow.ready(); }
    bool tour(Engine& e, float t, Camera& c) override { // low over the treetops, then down into a meadow
        (void)e; float a = t * 0.022f + 2.2f, R = 820 + 260 * std::sin(t * 0.017f); vec3 p(std::sin(a) * R, 0, std::cos(a) * R), q(std::sin(a + 0.16f) * R * 0.98f, 0, std::cos(a + 0.16f) * R * 0.98f); float top = 0; for (int i = 0; i < 8; i++) { vec3 k = mix(p, q, float(i) / 7); top = std::max(top, hills(k.x, k.z)); } float up = 52 + 14 * std::sin(t * 0.05f); static float y = 1e9f; float want = std::max(top, 0.f) + up; y = y > 1e8f || std::fabs(want - y) > 200 ? want : y + (want - y) * 0.012f; c.pos = {p.x, std::max(y, hills(p.x, p.z) + 3), p.z}; c.lookAtPoint({q.x, c.pos.y - 22, q.z}); return true;
    }
    void update(Engine& e, float) override {
        if (e.shotTime >= 0 && (still || e.input.hit[int('G')])) { still = true; e.touring = false; e.camera.pos = {-262, 0, 330}; e.camera.pos.y = hills(-262, 330) + 1.8f; e.camera.yaw = 60; e.camera.pitch = 1; }
        if (e.input.pressed(GLFW_KEY_F)) e.renderer.wireframe = !e.renderer.wireframe; if (e.input.pressed(GLFW_KEY_EQUAL)) detail = std::min(2.5f, detail * 1.15f); if (e.input.pressed(GLFW_KEY_MINUS)) detail = std::max(0.4f, detail / 1.15f);
        if (!e.touring) e.camera.pos.y = std::max(e.camera.pos.y, hills(e.camera.pos.x, e.camera.pos.z) + 1.7f);
        land.draw(e.renderer, e.camera, detail); wood.draw(e.renderer, e.camera, &land, detail); if (e.camera.pos.y - hills(e.camera.pos.x, e.camera.pos.z) < 60) meadow.draw(e.renderer, e.camera, &land, std::min(1.4f, detail));
        char b[200]; snprintf(b, sizeof b, "About %.1f million trees and saplings over %.0f square km", total, Size * Size / 1e6); e.hud(b); snprintf(b, sizeof b, "%d one by one, the rest as %d merged patches (%.0fk triangles)", wood.stats.trees, wood.stats.patches, double(wood.stats.patchTriangles) / 1000); e.hud(b); snprintf(b, sizeof b, "%d patches and %d ground tiles hidden by hills, %d being built", wood.stats.hidden, land.stats.hidden, wood.stats.building + land.stats.building); e.hud(b);
    }
    std::string help() override { return "F wires, to see the patches   -/= detail"; }
};
FACET_DEMO(OldGrowth, "forest", "Old Growth", 4)
