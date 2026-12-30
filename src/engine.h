// Facet - the application layer: window, input, camera, and the Demo interface you write against.
#pragma once
#include "audio.h"
#include "jobs.h"
#include "renderer.h"
#include "sdf.h"
#include "update.h"
#include <cstring>
#include <mutex>

struct GLFWwindow;
namespace facet {

struct Input {
    bool down[512] = {}, hit[512] = {};       // GLFW key codes; `hit` is true for one frame
    bool mouse[3] = {}, click[3] = {};
    bool rep[512] = {};                       // like `hit`, but also repeats while held (for typing)
    std::string typed;                        // characters entered this frame
    // Controller (Xbox layout): buttons are GLFW_GAMEPAD_BUTTON_*, then 15 = left trigger, 16 = right trigger.
    bool padOn = false, pad[17] = {}, padHit[17] = {}; float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0; // lt, rt: how far the triggers are pulled, 0..1
    std::string padName;
    float mx = 0, my = 0, dx = 0, dy = 0, wheel = 0;
    bool key(int k) const { return down[k]; }
    bool pressed(int k) const { return hit[k]; }
};

struct Display { // used by games made with Facet, and saved for them
    int fullscreen = 1, vsync = 1, quality = -1, fps = 60; // quality -1: choose from the graphics card. fps: what automatic resolution aims for
    float scale = 0;                                       // 0 automatic, otherwise 0.5 to 1.5 times the screen
};
#ifdef FACET_GAME
constexpr bool isGame = true;
#else
constexpr bool isGame = false; // true in a game's own program, false in Facet itself
#endif
class Engine;
class Demo {
public:
    virtual ~Demo() = default;
    virtual void init(Engine&) {}
    virtual void update(Engine&, float dt) = 0;            // move things, then queue draws
    virtual bool tour(Engine&, float, Camera&) { return false; } // optional automatic camera; return true if set
    virtual bool ready() { return true; }                  // false while loading in the background
    virtual bool ownsInput() { return false; }             // true: no fly camera or tour, the demo uses the keys itself
    virtual bool showPanel() { return true; }              // false: no statistics panel (games draw their own)
    virtual bool usesTab() { return false; }               // true: Tab goes to the demo instead of switching
    virtual bool usesEscape() { return false; }            // true: Escape goes to the demo instead of quitting
    virtual bool ownsScreen() { return false; }            // true: no panel or hotkeys either (the editor)
    virtual std::string help() { return ""; }
};
struct DemoInfo { const char *id, *title; Demo* (*create)(); int order; };
std::vector<DemoInfo>& demoList();
struct DemoRegistrar { DemoRegistrar(DemoInfo i) { demoList().push_back(i); } };
// Put this at the bottom of a .cpp in demos/ and it shows up in the engine.
#define FACET_DEMO(Class, id, title, order) \
    static facet::DemoRegistrar reg_##Class({id, title, [] { return static_cast<facet::Demo*>(new Class); }, order});

class Engine {
public:
    int run(int argc, char** argv);
    Renderer renderer;
    Input input;
    Camera camera;
    Environment env;
    float time = 0, dt = 0, moveSpeed = 12;
    bool showHud = true, touring = true;
    void rumble(float strong, float weak, float seconds); // shakes the controller (Windows)
    bool captureMouse = false;              // hide the cursor and read input.dx, dy (for games)
    float contentScale = 1;                 // the monitor's text scaling, e.g. 1.5
    std::string root = ".";                 // folder holding shaders/, projects/ and demos/
    float shotTime = -1;                    // seconds to show when saving a still, else -1
    std::string openFile; bool openPlay = false; // from --open and --play
    void nextDemo() { switch_ = true; }
    void quit(bool startAgain = false) { quit_ = true; again_ = startAgain; }
    std::unique_ptr<Updater> updater;       // looks for a newer build at start
    void updateNow() { updating_ = true; if (updater->status().state == Updater::State::Failed) updater->check(); } // fetch, install and come back to this demo
    Display display; void applyDisplay(bool save = true);
    float gpuMs() const { return gpu_; } float framesPerSecond() const { return fps_; }
    int quality() const { return quality_; }
    void setQuality(int q) { quality_ = q; renderer.setQuality(Quality::preset(q)); }
    // Ray through the mouse cursor (or the screen centre while looking around).
    vec3 mouseRay() const;
    bool project(vec3 world, float& x, float& y) const; // to pixels; false if behind the camera
    // Extra lines for the panel in the top left corner.
    void hud(const std::string& line, vec4 color = {0.85f, 0.9f, 0.95f, 1}) { lines_.push_back({line, color}); }

private:
    void load(int index);
    void drawHud(float fps);
    void readPad();
    float rumbleLeft_ = 0;
    void updateCard(bool clicks);
    void autoScale(float dt);
    float gpu_ = 0, fps_ = 60, scaleWait_ = 1.5f; int back_[4] = {60, 60, 1600, 900}; bool full_ = false;
    bool updating_ = false, later_ = false; float card_[6] = {};
    bool switch_ = false, quit_ = false, again_ = false;
    GLFWwindow* win_ = nullptr;
    std::unique_ptr<Demo> demo_;
    int index_ = 0, quality_ = 2;
    std::vector<std::pair<std::string, vec4>> lines_;
};
} // namespace facet
