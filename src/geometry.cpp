#include "geometry.h"
#include "jobs.h"
#include <array>
#include <chrono>
#include <map>
#include <queue>
#include <unordered_map>

namespace facet {
using Clock = std::chrono::steady_clock;
static float msSince(Clock::time_point t) { return std::chrono::duration<float, std::milli>(Clock::now() - t).count(); }

// ===== packing ===============================================================
static uint32_t u8(float v) { return uint32_t(saturate(v) * 255 + 0.5f); }
uint32_t packNormal(vec3 n) {
    auto q = [](float v) { return uint32_t(int(std::lround(clamp(v, -1, 1) * 511))) & 1023; };
    return q(n.x) | q(n.y) << 10 | q(n.z) << 20;
}
vec3 unpackNormal(uint32_t n) {
    auto q = [&](int s) { int v = int(n >> s & 1023); return float(v > 511 ? v - 1024 : v) / 511.f; };
    return normalize({q(0), q(10), q(20)});
}
uint32_t packColor(vec3 c, float a) {
    return u8(std::sqrt(saturate(c.x))) | u8(std::sqrt(saturate(c.y))) << 8 | u8(std::sqrt(saturate(c.z))) << 16 | u8(a) << 24;
}
uint32_t packMaterial(const Material& m) { return u8(m.rough) | u8(m.metal) << 8 | u8(m.emissive) << 16 | u8(m.detail) << 24; }
Vertex makeVertex(vec3 p, vec3 n, const Material& m) { return {p, packNormal(n), packColor(m.color, m.sway), packMaterial(m)}; }

AABB MeshData::bounds() const { AABB b; for (auto& v : vertices) b.add(v.p); return b; }
void MeshData::append(const MeshData& o, const mat4& xf) {
    uint32_t base = uint32_t(vertices.size());
    for (Vertex v : o.vertices) {
        v.p = (xf * vec4(v.p, 1)).xyz();
        v.n = packNormal(normalize((xf * vec4(unpackNormal(v.n), 0)).xyz()));
        vertices.push_back(v);
    }
    for (uint32_t i : o.indices) indices.push_back(base + i);
}
void MeshData::quad(vec3 a, vec3 b, vec3 c, vec3 d, const Material& m) {
    uint32_t i = uint32_t(vertices.size());
    vec3 n = normalize(cross(b - a, c - a));
    for (vec3 p : {a, b, c, d}) vertices.push_back(makeVertex(p, n, m));
    for (uint32_t k : {0, 1, 2, 0, 2, 3}) indices.push_back(i + k);
}

vec3 Field::gradient(vec3 p, float e) const { // 4 samples instead of the usual 6
    float a = dist(p + vec3(e, -e, -e)), b = dist(p + vec3(-e, -e, e)), c = dist(p + vec3(-e, e, -e)), d = dist(p + vec3(e, e, e));
    return normalize({a - b - c + d, -a - b + c + d, -a + b - c + d});
}

const char* mesherName(Mesher m) {
    static const char* n[] = {"Marching Cubes", "Marching Tetrahedra", "Surface Nets", "Dual Contouring", "Greedy Voxels"};
    return n[int(m)];
}
const char* mesherSummary(Mesher m) {
    static const char* n[] = {"accurate on smooth shapes, rounds off corners", "simplest maths, most triangles",
                              "quick and even, softest shape", "keeps sharp edges and corners", "blocks, merged into big rectangles"};
    return n[int(m)];
}

// ===== sampling ==============================================================
namespace {
struct Grid { // values at cell corners
    ivec3 cells, n, bricks;
    vec3 origin;
    float h = 1;
    std::vector<float> d;
    std::vector<uint8_t> active; // per 8x8x8 brick: may contain surface
    static constexpr int B = 8;
    bool any = false;
    int idx(int x, int y, int z) const { return x + n.x * (y + n.y * z); }
    vec3 pos(int x, int y, int z) const { return origin + vec3(float(x), float(y), float(z)) * h; }
    bool on(int bx, int by, int bz) const {
        return bx >= 0 && by >= 0 && bz >= 0 && bx < bricks.x && by < bricks.y && bz < bricks.z && active[bx + bricks.x * (by + bricks.y * bz)];
    }
};

// If the distance at a brick's centre is bigger than the brick can span, no surface can
// be inside it, so all ~512 samples are skipped. This is where most of the speed comes from.
Grid sampleGrid(const Field& f, vec3 origin, ivec3 cells, float h, const MeshSettings& s, MeshStats& st) {
    Grid g;
    constexpr int B = Grid::B;
    g.cells = cells; g.n = {cells.x + 1, cells.y + 1, cells.z + 1}; g.origin = origin; g.h = h;
    g.bricks = {(cells.x + B - 1) / B, (cells.y + B - 1) / B, (cells.z + B - 1) / B};
    int nb = g.bricks.x * g.bricks.y * g.bricks.z;
    g.active.assign(nb, 1);
    std::vector<float> centre(nb, 1.f);
    std::atomic<size_t> samples{0};
    std::atomic<bool> any{false};
    auto run = [&](int n, int grain, auto&& fn) { if (s.parallel) Jobs::get().parallelFor(n, grain, fn); else for (int i = 0; i < n; i++) fn(i); };
    bool sparse = s.sparse && f.lipschitz > 0;
    if (sparse) {
        float reach = B * h * 0.8661f * f.lipschitz;
        run(nb, 64, [&](int i) {
            int bx = i % g.bricks.x, by = i / g.bricks.x % g.bricks.y, bz = i / (g.bricks.x * g.bricks.y);
            float d = centre[i] = f.dist(g.pos(bx * B, by * B, bz * B) + vec3(B * h * 0.5f));
            g.active[i] = std::fabs(d) <= reach;
        });
        samples += nb;
    }
    for (uint8_t a : g.active) if (a) { any = true; break; }
    g.any = any;
    if (!any) { st.fieldSamples += samples; return g; }
    g.d.resize(size_t(g.n.x) * g.n.y * g.n.z);
    run(nb, 4, [&](int i) {
        int bx = i % g.bricks.x, by = i / g.bricks.x % g.bricks.y, bz = i / (g.bricks.x * g.bricks.y);
        int x1 = bx + 1 == g.bricks.x ? g.n.x : bx * B + B, y1 = by + 1 == g.bricks.y ? g.n.y : by * B + B, z1 = bz + 1 == g.bricks.z ? g.n.z : bz * B + B;
        bool act = g.active[i];
        float fill = centre[i] < 0 ? -h : h;
        size_t cnt = 0;
        for (int z = bz * B; z < z1; z++) for (int y = by * B; y < y1; y++) for (int x = bx * B; x < x1; x++) {
            bool need = act;
            if (!need) { // corners shared with an active neighbour still need the true value
                int ax = x == bx * B ? -1 : 0, ay = y == by * B ? -1 : 0, az = z == bz * B ? -1 : 0;
                if (ax | ay | az)
                    for (int k = az; k <= 0 && !need; k++) for (int j = ay; j <= 0 && !need; j++) for (int l = ax; l <= 0 && !need; l++) need = g.on(bx + l, by + j, bz + k);
            }
            g.d[g.idx(x, y, z)] = need ? f.dist(g.pos(x, y, z)) : fill;
            cnt += need;
        }
        samples += cnt;
    });
    st.fieldSamples += samples;
    st.gridSamples += g.d.size();
    return g;
}

// ===== case tables (derived, not hard coded) =================================
// Corner i of a cell is (i&1, i>>1&1, i>>2&1). A surface vertex sits on the edge
// between corners a and b, stored as a | b<<4 with a the lower corner.
using CaseTable = std::array<std::vector<uint8_t>, 256>;
uint8_t edgeCode(int a, int b) { return uint8_t(std::min(a, b) | std::max(a, b) << 4); }
vec3 cornerPos(int c) { return {float(c & 1), float(c >> 1 & 1), float(c >> 2 & 1)}; }
vec3 edgeMid(uint8_t e) { return (cornerPos(e & 7) + cornerPos(e >> 4)) * 0.5f; }

const CaseTable& cubesTable() {
    static const CaseTable table = [] {
        // Cube faces, corners counter clockwise seen from outside.
        const int faces[6][4] = {{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
        CaseTable t;
        for (int c = 0; c < 256; c++) {
            auto in = [&](int k) { return c >> k & 1; };
            std::map<uint8_t, uint8_t> next; // surface outline on the cell's faces, edge -> edge
            for (auto& f : faces)
                for (int i = 0; i < 4; i++) {
                    if (in(f[i]) || !in(f[(i + 1) & 3])) continue;         // find where we step outside -> inside
                    int j = (i + 1) & 3;
                    while (in(f[(j + 1) & 3])) j = (j + 1) & 3;            // follow the inside run to its end
                    next[edgeCode(f[i], f[(i + 1) & 3])] = edgeCode(f[j], f[(j + 1) & 3]);
                } // both cells sharing a face make the same choice, so the mesh cannot tear
            while (!next.empty()) {
                std::vector<uint8_t> loop;
                for (uint8_t e = next.begin()->first; next.count(e);) { loop.push_back(e); uint8_t n = next[e]; next.erase(e); e = n; }
                for (size_t i = 1; i + 1 < loop.size(); i++) for (uint8_t e : {loop[0], loop[i], loop[i + 1]}) t[c].push_back(e);
            }
        }
        return t;
    }();
    return table;
}
const CaseTable& tetsTable() {
    static const CaseTable table = [] {
        const int perms[6][2] = {{1, 3}, {1, 5}, {2, 3}, {2, 6}, {4, 5}, {4, 6}}; // paths 0 -> a -> b -> 7
        CaseTable t;
        for (int c = 0; c < 256; c++)
            for (auto& p : perms) {
                int v[4] = {0, p[0], p[1], 7};
                std::vector<int> in, out;
                for (int k : v) (c >> k & 1 ? in : out).push_back(k);
                if (in.empty() || out.empty()) continue;
                vec3 dir; // from inside to outside
                for (int k : in) dir -= cornerPos(k) / float(in.size());
                for (int k : out) dir += cornerPos(k) / float(out.size());
                auto tri = [&](uint8_t a, uint8_t b, uint8_t d) {
                    if (dot(cross(edgeMid(b) - edgeMid(a), edgeMid(d) - edgeMid(a)), dir) < 0) std::swap(b, d);
                    for (uint8_t e : {a, b, d}) t[c].push_back(e);
                };
                if (in.size() == 1) tri(edgeCode(in[0], out[0]), edgeCode(in[0], out[1]), edgeCode(in[0], out[2]));
                else if (in.size() == 3) tri(edgeCode(in[0], out[0]), edgeCode(in[1], out[0]), edgeCode(in[2], out[0]));
                else {
                    uint8_t a = edgeCode(in[0], out[0]), b = edgeCode(in[0], out[1]), d = edgeCode(in[1], out[1]), e = edgeCode(in[1], out[0]);
                    tri(a, b, d); tri(a, d, e);
                }
            }
        return t;
    }();
    return table;
}

struct Raw { // positions + triangles, before normals and materials
    std::vector<vec3> pos;
    std::vector<uint32_t> tri;
};

// Where the surface crosses the segment a-b. One extra field sample removes most of the
// error that straight line interpolation leaves behind.
vec3 crossing(const Field& f, vec3 a, vec3 b, float da, float db) {
    float t = saturate(da / (da - db));
    float dm = f.dist(mix(a, b, t));
    float t2 = (dm < 0) == (da < 0) ? (dm == db ? t : t + (1 - t) * dm / (dm - db)) : (da == dm ? t : t * da / (da - dm));
    return mix(a, b, saturate(t2));
}

template <class Fn> void forActiveCells(const Grid& g, Fn&& fn) {
    constexpr int B = Grid::B;
    for (int z = 0; z < g.cells.z; z++) for (int y = 0; y < g.cells.y; y++)
        for (int bx = 0; bx < g.bricks.x; bx++) {
            if (!g.on(bx, y / B, z / B)) continue;
            for (int x = bx * B, e = std::min(g.cells.x, x + B); x < e; x++) fn(x, y, z);
        }
}
int cellCase(const Grid& g, int x, int y, int z) {
    const float* d = &g.d[g.idx(x, y, z)];
    int X = 1, Y = g.n.x, Z = g.n.x * g.n.y;
    return (d[0] < 0) | (d[X] < 0) << 1 | (d[Y] < 0) << 2 | (d[X + Y] < 0) << 3 | (d[Z] < 0) << 4 | (d[Z + X] < 0) << 5 | (d[Z + Y] < 0) << 6 | (d[Z + X + Y] < 0) << 7;
}

// ----- marching cubes / marching tetrahedra: same walk, different table ------
Raw meshPrimal(const Field& f, const Grid& g, const CaseTable& table) {
    Raw r;
    // An edge is its low corner plus a direction 1..7. Only two z-layers are ever live.
    size_t layer = size_t(g.n.x) * g.n.y * 7;
    std::vector<int> cache[2] = {std::vector<int>(layer, -1), std::vector<int>(layer, -1)};
    int cur = -1;
    forActiveCells(g, [&](int x, int y, int z) {
        if (z != cur) {
            for (int k = 0; k < 2; k++) if (cur != z - 1 || k == ((z + 1) & 1)) std::fill(cache[k].begin(), cache[k].end(), -1);
            cur = z;
        }
        int c = cellCase(g, x, y, z);
        if (c == 0 || c == 255) return;
        for (uint8_t e : table[c]) {
            int a = e & 7, b = e >> 4;
            int ax = x + (a & 1), ay = y + (a >> 1 & 1), az = z + (a >> 2);
            int bx = x + (b & 1), by = y + (b >> 1 & 1), bz = z + (b >> 2);
            int& id = cache[az & 1][(size_t(ay) * g.n.x + ax) * 7 + (b - a) - 1];
            if (id < 0) {
                id = int(r.pos.size());
                r.pos.push_back(crossing(f, g.pos(ax, ay, az), g.pos(bx, by, bz), g.d[g.idx(ax, ay, az)], g.d[g.idx(bx, by, bz)]));
            }
            r.tri.push_back(uint32_t(id));
        }
    });
    return r;
}

// ----- surface nets / dual contouring ----------------------------------------
// Least squares point closest to all the tangent planes, pulled weakly to their average
// position so that flat areas (where the answer is not unique) stay well behaved.
vec3 solveQEF(const vec3* p, const vec3* n, int count, vec3 mass) {
    constexpr float pull = 0.004f;
    float a00 = pull * count, a11 = a00, a22 = a00, a01 = 0, a02 = 0, a12 = 0;
    vec3 b;
    for (int i = 0; i < count; i++) {
        vec3 q = n[i]; float d = dot(q, p[i] - mass);
        a00 += q.x * q.x; a11 += q.y * q.y; a22 += q.z * q.z; a01 += q.x * q.y; a02 += q.x * q.z; a12 += q.y * q.z;
        b += q * d;
    }
    float c0 = a11 * a22 - a12 * a12, c1 = a02 * a12 - a01 * a22, c2 = a01 * a12 - a02 * a11;
    float det = a00 * c0 + a01 * c1 + a02 * c2;
    if (std::fabs(det) < 1e-12f) return mass;
    return mass + vec3(c0 * b.x + c1 * b.y + c2 * b.z,
                       c1 * b.x + (a00 * a22 - a02 * a02) * b.y + (a01 * a02 - a00 * a12) * b.z,
                       c2 * b.x + (a01 * a02 - a00 * a12) * b.y + (a00 * a11 - a01 * a01) * b.z) / det;
}

Raw meshDual(const Field& f, const Grid& g, bool sharp) {
    Raw r;
    struct Hit { vec3 p, n; bool set = false; };
    size_t layer = size_t(g.n.x) * g.n.y;
    std::vector<int> vert[2] = {std::vector<int>(layer, -1), std::vector<int>(layer, -1)};
    std::vector<Hit> hits[2]; // edge crossings, shared by up to 4 cells
    for (auto& h : hits) h.resize(layer * 3);
    int cur = -1;
    static const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    forActiveCells(g, [&](int x, int y, int z) {
        if (z != cur) {
            bool step = cur == z - 1;
            int fresh = z & 1;
            std::fill(vert[fresh].begin(), vert[fresh].end(), -1);
            if (!step) std::fill(vert[!fresh].begin(), vert[!fresh].end(), -1);
            for (int k = 0; k < 2; k++) if (!step || k == !fresh) for (auto& h : hits[k]) h.set = false;
            cur = z;
        }
        int c = cellCase(g, x, y, z);
        if (c == 0 || c == 255) return;
        vec3 p[12], n[12], mass;
        int cnt = 0;
        for (auto& e : edges) {
            int a = e[0], b = e[1];
            if ((c >> a & 1) == (c >> b & 1)) continue;
            int ax = x + (a & 1), ay = y + (a >> 1 & 1), az = z + (a >> 2), dir = b - a;
            Hit& h = hits[az & 1][(size_t(ay) * g.n.x + ax) * 3 + (dir >> 1)];
            if (!h.set) {
                float da = g.d[g.idx(ax, ay, az)], db = g.d[g.idx(ax + (dir == 1), ay + (dir == 2), az + (dir == 4))];
                vec3 pa = g.pos(ax, ay, az), pb = g.pos(ax + (dir == 1), ay + (dir == 2), az + (dir == 4));
                h.p = sharp ? crossing(f, pa, pb, da, db) : mix(pa, pb, saturate(da / (da - db)));
                if (sharp) h.n = f.gradient(h.p, g.h * 0.01f);
                h.set = true;
            }
            p[cnt] = h.p; n[cnt] = h.n; mass += h.p; cnt++;
        }
        mass = mass / float(cnt);
        vec3 v = mass;
        if (sharp) {
            v = solveQEF(p, n, cnt, mass);
            vec3 lo = g.pos(x, y, z), hi = lo + vec3(g.h);
            v = min(max(v, lo), hi); // staying in the cell rules out fold-overs between cells
        }
        int id = int(r.pos.size());
        r.pos.push_back(v);
        vert[z & 1][size_t(y) * g.n.x + x] = id;

        // One quad per crossed edge leaving this cell's low corner; its 4 cells are all done by now.
        if (!x || !y || !z) return;
        auto V = [&](int i, int j, int k) { return vert[k & 1][size_t(j) * g.n.x + i]; };
        bool in = c & 1;
        for (int axis = 0; axis < 3; axis++) {
            if ((c >> (1 << axis) & 1) == int(in)) continue;
            int q[4];
            if (axis == 0) { q[0] = V(x, y - 1, z - 1); q[1] = V(x, y, z - 1); q[2] = id; q[3] = V(x, y - 1, z); }
            if (axis == 1) { q[0] = V(x - 1, y, z - 1); q[1] = V(x - 1, y, z); q[2] = id; q[3] = V(x, y, z - 1); }
            if (axis == 2) { q[0] = V(x - 1, y - 1, z); q[1] = V(x, y - 1, z); q[2] = id; q[3] = V(x - 1, y, z); }
            if (q[0] < 0 || q[1] < 0 || q[3] < 0) continue;
            if (!in) std::swap(q[1], q[3]);
            vec3 a = r.pos[q[0]], b = r.pos[q[1]], cc = r.pos[q[2]], d = r.pos[q[3]];
            bool alt = sharp ? std::fabs(f.dist((b + d) * 0.5f)) < std::fabs(f.dist((a + cc) * 0.5f)) // follow creases
                             : dot(b - d, b - d) < dot(a - cc, a - cc);                               // shorter diagonal
            int o = alt ? 1 : 0;
            for (int k : {0, 1, 2, 0, 2, 3}) r.tri.push_back(uint32_t(q[(k + o) & 3]));
        }
    });
    return r;
}

// ----- greedy voxels ---------------------------------------------------------
MeshData meshVoxels(const Field& f, const Grid& g) { // g holds voxel centres, padded by one on each side
    MeshData out;
    int N[3] = {g.n.x, g.n.y, g.n.z};
    auto solid = [&](const int* c) { return g.d[g.idx(c[0], c[1], c[2])] < 0; };
    struct Key { uint32_t color = 0, mat = 0; bool used = false; bool operator==(const Key& o) const { return used == o.used && color == o.color && mat == o.mat; } };
    vec3 base = g.origin - vec3(g.h * 0.5f);
    std::vector<Key> mask;
    for (int ax = 0; ax < 3; ax++) {
        int u = (ax + 1) % 3, v = (ax + 2) % 3;
        for (int side = -1; side <= 1; side += 2)
            for (int s = 1; s < N[ax] - 1; s++) {
                mask.assign(size_t(N[u]) * N[v], {});
                bool any = false;
                vec3 nrm; nrm[ax] = float(side);
                for (int j = 1; j < N[v] - 1; j++) for (int i = 1; i < N[u] - 1; i++) {
                    int c[3]; c[ax] = s; c[u] = i; c[v] = j;
                    if (!solid(c)) continue;
                    c[ax] += side;
                    if (solid(c)) continue;
                    c[ax] -= side;
                    Material m = f.material ? f.material(g.pos(c[0], c[1], c[2]), nrm) : Material{};
                    mask[size_t(j) * N[u] + i] = {packColor(m.color, m.sway), packMaterial(m), true};
                    any = true;
                }
                if (!any) continue;
                for (int j = 1; j < N[v] - 1; j++) for (int i = 1; i < N[u] - 1;) {
                    Key k = mask[size_t(j) * N[u] + i];
                    if (!k.used) { i++; continue; }
                    int w = 1, h = 1; // grow a rectangle: first sideways, then row by row
                    while (i + w < N[u] - 1 && mask[size_t(j) * N[u] + i + w] == k) w++;
                    for (; j + h < N[v] - 1; h++) {
                        bool ok = true;
                        for (int q = 0; q < w && ok; q++) ok = mask[size_t(j + h) * N[u] + i + q] == k;
                        if (!ok) break;
                    }
                    for (int a = 0; a < h; a++) for (int b = 0; b < w; b++) mask[size_t(j + a) * N[u] + i + b].used = false;
                    vec3 o = base, du, dv;
                    o[ax] += (s + (side > 0)) * g.h; o[u] += i * g.h; o[v] += j * g.h;
                    du[u] = w * g.h; dv[v] = h * g.h;
                    uint32_t id = uint32_t(out.vertices.size()), n = packNormal(nrm);
                    for (vec3 p : {o, o + du, o + du + dv, o + dv}) out.vertices.push_back({p, n, k.color, k.mat});
                    if (side > 0) for (uint32_t q : {0, 1, 2, 0, 2, 3}) out.indices.push_back(id + q);
                    else for (uint32_t q : {0, 2, 1, 0, 3, 2}) out.indices.push_back(id + q);
                    i += w;
                }
            }
    }
    return out;
}

// ===== simplification: quadric error metric edge collapse (Garland & Heckbert) =
struct Quadric {
    double a[10] = {};
    void plane(vec3 n, double d, double w = 1) {
        double v[4] = {n.x, n.y, n.z, d};
        for (int i = 0, k = 0; i < 4; i++) for (int j = i; j < 4; j++) a[k++] += w * v[i] * v[j];
    }
    void add(const Quadric& o) { for (int i = 0; i < 10; i++) a[i] += o.a[i]; }
    double eval(vec3 p) const {
        double x = p.x, y = p.y, z = p.z;
        return a[0] * x * x + 2 * a[1] * x * y + 2 * a[2] * x * z + 2 * a[3] * x + a[4] * y * y + 2 * a[5] * y * z + 2 * a[6] * y + a[7] * z * z + 2 * a[8] * z + a[9];
    }
    bool best(vec3& out) const {
        double c0 = a[4] * a[7] - a[5] * a[5], c1 = a[2] * a[5] - a[1] * a[7], c2 = a[1] * a[5] - a[2] * a[4];
        double det = a[0] * c0 + a[1] * c1 + a[2] * c2, tr = a[0] + a[4] + a[7];
        if (std::fabs(det) < 1e-4 * tr * tr * tr) return false;
        double b0 = -a[3], b1 = -a[6], b2 = -a[8];
        out = {float((c0 * b0 + c1 * b1 + c2 * b2) / det),
               float((c1 * b0 + (a[0] * a[7] - a[2] * a[2]) * b1 + (a[1] * a[2] - a[0] * a[5]) * b2) / det),
               float((c2 * b0 + (a[1] * a[2] - a[0] * a[5]) * b1 + (a[0] * a[4] - a[1] * a[1]) * b2) / det)};
        return true;
    }
};

void simplifyRaw(Raw& r, float tolerance, vec3 centre) {
    int nv = int(r.pos.size()), nt = int(r.tri.size() / 3);
    for (auto& p : r.pos) p -= centre; // keeps the quadrics well conditioned far from the origin
    std::vector<Quadric> q(nv);
    std::vector<std::vector<int>> tris(nv);
    std::vector<uint8_t> dead(nt, 0), locked(nv, 0);
    std::vector<int> version(nv, 0);
    std::unordered_map<uint64_t, int> count;
    count.reserve(r.tri.size());
    auto key = [](uint32_t a, uint32_t b) { return uint64_t(std::min(a, b)) << 32 | std::max(a, b); };
    for (int t = 0; t < nt; t++) {
        uint32_t* i = &r.tri[t * 3];
        if (i[0] == i[1] || i[1] == i[2] || i[0] == i[2]) { dead[t] = 1; continue; }
        vec3 n = cross(r.pos[i[1]] - r.pos[i[0]], r.pos[i[2]] - r.pos[i[0]]);
        float len = length(n);
        for (int k = 0; k < 3; k++) {
            tris[i[k]].push_back(t);
            if (len > 1e-20f) q[i[k]].plane(n / len, -dot(n / len, r.pos[i[0]]));
            count[key(i[k], i[(k + 1) % 3])]++;
        }
    }
    struct Cand { double cost; uint32_t a, b; int va, vb; vec3 p; bool operator<(const Cand& o) const { return cost > o.cost; } };
    std::priority_queue<Cand> heap;
    double limit = double(tolerance) * tolerance;
    auto push = [&](uint32_t a, uint32_t b) {
        if (locked[a] && locked[b]) return;
        Quadric s = q[a]; s.add(q[b]);
        vec3 pa = r.pos[a], pb = r.pos[b], p;
        if (locked[a]) p = pa;
        else if (locked[b]) p = pb;
        else if (!s.best(p) || length(p - (pa + pb) * 0.5f) > length(pa - pb) * 1.5f) {
            vec3 m = (pa + pb) * 0.5f;
            double ea = s.eval(pa), eb = s.eval(pb), em = s.eval(m);
            p = em <= ea && em <= eb ? m : ea < eb ? pa : pb;
        }
        double cost = std::max(0.0, s.eval(p));
        if (cost <= limit) heap.push({cost + 1e-7 * limit * dot(pa - pb, pa - pb), a, b, version[a], version[b], p});
    };
    for (auto& [k, c] : count) if (c != 2) locked[k >> 32] = locked[uint32_t(k)] = 1; // chunk borders must not move
    for (auto& [k, c] : count) push(uint32_t(k >> 32), uint32_t(k));
    std::vector<uint32_t> ring;
    while (!heap.empty()) {
        Cand c = heap.top(); heap.pop();
        if (version[c.a] != c.va || version[c.b] != c.vb) continue;
        // The edge may collapse only if its ends share exactly two neighbours (keeps it watertight)...
        ring.clear();
        for (int t : tris[c.a]) if (!dead[t]) for (int k = 0; k < 3; k++) ring.push_back(r.tri[t * 3 + k]);
        std::sort(ring.begin(), ring.end()); ring.erase(std::unique(ring.begin(), ring.end()), ring.end());
        std::vector<uint32_t> shared;
        for (int t : tris[c.b]) if (!dead[t]) for (int k = 0; k < 3; k++) {
            uint32_t v = r.tri[t * 3 + k];
            if (v != c.a && v != c.b && std::binary_search(ring.begin(), ring.end(), v)) shared.push_back(v);
        }
        std::sort(shared.begin(), shared.end()); shared.erase(std::unique(shared.begin(), shared.end()), shared.end());
        if (shared.size() != 2) continue;
        // ...and no surviving triangle flips over or turns into a sliver.
        bool ok = true;
        for (uint32_t v : {c.a, c.b}) for (int t : tris[v]) {
            if (!ok || dead[t]) continue;
            uint32_t* i = &r.tri[t * 3];
            bool hasA = i[0] == c.a || i[1] == c.a || i[2] == c.a, hasB = i[0] == c.b || i[1] == c.b || i[2] == c.b;
            if (hasA && hasB) continue;
            vec3 o[3], m[3];
            for (int k = 0; k < 3; k++) { o[k] = r.pos[i[k]]; m[k] = i[k] == v ? c.p : o[k]; }
            vec3 n0 = cross(o[1] - o[0], o[2] - o[0]), n1 = cross(m[1] - m[0], m[2] - m[0]);
            float l1 = length(n1), e = std::max({dot(m[1] - m[0], m[1] - m[0]), dot(m[2] - m[0], m[2] - m[0]), dot(m[2] - m[1], m[2] - m[1])});
            if (dot(n0, n1) < 0.5f * length(n0) * l1 || l1 < 0.03f * e) ok = false;
        }
        if (!ok) continue;
        r.pos[c.a] = c.p;
        locked[c.a] |= locked[c.b];
        q[c.a].add(q[c.b]);
        version[c.a]++; version[c.b]++;
        for (int t : tris[c.b]) {
            if (dead[t]) continue;
            uint32_t* i = &r.tri[t * 3];
            if (i[0] == c.a || i[1] == c.a || i[2] == c.a) { dead[t] = 1; continue; }
            for (int k = 0; k < 3; k++) if (i[k] == c.b) i[k] = c.a;
            tris[c.a].push_back(t);
        }
        tris[c.b] = {};
        auto& ta = tris[c.a];
        ta.erase(std::remove_if(ta.begin(), ta.end(), [&](int t) { return dead[t]; }), ta.end());
        ring.clear();
        for (int t : ta) for (int k = 0; k < 3; k++) if (r.tri[t * 3 + k] != c.a) ring.push_back(r.tri[t * 3 + k]);
        std::sort(ring.begin(), ring.end()); ring.erase(std::unique(ring.begin(), ring.end()), ring.end());
        for (uint32_t v : ring) push(c.a, v);
    }
    Raw o;
    std::vector<int> remap(nv, -1);
    for (int t = 0; t < nt; t++) if (!dead[t]) for (int k = 0; k < 3; k++) {
        uint32_t v = r.tri[t * 3 + k];
        if (remap[v] < 0) { remap[v] = int(o.pos.size()); o.pos.push_back(r.pos[v] + centre); }
        o.tri.push_back(uint32_t(remap[v]));
    }
    r = std::move(o);
}

// ===== normals and materials =================================================
MeshData finish(const Field& f, Raw& r, float h, bool crease, float creaseAngle, bool parallel) {
    MeshData m;
    size_t nv = r.pos.size();
    std::vector<vec3> pos = std::move(r.pos), nrm;
    m.indices = std::move(r.tri);
    std::vector<uint8_t> have;
    if (crease) { // split vertices where the faces around them meet at a sharp angle
        size_t nt = m.indices.size() / 3;
        std::vector<vec3> fn(nt);
        std::vector<uint32_t> start(nv + 1, 0), list(m.indices.size());
        for (size_t t = 0; t < nt; t++) { uint32_t* i = &m.indices[t * 3]; fn[t] = cross(pos[i[1]] - pos[i[0]], pos[i[2]] - pos[i[0]]); }
        for (uint32_t i : m.indices) start[i + 1]++;
        for (size_t i = 0; i < nv; i++) start[i + 1] += start[i];
        auto fill = start;
        for (size_t c = 0; c < m.indices.size(); c++) list[fill[m.indices[c]]++] = uint32_t(c);
        nrm.assign(nv, {}); have.assign(nv, 0);
        const std::vector<uint32_t> tri = m.indices; // the unsplit triangles
        float cosA = std::cos(creaseAngle * PI / 180);
        struct Group { vec3 rep, sum; uint32_t id; };
        std::vector<Group> groups;
        for (size_t v = 0; v < nv; v++) {
            groups.clear();
            auto cb = list.begin() + start[v], ce = list.begin() + start[v + 1];
            std::sort(cb, ce, [&](uint32_t a, uint32_t b) { return dot(fn[a / 3], fn[a / 3]) > dot(fn[b / 3], fn[b / 3]); }); // big faces lead
            bool sharp = false;
            for (auto c = cb; c != ce && !sharp; ++c) sharp = dot(fn[*c / 3], fn[*cb / 3]) < cosA * length(fn[*c / 3]) * length(fn[*cb / 3]);
            if (!sharp) continue;
            for (auto c = cb; c != ce; ++c) {
                // Ask the real surface on this triangle's side of the edge. Its own flat normal would be
                // wrong for the small triangles that bridge an edge running diagonally through the grid.
                const uint32_t* q = &tri[*c / 3 * 3];
                vec3 mid = (pos[q[0]] + pos[q[1]] + pos[q[2]]) / 3.f, at = pos[v] + (mid - pos[v]) * 0.6f;
                vec3 n = f.gradient(at, h * 0.02f) * (length(fn[*c / 3]) + 1e-12f), u = normalize(n);
                Group* g = nullptr;
                for (auto& k : groups) if (dot(k.rep, u) > cosA) { g = &k; break; }
                if (!g) {
                    uint32_t id = uint32_t(v);
                    if (!groups.empty()) { id = uint32_t(pos.size()); pos.push_back(pos[v]); nrm.push_back({}); have.push_back(1); }
                    groups.push_back({u, {}, id});
                    g = &groups.back();
                }
                g->sum += n;
                m.indices[*c] = g->id;
            }
            if (groups.size() > 1) { have[v] = 1; for (auto& g : groups) nrm[g.id] = normalize(g.sum); }
        }
    }
    m.vertices.resize(pos.size());
    auto one = [&](int i) {
        vec3 n = !have.empty() && have[i] ? nrm[i] : f.gradient(pos[i], h * 0.25f);
        m.vertices[i] = makeVertex(pos[i], n, f.material ? f.material(pos[i], n) : Material{});
    };
    if (parallel) Jobs::get().parallelFor(int(pos.size()), 512, one); else for (int i = 0; i < int(pos.size()); i++) one(i);
    return m;
}
} // namespace

// ===== entry points ==========================================================
MeshData polygonize(const Field& f, vec3 origin, ivec3 cells, float h, const MeshSettings& s, MeshStats* stats) {
    MeshStats local, &st = stats ? *stats : local;
    st = {};
    auto t = Clock::now();
    if (s.mesher == Mesher::GreedyVoxels) {
        Grid g = sampleGrid(f, origin - vec3(h * 0.5f), {cells.x + 1, cells.y + 1, cells.z + 1}, h, s, st);
        st.sampleMs = msSince(t); t = Clock::now();
        MeshData m;
        if (g.any) m = meshVoxels(f, g);
        st.meshMs = msSince(t);
        return m;
    }
    bool dual = s.mesher == Mesher::SurfaceNets || s.mesher == Mesher::DualContouring;
    if (dual) { origin -= vec3(h); cells = {cells.x + 1, cells.y + 1, cells.z + 1}; } // one cell of overlap joins chunks up
    Grid g = sampleGrid(f, origin, cells, h, s, st);
    st.sampleMs = msSince(t); t = Clock::now();
    if (!g.any) return {};
    Raw r = dual ? meshDual(f, g, s.mesher == Mesher::DualContouring)
                 : meshPrimal(f, g, s.mesher == Mesher::MarchingCubes ? cubesTable() : tetsTable());
    st.meshMs = msSince(t); t = Clock::now();
    if (r.tri.empty()) return {};
    if (s.simplify > 0) {
        simplifyRaw(r, s.simplify * h, origin + vec3(float(cells.x), float(cells.y), float(cells.z)) * (h * 0.5f));
        st.simplifyMs = msSince(t); t = Clock::now();
    }
    MeshData m = finish(f, r, h, s.mesher == Mesher::DualContouring, s.creaseAngle, s.parallel);
    st.finishMs = msSince(t);
    return m;
}

static void fit(AABB b, int res, vec3& origin, ivec3& cells, float& h) {
    vec3 e = b.hi - b.lo;
    h = std::max(e.x, std::max(e.y, e.z)) / float(res);
    b.lo -= vec3(h); b.hi += vec3(h);
    e = b.hi - b.lo;
    cells = {int(std::ceil(e.x / h)), int(std::ceil(e.y / h)), int(std::ceil(e.z / h))};
    origin = b.lo;
}
MeshData polygonize(const Field& f, AABB b, int res, const MeshSettings& s, MeshStats* stats) {
    vec3 o; ivec3 c; float h;
    fit(b, res, o, c, h);
    return polygonize(f, o, c, h, s, stats);
}

MeshQuality measure(const MeshData& m, const Field& f, float h) {
    MeshQuality q;
    double sum = 0, area = 0, ang = 0;
    std::map<std::array<int64_t, 3>, uint32_t> ids; // weld by position so split normals do not count as holes
    std::vector<uint32_t> weld(m.vertices.size());
    for (size_t i = 0; i < m.vertices.size(); i++) {
        vec3 p = m.vertices[i].p;
        float s = 4096 / h;
        weld[i] = ids.try_emplace({std::llround(p.x * s), std::llround(p.y * s), std::llround(p.z * s)}, uint32_t(ids.size())).first->second;
    }
    std::unordered_map<uint64_t, int> balance;
    for (size_t t = 0; t < m.indices.size(); t += 3) {
        const Vertex* v[3];
        for (int k = 0; k < 3; k++) {
            v[k] = &m.vertices[m.indices[t + k]];
            uint32_t a = weld[m.indices[t + k]], b = weld[m.indices[t + (k + 1) % 3]];
            if (a != b) balance[uint64_t(std::min(a, b)) << 32 | std::max(a, b)] += a < b ? 1 : -1;
        }
        float w = length(cross(v[1]->p - v[0]->p, v[2]->p - v[0]->p));
        const float bary[4][3] = {{1 / 3.f, 1 / 3.f, 1 / 3.f}, {.6f, .2f, .2f}, {.2f, .6f, .2f}, {.2f, .2f, .6f}};
        for (auto& b : bary) {
            vec3 p = v[0]->p * b[0] + v[1]->p * b[1] + v[2]->p * b[2];
            vec3 n = normalize(unpackNormal(v[0]->n) * b[0] + unpackNormal(v[1]->n) * b[1] + unpackNormal(v[2]->n) * b[2]);
            float d = std::fabs(f.dist(p));
            sum += d * w; area += w;
            q.maxError = std::max(q.maxError, d);
            ang += std::acos(clamp(dot(n, f.gradient(p, h * 0.05f)), -1, 1)) * 180 / PI * w;
        }
    }
    if (area > 0) { q.meanError = float(sum / area); q.normalError = float(ang / area); }
    for (auto& [k, b] : balance) q.openEdges += b != 0;
    return q;
}

const char* goalName(Goal g) { static const char* n[] = {"Speed", "Fewest triangles", "Accuracy", "Balanced"}; return n[int(g)]; }

std::vector<BenchRow> benchmark(const Field& f, AABB bounds, int res, Goal goal, int* best, int repeats) {
    vec3 o; ivec3 c; float h;
    fit(bounds, res, o, c, h);
    std::vector<BenchRow> rows;
    for (int i = 0; i <= int(Mesher::Count); i++) {
        BenchRow r;
        bool extra = i == int(Mesher::Count);
        r.settings.mesher = extra ? Mesher::DualContouring : Mesher(i);
        if (extra) r.settings.simplify = 0.05f;
        r.name = std::string(mesherName(r.settings.mesher)) + (extra ? " + simplify" : "");
        MeshData m;
        for (int k = 0; k < repeats; k++) { MeshStats st; m = polygonize(f, o, c, h, r.settings, &st); if (!k || st.totalMs() < r.stats.totalMs()) r.stats = st; }
        r.tris = m.triangles();
        r.quality = measure(m, f, h);
        rows.push_back(r);
    }
    // Each measurement is scored relative to the best result, so 1 is ideal. Voxels are left out
    // of the vote: they are a different look rather than an approximation of the same surface.
    float ms = 1e30f, tris = 1e30f, err = 1e30f;
    auto e = [&](const BenchRow& r) { return r.quality.meanError + h * 1e-4f; };
    for (auto& r : rows) if (r.settings.mesher != Mesher::GreedyVoxels) { ms = std::min(ms, r.stats.totalMs()); tris = std::min(tris, float(r.tris)); err = std::min(err, e(r)); }
    const float w[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1 / 3.f, 1 / 3.f, 1 / 3.f}};
    int win = -1;
    for (size_t i = 0; i < rows.size(); i++) {
        auto& r = rows[i];
        if (r.settings.mesher == Mesher::GreedyVoxels || !r.tris) continue;
        const float* k = w[int(goal)];
        r.score = std::pow(ms / r.stats.totalMs(), k[0]) * std::pow(tris / float(r.tris), k[1]) * std::pow(err / e(r), k[2]);
        if (win < 0 || r.score > rows[win].score) win = int(i);
    }
    if (best) *best = win;
    return rows;
}

// ===== direct generators =====================================================
MeshData makeBox(vec3 h, const Material& mat) {
    MeshData m;
    for (int ax = 0; ax < 3; ax++) for (int s = -1; s <= 1; s += 2) {
        vec3 n, u, v; n[ax] = float(s); u[(ax + 1) % 3] = 1; v[(ax + 2) % 3] = float(s);
        n = n * h; u = u * h; v = v * h;
        m.quad(n - u - v, n + u - v, n + u + v, n - u + v, mat);
    }
    return m;
}
MeshData makeIcosphere(int sub, float radius, const Material& mat) {
    const float t = (1 + std::sqrt(5.f)) / 2;
    std::vector<vec3> p = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    std::vector<uint32_t> idx = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                                 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (auto& v : p) v = normalize(v);
    for (int s = 0; s < sub; s++) {
        std::unordered_map<uint64_t, uint32_t> mid;
        std::vector<uint32_t> out;
        auto m = [&](uint32_t a, uint32_t b) {
            auto [it, fresh] = mid.try_emplace(uint64_t(std::min(a, b)) << 32 | std::max(a, b), uint32_t(p.size()));
            if (fresh) p.push_back(normalize(p[a] + p[b]));
            return it->second;
        };
        for (size_t i = 0; i < idx.size(); i += 3) {
            uint32_t a = idx[i], b = idx[i + 1], c = idx[i + 2], ab = m(a, b), bc = m(b, c), ca = m(c, a);
            for (uint32_t k : {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca}) out.push_back(k);
        }
        idx.swap(out);
    }
    MeshData m;
    for (vec3 v : p) m.vertices.push_back(makeVertex(v * radius, v, mat));
    m.indices = std::move(idx);
    return m;
}
MeshData makePlane(float half, int seg, const Material& mat) {
    MeshData m;
    for (int z = 0; z <= seg; z++) for (int x = 0; x <= seg; x++)
        m.vertices.push_back(makeVertex({half * (2.f * x / seg - 1), 0, half * (2.f * z / seg - 1)}, {0, 1, 0}, mat));
    for (int z = 0; z < seg; z++) for (int x = 0; x < seg; x++) {
        uint32_t a = uint32_t(z * (seg + 1) + x), b = a + 1, c = a + seg + 1, d = c + 1;
        for (uint32_t k : {a, c, b, b, c, d}) m.indices.push_back(k);
    }
    return m;
}
} // namespace facet
