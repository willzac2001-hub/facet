#include "bench.h"
#include "geometry.h"
#include "jobs.h"
#include "sdf.h"
#include <cstdio>

namespace facet {
int runBench(int res) {
    using namespace sdf;
    struct Shape { const char* name; Field f; AABB b; };
    auto mk = [](std::function<float(vec3)> d, float lip = 1) { Field f; f.dist = std::move(d); f.lipschitz = lip; return f; };
    Shape shapes[] = {
        {"Sphere (smooth)", mk([](vec3 p) { return sphere(p, 1); }), {{-1, -1, -1}, {1, 1, 1}}},
        {"Machined block (sharp edges)", mk([](vec3 p) { p = rotY(p, .4f); float d = box(p, {.9f, .5f, .7f}); d = subtract(d, cylinder(p, .35f, 2)); return subtract(d, box(p - vec3(.9f, .5f, 0), {.35f, .2f, .4f})); }), {{-1.2f, -.6f, -1.1f}, {1.2f, .6f, 1.1f}}},
        {"Gyroid (thin, complex)", mk([](vec3 p) { return intersect(sphere(p, 1), gyroid(p, 9, .035f)); }), {{-1, -1, -1}, {1, 1, 1}}},
    };
    int failures = 0;
    printf("%d worker threads + main, %d cells across\n", Jobs::get().workers(), res);
    for (auto& s : shapes) {
        printf("\n%s\n  %-28s %8s %9s %10s %10s %8s %7s %6s\n", s.name, "method", "ms", "triangles", "mean err", "max err", "normal", "sampled", "holes");
        int best = 0;
        auto rows = benchmark(s.f, s.b, res, Goal::Balanced, &best);
        for (size_t i = 0; i < rows.size(); i++) {
            auto& r = rows[i];
            bool vox = r.settings.mesher == Mesher::GreedyVoxels; // T-junctions are expected between merged rectangles
            printf("%c %-28s %8.1f %9zu %10.5f %10.5f %7.1f` %6.1f%% %6s\n", int(i) == best ? '*' : ' ', r.name.c_str(), r.stats.totalMs(), r.tris, r.quality.meanError, r.quality.maxError,
                   r.quality.normalError, 100.0 * double(r.stats.fieldSamples) / double(r.stats.gridSamples), vox ? "n/a" : std::to_string(r.quality.openEdges).c_str());
            if (!vox && r.quality.openEdges) failures++;
        }
        for (int g = 0; g < int(Goal::Count) - 1; g++) {
            int w = 0; float bs = -1;
            for (size_t i = 0; i < rows.size(); i++) { auto& r = rows[i]; if (r.settings.mesher == Mesher::GreedyVoxels) continue;
                float v = g == 0 ? 1 / r.stats.totalMs() : g == 1 ? 1.f / float(r.tris) : 1 / (r.quality.meanError + 1e-9f); if (v > bs) bs = v, w = int(i); }
            printf("  best for %-17s %s\n", goalName(Goal(g)), rows[w].name.c_str());
        }
    }
    // Self tests: sparse == dense, and chunks meet exactly.
    printf("\nself test\n");
    for (int i = 0; i < int(Mesher::Count); i++) {
        MeshSettings a; a.mesher = Mesher(i); a.creaseAngle = 180;
        MeshSettings b = a; b.sparse = false;
        const Field& f = shapes[1].f; float h = 0.05f; vec3 o(-1.6f, -1.6f, -1.6f);
        MeshData whole = polygonize(f, o, {64, 64, 64}, h, a), dense = polygonize(f, o, {64, 64, 64}, h, b), joined;
        for (int c = 0; c < 8; c++) joined.append(polygonize(f, o + vec3(float(c & 1), float(c >> 1 & 1), float(c >> 2)) * (32 * h), {32, 32, 32}, h, a), mat4());
        bool same = whole.indices == dense.indices, sealed = i == int(Mesher::GreedyVoxels) || measure(joined, f, h).openEdges == 0;
        double vol = 0; for (size_t t = 0; t < whole.indices.size(); t += 3) vol += dot(whole.vertices[whole.indices[t]].p, cross(whole.vertices[whole.indices[t + 1]].p, whole.vertices[whole.indices[t + 2]].p)) / 6;
        printf("  %-20s skipping empty space changes nothing: %s   chunks join: %s   faces outward: %s\n", mesherName(Mesher(i)), same ? "ok" : "FAIL", sealed ? "ok" : "FAIL", vol > 0 ? "ok" : "FAIL");
        failures += !same + !sealed + !(vol > 0);
    }
    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures;
}
} // namespace facet
