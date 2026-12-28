// Facet - vector maths, noise and frustum helpers. Header only, no dependencies.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace facet {
constexpr float PI = 3.14159265358979f;

struct vec2 { float x = 0, y = 0; };
struct vec3 {
    float x = 0, y = 0, z = 0;
    constexpr vec3() = default;
    constexpr explicit vec3(float s) : x(s), y(s), z(s) {}
    constexpr vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    float& operator[](int i) { return (&x)[i]; }
    float operator[](int i) const { return (&x)[i]; }
};
struct vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    constexpr vec4() = default;
    constexpr vec4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
    constexpr vec4(vec3 v, float d) : x(v.x), y(v.y), z(v.z), w(d) {}
    vec3 xyz() const { return {x, y, z}; }
};
struct ivec3 {
    int x = 0, y = 0, z = 0;
    bool operator==(const ivec3& o) const { return x == o.x && y == o.y && z == o.z; }
};

inline vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline vec3 operator-(vec3 a, vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline vec3 operator-(vec3 a) { return {-a.x, -a.y, -a.z}; }
inline vec3 operator*(vec3 a, vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline vec3 operator*(vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline vec3 operator*(float s, vec3 a) { return a * s; }
inline vec3 operator/(vec3 a, float s) { return a * (1.0f / s); }
inline vec3& operator+=(vec3& a, vec3 b) { return a = a + b; }
inline vec3& operator-=(vec3& a, vec3 b) { return a = a - b; }
inline vec3& operator*=(vec3& a, float s) { return a = a * s; }
inline float dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline vec3 cross(vec3 a, vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(vec3 a) { return std::sqrt(dot(a, a)); }
inline float length(float x, float y) { return std::sqrt(x * x + y * y); }
inline vec3 normalize(vec3 a) { float l = length(a); return l > 1e-20f ? a / l : vec3(0, 1, 0); }
inline vec3 abs(vec3 a) { return {std::fabs(a.x), std::fabs(a.y), std::fabs(a.z)}; }
inline vec3 min(vec3 a, vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline vec3 max(vec3 a, vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline float clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float sq(float v) { return v * v; }
inline float saturate(float v) { return clamp(v, 0, 1); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline vec3 mix(vec3 a, vec3 b, float t) { return a + (b - a) * t; }
// Works with a > b too, which gives a falling edge.
inline float smoothstep(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }

// ---- matrices (column major, right handed, GL clip space) -------------------
struct mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float& at(int col, int row) { return m[col * 4 + row]; }
    float at(int col, int row) const { return m[col * 4 + row]; }
};
inline mat4 operator*(const mat4& a, const mat4& b) {
    mat4 r;
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 4; i++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a.at(k, i) * b.at(c, k);
            r.at(c, i) = s;
        }
    return r;
}
inline vec4 operator*(const mat4& a, vec4 v) {
    float in[4] = {v.x, v.y, v.z, v.w}, o[4];
    for (int i = 0; i < 4; i++) o[i] = a.at(0, i) * in[0] + a.at(1, i) * in[1] + a.at(2, i) * in[2] + a.at(3, i) * in[3];
    return {o[0], o[1], o[2], o[3]};
}
inline mat4 perspective(float fovY, float aspect, float n, float f) {
    mat4 r;
    float t = 1.0f / std::tan(fovY * 0.5f);
    r.at(0, 0) = t / aspect; r.at(1, 1) = t;
    r.at(2, 2) = (f + n) / (n - f); r.at(2, 3) = -1;
    r.at(3, 2) = 2 * f * n / (n - f); r.at(3, 3) = 0;
    return r;
}
inline mat4 ortho(float r, float t, float n, float f) {
    mat4 m;
    m.at(0, 0) = 1 / r; m.at(1, 1) = 1 / t; m.at(2, 2) = -2 / (f - n); m.at(3, 2) = -(f + n) / (f - n);
    return m;
}
inline mat4 lookAt(vec3 eye, vec3 target, vec3 up) {
    vec3 f = normalize(target - eye), s = normalize(cross(f, up)), u = cross(s, f);
    mat4 r;
    for (int i = 0; i < 3; i++) { r.at(i, 0) = s[i]; r.at(i, 1) = u[i]; r.at(i, 2) = -f[i]; }
    r.at(3, 0) = -dot(s, eye); r.at(3, 1) = -dot(u, eye); r.at(3, 2) = dot(f, eye);
    return r;
}
inline mat4 inverse(const mat4& a) {
    double t[4][8];
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { t[r][c] = a.at(c, r); t[r][c + 4] = r == c; }
    for (int i = 0; i < 4; i++) {
        int p = i;
        for (int r = i + 1; r < 4; r++) if (std::fabs(t[r][i]) > std::fabs(t[p][i])) p = r;
        for (int c = 0; c < 8; c++) std::swap(t[i][c], t[p][c]);
        double d = 1.0 / t[i][i];
        for (int c = 0; c < 8; c++) t[i][c] *= d;
        for (int r = 0; r < 4; r++) if (r != i) { double k = t[r][i]; for (int c = 0; c < 8; c++) t[r][c] -= k * t[i][c]; }
    }
    mat4 o;
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) o.at(c, r) = float(t[r][c + 4]);
    return o;
}

// ---- bounds & culling -------------------------------------------------------
struct AABB {
    vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
    void add(vec3 p) { lo = min(lo, p); hi = max(hi, p); }
    vec3 center() const { return (lo + hi) * 0.5f; }
    float radius() const { return length(hi - lo) * 0.5f; }
};
struct Frustum {
    vec4 p[6];
    int count = 6;
    // `ignoreNear` keeps shadow casters that sit between the sun and the view.
    static Frustum from(const mat4& m, bool ignoreNear = false) {
        Frustum f;
        auto row = [&](int r) { return vec4(m.at(0, r), m.at(1, r), m.at(2, r), m.at(3, r)); };
        vec4 w = row(3);
        const int order[6][2] = {{0, 1}, {0, -1}, {1, 1}, {1, -1}, {2, -1}, {2, 1}}; // near plane is last
        for (int i = 0; i < 6; i++) {
            vec4 r = row(order[i][0]); float s = float(order[i][1]);
            vec4 q(w.x + s * r.x, w.y + s * r.y, w.z + s * r.z, w.w + s * r.w);
            float l = 1.0f / length(q.xyz());
            f.p[i] = {q.x * l, q.y * l, q.z * l, q.w * l};
        }
        f.count = ignoreNear ? 5 : 6;
        return f;
    }
    bool sphere(vec3 c, float r) const {
        for (int i = 0; i < count; i++) if (dot(p[i].xyz(), c) + p[i].w < -r) return false;
        return true;
    }
};

// ---- hashing & noise --------------------------------------------------------
inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; return x ^ (x >> 16); }
inline uint32_t hash3i(int x, int y, int z) { return hash32(uint32_t(x) * 73856093U ^ uint32_t(y) * 19349663U ^ uint32_t(z) * 83492791U); }

struct Rng { // tiny deterministic generator
    uint32_t s;
    explicit Rng(uint32_t seed = 1) : s(hash32(seed + 0x9e3779b9U)) {}
    uint32_t next() { s += 0x9e3779b9U; return hash32(s); }
    float f() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * f(); }
    vec3 dir() { float z = range(-1, 1), a = range(0, 2 * PI), r = std::sqrt(std::max(0.f, 1 - z * z)); return {r * std::cos(a), z, r * std::sin(a)}; }
};

// Gradient noise, roughly -1..1
inline float noise(vec3 p) {
    float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    int X = int(fx), Y = int(fy), Z = int(fz);
    float x = p.x - fx, y = p.y - fy, z = p.z - fz;
    auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    float u = fade(x), v = fade(y), w = fade(z);
    auto g = [&](int i, int j, int k) {
        uint32_t h = hash3i(X + i, Y + j, Z + k) & 15;
        float a = x - i, b = y - j, c = z - k;
        float q = h < 8 ? a : b, r = h < 4 ? b : (h == 12 || h == 14) ? a : c;
        return ((h & 1) ? -q : q) + ((h & 2) ? -r : r);
    };
    return mix(mix(mix(g(0, 0, 0), g(1, 0, 0), u), mix(g(0, 1, 0), g(1, 1, 0), u), v),
               mix(mix(g(0, 0, 1), g(1, 0, 1), u), mix(g(0, 1, 1), g(1, 1, 1), u), v), w);
}
inline float fbm(vec3 p, int octaves) {
    float s = 0, a = 0.5f;
    for (int i = 0; i < octaves; i++) { s += a * noise(p); p = p * 2.03f + vec3(17.3f, 5.1f, 9.7f); a *= 0.5f; }
    return s;
}
inline float ridged(vec3 p, int octaves) {
    float s = 0, a = 0.5f, w = 1;
    for (int i = 0; i < octaves; i++) { float n = 1 - std::fabs(noise(p)); n *= n; s += a * n * w; w = saturate(n * 1.6f); p = p * 2.07f + vec3(3.1f, 11.7f, 7.9f); a *= 0.5f; }
    return s;
}
} // namespace facet
