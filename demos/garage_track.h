// Garage - the place you drive: an 8 km road loop with a long flat motorway, a village and a hill, plus a test pad with rough lanes.
// One function gives the height of the ground. The pictures and the physics both use it, so what you see is what you feel.
#pragma once
#include "garage_sim.h"

namespace garage {
using facet::vec3; using facet::noise; using facet::fbm;
constexpr float World = 4608, RoadHalf = 5.2f, PadX = 130, PadZ = 40, PadR = 92, Cell = 2;
struct House { vec3 pos; float yaw, w, d, h; int kind; };
class Track {
public:
    struct Node { vec3 p, side; float s; }; std::vector<Node> road; std::vector<Bend> bends; std::vector<House> houses; float length = 0, villageA = 0, villageB = 0, fastA = 0, fastB = 0;
    static const Track& get() { static Track t; return t; }
    float natural(float x, float z) const { float h = 34 * fbm({x * 0.0021f, 4, z * 0.0021f}, 4) + 3 * noise({x * 0.013f, 7, z * 0.013f}); float dx = std::max(0.f, std::fabs(x) - 620), dz = std::max({0.f, z - 2180, -z - 850}), r = std::sqrt(dx * dx + dz * dz); return h + 120 * smoothstep(60, 560, r) * (0.55f + 0.6f * std::fabs(noise({x * 0.003f, 12, z * 0.003f}))); }
    // where on the road is this? across: metres from the middle line, to the right of the way round
    bool find(float x, float z, float& s, float& across, float& height) const {
        int i = int((x + World / 2) / Cell), j = int((z + World / 2) / Cell); if (i < 0 || j < 0 || i >= N || j >= N) return false; int k = near_[size_t(j) * N + size_t(i)]; if (k < 0) return false; int n = int(road.size()); float best = 1e9f; bool ok = false;
        for (int q = k - 2; q <= k + 1; q++) { const Node &a = road[size_t((q + n) % n)], &b = road[size_t((q + 1 + n) % n)]; float dx = b.p.x - a.p.x, dz = b.p.z - a.p.z, L2 = dx * dx + dz * dz, t = ((x - a.p.x) * dx + (z - a.p.z) * dz) / L2, c = saturate(t), ex = x - a.p.x - dx * c, ez = z - a.p.z - dz * c, d = ex * ex + ez * ez; if (d < best) { best = d; ok = true; s = a.s + std::sqrt(L2) * c; vec3 side = facet::mix(a.side, b.side, c); across = ex * side.x + ez * side.z; if (std::fabs(across) * 1.02f < std::sqrt(d) - 0.05f) across = across < 0 ? -std::sqrt(d) : std::sqrt(d);
                const Node &p0 = road[size_t((q - 1 + n) % n)], &p3 = road[size_t((q + 2 + n) % n)]; float y0 = p0.p.y, y1 = a.p.y, y2 = b.p.y, y3 = p3.p.y; height = 0.5f * (2 * y1 + (y2 - y0) * c + (2 * y0 - 5 * y1 + 4 * y2 - y3) * c * c + (3 * y1 - y0 - 3 * y2 + y3) * c * c * c); } }
        return ok; }
    // extra height of the surface itself: bumps, cobbles, potholes
    float rough(float x, float z, float s, float across, bool onRoad) const {
        float h = 0; if (onRoad && s > villageA && s < villageB) { for (int i = 0; i < 4; i++) { float d = std::fabs(s - (villageA + 60 + 70 * float(i))); if (d < 1.9f) h += 0.075f * 0.5f * (1 + std::cos(PI * d / 1.9f)) * smoothstep(RoadHalf, RoadHalf - 0.8f, std::fabs(across)); } h -= pothole(s, across); }
        float px = x - PadX, pz = z - PadZ; if (px * px + pz * pz < PadR * PadR) { if (pz > 50 && pz < 60 && std::fabs(px) < 58) h += lane(px + 58, pz - 55); if (pz > 63 && pz < 69 && std::fabs(px) < 50) { float e = smoothstep(0, 1.5f, 50 - std::fabs(px)) * smoothstep(0, 0.4f, 3 - std::fabs(pz - 66)); h += e * 0.022f * std::fabs(std::sin(px * PI / 0.18f) * std::sin((pz + (int(std::floor(px / 0.18f)) & 1) * 0.09f) * PI / 0.18f)); } }
        return h; }
    static float lane(float x, float z) { // speed humps, then sharp ones, then potholes
        float h = 0, e = smoothstep(5, 4.3f, std::fabs(z)); for (int i = 0; i < 3; i++) { float d = std::fabs(x - (12 + 14 * float(i))); if (d < 1.85f) h += 0.10f * 0.5f * (1 + std::cos(PI * d / 1.85f)); d = std::fabs(x - (54 + 6 * float(i))); if (d < 0.25f) h += 0.05f * std::sqrt(std::max(0.f, 1 - sq(d / 0.25f))); } for (int i = 0; i < 9; i++) { float cx = 76 + 4.2f * float(i), cz = i % 2 ? 0.8f : -0.8f, d = facet::length(x - cx, z - cz); if (d < 0.45f) h -= 0.065f * smoothstep(0.45f, 0.30f, d); } return h * e; }
    float pothole(float s, float across) const { float h = 0; for (int i = 0; i < 14; i++) { float a = villageA + 25 + 21.7f * float(i), c = (i % 3 - 1) * 1.1f + (i & 1 ? 2.4f : -2.4f), d = facet::length(s - a, across - c), r = 0.30f + 0.12f * float(i % 4); if (d < r) h += 0.05f * smoothstep(r, r * 0.6f, d); } return h; }
    struct Spot { float height = 0, s = 0, across = 99; int kind = 0; }; // kind 0 grass, 1 tarmac
    Spot at(float x, float z) const {
        Spot r; float h = 0, s = 0, a = 0; bool f = find(x, z, s, a, h); if (f && std::fabs(a) < RoadHalf) { r.s = s; r.across = a; r.height = h + rough(x, z, s, a, true); r.kind = 1; return r; } if (!f && facet::length(x - PadX, z - PadZ) < PadR - 1) { r.height = padY_ + rough(x, z, 0, 99, false); r.kind = 1; return r; } const float n = natural(x, z); float pd = facet::length(x - PadX, z - PadZ), spur = std::max(std::fabs(z - PadZ) - 5.f, std::max(PadX - x, x - 412.f)); bool flat = pd < PadR || spur < 0; r.height = n;
        float toPad = std::min(std::max(0.f, pd - PadR), std::max(0.f, spur)); if (toPad < 45) r.height = mix(padY_, n, smoothstep(2, 45, toPad)); if (f) { float d = std::fabs(a); r.s = s; r.across = a; float w = smoothstep(RoadHalf + 1.2f, 42, d); r.height = mix(h, r.height, w); }
        if (flat) { r.height = mix(padY_, r.height, f ? smoothstep(RoadHalf + 14, RoadHalf + 0.5f, std::fabs(a)) : 0) + rough(x, z, 0, 99, false); r.kind = 1; } return r; }
    float height(float x, float z) const { return at(x, z).height; }
    vec3 normal(float x, float z, float e = 0.15f) const { return facet::normalize(vec3(height(x - e, z) - height(x + e, z), 2 * e, height(x, z - e) - height(x, z + e))); }
    vec3 point(float s, float across, vec3* dir = nullptr) const { s = std::fmod(std::fmod(s, length) + length, length); size_t i = 0, j = road.size(); while (j - i > 1) { size_t m = (i + j) / 2; (road[m].s <= s ? i : j) = m; } const Node &a = road[i], &b = road[(i + 1) % road.size()]; float L = facet::length(b.p.x - a.p.x, b.p.z - a.p.z), t = (s - a.s) / L; vec3 side = facet::normalize(facet::mix(a.side, b.side, t)), p = facet::mix(a.p, b.p, t) + side * across; p.y = height(p.x, p.z); if (dir) *dir = facet::normalize(vec3(b.p.x - a.p.x, 0, b.p.z - a.p.z)); return p; }
    float padY() const { return padY_; }

private:
    static constexpr int N = int(World / Cell); std::vector<int> near_; float padY_ = 0;
    Track() {
        const float c[][2] = {{410, -640}, {410, -430}, {410, -220}, {410, 0}, {410, 220}, {410, 430}, {410, 640}, {410, 850}, {410, 1060}, {410, 1270}, {410, 1480}, {410, 1690}, {410, 1880}, {385, 2030}, {290, 2130}, {150, 2130}, {50, 2040}, {30, 1900}, {80, 1770}, {60, 1620}, {-60, 1520}, {-190, 1440}, {-210, 1290}, {-110, 1170}, {10, 1080}, {40, 940}, {-20, 810}, {-70, 690}, {-80, 580}, {-150, 480}, {-290, 455}, {-420, 505}, {-545, 440}, {-560, 300}, {-455, 200}, {-400, 80}, {-450, -60}, {-545, -180}, {-520, -330}, {-390, -400}, {-220, -400}, {-50, -400}, {60, -415}, {105, -470}, {70, -530}, {-10, -560}, {-30, -625}, {30, -670}, {130, -660}, {210, -700}, {300, -760}, {385, -735}}; int n = int(std::size(c)); std::vector<vec3> pts;
        for (int i = 0; i < n; i++) { auto P = [&](int k) { k = (k + n) % n; return vec3(c[k][0], 0, c[k][1]); }; vec3 a = P(i - 1), b = P(i), d = P(i + 1), e = P(i + 2); for (int k = 0; k < 64; k++) { float t = float(k) / 64; pts.push_back(0.5f * (2 * b + (d - a) * t + (2 * a - 5 * b + 4 * d - e) * (t * t) + (3 * b - a - 3 * d + e) * (t * t * t))); } }
        for (int pass = 0; pass < 9; pass++) { auto q = pts; size_t m = pts.size(); for (size_t i = 0; i < m; i++) q[i] = (pts[(i + m - 6) % m] + pts[i] * 2 + pts[(i + 6) % m]) * 0.25f; pts = q; }
        float L = 0; size_t m = pts.size(); std::vector<float> at(m + 1); for (size_t i = 0; i < m; i++) { at[i] = L; L += facet::length(pts[(i + 1) % m] - pts[i]); } at[m] = L; length = L; int count = int(L / 2); for (int i = 0; i < count; i++) { float s = L * float(i) / float(count); size_t k = size_t(std::upper_bound(at.begin(), at.end(), s) - at.begin()) - 1; float t = (s - at[k]) / std::max(1e-5f, at[k + 1] - at[k]); Node o; o.p = facet::mix(pts[k], pts[(k + 1) % m], t); o.s = s; road.push_back(o); }
        for (auto& r : road) r.p.y = natural(r.p.x, r.p.z); size_t q = road.size(); for (int pass = 0; pass < 60; pass++) { std::vector<float> y(q); for (size_t i = 0; i < q; i++) y[i] = (road[(i + q - 5) % q].p.y + road[i].p.y + road[(i + 5) % q].p.y) / 3; for (size_t i = 0; i < q; i++) road[i].p.y = y[i]; } { float flat = natural(410, PadZ); for (auto& r : road) if (r.p.x > 330) r.p.y = mix(r.p.y, flat, smoothstep(2010, 1780, r.p.z) * smoothstep(-790, -600, r.p.z) * smoothstep(340, 400, r.p.x)); } // the motorway is level
        for (size_t i = 0; i < q; i++) { vec3 d = road[(i + 1) % q].p - road[(i + q - 1) % q].p; d.y = 0; d = facet::normalize(d); road[i].side = vec3(-d.z, 0, d.x); } // to the right when going forward
        for (size_t i = 0; i < q; i++) { vec3 a = road[(i + q - 4) % q].p, b = road[i].p, d = road[(i + 4) % q].p; a.y = b.y = d.y = 0; vec3 u = b - a, v = d - b; float cr = u.x * v.z - u.z * v.x, la = facet::length(u), lb = facet::length(v); bends.push_back({L / float(q), std::asin(clamp(cr / (la * lb), -1, 1)) / ((la + lb) / 2)}); }
        near_.assign(size_t(N) * N, -1); std::vector<float> best(size_t(N) * N, 1e9f); int R = int(46 / Cell); for (size_t k = 0; k < q; k++) { int ci = int((road[k].p.x + World / 2) / Cell), cj = int((road[k].p.z + World / 2) / Cell); for (int j = std::max(0, cj - R); j <= std::min(N - 1, cj + R); j++) for (int i = std::max(0, ci - R); i <= std::min(N - 1, ci + R); i++) { float dx = (float(i) + 0.5f) * Cell - World / 2 - road[k].p.x, dz = (float(j) + 0.5f) * Cell - World / 2 - road[k].p.z, d = dx * dx + dz * dz; if (d < 46 * 46 && d < best[size_t(j) * N + size_t(i)]) { best[size_t(j) * N + size_t(i)] = d; near_[size_t(j) * N + size_t(i)] = int(k); } } }
        auto nearest = [&](float x, float z) { const Node* k = &road[0]; for (auto& r : road) if (facet::length(r.p.x - x, r.p.z - z) < facet::length(k->p.x - x, k->p.z - z)) k = &r; return *k; }; padY_ = nearest(410, PadZ).p.y; villageA = nearest(-390, -400).s; villageB = nearest(-50, -400).s; fastA = nearest(410, -600).s; fastB = nearest(410, 1860).s;
        facet::Rng g(9); for (int i = 0; i < 26; i++) { float s = villageA + 14 + float(i / 2) * 24 + g.range(-2, 2), a = (i & 1 ? 1.f : -1.f) * g.range(15, 19); vec3 d, p = point(s, a, &d); houses.push_back({p, std::atan2(d.x, d.z), g.range(8, 13), g.range(7, 9), g.range(4.6f, 5.8f), int(g.next() % 4)}); }
    }
};
} // namespace garage
