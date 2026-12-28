// Facet - the small game world that blueprints and exported C++ both run on.
#pragma once
#include "engine.h"
#include "shape.h"
#include <map>

namespace facet {

struct Thing { // one spawned copy of an object
    int id = 0, type = 0;
    vec3 pos, rot, color{1, 1, 1}, vel, spin;
    float scale = 1, glow = 1, gravity = 0, bounce = 0;
    vec3 light; float lightRadius = 0;
    bool dead = false;
};
struct ObjectType { std::string name; MeshRef mesh; AABB box{{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}}; };

class World {
public:
    using Fn = std::function<void()>;
    using Fn1 = std::function<void(int)>;
    using Fn2 = std::function<void(int, int)>;

    // ---- setup
    std::vector<ObjectType> types;
    int object(const std::string& name, const std::function<shape::Sample(vec3)>& f, Mesher m, float detail, float simplify);
    void onStart(Fn f) { start_.push_back(std::move(f)); }
    void onFrame(Fn f) { frame_.push_back(std::move(f)); }
    void onKey(int key, Fn f) { key_.push_back({key, std::move(f)}); }
    void onHeld(int key, Fn f) { held_.push_back({key, std::move(f)}); }
    void onClick(int type, Fn1 f) { click_.push_back({type, std::move(f)}); }
    void onTouch(int a, int b, Fn2 f) { touch_.push_back({a, b, std::move(f), {}}); }
    void onTimer(float seconds, Fn f) { timer_.push_back({std::max(seconds, 0.01f), std::move(f)}); }
    void onMessage(const std::string& name, Fn f) { message_.push_back({name, std::move(f)}); }
    void clearHandlers();

    // ---- running
    Engine* engine = nullptr; // null when simulating without a window
    const Input* input = nullptr;
    void start();             // forget everything and fire the start events
    void step(float dt);
    void draw();
    void reset();

    float time = 0, dt = 0;
    long frames = 0;
    std::map<std::string, float> num;  // variables
    std::map<std::string, vec3> vec;
    std::map<std::string, int> obj;
    std::vector<Thing> things;
    Environment env;
    std::vector<std::string> log;      // shown by the editor

    // ---- actions
    int spawn(int type, vec3 pos, float scale, vec3 color);
    void destroy(int id) { if (Thing* t = find(id)) t->dead = true; }
    void destroyAll(int type) { for (auto& t : things) if (t.type == type) t.dead = true; }
    void setPosition(int id, vec3 p) { if (Thing* t = find(id)) t->pos = p; }
    void moveBy(int id, vec3 v) { if (Thing* t = find(id)) t->pos += v; }
    void setRotation(int id, vec3 r) { if (Thing* t = find(id)) t->rot = r; }
    void rotateBy(int id, vec3 r) { if (Thing* t = find(id)) t->rot += r; }
    void setScale(int id, float s) { if (Thing* t = find(id)) t->scale = s; }
    void setColor(int id, vec3 c, float glow) { if (Thing* t = find(id)) { t->color = c; t->glow = glow; } }
    void setVelocity(int id, vec3 v) { if (Thing* t = find(id)) t->vel = v; }
    void setSpin(int id, vec3 v) { if (Thing* t = find(id)) t->spin = v; }
    void push(int id, vec3 v) { if (Thing* t = find(id)) t->vel += v; }
    void setPhysics(int id, float gravity, float bounce) { if (Thing* t = find(id)) { t->gravity = gravity; t->bounce = bounce; } }
    void attachLight(int id, vec3 color, float brightness, float radius) { if (Thing* t = find(id)) { t->light = color * brightness; t->lightRadius = radius; } }
    void setCamera(vec3 pos, vec3 target, float fov) { camPos_ = pos; camTarget_ = target; fov_ = clamp(fov, 10, 120); hasCam_ = true; }
    void setSun(float height, float direction, float brightness) { env.sunElevation = std::round(height * 2) / 2; env.sunAzimuth = std::round(direction * 2) / 2; env.sunIntensity = brightness; }
    void setSky(int kind, float clouds); // 0 day, 1 space, 2 neon night, 3 studio
    void setGround(bool show, vec3 color, float rough) { ground_ = show; groundColor_ = color; groundRough_ = rough; }
    void setWater(bool show, float height, float waves) { env.water = show; env.waterHeight = height; env.waves = waves; }
    void setFog(float amount) { env.fogDensity = std::max(0.f, amount) * 0.01f; }
    void setLook(float exposure, float bloom, float saturation) { env.exposure = exposure; env.bloom = bloom; env.saturation = saturation; }
    void label(const std::string& slot, const std::string& text, float number, bool showNumber, float x, float y, float size, vec3 color);
    void print(const std::string& text, float number, bool showNumber);
    void sendMessage(const std::string& name);
    void after(float seconds, Fn f) { later_.push_back({time + seconds, std::move(f)}); }
    void restart() { wantRestart_ = true; }
    bool once(int key) { return !flags_[key]++; }
    bool flip(int key) { return flags_[key]++ % 2 == 0; }

    // ---- questions
    Thing* find(int id);
    vec3 position(int id) { Thing* t = find(id); return t ? t->pos : vec3(); }
    vec3 rotation(int id) { Thing* t = find(id); return t ? t->rot : vec3(); }
    vec3 velocity(int id) { Thing* t = find(id); return t ? t->vel : vec3(); }
    float scaleOf(int id) { Thing* t = find(id); return t ? t->scale : 0; }
    bool exists(int id) { return find(id) != nullptr; }
    float count(int type) { float n = 0; for (auto& t : things) n += !t.dead && t.type == type; return n; }
    std::vector<int> all(int type) { std::vector<int> r; for (auto& t : things) if (!t.dead && t.type == type) r.push_back(t.id); return r; }
    int nearest(int type, vec3 p);
    bool keyDown(int k) const { return input && k > 0 && k < 512 && input->down[k]; }
    vec3 moveInput() const;          // WASD or arrows as a direction on the ground
    vec3 mouseOnGround(float height) const;
    vec3 cameraPos() const { return camPos_; }
    float random(float a, float b) { return rng_.range(a, b); }
    float recall(const std::string& n) const { auto i = num.find(n); return i == num.end() ? 0 : i->second; }
    vec3 recallVec(const std::string& n) const { auto i = vec.find(n); return i == vec.end() ? vec3() : i->second; }
    int recallObj(const std::string& n) const { auto i = obj.find(n); return i == obj.end() ? 0 : i->second; }
    uint32_t fingerprint() const;    // changes if anything in the world differs (used by tests)

    bool hasCamera() const { return hasCam_; }
    vec3 orbitTarget{0, 1, 0}; float orbitYaw = 35, orbitPitch = 18, orbitDist = 9; // used until a camera is set

private:
    AABB boundsOf(const Thing& t) const;
    struct KeyFn { int key; Fn f; };
    struct ClickFn { int type; Fn1 f; };
    struct TouchFn { int a, b; Fn2 f; std::vector<std::pair<int, int>> now; };
    struct TimerFn { float every; Fn f; float left = -1; };
    struct MsgFn { std::string name; Fn f; };
    struct Later { float at; Fn f; };
    struct Label { std::string slot, text; float x, y, size; vec3 color; };
    std::vector<Fn> start_, frame_;
    std::vector<KeyFn> key_, held_;
    std::vector<ClickFn> click_;
    std::vector<TouchFn> touch_;
    std::vector<TimerFn> timer_;
    std::vector<MsgFn> message_;
    std::vector<Later> later_;
    std::vector<Label> labels_;
    std::vector<std::pair<std::string, float>> prints_;
    std::map<int, int> flags_;
    std::vector<std::vector<Instance>> inst_;
    MeshRef groundMesh_; vec3 groundMade_{-1, -1, -1}; float groundMadeRough_ = -1;
    vec3 camPos_{0, 4, 10}, camTarget_{0, 1, 0}, groundColor_{0.2f, 0.21f, 0.23f};
    float fov_ = 55, groundRough_ = 0.45f;
    bool hasCam_ = false, ground_ = true, wantRestart_ = false;
    int nextId_ = 1, depth_ = 0;
    Rng rng_{1};
};

// What exported blueprints derive from.
class WorldDemo : public Demo {
public:
    World w;
    virtual void objects() = 0;
    virtual void events() = 0;
    void init(Engine& e) override { w.engine = &e; w.input = &e.input; objects(); events(); w.start(); }
    void update(Engine&, float dt) override { w.step(dt); w.draw(); }
    bool ownsInput() override { return true; }
};
} // namespace facet
