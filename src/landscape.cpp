#include "landscape.h"
#include "jobs.h"
#include "sdf.h"
#include <algorithm>
#include <cmath>

namespace facet {
using namespace sdf;
static float boxDistance(vec3 p, float x, float z, float size) { float dx = std::max({x - p.x, p.x - x - size, 0.f}), dz = std::max({z - p.z, p.z - z - size, 0.f}); return std::sqrt(dx * dx + dz * dz); }

// ===== ground ================================================================
void Landscape::start(const Settings& s) {
    if (sh_) sh_->stop = true;
    s_ = s; sh_ = std::make_shared<Shared>(); tiles_.clear(); levels_ = 1; float leaf = s.cell * float(s.cells); while (leaf * float(1 << (levels_ - 1)) < s.size - 0.01f) levels_++;
    s_.size = leaf * float(1 << (levels_ - 1));
    // a rough copy of the hills, for working out what they hide. Each value is the lowest nearby point, so it never hides too much.
    roughN_ = int(s_.size / roughCell_) + 1; std::vector<float> h(size_t(roughN_) * roughN_); Jobs::get().parallelFor(roughN_, 4, [&](int z) { for (int x = 0; x < roughN_; x++) h[size_t(z) * roughN_ + x] = s_.height(float(x) * roughCell_ - s_.size / 2, float(z) * roughCell_ - s_.size / 2); });
    rough_.resize(h.size()); for (int z = 0; z < roughN_; z++) for (int x = 0; x < roughN_; x++) { float m = 1e9f; for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) m = std::min(m, h[size_t(std::clamp(z + j, 0, roughN_ - 1)) * roughN_ + std::clamp(x + i, 0, roughN_ - 1)]); rough_[size_t(z) * roughN_ + x] = m; }
    risenAt_ = {1e9f, 0, 0}; frame_ = 0;
}
Landscape::~Landscape() { if (sh_) { sh_->stop = true; } }

MeshData Landscape::build(const Settings& s, int level, int x, int z, int levels) {
    (void)levels; int N = s.cells; float step = s.cell * float(1 << level), x0 = float(x) * step * float(N) - s.size / 2, z0 = float(z) * step * float(N) - s.size / 2;
    std::vector<float> h(size_t(N + 3) * (N + 3)); for (int j = 0; j < N + 3; j++) for (int i = 0; i < N + 3; i++) h[size_t(j) * (N + 3) + i] = s.height(x0 + float(i - 1) * step, z0 + float(j - 1) * step);
    MeshData m; m.vertices.reserve(size_t(N + 1) * (N + 5)); m.indices.reserve(size_t(N) * N * 6 + size_t(N) * 24); auto at = [&](int i, int j) { return h[size_t(j + 1) * (N + 3) + i + 1]; };
    for (int j = 0; j <= N; j++) for (int i = 0; i <= N; i++) { vec3 p(x0 + float(i) * step, at(i, j), z0 + float(j) * step), n = normalize(vec3(at(i - 1, j) - at(i + 1, j), 2 * step, at(i, j - 1) - at(i, j + 1))); m.vertices.push_back(makeVertex(p, n, s.material(p, n))); }
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { uint32_t a = uint32_t(j * (N + 1) + i), b = a + 1, c = a + uint32_t(N) + 1, d = c + 1; if (std::fabs(m.vertices[a].p.y - m.vertices[d].p.y) > std::fabs(m.vertices[b].p.y - m.vertices[c].p.y)) for (uint32_t q : {a, c, b, b, c, d}) m.indices.push_back(q); else for (uint32_t q : {a, c, d, a, d, b}) m.indices.push_back(q); }
    float drop = step * 1.6f; // a skirt round the edge covers the gap to a neighbour with fewer polygons
    for (int e = 0; e < 4; e++) for (int k = 0; k <= N; k++) {
        int i = e == 0 ? k : e == 1 ? N : e == 2 ? N - k : 0, j = e == 0 ? 0 : e == 1 ? k : e == 2 ? N : N - k; uint32_t top = uint32_t(j * (N + 1) + i); Vertex v = m.vertices[top]; v.p.y -= drop; m.vertices.push_back(v);
        if (k) { uint32_t b = uint32_t(m.vertices.size()) - 1, a = b - 1; int pi = e == 0 ? k - 1 : e == 1 ? N : e == 2 ? N - k + 1 : 0, pj = e == 0 ? 0 : e == 1 ? k - 1 : e == 2 ? N : N - k + 1; uint32_t t0 = uint32_t(pj * (N + 1) + pi); for (uint32_t q : {t0, top, b, t0, b, a}) m.indices.push_back(q); }
    }
    return m;
}

void Landscape::horizon(vec3 eye) { // how high the hills reach in every direction, at growing distances
    if (length(eye - risenAt_) < 1.5f) return; risenAt_ = eye; rise_.resize(size_t(Rays) * Steps);
    Jobs::get().parallelFor(Rays, 32, [&](int a) {
        float t = (float(a) + 0.5f) / Rays * 2 * PI - PI, dx = std::cos(t), dz = std::sin(t), top = -1e9f, d = 20;
        for (int k = 0; k < Steps; k++) { float gx = (eye.x + dx * d + s_.size / 2) / roughCell_, gz = (eye.z + dz * d + s_.size / 2) / roughCell_; int i = int(std::lround(gx)), j = int(std::lround(gz)); if (i >= 0 && j >= 0 && i < roughN_ && j < roughN_) top = std::max(top, (rough_[size_t(j) * roughN_ + i] - eye.y) / d); rise_[size_t(a) * Steps + k] = top; d += 12 + d * 0.045f; }
    });
}
bool Landscape::hidden(vec3 c, float radius, float top) const {
    if (rise_.empty()) return false; float dx = c.x - eye_.x, dz = c.z - eye_.z, dist = std::sqrt(dx * dx + dz * dz), near = dist - radius; if (near < 40) return false;
    int k = 0; float d = 20; while (k + 1 < Steps && d + 12 + d * 0.045f < near) { d += 12 + d * 0.045f; k++; } float slope = (top - eye_.y) / (top > eye_.y ? near : dist + radius), mid = std::atan2(dz, dx), half = std::asin(std::min(1.f, radius / dist));
    int a0 = int(std::floor((mid - half + PI) / (2 * PI) * Rays)), a1 = int(std::floor((mid + half + PI) / (2 * PI) * Rays)); for (int a = a0; a <= a1; a++) if (rise_[size_t((a % Rays + Rays) % Rays) * Steps + size_t(k)] < slope + 0.002f) return false; return true;
}

void Landscape::visit(int level, int x, int z) {
    float size = s_.cell * float(s_.cells) * float(1 << level), x0 = float(x) * size - s_.size / 2, z0 = float(z) * size - s_.size / 2; Tile& t = tiles_[key(level, x, z)]; t.used = frame_; float d = boxDistance(eye_, x0, z0, size); d = std::sqrt(d * d + sq(std::max(0.f, eye_.y - t.hi)));
    if (t.mesh) { vec3 c(x0 + size / 2, (t.lo + t.hi) / 2, z0 + size / 2); float r = std::sqrt(size * size / 2 + sq((t.hi - t.lo) / 2)); if (!view_.sphere(c, r) && d > size * 0.5f + 60) return; if (hidden(c, size * 0.7072f, t.hi)) { stats.hidden++; return; } }
    if (level > 0 && d < size * 1.15f * detail_) { // close enough for four finer tiles, if they are ready
        bool all = true; for (int i = 0; i < 4; i++) { uint64_t k = key(level - 1, x * 2 + (i & 1), z * 2 + (i >> 1)); Tile& c = tiles_[k]; c.used = frame_; if (!c.mesh) { all = false; if (!c.asked) wanted_.push_back({d, k}); } }
        if (all) { for (int i = 0; i < 4; i++) visit(level - 1, x * 2 + (i & 1), z * 2 + (i >> 1)); return; }
    }
    if (t.mesh) { r_->draw(t.mesh); stats.drawn++; }
}
bool Landscape::ready() const { return frame_ > 0 && wanted_.empty() && !sh_->busy; }
void Landscape::draw(Renderer& r, const Camera& cam, float detail) {
    if (!sh_) return; r_ = &r; eye_ = cam.pos; detail_ = detail; frame_++; stats = {}; wanted_.clear(); horizon(eye_);
    float aspect = float(std::max(1, r.viewW())) / float(std::max(1, r.viewH())); view_ = Frustum::from(perspective(cam.fov * PI / 180, aspect, cam.zNear, cam.zFar) * lookAt(cam.pos, cam.pos + cam.forward(), {0, 1, 0}));
    { std::lock_guard l(sh_->m); int n = 0; while (!sh_->done.empty() && n++ < 6) { auto& [k, m] = sh_->done.back(); Tile& t = tiles_[k]; AABB b = m.bounds(); t.lo = b.lo.y; t.hi = b.hi.y; t.mesh = r.createMesh(m); t.asked = false; sh_->done.pop_back(); } }
    Tile& root = tiles_[key(levels_ - 1, 0, 0)]; if (!root.mesh) { MeshData m = build(s_, levels_ - 1, 0, 0, levels_); AABB b = m.bounds(); root.lo = b.lo.y; root.hi = b.hi.y; root.mesh = r.createMesh(m); }
    visit(levels_ - 1, 0, 0);
    std::sort(wanted_.begin(), wanted_.end()); int room = Jobs::get().workers() * 2 + 2 - sh_->busy; for (auto& [d, k] : wanted_) { if (room-- <= 0) break; tiles_[k].asked = true; sh_->busy++; Jobs::get().async([sh = sh_, s = s_, k, L = levels_] { if (!sh->stop) { MeshData m = build(s, int(k >> 48), int(k >> 24 & 0xffffff), int(k & 0xffffff), L); std::lock_guard l(sh->m); sh->done.push_back({k, std::move(m)}); } sh->busy--; }); }
    stats.building = sh_->busy; if (frame_ % 60 == 0 && tiles_.size() > 500) { for (auto i = tiles_.begin(); i != tiles_.end();) { if (frame_ - i->second.used > 400 && !i->second.asked && int(i->first >> 48) < levels_ - 2) i = tiles_.erase(i); else ++i; } } stats.kept = int(tiles_.size());
}

// ===== forest ================================================================
void Forest::start(const Settings& s) { if (sh_) sh_->stop = true; s_ = s; sh_ = std::make_shared<Shared>(); patches_.clear(); levels_ = 1; while (s.tile * float(1 << (levels_ - 1)) < s.size - 0.01f) levels_++; s_.size = s.tile * float(1 << (levels_ - 1)); frame_ = 0; first_ = false; }
Forest::~Forest() { if (sh_) sh_->stop = true; }

Forest::Result Forest::build(const Settings& s, int level, int x, int z, bool near) {
    Result out; out.key = key(level, x, z); float size = s.tile * float(1 << level), x0 = float(x) * size - s.size / 2, z0 = float(z) * size - s.size / 2; std::vector<Tree> trees; out.lo = 1e9f; out.hi = -1e9f;
    if (near) {
        s.plant(x0, z0, size, 1, trees); out.near.resize(s.kinds.size()); for (auto& t : trees) { out.near[size_t(t.kind)].push_back(Instance::make(t.pos, t.scale, t.yaw, t.tint)); out.lo = std::min(out.lo, t.pos.y); out.hi = std::max(out.hi, t.pos.y + s.kinds[size_t(t.kind)].height * t.scale); } return out; }
    // Merge the patch: every crown is stamped into a grid of voxels as a solid, then the grid becomes polygons.
    float v = s.voxel * float(1 << level), wide = level > 1 ? float(1 << (level - 1)) : 1; int every = level > 1 ? 1 << (2 * (level - 1)) : 1; s.plant(x0, z0, size, every, trees); if (trees.empty()) return out; // far off, fewer but wider trees fill the same space
    int n = int(std::ceil(size / v)); v = size / float(n); for (auto& t : trees) { const TreeKind& k = s.kinds[size_t(t.kind)]; out.lo = std::min(out.lo, t.pos.y - v); out.hi = std::max(out.hi, t.pos.y + k.height * t.scale + v); }
    int W = n + 3, H = std::max(3, int((out.hi - out.lo) / v) + 3); float y0 = out.lo - v; std::vector<float> d(size_t(W) * W * H, v * 2); std::vector<vec3> col(size_t(W) * W * H, vec3(0.05f, 0.08f, 0.02f)); auto id = [&](int i, int j, int k) { return (size_t(k) * W + size_t(i)) * H + size_t(j); };
    for (auto& t : trees) {
        const TreeKind& k = s.kinds[size_t(t.kind)]; float R = std::max(k.radius * t.scale * wide, v * 0.62f), top = t.pos.y + k.height * t.scale, low = t.pos.y + k.low * t.scale * 0.5f, hy = std::max((top - low) / 2, v * 0.6f), cy = (top + low) / 2; vec3 c = k.leaf * t.tint;
        int i0 = std::max(0, int((t.pos.x - R - x0) / v)), i1 = std::min(W - 1, int((t.pos.x + R - x0) / v) + 3), k0 = std::max(0, int((t.pos.z - R - z0) / v)), k1 = std::min(W - 1, int((t.pos.z + R - z0) / v) + 3), j0 = std::max(0, int((low - y0) / v) - 1), j1 = std::min(H - 1, int((top - y0) / v) + 2);
        for (int q = k0; q <= k1; q++) for (int i = i0; i <= i1; i++) for (int j = j0; j <= j1; j++) {
            float px = x0 + float(i - 1) * v - t.pos.x, py = y0 + float(j) * v - cy, pz = z0 + float(q - 1) * v - t.pos.z, r = std::sqrt(px * px + pz * pz), dd; if (k.cone) { float u = saturate((py + hy) / (2 * hy)); dd = std::max(r - R * (1 - u), std::fabs(py) - hy) * 0.9f; } else { float e = std::sqrt(sq(r / R) + sq(py / hy)); dd = (e - 1) * std::min(R, hy); }
            float& cell = d[id(i, j, q)]; if (dd < cell) { cell = dd; float light = 0.16f + 0.95f * std::pow(saturate((py + hy) / (2 * hy)), 1.3f); col[id(i, j, q)] = c * light; } } }
    auto sample = [&](vec3 p, int& i, int& j, int& k, float& fx, float& fy, float& fz) { fx = (p.x - x0) / v + 1; fy = (p.y - y0) / v; fz = (p.z - z0) / v + 1; i = std::clamp(int(fx), 0, W - 2); j = std::clamp(int(fy), 0, H - 2); k = std::clamp(int(fz), 0, W - 2); fx = saturate(fx - float(i)); fy = saturate(fy - float(j)); fz = saturate(fz - float(k)); };
    Field f; f.lipschitz = 0; f.dist = [&](vec3 p) { int i, j, k; float a, b, c; sample(p, i, j, k, a, b, c); auto g = [&](int q, int w, int e) { return d[id(i + q, j + w, k + e)]; }; return mix(mix(mix(g(0, 0, 0), g(1, 0, 0), a), mix(g(0, 1, 0), g(1, 1, 0), a), b), mix(mix(g(0, 0, 1), g(1, 0, 1), a), mix(g(0, 1, 1), g(1, 1, 1), a), b), c) + v * (0.42f * noise(p * (0.62f / v)) + 0.30f * noise(p * (1.45f / v))); };
    f.material = [&](vec3 p, vec3 nn) { int i, j, k; float a, b, c; sample(p, i, j, k, a, b, c); int q = i + (a > 0.5f), w = j + (b > 0.5f), e = k + (c > 0.5f); Material m; m.color = col[id(q, w, e)] * (0.75f + 0.3f * nn.y) * (0.72f + 0.56f * float(hash3i(q, w, e) & 255) / 255.f); m.rough = 0.95f; m.detail = 1; return m; };
    MeshSettings ms; ms.parallel = false; ms.mesher = Mesher::SurfaceNets; ms.sparse = false; out.mesh = polygonize(f, {x0, y0, z0}, ivec3{n, H - 1, n}, v, ms); return out;
}

void Forest::visit(int level, int x, int z) {
    float size = s_.tile * float(1 << level), x0 = float(x) * size - s_.size / 2, z0 = float(z) * size - s_.size / 2, d = boxDistance(eye_, x0, z0, size), reach = s_.reach * detail_; if (!s_.merge && d > reach) return;
    Patch& p = patches_[key(level, x, z)]; p.used = frame_; bool known = p.hasMesh || p.hasNear; float lo = known ? p.lo : -200, hi = known ? p.hi : 400; d = std::sqrt(d * d + sq(std::max(0.f, eye_.y - hi)));
    vec3 c(x0 + size / 2, (lo + hi) / 2, z0 + size / 2); if (!view_.sphere(c, std::sqrt(size * size / 2 + sq((hi - lo) / 2))) && d > 90) return; if (known && hills_ && hi > lo && hills_->hidden(c, size * 0.7072f, hi)) { stats.hidden++; return; }
    if (level > 0) {
        float split = level == 1 ? reach * 2 : reach * float(1 << level); if (!s_.merge || d < split) { // use the four smaller patches, once they exist
            bool all = true; if (s_.merge) for (int i = 0; i < 4; i++) { uint64_t k = key(level - 1, x * 2 + (i & 1), z * 2 + (i >> 1)); Patch& q = patches_[k]; q.used = frame_; if (!q.hasMesh) { all = false; if (!q.askMesh) wanted_.push_back({d, k}); } }
            if (all || !p.hasMesh) { for (int i = 0; i < 4; i++) visit(level - 1, x * 2 + (i & 1), z * 2 + (i >> 1)); return; } }
        if (p.hasMesh) { if (p.mesh) { r_->draw(p.mesh, Instance{}, s_.shadows); stats.patches++; stats.patchTriangles += p.tris; } } else if (!p.askMesh) wanted_.push_back({d, key(level, x, z)}); return; }
    // the smallest patch: one by one when near, merged when far, and both dissolving into each other in between
    float band = std::max(20.f, reach * 0.16f), t = saturate((reach - d) / band); if (!s_.merge) { if (!p.hasNear) { if (!p.askNear) wanted_.push_back({d, key(level, x, z) | 1ull << 63}); return; } } else { if (d < reach + 40 && !p.hasNear && !p.askNear) wanted_.push_back({d, key(level, x, z) | 1ull << 63}); if (!p.hasMesh && !p.askMesh) wanted_.push_back({d + 30, key(level, x, z)}); if (!p.hasNear) t = 0; if (!p.hasMesh && p.hasNear) t = 1; }
    if (t > 0 && p.hasNear) { for (size_t k = 0; k < p.near.size(); k++) { auto* src = &p.near[k]; if (t < 1) { p.shown.resize(p.near.size()); p.shown[k] = p.near[k]; for (auto& i : p.shown[k]) i.fade(t); src = &p.shown[k]; } if (!src->empty()) r_->draw(s_.kinds[k].mesh, src->data(), src->size(), s_.shadows); stats.trees += int(src->size()); } }
    if (t < 1 && p.hasMesh && p.mesh) { Instance i; if (t > 0) i.fade(t, true); r_->draw(p.mesh, i, s_.shadows && t <= 0); stats.patches++; stats.patchTriangles += p.tris; }
}
void Forest::draw(Renderer& r, const Camera& cam, const Landscape* hills, float detail) {
    if (!sh_) return; r_ = &r; hills_ = hills; eye_ = cam.pos; detail_ = detail; frame_++; stats = {}; wanted_.clear(); float aspect = float(std::max(1, r.viewW())) / float(std::max(1, r.viewH())); view_ = Frustum::from(perspective(cam.fov * PI / 180, aspect, cam.zNear, cam.zFar) * lookAt(cam.pos, cam.pos + cam.forward(), {0, 1, 0}));
    { std::lock_guard l(sh_->m); int n = 0; while (!sh_->done.empty() && n++ < 8) { Result& q = sh_->done.back(); Patch& p = patches_[q.key]; p.lo = std::min(q.lo, p.hasMesh || p.hasNear ? p.lo : 1e9f); p.hi = std::max(q.hi, p.hasMesh || p.hasNear ? p.hi : -1e9f); if (!q.near.empty()) { p.near = std::move(q.near); p.hasNear = true; p.askNear = false; } else { p.tris = q.mesh.triangles(); p.mesh = q.mesh.indices.empty() ? nullptr : r.createMesh(q.mesh); p.hasMesh = true; p.askMesh = false; } sh_->done.pop_back(); } }
    visit(levels_ - 1, 0, 0); std::sort(wanted_.begin(), wanted_.end()); int room = Jobs::get().workers() * 2 + 2 - sh_->busy;
    for (auto& [d, k] : wanted_) { if (room-- <= 0) break; bool near = k >> 63; uint64_t q = k & ~(1ull << 63); (near ? patches_[q].askNear : patches_[q].askMesh) = true; sh_->busy++; Jobs::get().async([sh = sh_, s = s_, q, near] { if (!sh->stop) { Result o = build(s, int(q >> 48), int(q >> 24 & 0xffffff), int(q & 0xffffff), near); std::lock_guard l(sh->m); sh->done.push_back(std::move(o)); } sh->busy--; }); }
    first_ = wanted_.empty() && !sh_->busy; stats.building = sh_->busy + int(wanted_.size());
    if (frame_ % 60 == 0) for (auto i = patches_.begin(); i != patches_.end();) { Patch& p = i->second; if (frame_ - p.used > 240 && p.hasNear && !p.askNear) { p.near.clear(); p.shown.clear(); p.hasNear = false; } if (patches_.size() > 900 && frame_ - p.used > 600 && !p.askMesh && !p.askNear) i = patches_.erase(i); else ++i; }
}

// ===== plants ================================================================
namespace {
struct Maker { // builds the same plant four times, with fewer and bigger leaves each time
    Rng r; MeshData m; explicit Maker(uint32_t s) : r(s) { r.f(); }
    void leaf(vec3 p, vec3 n, float size, const Material& c, float longer = 1.5f) { vec3 a = normalize(cross(n, r.dir() + vec3(0.01f, 0, 0))), b = cross(n, a); uint32_t v = uint32_t(m.vertices.size()); vec3 nn = normalize(n); for (vec3 q : {p - b * (size * longer * 0.5f), p + a * (size * 0.5f), p + b * (size * longer * 0.5f), p - a * (size * 0.5f)}) m.vertices.push_back(makeVertex(q, nn, c)); for (uint32_t i : {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2}) m.indices.push_back(v + i); }
    void sprig(vec3 p, vec3 n, float size, const Material& c, float longer) { // three pointed leaves instead of one diamond, for close up
        vec3 a = normalize(cross(n, r.dir() + vec3(0.01f, 0, 0))), b = cross(n, a), nn = normalize(n); for (int i = 0; i < 3; i++) { float t = float(i) * 2.1f + r.range(-0.4f, 0.4f), cs = std::cos(t), sn = std::sin(t), k = r.range(0.75f, 1.15f); vec3 d = a * cs + b * sn, s = b * cs - a * sn, o = p + nn * (size * 0.12f * float(i)); Material q = c; q.color = c.color * r.range(0.8f, 1.2f); uint32_t v = uint32_t(m.vertices.size()); vec3 ln = normalize(nn + d * 0.35f); m.vertices.push_back(makeVertex(o - s * (size * 0.24f), ln, q)); m.vertices.push_back(makeVertex(o + s * (size * 0.24f), ln, q)); m.vertices.push_back(makeVertex(o + d * (size * 0.62f * longer * k) - nn * (size * 0.12f), ln, q)); for (uint32_t j : {0, 1, 2, 0, 2, 1}) m.indices.push_back(v + j); } }
    void limb(vec3 a, vec3 b, float ra, float rb, int sides, const Material& c) { vec3 d = normalize(b - a), x = normalize(cross(d, std::fabs(d.y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0))), y = cross(d, x); uint32_t v = uint32_t(m.vertices.size()); for (int i = 0; i < sides; i++) { float t = float(i) / float(sides) * 2 * PI; vec3 n = x * std::cos(t) + y * std::sin(t); m.vertices.push_back(makeVertex(a + n * ra, n, c)); m.vertices.push_back(makeVertex(b + n * rb, n, c)); } for (int i = 0; i < sides; i++) { uint32_t p = v + uint32_t(i) * 2, q = v + uint32_t((i + 1) % sides) * 2; for (uint32_t k : {p, p + 1, q + 1, p, q + 1, q}) m.indices.push_back(k); } }
    void blob(vec3 c, vec3 s, int sub, const Material& q) { Material a = q; MeshData o = makeIcosphere(sub, 1, a); uint32_t v = uint32_t(m.vertices.size()); for (auto& k : o.vertices) { vec3 n = normalize(k.p), p = c + n * s * (0.92f + 0.12f * noise((c + n * 2) * 1.7f)); m.vertices.push_back(makeVertex(p, normalize(vec3(n.x / s.x, n.y / s.y, n.z / s.z)), a)); } for (uint32_t i : o.indices) m.indices.push_back(v + i); }
};
Material green(vec3 c, float sway) { Material m; m.color = c; m.rough = 0.72f; m.sway = sway; return m; }
void leafy(Maker& k, int lod, vec3 p, vec3 n, float size, const Material& c, float longer) { if (lod < 2) k.sprig(p, n, size * 1.25f, c, longer); else k.leaf(p, n, size, c, longer); }
MeshRef finish(Renderer& r, std::vector<MeshData>& l) { std::vector<const MeshData*> p; for (auto& m : l) p.push_back(&m); MeshRef o = r.createMesh(p); o->detail = 0.55f; return o; }
} // namespace

TreeKind makeBroadleaf(Renderer& r, uint32_t seed, float height, vec3 leaf, vec3 bark) {
    std::vector<MeshData> lod; float R = height * 0.32f, low = height * 0.28f; Rng q(seed * 77 + 5); struct Lobe { vec3 c; float r; }; std::vector<Lobe> lobes; lobes.push_back({{0, height * 0.72f, 0}, R * 0.72f}); for (int i = 0; i < 8; i++) { float a = float(i) * 2.4f + q.range(-0.4f, 0.4f), h = q.range(0.46f, 0.84f), d = R * (1.15f - h * 0.75f) * q.range(0.75f, 1.1f); lobes.push_back({{std::sin(a) * d, height * h, std::cos(a) * d}, R * q.range(0.42f, 0.6f)}); }
    Material wood; wood.color = bark; wood.rough = 0.9f; wood.detail = 0.8f; const int count[] = {2600, 430, 150, 44};
    for (int l = 0; l < 4; l++) {
        Maker k(seed); int sides[] = {9, 6, 4, 3}; vec3 bend(q.range(-0.03f, 0.03f) * height, 0, q.range(-0.03f, 0.03f) * height); k.limb({0, -0.4f, 0}, bend * 0.4f + vec3(0, height * 0.42f, 0), height * 0.034f, height * 0.022f, sides[l], wood); if (l < 3) { k.limb(bend * 0.4f + vec3(0, height * 0.41f, 0), lobes[0].c, height * 0.022f, height * 0.007f, sides[l], wood); if (l < 2) for (size_t i = 1; i < lobes.size(); i++) k.limb({bend.x * 0.4f, height * (0.26f + 0.03f * float(i)), bend.z * 0.4f}, lobes[i].c, height * 0.012f, height * 0.004f, l ? 3 : 5, wood); }
        for (auto& b : lobes) k.blob(b.c, vec3(b.r, b.r * 0.86f, b.r) * (l == 3 ? 1.02f : 0.80f), l < 2 ? 1 : 0, green(leaf * (l == 3 ? 0.85f : 0.62f), 0.03f));
        float size = height * 0.024f * std::sqrt(float(count[0]) / float(count[l])); for (int i = 0; i < count[l]; i++) { const Lobe& b = lobes[k.r.next() % lobes.size()]; vec3 d = k.r.dir(); if (d.y < -0.35f) d.y = -d.y * 0.6f; d = normalize(d); vec3 p = b.c + d * vec3(b.r, b.r * 0.86f, b.r) * k.r.range(0.82f, 1.10f), out = normalize(p - vec3(0, height * 0.52f, 0)); float up = saturate((p.y / height - 0.35f) / 0.6f); leafy(k, l, p, normalize(d * 0.75f + out * 0.6f + k.r.dir() * 0.45f), size * k.r.range(0.7f, 1.3f), green(leaf * (0.55f + 0.6f * up) * k.r.range(0.8f, 1.2f) * vec3(1 + 0.25f * k.r.f() * up, 1, 1), 0.10f), 1.5f); }
        lod.push_back(std::move(k.m)); }
    return {finish(r, lod), R * 1.12f, height, low, false, leaf};
}
TreeKind makePine(Renderer& r, uint32_t seed, float height, vec3 leaf, vec3 bark) {
    std::vector<MeshData> lod; float R = height * 0.21f; Material wood; wood.color = bark; wood.rough = 0.9f; wood.detail = 0.8f; const int count[] = {2000, 360, 140, 44};
    for (int l = 0; l < 4; l++) { Maker k(seed); int sides[] = {8, 6, 4, 3}; k.limb({0, -0.4f, 0}, {0, height * 0.97f, 0}, height * 0.021f, height * 0.003f, sides[l], wood); int rows = l == 3 ? 3 : 7; for (int i = 0; i < rows; i++) { float u = float(i) / float(rows), y = height * (0.17f + 0.8f * u), rad = R * (1 - u) * (l == 3 ? 1.0f : 0.72f); int s = l < 2 ? 9 : 6; k.limb({0, y, 0}, {0, y + height * (l == 3 ? 0.36f : 0.2f), 0}, rad, rad * 0.12f, s, green(leaf * (l == 3 ? 0.75f : 0.55f), 0.02f)); }
        float size = height * 0.026f * std::sqrt(float(count[0]) / float(count[l])); for (int i = 0; i < count[l]; i++) { float u = 1 - std::sqrt(k.r.f()), a = k.r.range(0, 2 * PI), layer = std::fmod(u * 8 + 0.13f * std::sin(a * 3), 1.f), rad = R * (1 - u) * (1.12f - 0.42f * layer); vec3 d(std::sin(a), 0, std::cos(a)), p = d * rad + vec3(0, height * (0.15f + 0.84f * u), 0); leafy(k, l, p, normalize(d * 0.8f + vec3(0, 0.75f, 0) + k.r.dir() * 0.4f), size * k.r.range(0.7f, 1.2f), green(leaf * (0.6f + 0.5f * (1 - layer)) * k.r.range(0.75f, 1.2f), 0.05f), 2.0f); }
        lod.push_back(std::move(k.m)); }
    return {finish(r, lod), R, height, height * 0.14f, true, leaf};
}
TreeKind makeBush(Renderer& r, uint32_t seed, float height, vec3 leaf) {
    std::vector<MeshData> lod; const int count[] = {180, 56, 24, 10}; float R = height * 0.62f; for (int l = 0; l < 4; l++) { Maker k(seed); for (int i = 0; i < 3; i++) { float a = float(i) * 2.1f; k.blob({std::sin(a) * R * 0.4f, height * 0.42f, std::cos(a) * R * 0.4f}, vec3(R * 0.55f, height * 0.42f, R * 0.55f) * (l == 3 ? 1.1f : 0.85f), l ? 0 : 1, green(leaf * (l == 3 ? 0.85f : 0.45f), 0.03f)); }
        float size = height * 0.15f * std::sqrt(float(count[0]) / float(count[l])); for (int i = 0; i < count[l]; i++) { vec3 d = k.r.dir(); d.y = std::fabs(d.y); vec3 p = d * vec3(R, height * 0.5f, R) * k.r.range(0.8f, 1.05f) + vec3(0, height * 0.4f, 0); leafy(k, l, p, normalize(d + vec3(0, 0.4f, 0) + k.r.dir() * 0.4f), size * k.r.range(0.7f, 1.3f), green(leaf * (0.65f + 0.5f * d.y) * k.r.range(0.8f, 1.2f), 0.08f), 1.5f); } lod.push_back(std::move(k.m)); }
    return {finish(r, lod), R, height, 0, false, leaf};
}
MeshRef makeGrass(Renderer& r, uint32_t seed, float height, vec3 dry, vec3 fresh) {
    std::vector<MeshData> lod; const int count[] = {46, 24, 12, 6}; for (int l = 0; l < 4; l++) { Rng q(seed); MeshData m; for (int i = 0; i < count[l]; i++) { float a = q.range(0, 2 * PI), h = height * q.range(0.5f, 1.1f), w = 0.011f * std::sqrt(float(count[0]) / float(count[l])) * height / 0.4f, rr = 0.42f * std::sqrt(q.f()), b = q.range(0, 6.28f); vec3 o(std::sin(b) * rr, -0.03f, std::cos(b) * rr), s(std::cos(a) * w, 0, std::sin(a) * w), lean(std::sin(a) * h * 0.45f, h, -std::cos(a) * h * 0.45f); Material c = green(mix(fresh, dry, q.f() * 0.7f), 0.0f); Material t = c; t.sway = 0.16f; t.color = c.color * 1.35f; c.color = c.color * 0.55f; uint32_t v = uint32_t(m.vertices.size()); vec3 n = normalize(vec3(0, 1, 0) + lean * 0.25f); m.vertices.push_back(makeVertex(o - s, n, c)); m.vertices.push_back(makeVertex(o + s, n, c)); m.vertices.push_back(makeVertex(o + lean, n, t)); for (uint32_t k : {0, 1, 2, 0, 2, 1}) m.indices.push_back(v + k); } lod.push_back(std::move(m)); } return finish(r, lod);
}
} // namespace facet
