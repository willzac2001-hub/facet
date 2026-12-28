// Dust and Blades: laser swords in a desert that doesn't care about you. The rules are in wastes.h and
// wastes_rules.h; this file is what you see, hear and press.
#include "wastes.h"
#include "engine.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
#include <deque>
#include <fstream>
#include <map>
#include <sstream>
using namespace facet;
using namespace facet::sdf;
using namespace wastes;

namespace {
Material plate(float shade, float rough = 0.55f, float metal = 0.30f) { Material m; m.color = vec3(shade); m.rough = rough; m.metal = metal; return m; }
Material matte(vec3 c, float rough = 0.85f, float detail = 0.6f) { Material m; m.color = c; m.rough = rough; m.detail = detail; return m; }
struct Form { std::function<float(vec3)> d; std::function<Material(vec3, vec3)> m; AABB box; };
MeshRef make(Engine& e, const Form& s, int res, float lip = 1) {
    Field f; f.dist = s.d; f.material = s.m; f.lipschitz = lip; MeshData a = polygonize(f, s.box, res, {Mesher::DualContouring, 0.04f}), b = polygonize(f, s.box, std::max(8, res / 3), {Mesher::SurfaceNets});
    return e.renderer.createMesh({&a, &b});
}
vec3 spinAround(vec3 v, vec3 axis, float a) { float c = std::cos(a), s = std::sin(a); return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1 - c)); }
} // namespace

class Wastes : public Demo {
    enum class Mode { Title, Play, Pause, Over } mode = Mode::Title;
    Game g; Engine* en = nullptr;
    MeshRef torso, hips, head, visor, upperArm, foreArm, hand, thigh, shin, foot, tail, hilt, core, drone, droneEye; // people; bones start at 0 and run along +Y
    MeshRef rifle, hut, well, tent, fire, post, crate, rib, giant, pylon, neonBar, rock, shrub, bags;
    std::vector<MeshRef> land; std::vector<std::pair<MeshRef, std::vector<Instance>>> props; std::vector<PointLight> lamps; std::vector<vec3> fires;
    std::map<const Mesh*, std::pair<MeshRef, std::vector<Instance>>> batch; // everyone's body parts, drawn together
    struct Rig { vec3 foot[2], from[2], to[2]; float t[2] = {1, 1}; vec3 cloth[4][4], old[4][4]; bool ready = false; std::deque<std::pair<vec3, vec3>> trail; float speed = 0, power = 1, spin = 0; vec3 axis{1, 0, 0}; };
    std::map<int, Rig> rigs;
    struct Spark { vec3 p, v; float life, max; vec3 c; float w; }; std::vector<Spark> sparks;
    struct Flash { vec3 p; float life, max, size; vec3 c; bool ring; vec3 dir; }; std::vector<Flash> flashes;
    struct Note { std::string s; vec4 c; float left; }; std::vector<Note> notes;
    float shake = 0, freeze = 0, camYaw = 0, camPitch = -0.10f, message = 0, hurtGlow = 0, clock = 0, saveWait = 30, zapSound = 0, fov = 60; std::string big, small; bool skills = false, haveSave = false, bot = false; int menu = 0; // 1 healer, 2 smith, 3 barkeep
    struct Recruit { std::string name; float level; int cost; }; std::vector<Recruit> bar;
    vec3 camPos{0, 6, 24}, camLook{0, 1.2f, 0}; Rng rng{99};
    Sound sHum, sSwing[2], sClash[2], sParry, sHit, sBolt, sDeflect, sPulse, sDown, sWave, sStep, sIgnite, sLose; int hum[2] = {0, 0};

    // ===== sounds, all from maths ============================================
    void makeSounds() {
        auto S = [](float f, float t) { return std::sin(2 * PI * f * t); }; static Rng n(5); auto noise = [] { return n.range(-1, 1); };
        sHum = Audio::make(1, [=](float t) { float a = 0.75f + 0.25f * S(6, t); return a * (0.34f * S(92, t) + 0.24f * S(93, t) + 0.20f * S(184, t) + 0.10f * S(277, t) + 0.07f * S(461, t)); }, true); // whole cycles, so it loops cleanly
        for (int k = 0; k < 2; k++) { float ph = 0, lp = 0; sSwing[k] = Audio::make(0.36f, [=](float t) mutable { float u = t / 0.36f, e = std::sin(PI * u), f = (k ? 120 : 105) + 170 * e; ph += f / Audio::Rate; lp += (noise() - lp) * (0.03f + 0.14f * e); return e * e * (0.55f * std::sin(2 * PI * ph) + 0.28f * std::sin(4 * PI * ph) + 1.1f * lp); }); }
        for (int k = 0; k < 2; k++) sClash[k] = Audio::make(0.6f, [=](float t) { float q = k ? 1.13f : 1, d = std::exp(-t * 9), c = std::exp(-t * 26); return 0.75f * c * noise() + d * (0.22f * S(1370 * q, t) + 0.18f * S(2143 * q, t) + 0.12f * S(3301 * q, t)) * (0.6f + 0.4f * S(61, t)) + 0.35f * std::exp(-t * 14) * S(98, t); });
        sParry = Audio::make(1.0f, [=](float t) { float d = std::exp(-t * 4.5f); return 0.6f * std::exp(-t * 30) * noise() + d * (0.26f * S(880, t) + 0.2f * S(1320, t) + 0.14f * S(2640, t) + 0.1f * S(3527, t)); });
        { float ph = 0, lp = 0; sHit = Audio::make(0.4f, [=](float t) mutable { ph += (55 + 90 * std::exp(-t * 18)) / Audio::Rate; lp += (noise() - lp) * 0.35f; return 0.9f * std::exp(-t * 10) * std::sin(2 * PI * ph) + 0.5f * std::exp(-t * 13) * lp; }); }
        { float ph = 0; sBolt = Audio::make(0.28f, [=](float t) mutable { ph += (260 + 1500 * std::exp(-t * 15)) / Audio::Rate; float s = std::sin(2 * PI * ph); return 0.45f * std::exp(-t * 11) * (s + 0.4f * (s > 0 ? 1.f : -1.f)); }); }
        { float ph = 0; sDeflect = Audio::make(0.35f, [=](float t) mutable { ph += (500 + 1300 * saturate(t * 6)) / Audio::Rate; return std::exp(-t * 10) * (0.5f * std::sin(2 * PI * ph) + 0.4f * std::exp(-t * 40) * noise()); }); }
        { float ph = 0, lp = 0; sPulse = Audio::make(1.0f, [=](float t) mutable { ph += (38 + 130 * std::exp(-t * 5)) / Audio::Rate; lp += (noise() - lp) * (0.02f + 0.25f * std::exp(-t * 6)); return std::min(1.f, t * 40) * std::exp(-t * 4) * (0.8f * std::sin(2 * PI * ph) + 0.9f * lp); }); }
        { float ph = 0; sDown = Audio::make(0.9f, [=](float t) mutable { ph += (30 + 240 * std::exp(-t * 4)) / Audio::Rate; return std::exp(-t * 3) * (0.5f * std::sin(2 * PI * ph) + 0.2f * std::sin(6 * PI * ph)); }); }
        sWave = Audio::make(1.4f, [=](float t) { float e = std::min(1.f, t * 8) * std::exp(-t * 2.4f), f = t < 0.18f ? 196.f : 294.f; return e * (0.3f * S(f, t) + 0.2f * S(f * 1.5f, t) + 0.12f * S(f * 2, t)); });
        { float lp = 0; sStep = Audio::make(0.12f, [=](float t) mutable { lp += (noise() - lp) * 0.12f; return std::exp(-t * 45) * (0.7f * S(75, t) + lp); }); }
        { float ph = 0; sIgnite = Audio::make(0.7f, [=](float t) mutable { ph += (92 + 260 * std::exp(-t * 9)) / Audio::Rate; return std::min(1.f, t * 60) * std::exp(-t * 3.5f) * (0.5f * std::sin(2 * PI * ph) + 0.25f * std::sin(4 * PI * ph) + 0.35f * std::exp(-t * 12) * noise()); }); }
        sLose = Audio::make(2.2f, [=](float t) { float e = std::min(1.f, t * 6) * std::exp(-t * 1.5f); return e * (0.3f * S(147, t) + 0.25f * S(174.6f, t) + 0.2f * S(73.4f, t)); });
    }
    void sound(const Sound& s, vec3 at, float vol, float pitch = 1) {
        if (en->shotTime >= 0) return;
        vec3 d = at - camPos; float l = length(d); if (l > 60) return; vec3 f = en->camera.forward();
        Audio::get().play(s, vol / (1 + l * 0.09f), pitch * rng.range(0.95f, 1.05f), clamp(dot(d / std::max(l, 0.1f), normalize(cross(f, {0, 1, 0}))), -1, 1) * 0.6f);
    }

    // ===== shapes ============================================================
    void makeMeshes(Engine& e) {
        auto same = [](Material m) { return [m](vec3, vec3) { return m; }; };
        torso = make(e, {[](vec3 p) {
            vec3 q = p; q.x = std::fabs(q.x); float w = 1 - 0.42f * saturate(0.35f - p.y * 1.6f);
            float suit = smoothUnite(capsule(p, {0, -0.30f, 0}, {0, 0.18f, 0}, 0.115f), capsule(q, {0, 0.17f, 0}, {0.17f, 0.17f, 0}, 0.075f), 0.1f);
            float chest = box(p - vec3(0, 0.06f, 0.015f), {0.195f * w, 0.165f, 0.125f}, 0.07f); chest = subtract(chest, box(p - vec3(0, 0.06f, 0.16f), {0.008f, 0.2f, 0.05f}));
            chest = subtract(chest, box(rotZ(q - vec3(0.12f, -0.02f, 0.14f), 0.5f), {0.09f, 0.007f, 0.05f}));
            float belly = box(p - vec3(0, -0.2f, 0.02f), {0.115f, 0.035f, 0.115f}, 0.03f), pads = sphere((q - vec3(0.235f, 0.17f, 0)) * vec3(1, 1.25f, 1), 0.105f); pads = std::max(pads, -(q.y - 0.12f));
            return unite(unite(suit, unite(chest, belly)), unite(pads, cylinder(p - vec3(0, 0.24f, 0), 0.075f, 0.04f))); },
            [](vec3 p, vec3) { bool suit = p.y < -0.13f && !(p.y > -0.24f && p.y < -0.16f); if (std::fabs(p.x) < 0.012f && p.z > 0.09f) suit = true; return suit ? plate(0.05f, 0.7f, 0) : plate(0.9f); }, {{-0.36f, -0.44f, -0.22f}, {0.36f, 0.33f, 0.22f}}}, 72);
        hips = make(e, {[](vec3 p) { vec3 q = p; q.x = std::fabs(q.x); float b = smoothUnite(capsule(q, {0, 0, 0}, {0.09f, -0.03f, 0}, 0.105f), box(p - vec3(0, 0.07f, 0), {0.15f, 0.035f, 0.115f}, 0.03f), 0.04f); return unite(b, box(p - vec3(0, 0.07f, 0.12f), {0.035f, 0.03f, 0.015f}, 0.01f)); },
            [](vec3 p, vec3) { return p.y > 0.03f ? plate(0.35f, 0.3f, 0.8f) : plate(0.05f, 0.7f, 0); }, {{-0.24f, -0.18f, -0.16f}, {0.24f, 0.14f, 0.18f}}}, 40);
        head = make(e, {[](vec3 p) {
            vec3 q = p; q.x = std::fabs(q.x); float s = smoothUnite(sphere(p * vec3(1.12f, 0.92f, 1), 0.125f), box(p - vec3(0, -0.07f, 0.03f), {0.065f, 0.06f, 0.075f}, 0.03f), 0.05f);
            s = unite(s, box(p - vec3(0, 0.075f, -0.02f), {0.012f, 0.07f, 0.12f}, 0.01f)); s = unite(s, cylinder(rotZ(q - vec3(0.112f, -0.01f, -0.005f), PI / 2), 0.04f, 0.018f));
            return subtract(s, box(p - vec3(0, 0.005f, 0.125f), {0.085f, 0.02f, 0.06f}, 0.01f)); }, same(plate(0.9f, 0.45f)), {{-0.16f, -0.17f, -0.17f}, {0.16f, 0.17f, 0.17f}}}, 56);
        Material glowing; glowing.color = vec3(1); glowing.emissive = 0.42f;
        visor = make(e, {[](vec3 p) { return std::max(sphere(p * vec3(1.12f, 0.92f, 1), 0.115f), box(p - vec3(0, 0.005f, 0.1f), {0.08f, 0.017f, 0.06f}, 0.01f)); }, same(glowing), {{-0.12f, -0.05f, 0.02f}, {0.12f, 0.05f, 0.15f}}}, 32);
        auto limb = [&](float len, float r0, float r1, float plateFrom, float plateTo, float bulge) {
            return Form{[=](vec3 p) { float t = saturate(p.y / len), r = length(p.x, p.z), inner = length(r, std::max(std::max(-p.y, p.y - len), 0.f)) - mix(r0, r1, t); if (p.y > 0 && p.y < len) inner = r - mix(r0, r1, t);
                float u = saturate((t - plateFrom) / (plateTo - plateFrom)); vec3 q = p - vec3(0, mix(plateFrom, plateTo, 0.5f) * len, 0.012f); float shell = std::max(length(q.x, q.z) - mix(r0, r1, t) - bulge * (1 - 0.6f * u), std::fabs(q.y) - (plateTo - plateFrom) * len * 0.5f); return unite(inner * 0.95f, shell); },
                [=](vec3 p, vec3) { float t = p.y / len; return t > plateFrom - 0.01f && t < plateTo + 0.01f && length(p.x, p.z) > mix(r0, r1, saturate(t)) + 0.003f ? plate(0.85f) : plate(0.05f, 0.7f, 0); }, {{-0.13f, -0.1f, -0.13f}, {0.13f, len + 0.1f, 0.14f}}}; };
        upperArm = make(e, limb(0.29f, 0.062f, 0.05f, 0.25f, 0.72f, 0.018f), 40); foreArm = make(e, limb(0.27f, 0.05f, 0.038f, 0.18f, 0.88f, 0.024f), 40);
        thigh = make(e, limb(0.45f, 0.088f, 0.064f, 0.22f, 0.80f, 0.022f), 44); shin = make(e, limb(0.45f, 0.064f, 0.045f, 0.02f, 0.85f, 0.028f), 44);
        hand = make(e, {[](vec3 p) { return box(p, {0.036f, 0.045f, 0.04f}, 0.022f); }, same(plate(0.12f, 0.6f, 0.1f)), {{-0.05f, -0.06f, -0.05f}, {0.05f, 0.06f, 0.05f}}}, 14);
        foot = make(e, {[](vec3 p) { return std::max(smoothUnite(box(p - vec3(0, 0.04f, 0.05f), {0.045f, 0.045f, 0.12f}, 0.03f), capsule(p, {0, 0.05f, 0}, {0, 0.1f, 0}, 0.05f), 0.04f), -p.y); }, same(plate(0.28f, 0.5f, 0.3f)), {{-0.07f, 0, -0.09f}, {0.07f, 0.16f, 0.19f}}}, 28);
        tail = make(e, {[](vec3 p) { return box(p - vec3(0, 0.1f, 0), {0.074f, 0.118f, 0.007f}, 0.006f); }, same(plate(0.13f, 0.85f, 0)), {{-0.09f, -0.03f, -0.02f}, {0.09f, 0.23f, 0.02f}}}, 28);
        hilt = make(e, {[](vec3 p) { float d = cylinder(p, 0.021f, 0.125f); for (int i = -3; i <= 1; i++) d = unite(d, cylinder(p - vec3(0, float(i) * 0.026f - 0.01f, 0), 0.025f, 0.007f)); d = unite(d, cylinder(p - vec3(0, 0.112f, 0), 0.029f, 0.018f)); return unite(d, box(p - vec3(0, 0.05f, 0.024f), {0.007f, 0.02f, 0.01f})); },
            [](vec3 p, vec3) { return length(p.x, p.z) > 0.0235f ? plate(0.16f, 0.4f, 0.6f) : plate(0.8f, 0.25f, 1); }, {{-0.04f, -0.14f, -0.04f}, {0.04f, 0.14f, 0.04f}}}, 48);
        Material blade; blade.color = vec3(1); blade.emissive = 0.75f;
        core = make(e, {[](vec3 p) { return capsule(p, {0, 0.02f, 0}, {0, BladeLen - 0.02f, 0}, 0.017f); }, same(blade), {{-0.03f, 0, -0.03f}, {0.03f, BladeLen, 0.03f}}}, 64);
        drone = make(e, {[](vec3 p) { vec3 q = p; q.x = std::fabs(q.x); float d = sphere(p, 0.2f); d = subtract(d, cylinder(rotX(p - vec3(0, 0, 0.2f), PI / 2), 0.085f, 0.07f)); d = subtract(d, std::fabs(p.y) - 0.006f < 0 && length(p.x, p.z) > 0.19f ? -1.f : 1.f); d = unite(d, box(rotZ(q - vec3(0.27f, 0, -0.03f), 0.3f), {0.022f, 0.17f, 0.09f}, 0.01f)); return unite(d, cylinder(rotZ(p, PI / 2), 0.03f, 0.27f)); }, [](vec3 p, vec3) { return length(p) > 0.21f ? plate(0.35f) : plate(0.22f, 0.3f, 0.8f); }, {{-0.36f, -0.24f, -0.24f}, {0.36f, 0.24f, 0.24f}}}, 56);
        droneEye = make(e, {[](vec3 p) { return sphere(p, 0.07f); }, same(glowing), {{-0.08f, -0.08f, -0.08f}, {0.08f, 0.08f, 0.08f}}}, 14);
        rifle = make(e, {[](vec3 p) { float d = box(p - vec3(0, 0.12f, 0), {0.022f, 0.24f, 0.04f}, 0.01f); d = unite(d, cylinder(p - vec3(0, 0.46f, 0.012f), 0.013f, 0.2f)); d = unite(d, box(p - vec3(0, -0.22f, -0.03f), {0.018f, 0.12f, 0.045f}, 0.01f)); return unite(d, cylinder(p - vec3(0, 0.16f, 0.062f), 0.015f, 0.11f)); }, [](vec3 p, vec3) { return p.y < -0.1f ? matte({0.16f, 0.08f, 0.04f}, 0.6f, 0) : plate(0.12f, 0.4f, 0.7f); }, {{-0.05f, -0.36f, -0.1f}, {0.05f, 0.68f, 0.1f}}}, 60);
    }
    void makeLand(Engine& e) {
        // The ground is one height function; these squares are just samples of it, so feet and picture always agree.
        constexpr int C = 7, N = 52; constexpr float H = 1.25f; std::vector<MeshData> md(C * C);
        Jobs::get().parallelFor(C * C, 1, [&](int c) {
            MeshData& m = md[size_t(c)]; float x0 = (float(c % C) - C * 0.5f) * N * H, z0 = (float(c / C) - C * 0.5f) * N * H; std::vector<float> h(size_t(N + 3) * (N + 3)); for (int z = 0; z < N + 3; z++) for (int x = 0; x < N + 3; x++) h[size_t(z * (N + 3) + x)] = ground(x0 + float(x - 1) * H, z0 + float(z - 1) * H);
            for (int z = 0; z <= N; z++) for (int x = 0; x <= N; x++) {
                auto at = [&](int i, int j) { return h[size_t((z + 1 + j) * (N + 3) + x + 1 + i)]; }; vec3 p(x0 + float(x) * H, at(0, 0), z0 + float(z) * H), n = normalize(vec3(at(-1, 0) - at(1, 0), 2 * H, at(0, -1) - at(0, 1)));
                float v = fbm(p * 0.05f, 3), steep = smoothstep(0.86f, 0.66f, n.y), strata = 0.5f + 0.5f * std::sin(p.y * 1.3f + 2.5f * noise(p * 0.06f)); Material q; q.rough = 0.92f; q.detail = 0.55f + 0.45f * steep;
                vec3 sand = mix(vec3(0.50f, 0.29f, 0.135f), vec3(0.66f, 0.43f, 0.22f), saturate(0.5f + v * 1.7f)), stone = mix(vec3(0.22f, 0.10f, 0.055f), vec3(0.44f, 0.23f, 0.12f), strata * 0.7f + v * 0.4f); q.color = mix(sand, stone, steep);
                for (auto& s : places()) { float d = length(p.x - s.at.x, p.z - s.at.z); q.color = mix(q.color, s.kind == Spot::Order ? vec3(0.13f, 0.075f, 0.06f) : s.kind == Spot::Ruins ? vec3(0.27f, 0.2f, 0.15f) : vec3(0.36f, 0.235f, 0.14f), 0.75f * smoothstep(s.r + 6, s.r * 0.5f, d + 4 * noise(p * 0.2f))); }
                m.vertices.push_back(makeVertex(p, n, q));
            }
            for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) { uint32_t a = uint32_t(z * (N + 1) + x), b = a + 1, k = a + N + 1, l = k + 1; bool flip = std::fabs(m.vertices[a].p.y - m.vertices[l].p.y) > std::fabs(m.vertices[b].p.y - m.vertices[k].p.y); if (flip) for (uint32_t i : {a, k, b, b, k, l}) m.indices.push_back(i); else for (uint32_t i : {a, k, l, a, l, b}) m.indices.push_back(i); }
        });
        for (auto& m : md) land.push_back(e.renderer.createMesh(m));
    }
    std::vector<Instance>& group(const MeshRef& m) { for (auto& p : props) if (p.first == m) return p.second; props.push_back({m, {}}); return props.back().second; }
    void put(const MeshRef& m, float x, float z, float yaw, float s = 1, float r = 0, float h = 4, vec3 tint = {1, 1, 1}, float sink = 0) { float y = ground(x, z); group(m).push_back(Instance::make({x, y - sink, z}, s, yaw, tint)); if (r > 0) g.blocks.push_back({{x, y, z}, r, h}); }
    void makePlaces(Engine& e) {
        auto same = [](Material m) { return [m](vec3, vec3) { return m; }; }; vec3 adobe(0.60f, 0.37f, 0.20f);
        hut = make(e, {[](vec3 p) { // a rounded mud house, hollow, with a doorway and little vents
            float d = std::max(sphere(p * vec3(1, 1.05f, 1), 3.3f), -p.y - 0.5f); d = smoothUnite(d, cylinder(p, 3.35f, 0.9f), 0.5f); d = subtract(d, std::max(sphere(p * vec3(1, 1.05f, 1), 3.0f), -p.y - 0.1f)); d = unite(d, std::max(std::fabs(box(p - vec3(0, 0.9f, 3.1f), {0.85f, 1.5f, 0.7f}, 0.3f)) - 0.12f, -p.y - 0.5f));
            d = subtract(d, box(p - vec3(0, 0.75f, 3.2f), {0.68f, 1.25f, 1.6f}, 0.25f)); d = subtract(d, cylinder(rotZ(p - vec3(0, 1.7f, -0.4f), PI / 2), 0.3f, 6)); d = unite(d, cylinder(p - vec3(0, 3.2f, 0), 0.38f, 0.35f)); return d + 0.05f * noise(p * 1.3f) + 0.02f * noise(p * 4); },
            [=](vec3 p, vec3) { return matte(adobe * (0.8f + 0.35f * noise(p * 0.9f) + (p.y > 3 ? -0.25f : 0.f)), 0.92f); }, {{-3.7f, -0.55f, -3.7f}, {3.7f, 3.7f, 4.2f}}}, 84, 1.3f);
        well = make(e, {[](vec3 p) { float d = subtract(cylinder(p - vec3(0, 0.3f, 0), 1.5f, 0.55f), cylinder(p - vec3(0, 0.6f, 0), 1.15f, 0.7f)); d = unite(d, cylinder(p, 2.1f, 0.12f)); vec3 q = p; q.x = std::fabs(q.x); d = unite(d, box(q - vec3(1.35f, 1.4f, 0), {0.09f, 1.3f, 0.09f}, 0.02f)); d = unite(d, cylinder(rotZ(p - vec3(0, 2.6f, 0), PI / 2), 0.1f, 1.6f)); return d + 0.03f * noise(p * 2.5f); }, [](vec3 p, vec3) { return p.y > 0.95f ? matte({0.2f, 0.11f, 0.06f}, 0.8f) : matte({0.34f, 0.29f, 0.25f}, 0.8f, 1); }, {{-2.2f, -0.2f, -2.2f}, {2.2f, 2.85f, 2.2f}}}, 72, 1.2f);
        tent = make(e, {[](vec3 p) { vec3 q = p; q.x = std::fabs(q.x); float d = std::max((q.x * 0.82f + p.y * 0.57f) - 1.25f, std::fabs(p.z) - 1.9f); d = std::max(d, -((q.x * 0.82f + p.y * 0.57f) - 1.19f) * (p.z > -1.8f ? 1.f : -1.f)); d = std::max(d, -p.y - 0.2f); return unite(d, cylinder(rotX(p - vec3(0, 2.16f, 0), PI / 2), 0.045f, 2.2f)); }, [](vec3 p, vec3) { return matte(vec3(0.42f, 0.25f, 0.14f) * (std::fmod(p.z + 20, 1.f) < 0.5f ? 1.f : 0.72f), 0.95f); }, {{-1.75f, -0.25f, -2.25f}, {1.75f, 2.3f, 2.25f}}}, 72, 1.2f);
        fire = make(e, {[](vec3 p) { float d = 9; for (int i = 0; i < 5; i++) { vec3 q = rotY(p, float(i) * 1.257f); d = unite(d, capsule(q, {0.45f, 0.03f, 0}, {0.05f, 0.3f, 0}, 0.06f)); } for (int i = 0; i < 9; i++) { vec3 q = rotY(p, float(i) * 0.698f); d = unite(d, sphere((q - vec3(0.72f, 0.03f, 0)) * vec3(1, 1.3f, 1), 0.13f)); } return d; }, [](vec3 p, vec3) { return length(p.x, p.z) > 0.58f ? matte({0.25f, 0.21f, 0.18f}, 0.9f, 1) : matte({0.05f, 0.03f, 0.02f}, 0.9f, 0); }, {{-0.9f, -0.12f, -0.9f}, {0.9f, 0.4f, 0.9f}}}, 48);
        post = make(e, {[](vec3 p) { float d = cylinder(p - vec3(0, 1.5f, 0), 0.055f, 1.7f); d = unite(d, capsule(p, {0, 3.0f, 0}, {0.55f, 3.12f, 0}, 0.035f)); return unite(d, box(p - vec3(0.55f, 2.86f, 0), {0.11f, 0.17f, 0.11f}, 0.03f)); }, [](vec3 p, vec3) { Material m = matte({0.13f, 0.075f, 0.045f}, 0.7f, 0.3f); if (p.x > 0.42f && p.y < 3.0f && p.y > 2.74f) { m.color = {1, 0.62f, 0.25f}; m.emissive = 0.42f; } return m; }, {{-0.08f, -0.25f, -0.13f}, {0.68f, 3.25f, 0.13f}}}, 80);
        crate = make(e, {[](vec3 p) { float d = box(p - vec3(0, 0.4f, 0), {0.45f, 0.42f, 0.42f}, 0.03f); vec3 q = facet::abs(p - vec3(0, 0.4f, 0)); d = subtract(d, box(q - vec3(0, 0, 0.45f), {0.32f, 0.28f, 0.06f})); return subtract(d, box(q - vec3(0.48f, 0, 0), {0.06f, 0.28f, 0.3f})); }, same(matte({0.27f, 0.2f, 0.13f}, 0.6f, 0.8f)), {{-0.5f, -0.05f, -0.46f}, {0.5f, 0.85f, 0.46f}}}, 36);
        rib = make(e, {[](vec3 p) { float r = length(p.x, p.y), a = std::atan2(p.y, p.x); float d = length(r - 7.5f, p.z) - (0.55f - 0.18f * saturate(a / PI)); d = std::max(d, -p.y - 0.8f); if (p.x < 0) d = std::max(d, p.y - 6.2f + 1.2f * noise(p * 0.8f)); float seg = std::fmod(a * 9 + 40, 1.f); return (d + (seg < 0.14f ? 0.10f : 0)) * 0.8f; }, [](vec3 p, vec3) { Material m = plate(0.17f + 0.08f * noise(p), 0.6f, 0.6f); m.detail = 0.8f; m.color = m.color * vec3(1.25f, 1, 0.8f); return m; }, {{-8.3f, -0.9f, -0.8f}, {8.3f, 8.3f, 0.8f}}}, 120, 1.4f);
        giant = make(e, {[](vec3 p) { vec3 q = p; q.x = std::fabs(q.x); float d = smoothUnite(sphere(p * vec3(1, 0.9f, 1), 5), box(p - vec3(0, -2.2f, 2.2f), {2.6f, 2, 2.8f}, 0.8f), 1.2f); d = subtract(d, box(p - vec3(0, 0.6f, 5), {3.4f, 0.55f, 1.6f}, 0.2f)); d = subtract(d, std::fabs(length(p.x, p.z) - 0.01f) < 0 ? 1.f : std::max(std::fabs(p.y - 2.6f) - 0.07f, 4.0f - length(p))); d = subtract(d, sphere(p - vec3(-3.6f, 3.4f, 1.0f), 1.9f)); d = subtract(d, sphere(p - vec3(-1.5f, 1.8f, 0), 2.6f)); return unite(d, cylinder(rotZ(q - vec3(4.6f, 0, 0), PI / 2), 1.5f, 0.6f)); }, [](vec3 p, vec3) { Material m = plate(0.2f, 0.55f, 0.6f); m.detail = 0.9f; m.color = m.color * mix(vec3(1.3f, 0.95f, 0.7f), vec3(0.8f), saturate(0.5f + noise(p * 0.6f))); if (p.z > 3.0f && p.x > 0.6f && p.x < 2.6f && std::fabs(p.y - 0.6f) < 0.5f && length(p) < 4.9f) { m.color = {0.2f, 0.75f, 1}; m.emissive = 0.35f; } return m; }, {{-5.4f, -4.5f, -5.2f}, {5.4f, 5.7f, 5.4f}}}, 120, 1.3f);
        pylon = make(e, {[](vec3 p) { float w = 0.75f - 0.05f * p.y; float d = box(p - vec3(0, 3.3f, 0), {w, 3.9f, w}, 0.05f) * 0.95f; d = subtract(d, box(p - vec3(0, 3.6f, w), {0.10f, 2.7f, 0.14f})); return unite(d, box(p, {1.05f, 0.4f, 1.05f}, 0.08f)); }, same(plate(0.045f, 0.4f, 0.5f)), {{-1.1f, -0.5f, -1.1f}, {1.1f, 7.3f, 1.1f}}}, 84, 1.1f);
        Material neon; neon.color = {1, 0.06f, 0.03f}; neon.emissive = 0.42f; neonBar = e.renderer.createMesh(makeBox({0.06f, 2.6f, 0.03f}, neon));
        rock = make(e, {[](vec3 p) { return (box(p, {0.85f, 0.6f, 0.7f}, 0.3f) - 0.38f * noise(p * 1.5f) - 0.14f * noise(p * 3.7f)) * 0.8f; }, [](vec3 p, vec3) { return matte(mix(vec3(0.25f, 0.125f, 0.07f), vec3(0.48f, 0.27f, 0.15f), saturate(0.5f + noise(p * 2.4f))), 0.9f, 1); }, {{-1.35f, -1.1f, -1.25f}, {1.35f, 1.1f, 1.25f}}}, 40, 1.3f);
        bags = make(e, {[](vec3 p) { float d = 9; for (int r = 0; r < 3; r++) for (int i = -2; i <= 2; i++) { vec3 q = p - vec3(float(i) * 0.62f + (r & 1) * 0.31f, 0.14f + float(r) * 0.25f, 0); d = unite(d, box(q, {0.30f, 0.14f, 0.2f}, 0.12f)); } return d; }, same(matte({0.4f, 0.29f, 0.17f}, 0.95f, 1)), {{-1.7f, -0.05f, -0.25f}, {2, 0.85f, 0.25f}}}, 56);
        MeshData sh; Rng r(5); for (int i = 0; i < 26; i++) { float a = r.range(0, 2 * PI), h = r.range(0.3f, 0.8f), w = 0.012f; vec3 b(r.range(-0.1f, 0.1f), -0.05f, r.range(-0.1f, 0.1f)), s(std::cos(a) * w, 0, std::sin(a) * w), l(std::sin(a) * h * 0.7f, h, -std::cos(a) * h * 0.7f); Material m = matte(mix(vec3(0.24f, 0.16f, 0.07f), vec3(0.42f, 0.3f, 0.13f), r.f()), 0.9f, 0); m.sway = 0.15f; uint32_t v = uint32_t(sh.vertices.size()); for (vec3 p : {b - s, b + s, b + l}) sh.vertices.push_back(makeVertex(p, normalize(vec3(0, 1, 0) + l * 0.3f), m)); for (uint32_t q : {0, 1, 2, 0, 2, 1}) sh.indices.push_back(v + q); }
        shrub = e.renderer.createMesh(sh);

        // ----- Last Well
        const float huts[][3] = {{-14, 3.5f, 1.4f}, {14.5f, 1.5f, -1.5f}, {0, -14, 0}, {-12, -13, 0.7f}, {13, -12.5f, -0.8f}, {-17, 14, 2.1f}, {17.5f, 13, -2.2f}}; for (auto& h : huts) put(hut, h[0], h[1], h[2], 1, 3.3f, 3.6f, vec3(rng.range(0.85f, 1.f)), 0.15f);
        put(well, 0, 0, 0.4f, 1, 1.6f, 1); const float posts[][3] = {{-5, 5, 0}, {5.5f, 4.5f, PI}, {-6, -5.5f, 0.5f}, {6, -6, 2.6f}, {-4, 17, 0}, {5, 18, PI}}; for (auto& p : posts) { put(post, p[0], p[1], p[2], 1, 0.12f); lamps.push_back({vec3(p[0] + 0.55f * std::cos(p[2]), ground(p[0], p[1]) + 2.8f, p[1] - 0.55f * std::sin(p[2])), 11, vec3(1, 0.55f, 0.22f) * 13.f, 0.012f}); }
        for (int i = 0; i < 9; i++) { float a = rng.range(0, 6.28f); put(crate, 11.5f + rng.range(-1.6f, 1.6f), 4.4f + rng.range(-1, 1.2f), a, rng.range(0.7f, 1.1f), 0.5f, 0.8f); }
        // ----- Bandit camp
        vec3 b = places()[1].at; for (int i = 0; i < 5; i++) { float a = float(i) * 1.257f + 0.3f; put(tent, b.x + std::sin(a) * 8.5f, b.z + std::cos(a) * 8.5f, a + PI, 1, 1.5f, 2); } put(fire, b.x, b.z, 0, 1.2f, 0.7f, 0.4f); fires.push_back({b.x, ground(b.x, b.z), b.z}); for (int i = 0; i < 5; i++) put(crate, b.x + rng.range(-5, 5), b.z + rng.range(-5, 5), rng.range(0, 6), 0.9f, 0.5f, 0.8f);
        // ----- Gun post
        b = places()[2].at; for (int i = 0; i < 7; i++) { float a = float(i) * 0.898f; put(bags, b.x + std::sin(a) * 10, b.z + std::cos(a) * 10, a, 1.2f, 1.1f, 0.9f); } put(hut, b.x, b.z - 2, 0.8f, 0.9f, 3, 3.4f, {0.75f, 0.75f, 0.7f}); put(fire, b.x + 3.5f, b.z + 5, 0, 1, 0.6f, 0.4f); fires.push_back({b.x + 3.5f, ground(b.x + 3.5f, b.z + 5), b.z + 5}); for (int i = 0; i < 6; i++) put(crate, b.x + rng.range(-7, 7), b.z + rng.range(2, 8), rng.range(0, 6), 1, 0.5f, 0.8f);
        // ----- The Old Machine
        b = places()[3].at; put(giant, b.x, b.z - 9, 0.35f, 1, 5, 6, {1, 1, 1}, -1.2f); for (int i = 0; i < 6; i++) { put(rib, b.x + float(i) * 0.7f - 2, b.z - 2 + float(i) * 5.2f, 0.12f + rng.range(-0.08f, 0.08f), 1 - 0.07f * float(i)); for (int s = -1; s <= 1; s += 2) g.blocks.push_back({{b.x + float(i) * 0.7f - 2 + float(s) * 7.4f * (1 - 0.07f * float(i)), ground(b.x, b.z), b.z - 2 + float(i) * 5.2f}, 0.6f, 8}); }
        lamps.push_back({{b.x + 3, ground(b.x, b.z) + 2.4f, b.z - 2.5f}, 14, vec3(0.2f, 0.7f, 1) * 14.f, 0.01f});
        // ----- Red Order Keep
        b = places()[4].at; for (int i = 0; i < 10; i++) { float a = float(i) * PI / 5 + 0.3f; vec3 p(b.x + std::sin(a) * 17, 0, b.z + std::cos(a) * 17), in = normalize(vec3(b.x, 0, b.z) - p); float yaw = std::atan2(in.x, in.z); put(pylon, p.x, p.z, yaw, 1, 1.0f, 7); float y = ground(p.x, p.z); group(neonBar).push_back(Instance::make(p + in * 0.62f + vec3(0, y + 3.6f, 0), 1, yaw)); lamps.push_back({p + in * 1.4f + vec3(0, y + 2.4f, 0), 11, vec3(1, 0.10f, 0.05f) * 9.f, 0.012f}); }
        // ----- open desert
        for (int i = 0; i < 900; i++) { float a = rng.range(0, 6.283f), d = 26 + (WorldR - 26) * std::sqrt(rng.f()), x = std::sin(a) * d, z = std::cos(a) * d; bool in = false; for (auto& p : places()) in |= length(x - p.at.x, z - p.at.z) < p.r + 2; if (in) continue; float y = ground(x, z), sl = std::fabs(ground(x + 0.6f, z) - y) + std::fabs(ground(x, z + 0.6f) - y); if (i % 5 < 2) { if (sl < 0.5f) put(shrub, x, z, a * 7, rng.range(0.7f, 1.6f)); } else { float s = rng.f(); s = 0.25f + 2.2f * s * s * s; put(rock, x, z, a * 5, s, s > 0.9f ? s * 0.95f : 0, s, vec3(rng.range(0.8f, 1)), s * 0.25f); } }
    }

    // ===== a person ==========================================================
    static vec3 joint(vec3 a, vec3 b, float l1, float l2, vec3 pole, vec3& end) { // where the elbow or knee goes
        vec3 d = b - a; float l = length(d); vec3 n = d / std::max(l, 1e-4f); l = clamp(l, std::fabs(l1 - l2) + 0.01f, l1 + l2 - 0.002f); end = a + n * l;
        float x = (l1 * l1 - l2 * l2 + l * l) / (2 * l), h = std::sqrt(std::max(0.f, l1 * l1 - x * x)); vec3 q = pole - n * dot(pole, n); return a + n * x + normalize(q) * h;
    }
    void add(const MeshRef& m, const Instance& i) { auto& b = batch[m.get()]; b.first = m; b.second.push_back(i); }
    void bone(const MeshRef& m, vec3 a, vec3 b, vec3 front, float s, vec3 tint, float glow = 1) { vec3 y = normalize(b - a), x = normalize(cross(y, front)), z = cross(x, y); add(m, Instance::make(a, x * s, y * s, z * s, tint, glow)); }
    void part(const MeshRef& m, vec3 p, vec3 right, vec3 up, float s, vec3 tint, float glow = 1) { vec3 z = normalize(cross(up, right)), x = cross(up, z); add(m, Instance::make(p, x * s, up * s, z * s, tint, glow)); }

    void drawFighter(Fighter& k, float dt, float gdt) {
        Rig& rig = rigs[k.id]; float far = length(k.pos - camPos); if (far > 150) { rig.ready = false; return; }
        if (far > 14 && dot(k.pos - camPos, en->camera.forward()) < -3) { rig.ready = false; rig.trail.clear(); return; } // behind the camera
        float s = k.scale; vec3 F = k.fwd(), R = k.right(), U(0, 1, 0); bool down = !k.up(), detail = far < 45;
        // rolls and somersaults turn the whole body around its middle
        float spin = 0; if (k.act == Act::Roll) { spin = ease(k.t / k.len) * 2 * PI; rig.axis = normalize(cross(U, k.rollDir)); } else if (k.air && k.flip > 0) { if (k.airTime < 0.05f) { vec3 v = flat(k.vel); rig.axis = dot(v, v) > 1 ? normalize(cross(U, v)) : -R; } spin = ease(k.airTime / 0.72f) * 2 * PI; }
        vec3 mid = k.pos + U * (k.act == Act::Roll ? 0.55f : 0.95f) * s; auto X = [&](vec3 p) { return spin != 0 ? mid + spinAround(p - mid, rig.axis, spin) : p; }; auto V = [&](vec3 d) { return spin != 0 ? spinAround(d, rig.axis, spin) : d; };
        float fall = ease(k.fall) * 1.5f * k.fallDir, cf = std::cos(fall), sf = std::sin(fall);
        auto W = [&](vec3 l) { float y = l.y * cf + 0.13f * std::fabs(sf), z = l.z * cf - l.y * sf; return X(k.pos + (R * l.x + U * y + F * z) * s); };
        auto D = [&](vec3 l) { return V(normalize(R * l.x + U * (l.y * cf + l.z * sf) + F * (l.z * cf - l.y * sf))); };
        vec3 v = flat(k.vel); float speed = length(v), run = saturate(speed / 4.4f); bool loose = down || k.air || k.act == Act::Roll || k.fall > 0.1f;
        // ----- feet: planted until the body moves away, then they step
        if (!rig.ready) for (int i = 0; i < 2; i++) { rig.foot[i] = rig.from[i] = rig.to[i] = W({i ? 0.13f : -0.13f, 0, i ? 0.12f : -0.12f}); rig.t[i] = 1; }
        for (int i = 0; i < 2; i++) {
            float side = i ? 1.f : -1.f; if (loose) { vec3 t = down || k.fall > 0.1f ? W({side * 0.17f, 0, 0}) : W({side * 0.13f, k.act == Act::Roll ? 0.38f : 0.22f + 0.18f * (i ? 1.f : 0.2f), k.act == Act::Roll ? 0.22f : i ? 0.22f : -0.12f}); rig.foot[i] = mix(rig.foot[i], t, saturate(dt * 25)); rig.t[i] = 1; if (down) rig.foot[i].y = std::max(rig.foot[i].y, ground(rig.foot[i].x, rig.foot[i].z)); continue; }
            bool limp = k.bad(i ? LegR : LegL); vec3 want = k.pos + (R * (side * (0.12f + 0.05f * (1 - run))) + F * (side * (k.act == Act::Strike || k.act == Act::Lock ? -0.24f : 0.13f) * (1 - run * 0.8f))) * s + v * (limp ? 0.06f : 0.13f); want.y = ground(want.x, want.z);
            if (rig.t[i] < 1) {
                rig.t[i] += gdt / mix(0.20f, 0.125f, run); rig.to[i] = want; float t = ease(rig.t[i]); rig.foot[i] = mix(rig.from[i], rig.to[i], t); rig.foot[i].y += std::sin(PI * saturate(rig.t[i])) * mix(0.07f, 0.24f, run);
                if (rig.t[i] >= 1) { rig.foot[i] = want; if (speed > 1.5f && far < 12) sound(sStep, want, k.id == g.me ? 0.14f : 0.07f); }
            } else if (float d = length(want - rig.foot[i]); d > mix(0.16f, 0.36f, run) * s && rig.t[1 - i] >= 1) { rig.t[i] = 0; rig.from[i] = rig.foot[i]; }
            if (length(rig.foot[i] - k.pos) > 1.15f * s) rig.foot[i] = want;
        }
        // ----- body
        bool aid = k.powerPose > 0 && k.powerPose <= 0.21f && k.act == Act::Free && k.bleed >= 0 && !k.zap; float limpDip = (k.bad(LegL) || k.bad(LegR)) && speed > 0.4f ? 0.06f * std::fabs(std::sin(clock * 7)) : 0;
        float crouch = 0.05f + limpDip + (k.act == Act::Strike ? 0.09f : 0) + (k.act == Act::Roll ? 0.40f : 0) + (k.act == Act::Lock ? 0.12f : 0) + (k.blockTime > 0 ? 0.06f : 0), bob = std::sin(clock * 1.9f + float(k.id)) * 0.008f + run * 0.03f * std::sin(clock * 22), lean = k.pose.lean + run * 0.06f + (k.act == Act::Roll ? 0.9f : 0), tw = k.pose.twist * 0.55f; (void)aid;
        vec3 hip{0, 0.90f - crouch + bob, 0}, chest = hip + vec3(0, 0.40f * std::cos(lean), 0.40f * std::sin(lean)), up = normalize(chest - hip), rt(std::cos(tw), 0, -std::sin(tw)), neck = hip + up * 0.66f;
        vec3 armour = k.armour; if (k.flash > 0) armour = mix(armour, {1, 0.75f, 0.6f}, k.flash * 0.7f); if (k.zap > 0) armour = mix(armour, {0.6f, 0.75f, 1}, 0.5f * k.zap * (0.5f + 0.5f * std::sin(clock * 90))); const vec3 copper(0.85f, 0.45f, 0.22f); auto tint = [&](int p) { return k.metal[p] ? copper : armour; };
        part(hips, W(hip), D({1, 0, 0}), D({0, 1, 0}), s, armour); part(torso, W(chest), D(rt), D(up), s, armour);
        vec3 look(std::cos(tw * 0.3f), 0, -std::sin(tw * 0.3f)), hp = W(neck + vec3(0, 0.09f, 0.02f)), hu = D(normalize(up + vec3(0, 0.6f, 0))); part(head, hp, D(look), hu, s, armour); part(visor, hp, D(look), hu, s, k.npc ? vec3(0.9f, 0.8f, 0.6f) : k.color, down ? 0.1f : 0.8f);
        for (int i = 0; i < 2; i++) {
            if (k.lost[i ? LegR : LegL] && !k.metal[i ? LegR : LegL]) continue;
            vec3 end, h = W(hip + vec3(i ? 0.095f : -0.095f, -0.03f, 0)), ankle = rig.foot[i] + (loose ? D({0, 1, 0}) : U) * (0.09f * s), knee = joint(h, ankle, 0.45f * s, 0.45f * s, D({i ? 0.18f : -0.18f, 0, 1}), end); vec3 c = tint(i ? LegR : LegL);
            bone(thigh, h, knee, D({0, 0, 1}), s, c); bone(shin, knee, end, D({0, 0, 1}), s, c); if (detail) part(foot, end - (loose ? D({0, 1, 0}) : U) * (0.09f * s), loose ? D({1, 0, 0}) : R, loose ? D({0, 1, 0}) : U, s, c);
        }
        // ----- arms hold the hilt
        vec3 blade = V(normalize(k.tip - k.hilt)), grip = X(k.hilt); if (down) { grip = W({0.45f, 0.9f, 0.1f}); blade = D({0.8f, 0.3f, 0.2f}); grip.y = std::max(grip.y, ground(grip.x, grip.z) + 0.05f); }
        bool power = k.powerPose > 0, one = k.act == Act::Stagger || down || (speed > 3.4f && k.act == Act::Free) || power || k.npc || k.act == Act::Roll; vec3 rifleUp = D({0, 1, 0});
        for (int i = 0; i < 2; i++) {
            if (k.lost[i ? ArmR : ArmL] && !k.metal[i ? ArmR : ArmL]) continue;
            vec3 sh = W(chest + up * 0.17f + rt * (i ? 0.225f : -0.225f)), target = i ? grip : k.gun ? grip + blade * 0.26f : grip - blade * (0.10f * s), end; float sw = run * 0.28f * std::sin(clock * 11 + (i ? 0 : PI));
            if ((!i && one) || k.npc) target = power && !i ? W({-0.10f, 1.34f, 0.66f}) : W({i ? 0.33f : -0.33f, 0.86f, 0.05f + sw + 0.03f * std::sin(clock * 1.4f + float(k.id))}); else if (i && !k.armed && !down) target = W({0.22f, 1.35f, 0.62f});
            vec3 el = joint(sh, target, 0.29f * s, 0.27f * s, D({i ? 0.75f : -0.75f, -0.8f, -0.25f}), end), c = tint(i ? ArmR : ArmL); bone(upperArm, sh, el, D({0, 0, 1}), s, c); bone(foreArm, el, end, D({0, 0, 1}), s, c); if (detail) bone(hand, end, end + (i || !one ? blade : normalize(end - el)), D({0, 0, 1}), s, k.metal[i ? ArmR : ArmL] ? copper : vec3(1));
        }
        // ----- coat tails swing behind
        if (detail) for (int c = 0; c < 4; c++) {
            float a = (float(c) - 1.5f) * 0.55f; vec3 root = W(hip + vec3(std::sin(a) * 0.15f, 0.04f, -std::cos(a) * 0.13f)), out = D({std::sin(a), 0, -std::cos(a)}); float seg = 0.19f * s;
            if (!rig.ready) for (int i = 0; i < 4; i++) rig.cloth[c][i] = rig.old[c][i] = root - U * (seg * float(i));
            rig.cloth[c][0] = root; float floorY = ground(root.x, root.z) + 0.03f; vec3 wind(std::sin(clock * 1.3f + float(c)) * 1.2f, 0, std::cos(clock * 0.9f) * 0.8f);
            for (int i = 1; i < 4; i++) { vec3& p = rig.cloth[c][i]; vec3 vel = (p - rig.old[c][i]) * std::exp(-gdt * 3.5f); if (length(vel) > 0.25f) vel = normalize(vel) * 0.25f; rig.old[c][i] = p; p += vel + (vec3(0, -9, 0) + out * 0.5f + wind) * (gdt * gdt); if (p.y < floorY) p.y = floorY; }
            for (int n = 0; n < 3; n++) for (int i = 1; i < 4; i++) { vec3 d = rig.cloth[c][i] - rig.cloth[c][i - 1]; float l = std::max(length(d), 1e-4f); rig.cloth[c][i] = rig.cloth[c][i - 1] + d * (seg / l); float in = dot(rig.cloth[c][i] - root, out); if (in < 0.03f * float(i)) rig.cloth[c][i] += out * (0.03f * float(i) - in); }
            for (int i = 1; i < 4; i++) bone(tail, rig.cloth[c][i - 1], rig.cloth[c][i], out, s, mix(armour, k.color, 0.15f));
        }
        rig.ready = detail; if (!detail) for (int i = 0; i < 2; i++) rig.ready = true;
        if (k.gun && !k.npc) { bone(rifle, grip, grip + blade, rifleUp, s, {1, 1, 1}); return; }
        if (k.npc || (!k.armed && !down)) { rig.trail.clear(); return; }
        // ----- the sword
        drawBlade(k.color, grip, blade, s, rig, down ? -3.f : 2.4f, dt, gdt, k.id); vec3 b = k.tip; float gy = ground(b.x, b.z); if (b.y < gy + 0.06f && !down && gdt > 0 && spin == 0) burst(vec3(b.x, gy + 0.02f, b.z), {0, 1, 0}, k.color, 2, 2);
    }
    void drawBlade(vec3 color, vec3 grip, vec3 blade, float s, Rig& rig, float grow, float dt, float gdt, int id) {
        Renderer& r = en->renderer; rig.power = clamp(rig.power + grow * dt, 0, 1); float len = BladeLen * s * ease(rig.power); vec3 bx = normalize(cross(blade, std::fabs(blade.y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0))), bz = cross(bx, blade), eye = camPos; add(hilt, Instance::make(grip, bx * s, blade * s, bz * s)); if (rig.power < 0.02f) { rig.trail.clear(); return; }
        vec3 a = grip + blade * (0.12f * s), b = grip + blade * std::max(len, 0.13f); if (gdt > 0) { float v = rig.trail.empty() ? 0 : length(b - rig.trail.front().second) / gdt; rig.speed += (std::min(v, 30.f) - rig.speed) * std::min(1.f, dt * 12); }
        float flicker = 0.93f + 0.07f * std::sin(clock * 61 + float(id)) * std::sin(clock * 37); r.draw(core, Instance::make(a, bx * s, blade * ((len - 0.12f * s) / BladeLen), bz * s, mix(color, vec3(1), 0.5f)), false);
        r.glowLine(a, b, 0.05f * s, color * (7.f * flicker), eye); r.glowLine(a, b, 0.14f * s, color * (0.95f * flicker), eye); r.glowLine(a, b, 0.36f * s, color * (0.22f * flicker), eye); for (int i = 0; i < 2; i++) r.light({mix(a, b, 0.25f + 0.5f * float(i)), 5.5f, color * (5.5f * flicker * rig.power), 0});
        if (gdt > 0) { rig.trail.push_front({a, b}); while (rig.trail.size() > 9) rig.trail.pop_back(); }
        auto& t = rig.trail; size_t n = t.size(); auto tip = [&](size_t i, bool h) { auto& q = t[std::min(i, n - 1)]; return h ? mix(q.first, q.second, 0.25f) : q.second; };
        for (size_t i = 0; i + 1 < n; i++) { // the light a fast blade leaves behind, curved between frames
            float sp = gdt > 0 ? length(t[i].second - t[i + 1].second) / std::max(gdt, 1e-3f) : 0, str = smoothstep(6, 15, sp); if (str <= 0 || length(t[i].second - t[i + 1].second) > 1.7f) continue; vec3 pa = tip(i, true), pb = tip(i, false);
            for (int j = 1; j <= 4; j++) { float u = float(j) / 4; auto cr = [&](bool h) { vec3 p0 = tip(i ? i - 1 : 0, h), p1 = tip(i, h), p2 = tip(i + 1, h), p3 = tip(i + 2, h); return (p1 * 2 + (p2 - p0) * u + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * (u * u) + (p1 * 3 - p0 - p2 * 3 + p3) * (u * u * u)) * 0.5f; }; vec3 qa = cr(true), qb = cr(false); auto shade = [&](float x) { float e = 1 - (float(i) + x) / float(n); return color * (2.0f * str * e * e); }; vec3 c0 = shade(u - 0.25f), c1 = shade(u); r.glowQuad({pa, pb, qb, qa}, {c0, c0, c1, c1}, {{0.95f, 0}, {0, 0}, {0, 0}, {0.95f, 0}}); pa = qa; pb = qb; }
        }
    }

    // ===== effects ===========================================================
    void burst(vec3 p, vec3 dir, vec3 c, int n, float speed) { for (int i = 0; i < n && sparks.size() < 1500; i++) { vec3 v = (rng.dir() + dir * 0.5f) * (speed * rng.range(0.25f, 1)); v.y += speed * 0.25f; float l = rng.range(0.25f, 0.75f); sparks.push_back({p, v, l, l, mix(c, {1, 0.8f, 0.45f}, rng.range(0.3f, 0.9f)) * rng.range(3, 9), rng.range(0.006f, 0.016f)}); } }
    void flash(vec3 p, float size, float life, vec3 c, bool ring = false, vec3 dir = {0, 1, 0}) { flashes.push_back({p, life, life, size, c, ring, dir}); }
    void show(const std::string& a, const std::string& b, float t) { big = a; small = b; message = t; }
    void note(const std::string& s, vec4 c = {0.9f, 0.88f, 0.8f, 1}) { notes.insert(notes.begin(), {s, c, 6}); if (notes.size() > 7) notes.pop_back(); }
    void react(const Event& e) {
        Fighter* k = g.find(e.who); bool mine = k && k->id == g.me && mode != Mode::Title, ours = k && k->team == Squad; float near = length(e.at - camPos); bool close = near < 14; vec3 c = k ? k->color : vec3(1, 0.4f, 0.1f); auto kick = [&](float a) { if (close) shake = std::max(shake, a); };
        switch (e.kind) {
        case Event::Swing: sound(sSwing[rng.next() & 1], e.at, 0.5f, k ? 0.8f + 0.2f * stance(k->stance).speed : 1); break;
        case Event::Clash: burst(e.at, {0, 0.5f, 0}, {1, 0.9f, 0.7f}, 38, 6); flash(e.at, 0.5f, 0.15f, {5, 4.6f, 4}); kick(0.3f); if (mine || near < 6) freeze = std::max(freeze, 0.035f); sound(sClash[rng.next() & 1], e.at, 0.75f); break;
        case Event::Hit: burst(e.at, e.dir, {1, 0.45f, 0.12f}, 26, 5); flash(e.at, 0.4f, 0.16f, {4, 1.8f, 0.7f}); kick(mine ? 0.65f : 0.25f); if (near < 7) freeze = std::max(freeze, 0.045f); if (mine) hurtGlow = 1; sound(sHit, e.at, 0.9f); break;
        case Event::Sever: burst(e.at, e.dir, {1, 0.7f, 0.3f}, 70, 7); flash(e.at, 0.7f, 0.25f, {6, 4, 2}); sound(sDown, e.at, 0.8f, 1.5f); if (ours) note(k->name + " lost a limb: " + lowerCase(e.text) + ". A smith can fit a metal one", {1, 0.4f, 0.3f, 1}); else if (k) note(k->name + " lost a limb: " + lowerCase(e.text)); break;
        case Event::Down: burst(e.at, e.dir, {1, 0.5f, 0.2f}, 30, 4); sound(sDown, e.at, 0.7f); if (ours) note(does(e.text, "is", "are") + " knocked out", {1, 0.55f, 0.3f, 1}); break;
        case Event::Death: if (ours) note(does(e.text, "has", "have") + " died", {1, 0.2f, 0.15f, 1}); break;
        case Event::Wake: note(e.text, {0.6f, 1, 0.6f, 1}); break;
        case Event::Bolt: flash(e.at, 0.3f, 0.10f, {4, 1.4f, 0.4f}); sound(sBolt, e.at, 0.4f); break;
        case Event::Deflect: burst(e.at, e.dir, c, 18, 5); flash(e.at, 0.4f, 0.12f, c * 3 + vec3(1)); kick(0.12f); sound(sDeflect, e.at, 0.6f); break;
        case Event::Roll: case Event::Jump: sound(sSwing[0], e.at, 0.3f, 0.6f); break;
        case Event::Land: kick(mine ? 0.25f : 0); sound(sStep, e.at, 0.6f, 0.7f); break;
        case Event::Push: flash(e.at + e.dir * 0.6f, 5.5f, 0.5f, c * 1.6f + vec3(0.6f), true, e.dir); flash(e.at + e.dir * 0.6f, 3.6f, 0.4f, vec3(1.2f), true, e.dir); kick(0.5f); sound(sPulse, e.at, 0.85f); break;
        case Event::Pull: flash(e.at + e.dir * 5, 3.5f, 0.45f, c * 1.6f + vec3(0.5f), true, -e.dir); kick(0.3f); sound(sPulse, e.at, 0.7f, 1.4f); break;
        case Event::Haste: flash(e.at, 2.6f, 0.6f, {1, 1.4f, 2.4f}, true, {0, 1, 0}); sound(sWave, e.at, 0.4f, 1.5f); break;
        case Event::Heal: for (int i = 0; i < 24; i++) sparks.push_back({e.at + rng.dir() * 0.7f, {0, rng.range(8, 11), 0}, 0.8f, 0.8f, {0.8f, 3, 1.2f}, 0.012f}); sound(sWave, e.at, 0.5f, 0.75f); break;
        case Event::Throw: sound(sSwing[1], e.at, 0.7f, 0.7f); break;
        case Event::Catch: sound(sIgnite, e.at, 0.3f, 1.4f); break;
        case Event::Break: if (mine) show("", "GUARD BROKEN", 0.9f); sound(sDown, e.at, 0.5f, 1.4f); break;
        case Event::Lock: sound(sParry, e.at, 0.7f); flash(e.at, 0.7f, 0.3f, {6, 6, 6}); break;
        case Event::LockEnd: burst(e.at, e.dir, c, 80, 8); flash(e.at, 1.0f, 0.3f, {6, 6, 7}); kick(0.6f); freeze = 0.07f; sound(sParry, e.at, 0.8f, 1.2f); break;
        case Event::DroneDown: burst(e.at, e.dir, {1, 0.6f, 0.2f}, 80, 7); flash(e.at, 1.2f, 0.3f, {7, 3.5f, 1}); kick(0.35f); sound(sHit, e.at, 0.9f, 0.7f); note("+25 cats of scrap", {1, 0.8f, 0.35f, 1}); break;
        case Event::Skill: if (k) note((mine ? "" : k->name + ": ") + e.text, {0.55f, 0.85f, 1, 1}); break;
        case Event::Say: if (e.text == "Everyone is dead") { if (mode == Mode::Play) { mode = Mode::Over; en->captureMouse = false; haveSave = false; std::remove(savePath().c_str()); sound(sLose, camPos, 0.9f); } } else if (k && k->champion) show("THE RED WARDEN HAS FALLEN", "The desert is a little quieter. Carry on as long as you like", 7); else note(e.text); break;
        case Event::Robbed: show("ROBBED", e.text, 6); sound(sLose, camPos, 0.7f); break;
        }
    }
    static std::string lowerCase(std::string s) { for (char& c : s) c = char(tolower(c)); return s; }
    void drawEffects(float gdt) {
        Renderer& r = en->renderer; vec3 eye = camPos;
        for (auto& p : sparks) { p.life -= gdt; p.v.y -= 9 * gdt; p.v *= 1 - gdt * 1.2f; p.p += p.v * gdt; if (p.v.y < 0) { float y = ground(p.p.x, p.p.z) + 0.01f; if (p.p.y < y) { p.p.y = y; p.v.y *= -0.35f; p.v.x *= 0.6f; p.v.z *= 0.6f; } } r.glowLine(p.p, p.p - p.v * 0.022f + vec3(0, 1e-4f, 0), p.w, p.c * saturate(p.life / p.max), eye); }
        sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](auto& p) { return p.life <= 0; }), sparks.end());
        for (auto& f : flashes) {
            f.life -= gdt; float k = saturate(f.life / f.max); if (!f.ring) { r.glowSprite(f.p, f.size * (1.4f - 0.5f * k), f.c * (k * k), eye); r.light({f.p, 9, f.c * (4 * k), 0}); continue; }
            vec3 x = normalize(cross(std::fabs(f.dir.y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0), f.dir)), y = cross(f.dir, x), c = f.c * (k * k); float R = f.size * (1 - k * k), w = 0.12f + 0.3f * (1 - k); vec3 o = f.p + f.dir * ((1 - k) * f.size * 0.45f);
            for (int i = 0; i < 40; i++) { float a = float(i) * PI / 20, b = a + PI / 20; vec3 p = x * std::cos(a) + y * std::sin(a), q = x * std::cos(b) + y * std::sin(b); r.glowQuad({o + p * R, o + q * R, o + q * (R + w), o + p * (R + w)}, {c, c, c, c}, {{0, -1}, {0, -1}, {0, 1}, {0, 1}}); }
        }
        flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [](auto& f) { return f.life <= 0; }), flashes.end());
        for (auto& b : g.bolts) { vec3 d = normalize(b.vel); r.glowLine(b.pos - d * 0.9f, b.pos, 0.05f, b.color * 11, eye); r.glowLine(b.pos - d * 0.9f, b.pos, 0.17f, b.color * 2, eye); r.light({b.pos, 4.5f, b.color * 7, 0}); }
        for (auto& t : g.thrown) if (Fighter* o = g.find(t.owner)) { Rig& q = rigs[-t.owner]; float a = t.t * 26; vec3 f = normalize(flat(t.dir) + vec3(1e-3f, 0, 0)), side = cross(f, {0, 1, 0}), b = f * std::cos(a) + side * std::sin(a); drawBlade(o->color, t.pos - b * 0.4f, normalize(b + vec3(0, 0.08f, 0)), 1, q, 9, gdt, gdt, 0); }
        for (auto& k : g.f) if (k.zap > 0.5f && k.up()) for (auto& o : g.f) if (hostile(o.team, k.team) && o.powerPose > 0 && length(o.pos - k.pos) < 14) { // lightning from the hand
            vec3 a = o.world({-0.10f, 1.34f, 0.72f}), b = k.chest(); for (int l = 0; l < 3; l++) { vec3 p = a; for (int i = 1; i <= 9; i++) { float u = float(i) / 9; vec3 n = mix(a, b, u) + rng.dir() * (0.32f * std::sin(PI * u)); r.glowLine(p, n, 0.022f, {5, 7, 14}, eye); r.glowLine(p, n, 0.10f, {0.5f, 0.8f, 2}, eye); p = n; } } r.light({mix(a, b, 0.5f), 9, {6, 9, 18}, 0}); r.light({b, 5, {4, 6, 12}, 0}); if (zapSound <= 0) { zapSound = 0.09f; sound(sClash[1], a, 0.35f, 1.6f); } }
        zapSound -= gdt; Fighter& p = g.player(); if (p.powerPose > 0 && p.powerPose <= 0.16f && en->input.key(GLFW_KEY_C)) for (int i = 0; i < 3; i++) { vec3 a = p.world({-0.10f, 1.34f, 0.72f}), b = a + (en->camera.forward() + rng.dir() * 0.35f) * 2.6f; r.glowLine(a, mix(a, b, 0.5f) + rng.dir() * 0.2f, 0.02f, {4, 6, 12}, eye); }
        for (auto& d : g.drones) {
            Fighter& q = g.player(); vec3 f = d.dead ? normalize(vec3(std::sin(std::min(d.fall, 1.5f) * 9), 0.4f, std::cos(std::min(d.fall, 1.5f) * 9))) : normalize(d.charge > 0 ? q.chest() - d.pos : vec3(std::sin(d.phase * 0.4f), 0, std::cos(d.phase * 0.4f))), x = normalize(cross({0, 1, 0}, f)), y = cross(f, x); add(drone, Instance::make(d.pos, x, y, f, mix(vec3(0.9f), {1, 0.6f, 0.4f}, d.flash))); if (d.dead) { if (gdt > 0 && d.fall < 2) burst(d.pos, {0, 1, 0}, {1, 0.5f, 0.2f}, 1, 2); continue; }
            vec3 e = d.pos + f * 0.15f; add(droneEye, Instance::make(e, x, y, f, {1, 0.25f, 0.06f}, 0.6f + 0.4f * d.charge)); r.glowSprite(e + f * 0.08f, 0.12f + 0.3f * d.charge * d.charge, vec3(1, 0.25f, 0.05f) * (1 + 4 * d.charge), eye); r.light({e + f * 0.2f, 4, vec3(1, 0.25f, 0.06f) * (1 + 3 * d.charge), 0});
        }
        for (auto& f : fires) if (length(f - eye) < 90) { for (int i = 0; i < 9; i++) { float a = float(i) * 2.4f, u = std::fmod(clock * (0.9f + 0.1f * float(i % 3)) + float(i) * 0.37f, 1.f); r.glowSprite(f + vec3(std::sin(a) * 0.22f * (1 - u), 0.15f + u * 1.1f, std::cos(a) * 0.22f * (1 - u)), 0.42f * (1 - u * 0.75f), mix(vec3(3, 1.3f, 0.3f), vec3(1.1f, 0.2f, 0.03f), u) * (1 - u), eye); } r.light({f + vec3(0, 0.9f, 0), 12, vec3(1, 0.45f, 0.13f) * (16 + 4 * std::sin(clock * 13) * std::sin(clock * 7.7f)), 0.015f}); }
        for (int i = 0; i < 70; i++) { Rng q{uint32_t(i)}; vec3 o(q.range(0, 24), q.range(0.2f, 5), q.range(0, 24)); o.x += clock * (1.6f + q.f()); o.y += 0.4f * std::sin(clock + float(i)); auto wrap = [](float v, float c) { return c + (v - c) - 24 * std::floor((v - c) / 24 + 0.5f); }; vec3 p(wrap(o.x, eye.x), eye.y - 1.5f + o.y, wrap(o.z, eye.z)); r.glowSprite(p, 0.012f + 0.012f * q.f(), {0.9f, 0.55f, 0.25f}, eye); } // blown sand
    }

    // ===== playing ===========================================================
    std::string savePath() { return en->root + "/dust-and-blades.save"; }
    void save() { // one line per person, so it is easy to read (and to cheat with)
        if (mode == Mode::Title || g.over || en->shotTime >= 0) return; std::ofstream o(savePath()); o << "dust 1\n" << g.cats << ' ' << g.kills << ' ' << g.won << '\n';
        for (auto& k : g.f) if (k.team == Squad && !k.dead) { o << (k.id == g.me) << ' ' << k.pos.x << ' ' << k.pos.z << ' ' << k.stance << ' ' << k.grade << ' ' << k.blood; for (float h : k.hp) o << ' ' << h; for (bool b : k.lost) o << ' ' << b; for (bool b : k.metal) o << ' ' << b; for (float s : k.skill) o << ' ' << s; for (vec3 c : {k.color, k.armour}) o << ' ' << c.x << ' ' << c.y << ' ' << c.z; o << ' ' << k.name << '\n'; }
    }
    bool load() {
        std::ifstream i(savePath()); std::string w; int v; if (!(i >> w >> v) || w != "dust") return false; g.start(rng.next()); int c, n; bool won; if (!(i >> c >> n >> won)) return false; std::vector<Fighter> team; int lead = 0; bool me;
        while (i >> me) { Fighter k; i >> k.pos.x >> k.pos.z >> k.stance >> k.grade >> k.blood; for (float& h : k.hp) i >> h; for (bool& b : k.lost) i >> b; for (bool& b : k.metal) i >> b; for (float& s : k.skill) i >> s; for (vec3* q : {&k.color, &k.armour}) i >> q->x >> q->y >> q->z; std::getline(i >> std::ws, k.name); if (i.fail()) return false; if (me) lead = int(team.size()); team.push_back(k); }
        if (team.empty()) return false; g.f.erase(std::remove_if(g.f.begin(), g.f.end(), [&](auto& k) { return k.team == Squad || (won && k.champion); }), g.f.end()); g.cats = c; g.kills = n; g.won = won;
        for (size_t q = 0; q < team.size(); q++) { Fighter& k = team[q]; Fighter& p = g.person(Squad, k.pos, 1); k.id = p.id; vec3 at = p.pos; k.post = at; k.pos = at; k.hilt = k.tip = k.oldHilt = k.oldTip = at + vec3(0, 1, 0); p = k; if (int(q) == lead) g.me = k.id; } return true;
    }
    void begin(bool fresh) { bool damaged = !fresh && haveSave && !load(); if (damaged) { std::string bad = savePath() + ".unreadable"; std::remove(bad.c_str()); std::rename(savePath().c_str(), bad.c_str()); } // never write over a save we couldn't read
        if (fresh || !haveSave || damaged) { g.start(uint32_t(clock * 1000) + rng.next()); fresh = true; } rigs.clear(); sparks.clear(); notes.clear(); mode = Mode::Play; menu = 0; camYaw = 0; camPitch = -0.12f; camPos = g.player().pos + vec3(0, 3, 6); en->captureMouse = true; sound(sIgnite, camPos, 0.8f); newFaces(); if (damaged) note("Your save could not be read. It was kept as .unreadable", {1, 0.5f, 0.4f, 1}); if (fresh) show("", "You own a scrap sword and 120 cats. Nobody here knows your name", 6); saveWait = 30; }
    void newFaces() { static const char* n[] = {"Ruka", "Tam", "Oren", "Sable", "Hobb", "Mirel", "Kesh", "Pike", "Vara", "Joss", "Ember", "Nim", "Rook", "Isla"}; bar.clear(); for (int i = 0; i < 3; i++) { float l = i == 0 ? rng.range(6, 10) : i == 1 ? rng.range(12, 18) : rng.range(22, 30); bar.push_back({n[rng.next() % 14], l, int(l * l * 0.55f + 40)}); } }
    void switchTo(int id) { if (Fighter* k = g.find(id); k && !k->dead) { g.me = id; camYaw = k->yaw; note(k->name == "You" ? "You are yourself again" : "You are now " + k->name); } }
    void nearby(std::string& prompt, bool use) {
        Fighter& p = g.player(); if (!p.up()) return; Fighter* b = nullptr; float bd = 2.6f;
        for (auto& k : g.f) { bool ok = k.npc || (k.team == Hostile && !k.up() && !k.looted) || (k.team == Squad && !k.up() && !k.dead); float d = length(k.pos - p.pos); if (ok && d < bd) bd = d, b = &k; } if (!b) return;
        if (b->npc) { prompt = "F  talk to the " + lowerCase(b->name); if (use) { menu = b->name == "Healer" ? 1 : b->name == "Smith" ? 2 : 3; sound(sStep, p.pos, 0.6f, 1.6f); } }
        else if (b->team == Hostile) { prompt = "F  search " + lowerCase(b->name); if (use) { b->looted = true; g.cats += b->cats; std::string s = "+" + std::to_string(b->cats) + " cats"; if (b->grade > p.grade && b->grade < 5) { p.grade = b->grade; s += " and a better sword: " + std::string(gradeName(p.grade)); } note(s, {1, 0.8f, 0.35f, 1}); sound(sWave, p.pos, 0.3f, 2); } }
        else prompt = "Hold H  help " + b->name;
    }
    std::vector<std::pair<std::string, std::function<void()>>> menuItems() {
        std::vector<std::pair<std::string, std::function<void()>>> v; auto pay = [this](int n) { if (g.cats < n) { note("Not enough cats", {1, 0.5f, 0.4f, 1}); return false; } g.cats -= n; sound(sWave, g.player().pos, 0.35f, 1.8f); return true; }; Fighter& p = g.player();
        if (menu == 1) for (Fighter* k : g.squad()) { int c = std::max(1, g.healCost(*k)); bool well = c <= 1 && k->bleed <= 0; v.push_back({k->name + (well ? "  is well" : "  treat every wound   " + std::to_string(c) + " cats"), [this, id = k->id, c, well, pay] { if (!well && pay(c)) if (Fighter* q = g.find(id)) { g.healAll(*q); if (!q->up()) { q->go(Act::Recover, 0.8f); q->fall = 0.99f; } note(does(q->name, "is", "are") + " patched up", {0.6f, 1, 0.6f, 1}); } }}); }
        if (menu == 2) {
            int c = 90 * (p.grade + 1) * (p.grade + 1); if (p.grade < 5) v.push_back({"Rebuild your sword: " + std::string(gradeName(p.grade)) + " to " + gradeName(p.grade + 1) + "   " + std::to_string(c) + " cats", [this, c, pay] { if (g.player().grade < 5 && pay(c)) g.player().grade++; }}); else v.push_back({"Your sword can't be improved", [] {}});
            for (Fighter* k : g.squad()) for (int i = ArmL; i < Parts; i++) if (k->lost[i] && !k->metal[i]) v.push_back({"Metal " + lowerCase(partName(i)) + " for " + k->name + "   130 cats", [this, id = k->id, i, pay] { if (Fighter* q = g.find(id); q && !q->metal[i] && pay(130)) { q->metal[i] = true; q->hp[i] = 100; note(does(q->name, "has", "have") + " a metal " + lowerCase(partName(i)), {1, 0.7f, 0.4f, 1}); } }});
        }
        if (menu == 3) { for (size_t i = 0; i < bar.size(); i++) v.push_back({"Hire " + bar[i].name + ", skill " + std::to_string(int(bar[i].level)) + "   " + std::to_string(bar[i].cost) + " cats", [this, i, pay] { if (g.squad().size() >= 6) { note("Six is the most you can lead"); return; } if (i < bar.size() && pay(bar[i].cost)) { Fighter& k = g.person(Squad, g.player().pos + vec3(1.2f, 0, 0), bar[i].level); k.name = bar[i].name; note(k.name + " joins you. Press its number to take control", {0.6f, 1, 0.6f, 1}); bar.erase(bar.begin() + long(i)); } }}); v.push_back({"Buy everyone a drink and hear who else is around   10 cats", [this, pay] { if (pay(10)) newFaces(); }}); }
        return v;
    }
    Controls read(Input& in, float dt) {
        Controls c; Fighter& p = g.player(); if (menu) return c; camYaw = wrapAngle(camYaw + in.dx * 0.0030f); camPitch = clamp(camPitch - in.dy * 0.0024f, -1.1f, 0.6f); (void)dt;
        vec3 f(std::sin(camYaw), 0, -std::cos(camYaw)), r(std::cos(camYaw), 0, std::sin(camYaw)); float x = float(in.key(GLFW_KEY_D)) - float(in.key(GLFW_KEY_A)), y = float(in.key(GLFW_KEY_W)) - float(in.key(GLFW_KEY_S)); c.move = f * y + r * x; if (dot(c.move, c.move) > 1) c.move = normalize(c.move);
        c.face = camYaw; c.turn = true; vec3 look = en->camera.forward(); c.aim = normalize(camPos + look * 18 - p.chest()); // like the classics: you always face where you look
        if (in.click[0]) g.mash(); c.attack = in.mouse[0]; if (c.attack && p.act != Act::Windup) c.swing = x > 0 ? 1 : x < 0 ? 0 : y > 0 ? (g.player().attackId % 2 ? 2 : 4) : y < 0 ? 3 : -1; // the way you move picks the swing
        c.thrown = in.click[1]; c.jump = in.pressed(GLFW_KEY_SPACE); c.jumpHeld = in.key(GLFW_KEY_SPACE); c.roll = in.pressed(GLFW_KEY_LEFT_CONTROL) || in.pressed(GLFW_KEY_LEFT_SHIFT); c.push = in.pressed(GLFW_KEY_E); c.pull = in.pressed(GLFW_KEY_Q); c.haste = in.pressed(GLFW_KEY_R); c.bolt = in.key(GLFW_KEY_C); c.heal = in.pressed(GLFW_KEY_V); c.aid = in.key(GLFW_KEY_H);
        if (bot) { c = g.think(p); camYaw = wrapAngle(camYaw + wrapAngle((c.turn ? c.face : camYaw) - camYaw) * 0.08f); }
        return c;
    }
    void camera(float dt) {
        Camera& c = en->camera; vec3 pos, look; float k = 14; Fighter& p = g.player();
        if (mode == Mode::Title) { vec3 m = (g.f[0].pos + g.f[1].pos) * 0.5f; float a = clock * 0.10f + 2.6f, d = 4.6f + 0.8f * std::sin(clock * 0.21f); pos = m + vec3(std::sin(a) * d, 1.5f + 0.4f * std::sin(clock * 0.17f), std::cos(a) * d); look = m + vec3(0, 1.15f, 0); k = 4; }
        else {
            vec3 f(std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), -std::cos(camYaw) * std::cos(camPitch)), r(std::cos(camYaw), 0, std::sin(camYaw)), o = p.pos + vec3(0, p.up() ? 1.75f : 0.9f, 0) + r * 0.45f; float d = p.up() ? 3.1f : 4.2f; if (menu) d = 2.2f;
            for (auto& b : g.blocks) { vec3 q = flat(o - b.at); float back = 0; for (; back < d; back += 0.25f) { vec3 t = o - f * back; if (length(flat(t - b.at)) < b.r + 0.15f && t.y < b.at.y + b.h && length(q) > b.r) break; } d = std::min(d, std::max(0.6f, back - 0.2f)); } pos = o - f * d; look = pos + f * 10; if (mode == Mode::Over) { pos = p.pos + vec3(std::sin(clock * 0.2f) * 4, 2.6f, std::cos(clock * 0.2f) * 4); look = p.pos + vec3(0, 0.5f, 0); k = 2; }
        }
        pos.y = std::max(pos.y, ground(pos.x, pos.z) + 0.35f); float s = 1 - std::exp(-dt * k); camPos = mix(camPos, pos, s); if (mode == Mode::Play) camLook = camPos + (look - pos); else camLook = mix(camLook, look, s); shake = std::max(0.f, shake - dt * 2.4f); float q = shake * shake * 0.10f; fov += ((p.haste > 0 && mode == Mode::Play ? 72.f : 62.f) - fov) * std::min(1.f, dt * 5);
        c.pos = camPos + vec3(noise({clock * 31, 0, 0}), noise({0, clock * 31, 5}), noise({9, 0, clock * 31})) * q; c.lookAtPoint(camLook + (c.pos - camPos)); c.fov = fov; c.zNear = 0.1f; c.zFar = 1500;
    }

    void hud() {
        Renderer& r = en->renderer; float k = en->contentScale * std::max(0.8f, std::min(float(r.height()) / en->contentScale / 900, 1.6f)); r.uiScale = k; float W = float(r.width()) / k, H = float(r.height()) / k; Fighter& p = g.player();
        auto text = [&](float x, float y, const std::string& s, vec4 c, float size = 1) { r.text(x + 1.3f * size, y + 1.3f * size, s, {0, 0, 0, 0.7f * c.w}, size); r.text(x, y, s, c, size); }; auto centre = [&](const std::string& s, float y, float size, vec4 c) { text((W - float(s.size()) * 9 * size) / 2, y, s, c, size); };
        auto bar = [&](float x, float y, float w, float h, float v, vec4 c) { r.rect(x - 2, y - 2, w + 4, h + 4, {0, 0, 0, 0.55f}, h * 0.5f + 2); if (v > 0.005f) r.rect(x, y, std::max(h, w * saturate(v)), h, c, h * 0.5f); };
        const vec4 sand(1, 0.86f, 0.62f, 1), dim(0.75f, 0.70f, 0.62f, 1); if (hurtGlow > 0) for (int i = 0; i < 2; i++) r.rect(-60, i ? H - 20 : -140, W + 120, 160, {0.7f, 0.05f, 0.02f, 0.3f * hurtGlow}, 80, 160);
        if (mode == Mode::Title) {
            centre("DUST & BLADES", H * 0.12f, 6, {1, 0.95f, 0.85f, 1}); centre("laser swords in a desert that doesn't care about you", H * 0.12f + 116, 1.5f, sand); if (std::fmod(clock, 1.4f) < 1.0f) centre(haveSave ? "Enter to carry on     N for a new game" : "Press Enter to begin", H * 0.60f, 2, {1, 0.85f, 0.5f, 1});
            r.rect(W / 2 - 440, H * 0.68f, 880, 176, {0, 0, 0, 0.55f}, 10); const char* l[] = {"WASD move   Mouse look   Left mouse swing (hold to chain, your movement picks the swing)", "Right mouse throw sword   Space jump (hold to leap)   Shift or Ctrl roll   X stance", "E push   Q pull   R speed   C lightning   V heal   H bandage", "F talk or search   1-6 change person   G squad wait or follow   K skills   Esc pause", "Your sword blocks by itself when you face an attacker and aren't swinging"}; for (int i = 0; i < 5; i++) centre(l[i], H * 0.68f + 14 + float(i) * 30, 1, i == 4 ? sand : vec4(0.9f, 0.88f, 0.84f, 1)); centre("Tab next demo   M sound", H * 0.68f + 184, 1, dim); return;
        }
        // ----- the body, coloured by how hurt each part is
        auto shade = [&](Fighter& q, int i) { if (q.lost[i] && !q.metal[i]) return vec4(0.12f, 0.12f, 0.12f, 0.8f); float v = q.hp[i] / 100; vec4 c = v <= 0 ? vec4(0.75f, 0.05f, 0.05f, 1) : vec4(mix(vec3(1, 0.35f, 0.1f), q.metal[i] ? vec3(0.75f, 0.55f, 0.4f) : vec3(0.45f, 0.85f, 0.5f), saturate(v)), 1); return c; };
        float bx = 30, by = H - 168; r.rect(bx - 14, by - 14, 330, 168, {0, 0, 0, 0.42f}, 10); r.rect(bx + 26, by, 20, 20, shade(p, Head), 8); r.rect(bx + 20, by + 23, 32, 32, shade(p, Chest), 5); r.rect(bx + 22, by + 58, 28, 20, shade(p, Belly), 5); r.rect(bx + 6, by + 24, 11, 48, shade(p, ArmL), 5); r.rect(bx + 55, by + 24, 11, 48, shade(p, ArmR), 5); r.rect(bx + 21, by + 81, 13, 52, shade(p, LegL), 5); r.rect(bx + 38, by + 81, 13, 52, shade(p, LegR), 5);
        float tx = bx + 86; text(tx, by - 4, p.name, {1, 1, 1, 1}); bar(tx, by + 24, 200, 11, p.blood / 100, {0.85f, 0.15f, 0.12f, 1}); bar(tx, by + 44, 200, 9, p.guard / 100, {0.95f, 0.85f, 0.5f, 1}); bar(tx, by + 62, 200, 9, p.mind / 100, {0.35f, 0.6f, 1, 1}); text(tx, by + 78, p.bleed > 0.05f ? "Bleeding! Hold H" : p.haste > 0 ? "Speed" : "Blood / Guard / Mind", p.bleed > 0.05f ? vec4(1, 0.4f, 0.3f, 1) : dim); text(tx, by + 100, std::string(stance(p.stance).name) + " stance", sand); text(tx, by + 120, std::string(gradeName(p.grade)) + " sword", dim);
        // ----- squad, cats, places
        int n = 0; for (auto& q : g.f) if (q.team == Squad) { n++; float y = 16 + float(n - 1) * 26; float worst = std::min({q.hp[Head], q.hp[Chest], q.hp[Belly]}) / 100; r.rect(12, y - 3, 232, 24, {0, 0, 0, q.id == g.me ? 0.7f : 0.5f}, 5); r.text(20, y, std::to_string(n) + " " + q.name, q.dead ? vec4(0.5f, 0.2f, 0.2f, 1) : q.id == g.me ? vec4(1, 1, 1, 1) : dim); if (!q.dead) bar(148, y + 6, 84, 6, std::min(worst, q.blood / 100), q.up() ? vec4(0.45f, 0.85f, 0.5f, 1) : vec4(1, 0.5f, 0.2f, 1)); }
        if (g.holdAll) text(20, 20 + float(n) * 26, "Squad waiting (G)", sand); std::string cs = std::to_string(g.cats) + " cats"; text(W - float(cs.size()) * 12.6f - 20, 14, cs, {1, 0.82f, 0.4f, 1}, 1.4f);
        for (auto& s : places()) { float d = length(flat(s.at - p.pos)), x, y; if (d < s.r + 4 || !en->project(s.at + vec3(0, 14, 0), x, y)) continue; x /= k; y = clamp(y / k, 46, H * 0.45f); std::string t = std::string(s.name) + " " + std::to_string(int(d)) + "m"; if (x > 40 && x < W - 40) text(x - float(t.size()) * 4.5f, y, t, s.kind == Spot::Town ? vec4(0.6f, 1, 0.7f, 0.75f) : vec4(1, 0.7f, 0.5f, 0.65f)); }
        for (auto& q : g.f) { float d = length(q.pos - p.pos); if (q.id == g.me || d > 24 || q.dead || (!q.up() && q.team == Hostile)) continue; float x, y; if (!en->project(q.pos + vec3(0, (q.up() ? 2.05f : 0.7f) * q.scale, 0), x, y)) continue; x /= k; y /= k; if (hostile(q.team, Squad)) { bar(x - 34, y, 68, 5, std::min({q.hp[Head], q.hp[Chest], q.hp[Belly], q.blood}) / 100, {q.color, 1}); if (d < 12 || q.champion) { std::string t = q.name + " " + std::to_string(int(q.level())); text(x - float(t.size()) * 4.5f, y - 20, t, {1, 0.8f, 0.7f, 0.9f}); } } else if (d < 12) text(x - float(q.name.size()) * 4.5f, y - 16, q.name, q.team == Squad ? vec4(0.7f, 0.9f, 1, 0.9f) : vec4(0.7f, 1, 0.75f, 0.9f)); }
        for (auto& d : g.drones) if (!d.dead && length(d.pos - p.pos) < 24) { float x, y; if (en->project(d.pos + vec3(0, 0.42f, 0), x, y)) bar(x / k - 22, y / k, 44, 5, d.hp / 40, {1, 0.45f, 0.15f, 1}); }
        for (size_t i = 0; i < notes.size(); i++) { vec4 c = notes[i].c; c.w = std::min(1.f, notes[i].left); text(W - float(notes[i].s.size()) * 9 - 20, 50 + float(i) * 22, notes[i].s, c); }
        if (mode == Mode::Play && !menu && p.up()) r.circle(W / 2, H / 2, 2.2f, {1, 1, 1, 0.6f}); if (!p.up() && mode == Mode::Play) { centre(p.dead ? does(p.name, "is", "are") + " dead" : "Knocked out", H * 0.40f, 3, {1, 0.5f, 0.35f, 1}); centre(g.squad().size() > 1 ? "Press a number to become someone else" : p.bleed > 0.1f ? "Bleeding..." : "Coming round...", H * 0.40f + 62, 1.3f, dim); }
        if (p.act == Act::Lock) { centre("CLICK FAST!", H * 0.62f, 2.4f, {1, 1, 1, 0.7f + 0.3f * std::sin(clock * 30)}); bar(W / 2 - 160, H * 0.62f + 56, 320, 14, g.lockMeter, mix4({1, 0.3f, 0.2f, 1}, {0.4f, 0.8f, 1, 1}, g.lockMeter)); }
        std::string prompt; nearby(prompt, false); if (!prompt.empty() && !menu && mode == Mode::Play) centre(prompt, H * 0.74f, 1.4f, {1, 0.92f, 0.7f, 1});
        if (message > 0) { float a = std::min(1.f, message * 2.5f); if (!big.empty()) centre(big, H * 0.24f, 3.6f, {1, 1, 1, a}); centre(small, H * 0.24f + 78, 1.4f, {1, 0.85f, 0.55f, a}); }
        if (skills) { float x = W - 330, y = H - 262; r.rect(x - 16, y - 14, 322, 246, {0, 0, 0, 0.6f}, 10); text(x, y, p.name == "You" ? "Your skills" : p.name + "'s skills", {1, 1, 1, 1}); static const char* how[] = {"land and clash hits", "block swings and bolts", "heavy swings, blade locks", "get hurt", "run, jump, roll", "use powers"}; for (int i = 0; i < Skills; i++) { float q = y + 28 + float(i) * 34; text(x, q, skillName(i), sand); text(x + 110, q, std::to_string(int(p.skill[i])), {1, 1, 1, 1}); bar(x + 150, q + 6, 130, 7, p.skill[i] / 100, {0.55f, 0.8f, 1, 1}); r.text(x, q + 15, how[i], {0.55f, 0.52f, 0.47f, 1}, 0.8f); } }
        if (menu) { auto it = menuItems(); static const char* t[] = {"", "The healer looks you over", "The smith wipes her hands", "The barkeep nods at a table in the corner"}; float h = 96 + float(it.size()) * 30, y = H * 0.42f - h / 2; r.rect(W / 2 - 330, y, 660, h, {0.05f, 0.035f, 0.025f, 0.88f}, 12); text(W / 2 - 304, y + 18, t[menu], sand, 1.3f); for (size_t i = 0; i < it.size(); i++) text(W / 2 - 304, y + 56 + float(i) * 30, std::to_string(i + 1) + "  " + it[i].first, {0.95f, 0.93f, 0.88f, 1}); text(W / 2 - 304, y + h - 28, "Number to choose     F or Esc to leave", dim); }
        if (mode == Mode::Pause) { r.rect(0, 0, W, H, {0, 0, 0, 0.55f}); centre("PAUSED", H * 0.36f, 4, {1, 1, 1, 1}); centre("Esc or click to carry on     Backspace to save and go to the title", H * 0.36f + 96, 1.4f, dim); }
        if (mode == Mode::Over) { r.rect(0, 0, W, H, {0, 0, 0, 0.45f}); centre("THE DESERT KEEPS YOU", H * 0.30f, 4, {1, 0.4f, 0.28f, 1}); centre("You beat " + std::to_string(g.kills) + " people. Nobody wrote it down", H * 0.30f + 90, 1.6f, {1, 1, 1, 1}); centre("Enter to begin again     Esc for the title", H * 0.30f + 136, 1.4f, sand); }
    }
    static vec4 mix4(vec4 a, vec4 b, float t) { t = saturate(t); return {mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.z, b.z, t), 1}; }
    void title() { g.start(3); g.f.clear(); g.drones.clear(); Fighter a = g.person(Squad, {29, 0, 27}, 60); g.f.clear(); (void)a; Fighter& p = g.person(Squad, {29, 0, 27}, 60); p.color = {0.15f, 0.5f, 1}; p.armour = {0.7f, 0.72f, 0.78f}; g.me = p.id; g.foe(2, {29, 0, 24}, 60); rigs.clear(); mode = Mode::Title; en->captureMouse = false; haveSave = bool(std::ifstream(savePath())); camPos = {33, ground(33, 31) + 2, 31}; camLook = g.f[0].pos + vec3(0, 1, 0); }

public:
    bool ownsInput() override { return true; }
    bool usesEscape() override { return mode != Mode::Title; }
    bool showPanel() override { return false; }
    void init(Engine& e) override {
        en = &e; Environment& v = e.env; v.sunElevation = 7.5f; v.sunAzimuth = 38; v.sunIntensity = 1.25f; v.clouds = 0.34f; v.cloudSeed = 6; v.fogDensity = 0.0021f; v.fogFalloff = 0.035f; v.fogForward = 0.74f; v.fogDistance = 260; v.fogTint = {1.05f, 0.92f, 0.78f}; v.shadowDistance = 130; v.exposure = 0.82f; v.bloom = 0.065f; v.vignette = 0.45f; v.saturation = 1.1f;
        makeMeshes(e); makeLand(e); makePlaces(e); if (e.shotTime < 0) makeSounds(); title(); clock = std::max(0.f, e.shotTime);
        if (e.shotTime >= 0) for (int i = 0; i < int(e.shotTime * 60); i++) { for (auto& k : g.f) g.healAll(k); g.update(1 / 60.f, g.think(g.f[0])); }
        if (e.shotTime < 0) for (int i = 0; i < 2; i++) hum[i] = Audio::get().play(sHum, 0, 1, 0, true);
    }
    ~Wastes() override { if (en) { save(); en->renderer.uiScale = 1; } Audio::get().stopAll(); }
    void update(Engine& e, float dt) override {
        Input& in = e.input; clock += dt; if (in.pressed(GLFW_KEY_M)) Audio::get().volume(Audio::get().volume() > 0 ? 0 : 0.7f);
        if (e.shotTime >= 0 && mode == Mode::Title) { const char* keys = "TBGRO"; for (int i = 0; i < 5; i++) if (in.hit[int(keys[i])]) { // stills of each place
            begin(true); bot = i > 0; message = 0; vec3 at = places()[size_t(i)].at; Fighter& p = g.player(); for (float& s : p.skill) s = 48; if (i) for (int n = 0; n < 2; n++) g.person(Squad, at, 40); int n = 0; for (auto& k : g.f) if (k.team == Squad) { k.pos = at + vec3(float(n++) * 2, 0, places()[size_t(i)].r + 3); k.pos.y = ground(k.pos.x, k.pos.z); k.post = k.pos; } camYaw = 0; for (int t = 0; t < int(e.shotTime * 60); t++) { g.update(1 / 60.f, read(in, 1 / 60.f)); if (t % 2 == 0) camera(1 / 30.f); } } }
        bool go = in.pressed(GLFW_KEY_ENTER);
        if (mode == Mode::Title) { if (go) begin(false); else if (in.pressed(GLFW_KEY_N)) begin(true); }
        else if (mode == Mode::Over) { if (go) begin(true); else if (in.pressed(GLFW_KEY_ESCAPE)) title(); }
        else if (mode == Mode::Pause) { if (in.pressed(GLFW_KEY_ESCAPE) || in.click[0]) { mode = Mode::Play; e.captureMouse = true; in.click[0] = in.mouse[0] = false; } else if (in.pressed(GLFW_KEY_BACKSPACE)) { save(); title(); } }
        else if (menu) { auto it = menuItems(); for (size_t i = 0; i < it.size() && i < 9; i++) if (in.pressed(GLFW_KEY_1 + int(i))) { it[i].second(); break; } if (in.pressed(GLFW_KEY_ESCAPE) || in.pressed(GLFW_KEY_F)) menu = 0; }
        else {
            if (in.pressed(GLFW_KEY_ESCAPE)) { mode = Mode::Pause; e.captureMouse = false; }
            std::string s; if (in.pressed(GLFW_KEY_F)) nearby(s, true); if (in.pressed(GLFW_KEY_K)) skills = !skills; Fighter& p = g.player(); int d = in.pressed(GLFW_KEY_X) || in.wheel < 0 ? 1 : in.wheel > 0 ? 2 : 0; if (d) { p.stance = (p.stance + d) % 3; sound(sIgnite, p.pos, 0.2f, 1.6f); }
            if (in.pressed(GLFW_KEY_G)) { g.holdAll = !g.holdAll; for (auto& k : g.f) if (k.team == Squad) k.post = k.pos; } int n = 0; for (size_t i = 0; i < g.f.size(); i++) if (g.f[i].team == Squad) if (++n <= 6 && in.pressed(GLFW_KEY_0 + n)) { switchTo(g.f[i].id); break; }
            if ((saveWait -= dt) <= 0) { saveWait = 30; save(); }
        }
        float rate = mode == Mode::Pause || (menu && mode == Mode::Play) ? 0 : freeze > 0 ? 0.08f : 1; freeze -= dt; float gdt = dt * rate; Controls c; if (mode == Mode::Play) c = read(in, dt); if (mode == Mode::Title) { for (auto& k : g.f) { g.healAll(k); k.guard = std::max(k.guard, 30.f); } c = g.think(g.f[0]); }
        pend_.attack |= c.attack; pend_.thrown |= c.thrown; pend_.jump |= c.jump; pend_.roll |= c.roll; pend_.push |= c.push; pend_.pull |= c.pull; pend_.haste |= c.haste; pend_.heal |= c.heal; // presses during a freeze still count
        if (gdt > 0) { bool run = rate > 0.5f; if (run) { c.attack = pend_.attack; c.thrown = pend_.thrown; c.jump = pend_.jump; c.roll = pend_.roll; c.push = pend_.push; c.pull = pend_.pull; c.haste = pend_.haste; c.heal = pend_.heal; pend_ = {}; } else c.attack = c.thrown = c.jump = c.roll = c.push = c.pull = c.haste = c.heal = false; g.update(gdt, c); auto ev = g.events; for (auto& q : ev) react(q); }
        message -= dt; hurtGlow = std::max(0.f, hurtGlow - dt * 1.8f); for (auto& n : notes) n.left -= dt; notes.erase(std::remove_if(notes.begin(), notes.end(), [](auto& n) { return n.left <= 0; }), notes.end());
        camera(dt); Renderer& r = e.renderer; for (auto& b : batch) b.second.second.clear(); for (auto& l : land) r.draw(l); for (auto& p : props) r.draw(p.first, p.second.data(), p.second.size()); for (auto& l : lamps) if (length(l.pos - camPos) < 120) r.light(l);
        for (auto& f : g.f) drawFighter(f, dt, gdt); drawEffects(gdt); for (auto& b : batch) r.draw(b.second.first, b.second.second.data(), b.second.second.size());
        for (int i = 0; i < 2; i++) { // the hum follows your blade and the nearest enemy's
            Fighter* f = i == 0 ? &g.player() : nullptr; if (i) { float bd = 20; for (auto& k : g.f) if (k.team == Hostile && k.up() && !k.gun && length(k.pos - camPos) < bd) bd = length(k.pos - camPos), f = &k; }
            float vol = 0, pitch = 1; if (f && f->up() && f->armed && !f->gun && mode != Mode::Pause) { float s = saturate(rigs[f->id].speed / 14); vol = (0.09f + 0.28f * s) / (1 + 0.12f * length(f->pos - camPos)); pitch = (i ? 0.86f : 1) * (1 + 0.45f * s); } Audio::get().set(hum[i], vol, pitch, i ? 0.25f : -0.1f); }
        if (e.showHud) hud();
    }

private:
    Controls pend_;
};
FACET_DEMO(Wastes, "wastes", "Dust and Blades", 1)
