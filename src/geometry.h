// Facet - CPU geometry: vertex format, fields, and the interchangeable polygon generators.
#pragma once
#include "vecmath.h"
#include <functional>
#include <string>
#include <vector>

namespace facet {

// 24 bytes: full precision position, everything else packed.
struct Vertex {
    vec3 p;
    uint32_t n;     // 10-10-10-2 signed normalised
    uint32_t color; // RGBA8, square-root encoded; alpha = wind sway amount
    uint32_t mat;   // RGBA8: roughness, metalness, emission, detail
};
static_assert(sizeof(Vertex) == 24);

struct Material {
    vec3 color{0.8f, 0.8f, 0.8f}; // linear
    float rough = 0.6f, metal = 0, emissive = 0, sway = 0; // all 0..1
    float detail = 0;       // procedural surface roughness added in the pixel shader, 0..1
};
uint32_t packNormal(vec3 n);
vec3 unpackNormal(uint32_t n);
uint32_t packColor(vec3 linear, float a = 0);
uint32_t packMaterial(const Material& m);
Vertex makeVertex(vec3 p, vec3 n, const Material& m);

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    size_t triangles() const { return indices.size() / 3; }
    AABB bounds() const;
    void append(const MeshData& o, const mat4& xf);
    void quad(vec3 a, vec3 b, vec3 c, vec3 d, const Material& m); // counter clockwise
};

// A solid described by maths. dist() < 0 is inside.
struct Field {
    std::function<float(vec3)> dist;
    std::function<Material(vec3 p, vec3 n)> material;
    // Upper bound on how fast dist() changes per unit moved. 1 for exact SDFs.
    // Lets the sampler skip empty space. Set 0 if unknown (samples everything).
    float lipschitz = 1;
    vec3 gradient(vec3 p, float eps) const;
};

// The different ways of turning a Field into triangles.
enum class Mesher {
    MarchingCubes,       // triangles per cell from a 256 case table. Smooth, robust, rounds off corners
    MarchingTetrahedra,  // cell split in 6 tetrahedra. No ambiguous cases, but ~2-3x the triangles
    SurfaceNets,         // one averaged vertex per cell. Quick, evenly shaped quads, softest result
    DualContouring,      // one least-squares vertex per cell. Keeps sharp edges and corners
    GreedyVoxels,        // cubes, with coplanar faces merged into big rectangles
    Count
};
const char* mesherName(Mesher m);
const char* mesherSummary(Mesher m);

struct MeshSettings {
    Mesher mesher = Mesher::SurfaceNets;
    float simplify = 0;      // >0: collapse edges while error stays below this many cells (quadric error metric)
    float creaseAngle = 35;  // dual contouring: faces meeting at more than this get a hard edge
    bool sparse = true;      // skip empty bricks using Field::lipschitz
    bool parallel = true;    // turn off when already running inside a job
};
struct MeshStats {
    float sampleMs = 0, meshMs = 0, finishMs = 0, simplifyMs = 0;
    size_t fieldSamples = 0, gridSamples = 0;
    float totalMs() const { return sampleMs + meshMs + finishMs + simplifyMs; }
};

// Mesh the box starting at `origin`, `cells` cubes of size `cellSize` on each axis.
// Neighbouring boxes with the same cellSize and mesher join without cracks.
MeshData polygonize(const Field& f, vec3 origin, ivec3 cells, float cellSize,
                    const MeshSettings& s = {}, MeshStats* stats = nullptr);

// Convenience: fit a box around `bounds` with `res` cells on the longest side.
MeshData polygonize(const Field& f, AABB bounds, int res, const MeshSettings& s = {}, MeshStats* stats = nullptr);

struct MeshQuality {
    float meanError = 0, maxError = 0;   // distance from the triangles to the true surface, world units
    float normalError = 0;               // mean angle between shading normal and true normal, degrees
    size_t openEdges = 0;                // 0 = watertight
};
MeshQuality measure(const MeshData& m, const Field& f, float cellSize);

// Benchmarks every mesher on one shape and scores them for a goal.
enum class Goal { Speed, FewTriangles, Accuracy, Balanced, Count };
const char* goalName(Goal g);
struct BenchRow { std::string name; MeshSettings settings; MeshStats stats; size_t tris = 0; MeshQuality quality; float score = 0; };
std::vector<BenchRow> benchmark(const Field& f, AABB bounds, int res, Goal goal, int* best = nullptr, int repeats = 2);

// Direct (non field) generators
MeshData makeBox(vec3 half, const Material& m);
MeshData makeIcosphere(int subdivisions, float radius, const Material& m);
MeshData makePlane(float half, int segments, const Material& m);
} // namespace facet
