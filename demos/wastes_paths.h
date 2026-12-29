// Dust and Blades - finding a way around cliffs and buildings.
#pragma once
#include "jobs.h"
#include <queue>
namespace wastes {
class Paths {
public:
    static constexpr int N = 1240; static constexpr float C = 1.5f; // a square of N x N cells, C metres each
    void block(const std::vector<Block>& blocks) {
        heights(); solid_.assign(size_t(N) * N, 0);
        for (auto& b : blocks) { if (b.gate) continue; float r = b.r + 0.35f; int n = int(r / C) + 1, x = cx(b.at.x), z = cx(b.at.z); for (int j = -n; j <= n; j++) for (int i = -n; i <= n; i++) if (in(x + i, z + j) && length(pos(x + i) - b.at.x, pos(z + j) - b.at.z) < r) solid_[id(x + i, z + j)] = 1; }
        made_ = blocks.size() + 1;
    }
    bool stale(size_t blocks) const { return made_ != blocks + 1; }
    bool straight(vec3 a, vec3 b) const { // can you simply walk there?
        vec3 d = flat(b - a); float l = length(d); int n = std::max(1, int(l / 0.75f)), last = cell(a); if (last < 0 || cell(b) < 0) return true;
        for (int i = 1; i <= n; i++) { int c = cell(a + d * (float(i) / float(n))); if (c == last) continue; if (c < 0 || !step(last, c)) return false; last = c; } return true;
    }
    bool reach(vec3 a, vec3 b) { auto p = find(a, b); return !p.empty() && length(flat(p.back() - b)) < 6; }
    std::vector<vec3> find(vec3 a, vec3 b) { // A*: the shortest walk, or as near as it is possible to get
        std::vector<vec3> out; int s = cell(a), e = cell(b); if (s < 0 || e < 0) return out;
        if (cost_.empty()) { cost_.resize(size_t(N) * N); from_.resize(size_t(N) * N); seen_.assign(size_t(N) * N, 0); } turn_++; auto cost = [&](int c) { return seen_[size_t(c)] == turn_ ? cost_[size_t(c)] : 1e9f; }; auto put = [&](int c, float g, int f) { seen_[size_t(c)] = turn_; cost_[size_t(c)] = g; from_[size_t(c)] = f; };
        using Q = std::pair<float, int>; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open; auto left = [&](int c) { return length(float(c % N - e % N), float(c / N - e / N)); }; put(s, 0, -1); open.push({left(s), s}); int best = s; float bestLeft = left(s);
        for (int tries = 0; !open.empty() && tries < 160000; tries++) {
            auto [f, c] = open.top(); open.pop(); if (c == e) { best = c; break; } float g = cost(c), h = left(c); if (f > g + h * 1.2f + 0.01f) continue; if (h < bestLeft) bestLeft = h, best = c; int x = c % N, z = c / N;
            for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { if ((!i && !j) || !in(x + i, z + j)) continue; int n = int(id(x + i, z + j)); if (!step(c, n) && n != e) continue; if (i && j && (solid_[id(x + i, z)] || solid_[id(x, z + j)])) continue; float k = g + (i && j ? 1.414f : 1.f); if (k < cost(n)) { put(n, k, c); open.push({k + left(n) * 1.2f, n}); } }
        }
        std::vector<vec3> all; for (int c = best; c >= 0; c = from_[size_t(c)]) all.push_back({pos(c % N), 0, pos(c / N)}); std::reverse(all.begin(), all.end());
        vec3 at = a; for (size_t i = 0; i < all.size();) { size_t k = i; for (size_t j = std::min(all.size() - 1, i + 40); j > i; j--) if (straight(at, all[j])) { k = j; break; } out.push_back(all[k]); at = all[k]; i = k + 1; } // straighten the zigzags
        return out;
    }
private:
    static int cx(float v) { return int(std::floor(v / C)) + N / 2; }
    static float pos(int i) { return (float(i - N / 2) + 0.5f) * C; }
    static bool in(int x, int z) { return x >= 0 && z >= 0 && x < N && z < N; }
    static size_t id(int x, int z) { return size_t(z) * N + size_t(x); }
    static int cell(vec3 p) { int x = cx(p.x), z = cx(p.z); return in(x, z) ? int(id(x, z)) : -1; }
    static const std::vector<float>& heights() { static const std::vector<float> h = [] { places(); std::vector<float> v(size_t(N) * N); facet::Jobs::get().parallelFor(N, 8, [&](int z) { for (int x = 0; x < N; x++) v[id(x, z)] = ground(pos(x), pos(z)); }); return v; }(); return h; }
    bool step(int a, int b) const { const auto& h = heights(); float d = (a % N != b % N && a / N != b / N ? 1.414f : 1.f) * C; return !solid_[size_t(b)] && std::fabs(h[size_t(b)] - h[size_t(a)]) < d * 1.0f; }
    std::vector<uint8_t> solid_; std::vector<float> cost_; std::vector<int> from_; std::vector<uint32_t> seen_; uint32_t turn_ = 0; size_t made_ = 0;
};
// Which blocks are near a point? Kept in 8 metre squares, because there are thousands.
class Nearby {
public:
    void build(const std::vector<Block>& b) { start_.assign(size_t(N) * N + 1, 0); auto each = [&](const Block& k, auto f) { float r = k.r + 1; for (int z = cx(k.at.z - r); z <= cx(k.at.z + r); z++) for (int x = cx(k.at.x - r); x <= cx(k.at.x + r); x++) if (x >= 0 && z >= 0 && x < N && z < N) f(size_t(z) * N + size_t(x)); }; for (auto& k : b) each(k, [&](size_t c) { start_[c + 1]++; }); for (size_t i = 1; i < start_.size(); i++) start_[i] += start_[i - 1]; std::vector<int> at(start_.begin(), start_.end() - 1); item_.resize(size_t(start_.back())); for (size_t i = 0; i < b.size(); i++) each(b[i], [&](size_t c) { item_[size_t(at[c]++)] = int(i); }); }
    template <class F> void at(const std::vector<Block>& b, vec3 p, F f) const { if (start_.empty()) return; int x = cx(p.x), z = cx(p.z); if (x < 0 || z < 0 || x >= N || z >= N) return; size_t c = size_t(z) * N + size_t(x); for (int i = start_[c]; i < start_[c + 1]; i++) if (size_t(item_[size_t(i)]) < b.size()) f(b[size_t(item_[size_t(i)])]); }
private:
    static constexpr int N = 240; static int cx(float v) { return int(std::floor(v / 8)) + N / 2; } std::vector<int> start_, item_;
};
} // namespace wastes
