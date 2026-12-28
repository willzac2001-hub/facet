// Facet - building blocks for solid shapes with colour. Both the blueprint editor and the C++ it
// exports are made of these, so a graph and its exported code always give the same result.
#pragma once
#include "geometry.h"
#include "sdf.h"

namespace facet::shape {
struct Sample { float d = 1e9f; Material m; }; // distance to the surface, and what it is made of

inline Material mixMat(const Material& a, const Material& b, float t) {
    Material m;
    m.color = mix(a.color, b.color, t); m.rough = mix(a.rough, b.rough, t); m.metal = mix(a.metal, b.metal, t);
    m.emissive = mix(a.emissive, b.emissive, t); m.detail = mix(a.detail, b.detail, t);
    return m;
}
inline Sample solid(float d) { return {d, {}}; }
inline Sample paint(Sample s, vec3 color, float rough, float metal, float glow, float detail) {
    s.m.color = max(color, vec3(0)); s.m.rough = saturate(rough); s.m.metal = saturate(metal); s.m.emissive = saturate(glow); s.m.detail = saturate(detail);
    return s;
}
inline Sample unite(const Sample& a, const Sample& b, float blend) {
    if (blend <= 0) return a.d < b.d ? a : b;
    float h = saturate(0.5f + 0.5f * (b.d - a.d) / blend);
    return {mix(b.d, a.d, h) - blend * h * (1 - h), mixMat(b.m, a.m, h)};
}
inline Sample subtract(Sample a, const Sample& b, float blend) { a.d = blend > 0 ? sdf::smoothSubtract(a.d, b.d, blend * 2) : std::max(a.d, -b.d); return a; }
inline Sample intersect(Sample a, const Sample& b, float blend) { a.d = blend > 0 ? -sdf::smoothUnite(-a.d, -b.d, blend * 2) : std::max(a.d, b.d); return a; }
inline Sample morph(const Sample& a, const Sample& b, float t) { return {mix(a.d, b.d, saturate(t)), mixMat(a.m, b.m, saturate(t))}; }
inline Sample grow(Sample s, float r) { s.d -= r; return s; }
inline Sample shell(Sample s, float t) { s.d = std::fabs(s.d) - t; return s; }
inline Sample scaled(Sample s, float k) { s.d *= k; return s; }
inline Sample bumps(Sample s, vec3 p, float size, float height, float octaves, float seed) {
    if (std::fabs(s.d) < std::fabs(height) * 2 + 1) s.d -= height * fbm(p / std::max(size, 0.01f) + vec3(seed * 17.1f), int(clamp(octaves, 1, 6)));
    return s;
}
inline float safeScale(float k) { return std::fabs(k) < 0.01f ? 0.01f : std::fabs(k); }

// These move the point being measured, which moves the shape the opposite way.
inline vec3 turnBack(vec3 p, vec3 deg) { return sdf::rotX(sdf::rotY(sdf::rotZ(p, -deg.z * PI / 180), -deg.y * PI / 180), -deg.x * PI / 180); }
inline vec3 repeat(vec3 p, vec3 count, vec3 gap) {
    for (int i = 0; i < 3; i++) {
        float n = std::max(1.f, std::round(count[i])), g = std::max(gap[i], 0.01f), o = (n - 1) * 0.5f;
        p[i] -= (clamp(std::round(p[i] / g + o), 0, n - 1) - o) * g;
    }
    return p;
}
inline vec3 ring(vec3 p, float count, float radius) {
    float s = 2 * PI / std::max(1.f, std::round(count)), a = std::atan2(p.z, p.x), k = a - s * std::round(a / s), r = length(p.x, p.z);
    return {r * std::cos(k) - radius, p.y, r * std::sin(k)};
}
inline vec3 mirror(vec3 p, int axis) { p[axis] = std::fabs(p[axis]); return p; }
inline vec3 twist(vec3 p, float degPerUnit) { return sdf::rotY(p, p.y * degPerUnit * PI / 180); }

inline float cone(vec3 p, float radius, float height) {
    float s = std::sqrt(radius * radius + height * height), r = length(p.x, p.z);
    return std::max((r * height + (p.y - height * 0.5f) * radius) / s, -p.y - height * 0.5f);
}
inline float prism(vec3 p, float sides, float radius, float halfH) { // 3 = triangle, 6 = hexagon...
    float s = 2 * PI / std::max(3.f, std::round(sides)), a = std::atan2(p.z, p.x), r = length(p.x, p.z);
    return std::max(r * std::cos(a - s * std::floor(a / s + 0.5f)) - radius, std::fabs(p.y) - halfH);
}
inline float terrain(vec3 p, float size, float height, float bump, float seed) {
    float h = height * (0.15f + 1.3f * std::pow(ridged({p.x / bump, seed * 3.7f, p.z / bump}, 5), 2.0f)) * smoothstep(size * 0.5f, size * 0.32f, length(p.x, p.z));
    return std::max((p.y - h) * 0.6f, sdf::box(p + vec3(0, 1, 0), {size * 0.5f, 60, size * 0.5f}));
}

// Maths used by graph nodes.
inline float safeDivide(float a, float b) { return b == 0 ? 0 : a / b; }
inline float remainder(float a, float b) { return b == 0 ? 0 : a - b * std::floor(a / b); }
inline float mapRange(float v, float a, float b, float c, float d) { return mix(c, d, saturate(safeDivide(v - a, b - a))); }
inline bool compare(float a, int how, float b) { bool same = std::fabs(a - b) < 1e-4f; return how == 0 ? a > b : how == 1 ? a < b : how == 2 ? same : !same; }
inline float choose(bool c, float a, float b) { return c ? a : b; }
inline bool both(bool a, bool b) { return a && b; }
inline bool either(bool a, bool b) { return a || b; }
inline vec3 direction(vec3 v) { return dot(v, v) > 1e-12f ? normalize(v) : vec3(); }

// Finds how big the shape is and how fast its distance changes, then meshes it.
struct Built { MeshData mesh; MeshStats stats; AABB box; float cell = 0; bool cropped = false; };
Built build(const std::function<Sample(vec3)>& f, Mesher mesher, float detail, float simplify);
} // namespace facet::shape
