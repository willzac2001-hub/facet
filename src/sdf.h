// Facet - signed distance functions. Negative inside, positive outside.
// Combine these in a lambda to describe a shape, then hand it to any mesher.
#pragma once
#include "vecmath.h"
namespace facet::sdf {
inline float sphere(vec3 p, float r) { return length(p) - r; }
inline float box(vec3 p, vec3 half, float round = 0) {
    vec3 q = abs(p) - half + vec3(round);
    return length(max(q, vec3(0))) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.f) - round;
}
inline float torus(vec3 p, float R, float r) { return length(length(p.x, p.z) - R, p.y) - r; }
inline float cylinder(vec3 p, float r, float halfH) { // along Y
    float dx = length(p.x, p.z) - r, dy = std::fabs(p.y) - halfH;
    return std::min(std::max(dx, dy), 0.f) + length(std::max(dx, 0.f), std::max(dy, 0.f));
}
inline float capsule(vec3 p, vec3 a, vec3 b, float r) {
    vec3 pa = p - a, ba = b - a;
    return length(pa - ba * saturate(dot(pa, ba) / dot(ba, ba))) - r;
}
inline float gyroid(vec3 p, float scale, float thickness) {
    vec3 q = p * scale;
    float g = std::sin(q.x) * std::cos(q.y) + std::sin(q.y) * std::cos(q.z) + std::sin(q.z) * std::cos(q.x);
    return std::fabs(g) / (scale * 1.75f) - thickness;
}
inline float unite(float a, float b) { return std::min(a, b); }
inline float subtract(float a, float b) { return std::max(a, -b); }
inline float intersect(float a, float b) { return std::max(a, b); }
inline float smoothUnite(float a, float b, float k) { float h = std::max(k - std::fabs(a - b), 0.f) / k; return std::min(a, b) - h * h * k * 0.25f; }
inline float smoothSubtract(float a, float b, float k) { return -smoothUnite(-a, b, k); }
inline vec3 rotY(vec3 p, float a) { float c = std::cos(a), s = std::sin(a); return {c * p.x + s * p.z, p.y, -s * p.x + c * p.z}; }
inline vec3 rotX(vec3 p, float a) { float c = std::cos(a), s = std::sin(a); return {p.x, c * p.y - s * p.z, s * p.y + c * p.z}; }
inline vec3 rotZ(vec3 p, float a) { float c = std::cos(a), s = std::sin(a); return {c * p.x - s * p.y, s * p.x + c * p.y, p.z}; }
} // namespace facet::sdf
