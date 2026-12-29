// Facet - very large outdoor worlds: ground you can see for miles, and forests of millions of trees.
//
// Landscape: a height function becomes tiles of polygons, fine near the camera and coarse far away. Tiles are
//            made in the background when needed and dropped when not. Tiles behind hills are skipped.
// Forest:    near trees are drawn one by one. Further off, a whole patch of forest is merged into one solid made
//            of voxels and drawn as a single object; patches double in size with distance. The patches are also
//            built on the fly, so nothing is stored on disk.
#pragma once
#include "geometry.h"
#include "renderer.h"
#include <atomic>
#include <map>
#include <memory>
#include <mutex>

namespace facet {

class Landscape {
public:
    struct Settings {
        std::function<float(float x, float z)> height;       // must be safe to call from several threads
        std::function<Material(vec3 p, vec3 n)> material;
        float size = 4096;   // the world is a square this wide, centred on 0,0
        float cell = 1.25f;  // size of the finest polygons
        int cells = 48;      // polygons along the side of a tile
    };
    struct Stats { int drawn = 0, hidden = 0, building = 0, kept = 0; };
    void start(const Settings& s);
    void draw(Renderer& r, const Camera& cam, float detail = 1); // detail: 0.5 is quicker, 2 is finer
    bool ready() const;
    bool hidden(vec3 centre, float radius, float top) const;     // is this behind a hill, seen from the camera?
    Stats stats;
    ~Landscape();

private:
    struct Shared { std::mutex m; std::vector<std::pair<uint64_t, MeshData>> done; std::atomic<bool> stop{false}; std::atomic<int> busy{0}; };
    struct Tile { MeshRef mesh; int used = 0; bool asked = false; float lo = 0, hi = 0; };
    static uint64_t key(int level, int x, int z) { return uint64_t(level) << 48 | uint64_t(uint32_t(x)) << 24 | uint64_t(uint32_t(z)); }
    static MeshData build(const Settings& s, int level, int x, int z, int levels);
    void visit(int level, int x, int z);
    void horizon(vec3 eye);
    Settings s_; int levels_ = 0, frame_ = 0; std::shared_ptr<Shared> sh_;
    std::map<uint64_t, Tile> tiles_; std::vector<std::pair<float, uint64_t>> wanted_;
    Renderer* r_ = nullptr; vec3 eye_; float detail_ = 1; Frustum view_;
    static constexpr int Rays = 256, Steps = 72; std::vector<float> rough_, rise_; int roughN_ = 0; float roughCell_ = 16; vec3 risenAt_{1e9f, 0, 0};
};

struct TreeKind { MeshRef mesh; float radius, height, low; bool cone; vec3 leaf; }; // crown radius, total height, height where the crown starts
struct Tree { vec3 pos; float scale, yaw; int kind; vec3 tint; };

class Forest {
public:
    struct Settings {
        std::vector<TreeKind> kinds;
        // Add the trees that stand in the square from x,z. With every > 1, only add one in `every` (for far away).
        // Must always give the same trees for the same square, and be safe to call from several threads.
        std::function<void(float x, float z, float size, int every, std::vector<Tree>& out)> plant;
        float size = 4096, tile = 64, reach = 190; // reach: how far trees are drawn one by one
        float voxel = 1.6f;
        bool merge = true;                          // false: nothing beyond reach (grass)
        bool shadows = true;
    };
    struct Stats { int trees = 0, patches = 0, hidden = 0, building = 0; size_t patchTriangles = 0; };
    void start(const Settings& s);
    void draw(Renderer& r, const Camera& cam, const Landscape* hills = nullptr, float detail = 1);
    bool ready() const { return first_; }
    Stats stats;
    ~Forest();

private:
    struct Result { uint64_t key; MeshData mesh; std::vector<std::vector<Instance>> near; float lo, hi; };
    struct Shared { std::mutex m; std::vector<Result> done; std::atomic<bool> stop{false}; std::atomic<int> busy{0}; };
    struct Patch { MeshRef mesh; std::vector<std::vector<Instance>> near, shown; bool hasMesh = false, hasNear = false, askMesh = false, askNear = false; int used = 0; float lo = 0, hi = 0; size_t tris = 0; };
    static uint64_t key(int level, int x, int z) { return uint64_t(level) << 48 | uint64_t(uint32_t(x)) << 24 | uint64_t(uint32_t(z)); }
    static Result build(const Settings& s, int level, int x, int z, bool near);
    void visit(int level, int x, int z);
    Settings s_; int levels_ = 0, frame_ = 0; bool first_ = false; std::shared_ptr<Shared> sh_; std::map<uint64_t, Patch> patches_;
    std::vector<std::pair<float, uint64_t>> wanted_; Renderer* r_ = nullptr; const Landscape* hills_ = nullptr; vec3 eye_; float detail_ = 1; Frustum view_;
};

// Ready-made plants. Four levels of detail each; leaves are little polygons, no textures.
TreeKind makeBroadleaf(Renderer& r, uint32_t seed, float height, vec3 leaf, vec3 bark);
TreeKind makePine(Renderer& r, uint32_t seed, float height, vec3 leaf, vec3 bark);
TreeKind makeBush(Renderer& r, uint32_t seed, float height, vec3 leaf);
MeshRef makeGrass(Renderer& r, uint32_t seed, float height, vec3 dry, vec3 fresh);
} // namespace facet
