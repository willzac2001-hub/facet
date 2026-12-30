// Facet - deferred HDR renderer (OpenGL 3.3 core, so it runs on practically any PC).
#pragma once
#include "geometry.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace facet {

struct Camera {
    vec3 pos{0, 2, 8};
    float yaw = 0, pitch = 0, fov = 60; // degrees; yaw 0 looks down -Z
    float zNear = 0.15f, zFar = 6000;
    vec3 forward() const { float y = yaw * PI / 180, p = pitch * PI / 180; return {std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p)}; }
    void lookAtPoint(vec3 t) { vec3 d = normalize(t - pos); pitch = std::asin(clamp(d.y, -1, 1)) * 180 / PI; yaw = std::atan2(d.x, -d.z) * 180 / PI; }
};

enum class SkyMode { Atmosphere, Space, Gradient };

// Everything about the look of a scene that is not geometry.
struct Environment {
    SkyMode sky = SkyMode::Atmosphere;
    float sunElevation = 35, sunAzimuth = 40; // degrees
    float sunIntensity = 1;
    vec3 sunTint{1, 1, 1};
    float clouds = 0.45f, cloudSeed = 1;      // coverage 0..1
    float skyBrightness = 1;
    vec3 zenith{0.02f, 0.02f, 0.06f}, horizon{0.3f, 0.1f, 0.25f}; // space nebula / gradient colours
    vec3 planetDir{0, 0, 0}; float planetSize = 0; // angular radius in degrees
    float fogDensity = 0.0008f, fogFalloff = 0.02f, fogBase = 0, fogForward = 0.7f, fogDistance = 500;
    vec3 fogTint{1, 1, 1};
    bool water = false;
    float waterHeight = 0, waves = 1, waterClarity = 9;
    vec3 waterColor{0.03f, 0.22f, 0.26f};
    float wetness = 0;
    float exposure = 1, bloom = 0.05f, saturation = 1.08f, vignette = 0.35f;
    bool skyOverFrames = false; // for a moving sun: rebuild the sky a strip at a time instead of all at once
    float shadowDistance = 260;
    bool shadows = true;
    float shadowSoft = 0; // metres of blur along shadow edges, on top of the usual sharp ones
    vec3 treeline{0, 0, 0}; float treeHeight = 0; // what shiny car paint and glass reflect along the horizon outdoors
    struct Room { // indoors: a box with strip lights that light the scene and show up in every reflection
        bool on = false; vec3 lo{-5, 0, -5}, hi{5, 3, 5}, wall{0.3f, 0.3f, 0.3f}, band{0.1f, 0.1f, 0.1f}, floor{0.1f, 0.1f, 0.1f}, ceiling{0.2f, 0.2f, 0.2f}, light{1, 1, 1};
        float bandTop = 0, spacing = 2, halfWidth = 0.1f, halfLength = 2, lampY = 2.9f, middle = 0; int rows = 3;
    } room;
    vec3 sunDir() const { float e = sunElevation * PI / 180, a = sunAzimuth * PI / 180; return {std::cos(e) * std::sin(a), std::sin(e), -std::cos(e) * std::cos(a)}; }
};

struct Quality {
    float renderScale = 1;
    int shadowSize = 2048, shadowTaps = 12, reflectionSteps = 40, fogSteps = 28, aoSamples = 12, skyWidth = 2048, cloudSteps = 48;
    static Quality preset(int level); // 0 low .. 3 ultra
    static const char* name(int level);
};

struct Instance { // 3x4 row-major transform plus per-copy variation
    vec4 r0{1, 0, 0, 0}, r1{0, 1, 0, 0}, r2{0, 0, 1, 0};
    uint32_t tint = 0xffffffff; // RGB multiplies colour, A scales emission
    float phase = 0;            // fraction: offsets wind animation. Whole part: how dissolved it is, see fade()
    void fade(float keep, bool others = false) { phase = phase - float(int(phase)) + float(std::min(31, std::max(1, int(keep * 32)))) + (others ? 32.f : 0.f); } // others: the pixels that keep left out
    static Instance make(vec3 pos, float scale = 1, float yaw = 0, vec3 tint = {1, 1, 1}, float glow = 1);
    static Instance make(vec3 pos, vec3 axisX, vec3 axisY, vec3 axisZ, vec3 tint = {1, 1, 1}, float glow = 1);
};

struct Mesh {
    struct Lod { uint32_t offset = 0, count = 0; };
    unsigned vao = 0, vbo = 0, ibo = 0, indexType = 0;
    std::vector<Lod> lods;
    vec3 center; float radius = 0, detail = 1; // detail below 1 switches to simpler levels sooner
    Mesh() = default;
    Mesh(const Mesh&) = delete;
    ~Mesh();
};
using MeshRef = std::shared_ptr<Mesh>;

struct PointLight { vec3 pos; float radius = 10; vec3 color{1, 1, 1}; float glow = 0; vec3 dir; float beam = 0; }; // glow: visible halo in the air. beam: 0 all round, 1 dipped headlight, 2 main beam, 3 street lamp, all pointing along dir

struct RenderStats {
    size_t triangles = 0, shadowTriangles = 0, drawCalls = 0, instances = 0, instancesTotal = 0;
    std::vector<std::pair<std::string, float>> gpuMs;
};

class Renderer {
public:
    bool init(const std::string& shaderDir);
    void shutdown();
    bool reloadShaders();
    void resize(int w, int h);
    void setQuality(const Quality& q);
    void setScale(float s) { if (std::fabs(s - q_.renderScale) < 0.004f) return; q_.renderScale = s; if (winW_) makeTargets(); } // resolution of the 3D view, 1 = the window's
    float scale() const { return q_.renderScale; }
    std::string card() const; // name of the graphics card

    MeshRef createMesh(const MeshData& m) { return createMesh(std::vector<const MeshData*>{&m}); }
    MeshRef createMesh(const std::vector<const MeshData*>& lods); // detailed first; picked by size on screen

    // Queue things for this frame. Instances are culled and level-of-detailed individually.
    // The instance array must stay alive until render() returns.
    void draw(const MeshRef& m, const Instance* inst, size_t count, bool shadows = true);
    void draw(const MeshRef& m, const Instance& inst = {}, bool shadows = true);
    void glass(const MeshRef& m, const Instance& i) { if (m) { glass_.push_back({m.get(), nullptr, 0, 1, false, bending == 1 ? 1 : 0}); glassInst_.push_back(i); } } // see-through and reflecting; colour alpha is how much of it is there
    // Bending: whatever is drawn while `bending` is 1 is bent by this box of numbers. At 2 it is coloured by the fourth number instead.
    int bending = 0;
    void bendData(int nx, int ny, int nz, const float* rgba); // xyz how far each spot moves, in the car's own directions; w how badly it is folded
    void bendFrame(vec3 o, vec3 X, vec3 Y, vec3 Z, vec3 lo, vec3 hi); // where the car is, and which part of it the box covers
    void light(const PointLight& l) { lights_.push_back(l); }

    // Glowing, see-through light added on top of the 3D scene. Colours can go well above 1.
    void glowQuad(const vec3 (&p)[4], const vec3 (&c)[4], const vec2 (&uv)[4]); // brightest at uv 0,0; fades to nothing at +-1
    void glowLine(vec3 a, vec3 b, float width, vec3 color, vec3 eye);
    void glowSprite(vec3 p, float size, vec3 color, vec3 eye);

    // 2D overlay, in window pixels times uiScale, drawn over the 3D view in the order called.
    float uiScale = 1;
    void rect(float x, float y, float w, float h, vec4 color, float round = 0, float soft = 1);
    void line(float x0, float y0, float x1, float y1, float width, vec4 color);
    void circle(float x, float y, float r, vec4 color) { rect(x - r, y - r, r * 2, r * 2, color, r); }
    void clip(float x, float y, float w, float h); // limit what follows to a box; w <= 0 turns it off
    // Draw the 3D view into part of the window (pixels, from the top left). w <= 0: whole window.
    void setViewport(int x, int y, int w, int h);
    int viewX() const { return vx_; }
    int viewY() const { return vy_; }
    int viewW() const { return vw_; }
    int viewH() const { return vh_; }
    void text(float x, float y, const std::string& s, vec4 color = {1, 1, 1, 1}, float scale = 1);

    void render(const Camera& cam, const Environment& env, float time);
    bool screenshot(const std::string& pngPath); // call after render(), before swapping

    bool wireframe = false;
    float detail = 1; // above 1 keeps detailed models further away, below 1 is quicker
    RenderStats stats;
    std::string error;
    int width() const { return winW_; }
    int height() const { return winH_; }

private:
    struct Program { unsigned id = 0; std::map<std::string, int> loc; int at(const char* n); };
    struct Target { unsigned fbo = 0; int w = 0, h = 0; std::vector<unsigned> tex; };
    struct Item { const Mesh* mesh; const Instance* inst; size_t single, count; bool shadows; int bend = 0; };
    struct Batch { const Mesh* mesh; int lod; size_t first, count; bool fading = false; int bend = 0; };
    struct View { std::vector<Batch> batches; };

    bool build(const char* name, const char* file, const char* defines, bool fullscreen, bool gs = false);
    Program& use(const char* name);
    void bind(int unit, const char* sampler, unsigned tex, unsigned target = 0x0DE1);
    void pass(const Target& t);
    void fullscreen();
    void freeTargets();
    void makeTargets();
    void bakeSky(const Environment& e);
    void finishSky(int W);
    void cull(View& v, const mat4& vp, bool shadow, vec3 eye, float pixelScale);
    void drawView(const View& v, bool fading);
    void mark(const char* name);

    std::string dir_;
    std::map<std::string, Program> prog_;
    Program* cur_ = nullptr;
    Quality q_;
    void quad2D(const float (&p)[4][2], const float (&uv)[4][2], vec4 c, vec4 box);
    struct Clip { size_t start; int x, y, w, h; };
    std::vector<Clip> clips_;
    int vx_ = 0, vy_ = 0, vw_ = 0, vh_ = 0, wantV_[4] = {};
    int winW_ = 0, winH_ = 0, w_ = 0, h_ = 0, frame_ = 0;
    unsigned emptyVao_ = 0, frameUbo_ = 0, instVbo_ = 0, depthTex_ = 0, shadowTex_ = 0, shadowFbo_ = 0, lightVao_ = 0, lightVbo_ = 0, atmoTex_ = 0, skyTex_ = 0, skyFbo_ = 0, fontTex_ = 0, textVao_ = 0, textVbo_ = 0, glowVao_ = 0, glowVbo_ = 0;
    Target gbuf_, ao_[2], hdr_[2], fog_, refl_, ldr_;
    std::vector<Target> bloom_;
    MeshRef sphere_;
    std::vector<Item> items_, glass_; std::vector<Instance> glassInst_;
    std::vector<Instance> singles_, stream_;
    std::vector<PointLight> lights_;
    std::vector<float> text_, glow_;
    std::string skyKey_, nextKey_; unsigned nextSky_ = 0; int bakeRow_ = -1, nextW_ = 0;
    unsigned bendTex_ = 0; int bendN_[3] = {}; vec4 bendAxis_[3]; vec3 bendLo_, bendHi_; void bindBend();
    vec4 sh_[9];
    mat4 shadowVP_[4];
    float shadowTexel_[4] = {};
    bool shadowReset_ = true;
    struct Timer { std::vector<unsigned> q; std::vector<const char*> names; } timers_[4];
    std::map<std::string, float> smooth_;
};

bool writePNG(const std::string& path, int w, int h, const std::vector<uint8_t>& rgb);
} // namespace facet
