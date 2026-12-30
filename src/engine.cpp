#include "engine.h"
#include "bench.h"
#include "blueprint.h"
#include "update.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32 // laptops with two GPUs: ask for the fast one
extern "C" { __declspec(dllexport) unsigned long NvOptimusEnablement = 1; __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1; }
#endif

namespace facet {
std::vector<DemoInfo>& demoList() { static std::vector<DemoInfo> l; return l; }

static Input* gInput = nullptr;
static std::string findShaders(const char* exe) {
    namespace fs = std::filesystem;
    std::error_code ec;
    for (fs::path p : {fs::path("shaders"), fs::path(exe).parent_path() / "shaders", fs::path(exe).parent_path() / ".." / "shaders", fs::path(FACET_SOURCE_DIR) / "shaders"})
        if (fs::exists(p / "common.glsl", ec)) return p.string();
    return "shaders";
}
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
} // namespace facet
#include <windows.h>
namespace facet {
static void setRumble(float a, float b) { // found at run time, so nothing breaks where it is missing
    struct V { WORD l, r; }; using F = DWORD(WINAPI*)(DWORD, V*);
    static F f = [] { for (auto n : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) if (HMODULE m = LoadLibraryW(n)) return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, "XInputSetState"))); return F(nullptr); }();
    if (f) { V v{WORD(saturate(a) * 65535), WORD(saturate(b) * 65535)}; f(0, &v); }
}
#else
static void setRumble(float, float) {}
#endif
void Engine::rumble(float a, float b, float s) { if (input.padOn) { setRumble(a, b); rumbleLeft_ = s; } }
void Engine::readPad() {
    Input& in = input; bool was[17]; std::copy(std::begin(in.pad), std::end(in.pad), was); GLFWgamepadstate s; bool on = false;
    for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_4 && !on; j++) if (glfwJoystickIsGamepad(j) && glfwGetGamepadState(j, &s)) { on = true; if (const char* n = glfwGetGamepadName(j)) in.padName = n; }
    in.padOn = on; std::fill(std::begin(in.pad), std::end(in.pad), false); std::fill(std::begin(in.padHit), std::end(in.padHit), false); in.lx = in.ly = in.rx = in.ry = in.lt = in.rt = 0; if (!on) return;
    for (int i = 0; i < 15; i++) in.pad[i] = s.buttons[i] == GLFW_PRESS;
    for (int i = 0; i < 2; i++) in.pad[15 + i] = s.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER + i] > (was[15 + i] ? -0.5f : -0.2f);
    for (int i = 0; i < 17; i++) in.padHit[i] = in.pad[i] && !was[i];
    in.lx = s.axes[0]; in.ly = s.axes[1]; in.rx = s.axes[2]; in.ry = s.axes[3]; in.lt = saturate(s.axes[4] * 0.5f + 0.5f); in.rt = saturate(s.axes[5] * 0.5f + 0.5f);
}
static std::string human(size_t n) {
    char b[32];
    if (n >= 1000000) snprintf(b, sizeof b, "%.2fM", double(n) / 1e6); else if (n >= 1000) snprintf(b, sizeof b, "%.1fk", double(n) / 1e3); else snprintf(b, sizeof b, "%zu", n);
    return b;
}

void Engine::load(int i) {
    int n = int(demoList().size());
    index_ = (i % n + n) % n;
    demo_.reset(); captureMouse = false; Audio::get().stopAll();
    renderer.setViewport(0, 0, 0, 0); renderer.uiScale = 1;
    env = {}; camera = {}; time = 0; touring = true; moveSpeed = 12; renderer.wireframe = false;
    demo_.reset(demoList()[index_].create());
    demo_->init(*this);
    glfwSetWindowTitle(win_, (isGame ? std::string(demoList()[index_].title) : std::string("Facet - ") + demoList()[index_].title).c_str());
}

static int updateTool(const std::string& shaders, bool back) { // the same thing without the editor
    auto dir = std::filesystem::path(shaders).parent_path(); Updater u(dir.empty() ? "." : dir.string()); std::string e;
    if (back) { std::string v = u.previousVersion(); bool ok = u.goBack(e); printf("%s\n", ok ? ("Went back to " + v).c_str() : e.c_str()); return !ok; }
    if (u.gitCopy()) { printf("This is a git copy. Use: git pull, then rebuild\n"); return 1; }
    auto wait = [&](Updater::State s) { while (u.status().state == s) std::this_thread::sleep_for(std::chrono::milliseconds(50)); };
    printf("Facet %s. Checking...\n", facetVersion().c_str()); u.check(); wait(Updater::State::Checking);
    if (u.status().state == Updater::State::UpToDate) { printf("You have the newest version\n"); return 0; }
    if (u.status().state == Updater::State::Available) { printf("Downloading %s\n", u.status().version.c_str()); u.download(); wait(Updater::State::Downloading); }
    if (u.status().state == Updater::State::Ready && u.install(e)) { printf("Updated to %s\n", u.status().version.c_str()); return 0; }
    printf("%s\n", e.empty() ? u.status().error.c_str() : e.c_str()); return 1;
}

vec3 Engine::mouseRay() const {
    float x = 0, y = 0, W = float(renderer.viewW()), H = float(renderer.viewH());
    if (!input.mouse[1]) { x = (input.mx - float(renderer.viewX())) / W * 2 - 1; y = 1 - (input.my - float(renderer.viewY())) / H * 2; }
    vec3 f = camera.forward(), r = normalize(cross(f, {0, 1, 0})), u = cross(r, f);
    float t = std::tan(camera.fov * PI / 360);
    return normalize(f + r * (x * t * W / H) + u * (y * t));
}

bool Engine::project(vec3 w, float& x, float& y) const {
    float W = float(renderer.viewW()), H = float(renderer.viewH());
    vec4 c = perspective(camera.fov * PI / 180, W / H, camera.zNear, camera.zFar) * (lookAt(camera.pos, camera.pos + camera.forward(), {0, 1, 0}) * vec4(w, 1));
    if (c.w <= 0) return false;
    x = (c.x / c.w * 0.5f + 0.5f) * W + float(renderer.viewX()); y = (0.5f - c.y / c.w * 0.5f) * H + float(renderer.viewY());
    return true;
}

void Engine::drawHud(float fps) {
    char b[256];
    auto& s = renderer.stats;
    std::vector<std::pair<std::string, vec4>> l;
    vec4 dim(0.6f, 0.68f, 0.75f, 1);
    l.push_back({demoList()[index_].title, {1, 0.8f, 0.45f, 1}});
    snprintf(b, sizeof b, "%.0f fps  %.1f ms   %s", fps, 1000 / fps, Quality::name(quality_)); l.push_back({b, {1, 1, 1, 1}});
    snprintf(b, sizeof b, "%s triangles + %s shadow, %zu draws, %s of %s objects", human(s.triangles).c_str(), human(s.shadowTriangles).c_str(), s.drawCalls, human(s.instances).c_str(), human(s.instancesTotal).c_str()); l.push_back({b, dim});
    float sum = 0; std::string g = "GPU ";
    for (auto& [n, ms] : s.gpuMs) { snprintf(b, sizeof b, "%s %.1f  ", n.c_str(), ms); g += b; sum += ms; if (g.size() > 60 && g.find('\n') == std::string::npos) g += "\n    "; }
    snprintf(b, sizeof b, "= %.1f ms", sum);
    size_t from = 0; g += b;
    for (size_t p; (p = g.find('\n', from)) != std::string::npos; from = p + 1) l.push_back({g.substr(from, p - from), dim});
    l.push_back({g.substr(from), dim});
    if (!renderer.error.empty()) l.push_back({"Shader error (see console), keeping the last good version", {1, 0.4f, 0.3f, 1}});
    l.insert(l.end(), lines_.begin(), lines_.end());
    size_t w = 0; for (auto& i : l) w = std::max(w, i.first.size());
    float k = renderer.height() > 1500 ? 2.f : 1.f;
    renderer.rect(12 * k, 12 * k, float(w) * 9 * k + 24 * k, float(l.size()) * 19 * k + 18 * k, {0.02f, 0.03f, 0.05f, 0.62f});
    for (size_t i = 0; i < l.size(); i++) renderer.text(24 * k, (20 + 19 * float(i)) * k, l[i].first, l[i].second, k);
    std::string common = "Tab next demo   WASD + right mouse fly   C tour   F1 hide   F2 quality   F5 reload shaders   F12 screenshot", own = demo_->help();
    float hh = own.empty() ? 26.f : 45.f, y = float(renderer.height()) - hh * k;
    renderer.rect(0, y, float(renderer.width()), hh * k, {0.02f, 0.03f, 0.05f, 0.62f});
    if (!own.empty()) renderer.text(14 * k, y + 4 * k, own, {1, 0.85f, 0.55f, 1}, k);
    renderer.text(14 * k, float(renderer.height()) - 22 * k, common, {0.75f, 0.8f, 0.85f, 1}, k);
}

// ---- display settings for games: borderless full screen, and a resolution that keeps the frame rate up
void Engine::applyDisplay(bool save) {
    Display& d = display; int q = d.quality; if (q < 0) { std::string c = renderer.card(); auto has = [&](const char* s) { return c.find(s) != std::string::npos; }; q = has("RTX") || has("RX 6") || has("RX 7") || has("RX 9") ? 3 : has("llvmpipe") || has("Intel") ? 1 : 2; }
    if (q != quality_ || scaleWait_ > 1.4f) { quality_ = q; Quality k = Quality::preset(q); k.renderScale = d.scale > 0 ? d.scale : renderer.scale() > 1.01f ? 1.f : renderer.scale(); renderer.setQuality(k); } else if (d.scale > 0) renderer.setScale(d.scale);
    glfwSwapInterval(d.vsync ? 1 : 0); if (bool(d.fullscreen) != full_ && shotTime < 0) { full_ = d.fullscreen; if (full_) { glfwGetWindowPos(win_, &back_[0], &back_[1]); glfwGetWindowSize(win_, &back_[2], &back_[3]); GLFWmonitor* m = glfwGetPrimaryMonitor(); int n = 0; GLFWmonitor** all = glfwGetMonitors(&n); for (int i = 0; i < n; i++) { int x, y; glfwGetMonitorPos(all[i], &x, &y); const GLFWvidmode* v = glfwGetVideoMode(all[i]); if (v && back_[0] + back_[2] / 2 >= x && back_[0] + back_[2] / 2 < x + v->width && back_[1] + back_[3] / 2 >= y && back_[1] + back_[3] / 2 < y + v->height) m = all[i]; } if (m) if (const GLFWvidmode* v = glfwGetVideoMode(m)) { glfwWindowHint(GLFW_AUTO_ICONIFY, GLFW_FALSE); glfwSetWindowMonitor(win_, m, 0, 0, v->width, v->height, v->refreshRate); glfwSwapInterval(d.vsync ? 1 : 0); } } else glfwSetWindowMonitor(win_, nullptr, std::max(20, back_[0]), std::max(40, back_[1]), back_[2], back_[3], GLFW_DONT_CARE); }
    scaleWait_ = 1.2f; if (save && shotTime < 0) { std::ofstream o(std::filesystem::path(root) / "display.settings"); o << "fullscreen " << d.fullscreen << "\nvsync " << d.vsync << "\nquality " << d.quality << "\nfps " << d.fps << "\nscale " << d.scale << '\n'; }
}
void Engine::autoScale(float dt) { // once a second: is the graphics card early or late?
    float ms = 0; for (auto& [n, t] : renderer.stats.gpuMs) ms += t; gpu_ += (ms - gpu_) * std::min(1.f, dt * 4); if (display.scale > 0 || shotTime >= 0 || (scaleWait_ -= dt) > 0) return; scaleWait_ = 1; float aim = 1000.f / float(std::max(30, display.fps)) * 0.86f, now = renderer.scale(), px = float(renderer.width()) * float(renderer.height()), top = px > 6e6f ? 1.f : px > 3e6f ? 1.2f : 1.5f; if (gpu_ < 0.05f) return;
    float want = now; if (gpu_ > aim) want = now * std::sqrt(aim / gpu_) * 0.98f; else if (gpu_ < aim * 0.74f) want = now * std::min(1.12f, std::sqrt(aim * 0.90f / gpu_)); want = clamp(std::round(want * 40) / 40, 0.5f, top); if (std::fabs(want - now) > 0.02f) renderer.setScale(want);
}

// A small card that offers a new build in any demo. One click does the lot.
void Engine::updateCard(bool clicks) {
    using S = Updater::State; auto st = updater->status(); bool editor = demo_->ownsScreen();
    if (clicks) { // before the demo sees the mouse
        if (updating_ && st.state == S::Available) updater->download();
        if (updating_ && st.state == S::UpToDate) updating_ = false;
        if (updating_ && st.state == S::Ready) { std::string e; updating_ = false; if (updater->install(e)) quit(true); else fprintf(stderr, "%s\n", e.c_str()); return; }
        bool offered = card_[3] > 0; if (offered && input.pressed(GLFW_KEY_F9)) updateNow();
        if (offered && !captureMouse && input.my >= card_[1] && input.my < card_[1] + card_[3] && input.mx >= card_[0] && input.mx < card_[0] + card_[2]) {
            if (input.click[0]) { if (input.mx >= card_[5]) later_ = true; else if (input.mx >= card_[4]) updateNow(); }
            for (int i = 0; i < 3; i++) input.click[i] = input.mouse[i] = false;
        }
        return;
    }
    card_[3] = 0; bool busy = updating_ && (st.state == S::Downloading || st.state == S::Checking || st.state == S::Ready), failed = updating_ && st.state == S::Failed;
    if (editor || later_ || !(st.state == S::Available || busy || failed)) return;
    float k = renderer.uiScale, was = k; if (k < 0.8f) k = 0.8f; renderer.uiScale = k; float W = float(renderer.width()) / k;
    std::string s = failed ? "Update failed: " + st.error : busy ? st.state == S::Ready ? "Installing..." : "Updating... " + std::to_string(st.bytes / 1000000) + "." + std::to_string(st.bytes / 100000 % 10) + " MB" : (isGame ? "Version " : "Facet ") + st.version + " is out", b = failed ? "Try again" : captureMouse ? "F9 to update" : "Update now";
    float tw = float(s.size()) * 9 + 20, bw = busy ? 0 : float(b.size()) * 9 + 24, lw = busy ? 0 : 64, w = tw + bw + lw + 8, x = (W - w) / 2, y = 52;
    renderer.rect(x, y, w, 36, {0.05f, 0.055f, 0.07f, 0.96f}, 8); renderer.text(x + 14, y + 8, s, {0.95f, 0.95f, 0.95f, 1});
    if (!busy) { renderer.rect(x + tw, y + 4, bw, 28, {0.70f, 0.39f, 0.05f, 1}, 5); renderer.text(x + tw + 12, y + 8, b, {1, 1, 1, 1}); if (!captureMouse) renderer.text(x + tw + bw + 12, y + 8, "Later", {0.65f, 0.68f, 0.72f, 1}); }
    card_[0] = x * k; card_[1] = y * k; card_[2] = w * k; card_[3] = 36 * k; card_[4] = busy ? 1e9f : (x + tw) * k; card_[5] = busy ? 1e9f : (x + tw + bw) * k; renderer.uiScale = was;
}

int Engine::run(int argc, char** argv) {
    std::string shot, want; int w = 1600, h = 900; float at = 4; bool vsync = true, windowed = false, noHud = false, wire = false; std::string keys;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i]; auto next = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--bench") return runBench(i + 1 < argc ? std::max(16, atoi(argv[i + 1])) : 128);
        else if (a == "--demo") want = next();
        else if (a == "--shot") shot = next();
        else if (a == "--time") at = float(atof(next()));
        else if (a == "--size") sscanf(next(), "%dx%d", &w, &h);
        else if (a == "--quality") quality_ = atoi(next());
        else if (a == "--keys") keys = next(); // pressed once before a --shot, e.g. --keys 4W
        else if (a == "--no-vsync") vsync = false;
        else if (a == "--windowed") windowed = true;
        else if (a == "--no-hud") noHud = true;
        else if (a == "--wire") wire = true;
        else if (a == "--version") { printf("Facet %s\n", facetVersion().c_str()); return 0; }
        else if (a == "--update" || a == "--go-back") return updateTool(findShaders(argv[0]), a == "--go-back");
        else if (a == "--open") openFile = next();
        else if (a == "--play") openPlay = true;
        else if (a == "--sim" || a == "--sim-demo" || a == "--export") { std::string f = next(), o = next(); return blueprintTool(a, f, o); }
        else {
            printf("facet [--demo ID] [--size WxH] [--quality 0-3] [--no-vsync] [--no-hud]\n      [--shot FILE.png [--time SECONDS] [--keys KEYS]] [--bench [RESOLUTION]]\n      [--open PROJECT.facet [--play]] [--export PROJECT.facet OUT.cpp]\n\ndemos:\n");
            for (auto& d : demoList()) printf("  %-10s %s\n", d.id, d.title);
            return a == "--help" ? 0 : 1;
        }
    }
#ifdef FACET_GAME
    demoList().erase(std::remove_if(demoList().begin(), demoList().end(), [](auto& d) { return std::string(d.id) != FACET_GAME; }), demoList().end());
#endif
    std::sort(demoList().begin(), demoList().end(), [](auto& a, auto& b) { return a.order < b.order; });
    glfwSetErrorCallback([](int, const char* m) { fprintf(stderr, "GLFW: %s\n", m); });
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE); glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, 1);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);
    if (!shot.empty()) glfwWindowHint(GLFW_VISIBLE, 0);
    win_ = glfwCreateWindow(w, h, "Facet", nullptr, nullptr);
    if (!win_) { fprintf(stderr, "Could not open an OpenGL 3.3 window\n"); glfwTerminate(); return 1; }
    glfwMakeContextCurrent(win_);
    glfwSwapInterval(vsync && shot.empty());
    gInput = &input;
    glfwSetKeyCallback(win_, [](GLFWwindow*, int k, int, int act, int) { if (k >= 0 && k < 512) { if (act == GLFW_PRESS) gInput->hit[k] = true; if (act != GLFW_RELEASE) gInput->rep[k] = true; gInput->down[k] = act != GLFW_RELEASE; } });
    glfwSetMouseButtonCallback(win_, [](GLFWwindow*, int b, int act, int) { if (b < 3) { gInput->mouse[b] = act == GLFW_PRESS; if (act == GLFW_PRESS) gInput->click[b] = true; } });
    glfwSetCharCallback(win_, [](GLFWwindow*, unsigned c) { if (c >= 32 && c < 127) gInput->typed += char(c); });
    glfwSetScrollCallback(win_, [](GLFWwindow*, double, double y) { gInput->wheel += float(y); });
    float cs = 1; glfwGetWindowContentScale(win_, &cs, nullptr); contentScale = cs;
    std::string shaderDir = findShaders(argv[0]); root = std::filesystem::path(shaderDir).parent_path().string(); if (root.empty()) root = ".";
    if (!shot.empty()) shotTime = at;
    updater = std::make_unique<Updater>(root);
    if (shot.empty()) { // ask GitHub for the newest version number, unless that is turned off
        bool look = true; std::ifstream f(std::filesystem::path(root) / "settings.txt"); std::string l; while (std::getline(f, l)) if (l.rfind("check for updates = no", 0) == 0) look = false;
        updater->tidy(); if (look && !updater->gitCopy()) updater->check();
    }
    if (!renderer.init(shaderDir)) { fprintf(stderr, "%s\n", renderer.error.c_str()); glfwTerminate(); return 1; }
    renderer.setQuality(Quality::preset(quality_));
    int start = 0;
    for (size_t i = 0; i < demoList().size(); i++) if (want == demoList()[i].id) start = int(i);
    load(start);
    if (noHud) showHud = false;
    if (isGame && shot.empty()) { std::ifstream f(std::filesystem::path(root) / "display.settings"); std::string l, n; double x; while (std::getline(f, l)) { std::istringstream q(l); if (!(q >> n >> x)) continue; if (n == "fullscreen") display.fullscreen = x > 0; if (n == "vsync") display.vsync = x > 0; if (n == "quality") display.quality = std::clamp(int(x), -1, 3); if (n == "fps") display.fps = std::clamp(int(x), 30, 240); if (n == "scale") display.scale = x <= 0 ? 0 : clamp(float(x), 0.5f, 1.5f); } if (!vsync) display.vsync = 0; if (windowed) display.fullscreen = 0; applyDisplay(false); }

    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    float fps = 60;
    double px = 0, py = 0;
    glfwGetCursorPos(win_, &px, &py);
    int settle = 0, frameNo = 0;
    auto t0 = Clock::now();
    while (!glfwWindowShouldClose(win_)) {
        std::fill(std::begin(input.hit), std::end(input.hit), false); std::fill(std::begin(input.rep), std::end(input.rep), false); input.typed.clear(); std::fill(std::begin(input.click), std::end(input.click), false); input.wheel = 0;
        glfwPollEvents();
        readPad();
        int fw, fh; glfwGetFramebufferSize(win_, &fw, &fh);
        if (!fw || !fh) { glfwWaitEventsTimeout(0.1); continue; }
        renderer.resize(fw, fh);
        auto now = Clock::now();
        float real = std::chrono::duration<float>(now - last).count(); last = now;
        fps += (1 / std::max(real, 1e-4f) - fps) * 0.08f;
        dt = std::min(real, 0.1f);
        if (rumbleLeft_ > 0 && (rumbleLeft_ -= dt) <= 0) setRumble(0, 0);
        if (!shot.empty()) { // deterministic: wait for loading, jump to the time asked for, settle, save
            for (char c : keys) input.hit[int(c)] = frameNo == 0;
            dt = 1 / 60.f;
            if (demo_->ready() && settle == 0) { time = at; settle = 1; }
            if (wire) renderer.wireframe = true;
        }
        time += dt;
        double cx, cy; glfwGetCursorPos(win_, &cx, &cy);
        int ww, wh; glfwGetWindowSize(win_, &ww, &wh);
        float sx = float(fw) / float(std::max(ww, 1));
        input.dx = float(cx - px); input.dy = float(cy - py); px = cx; py = cy; input.mx = float(cx) * sx; input.my = float(cy) * sx;

        bool ui = demo_->ownsScreen(), own = ui || demo_->ownsInput();
        if (quit_ || (input.pressed(GLFW_KEY_ESCAPE) && !ui && !demo_->usesEscape())) break;
        if (switch_ || (!isGame && input.pressed(GLFW_KEY_TAB) && !ui && !demo_->usesTab())) { switch_ = false; load(index_ + (input.key(GLFW_KEY_LEFT_SHIFT) ? -1 : 1)); continue; }
        if (input.pressed(GLFW_KEY_F1) && !ui) showHud = !showHud;
        if (isGame) { fps_ = fps; autoScale(real); if (input.pressed(GLFW_KEY_F11)) { display.fullscreen = !display.fullscreen; applyDisplay(); } }
        if (input.pressed(GLFW_KEY_F2) && isGame) { display.quality = (quality_ + 1) % 4; applyDisplay(); } else if (input.pressed(GLFW_KEY_F2)) { quality_ = (quality_ + 1) % 4; renderer.setQuality(Quality::preset(quality_)); }
        if (input.pressed(GLFW_KEY_F5) && !ui) renderer.reloadShaders();
        if (input.pressed(GLFW_KEY_C) && !own) touring = !touring;

        // fly camera
        if (!own) {
        glfwSetInputMode(win_, GLFW_CURSOR, input.mouse[1] ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        if (input.mouse[1]) { touring = false; camera.yaw += input.dx * 0.12f; camera.pitch = clamp(camera.pitch - input.dy * 0.12f, -89, 89); }
        vec3 f = camera.forward(), r = normalize(cross(f, {0, 1, 0})), mv;
        if (input.key(GLFW_KEY_W)) mv += f;
        if (input.key(GLFW_KEY_S)) mv -= f;
        if (input.key(GLFW_KEY_D)) mv += r;
        if (input.key(GLFW_KEY_A)) mv -= r;
        if (input.key(GLFW_KEY_E)) mv.y += 1;
        if (input.key(GLFW_KEY_Q)) mv.y -= 1;
        if (dot(mv, mv) > 0) { touring = false; camera.pos += normalize(mv) * (moveSpeed * dt * (input.key(GLFW_KEY_LEFT_SHIFT) ? 4.f : 1.f)); }
        } else {
            touring = false;
            glfwSetInputMode(win_, GLFW_CURSOR, captureMouse ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        }
        if (touring) demo_->tour(*this, time, camera);

        updateCard(true);
        lines_.clear();
        demo_->update(*this, dt);
        if (showHud && !ui && demo_->showPanel()) drawHud(fps);
        if (shot.empty()) updateCard(false);
        renderer.render(camera, env, time);
        frameNo++;
        if (!shot.empty() && settle > 0 && ++settle > 7) {
            bool ok = renderer.screenshot(shot);
            printf("%s: %d frames, %.1fs, %zu triangles\n", shot.c_str(), frameNo, std::chrono::duration<float>(Clock::now() - t0).count(), renderer.stats.triangles);
            if (!ok) fprintf(stderr, "could not write %s\n", shot.c_str());
            break;
        }
        if (input.pressed(GLFW_KEY_F12)) { char n[64]; for (int i = 1;; i++) { snprintf(n, sizeof n, "facet_%03d.png", i); if (!std::filesystem::exists(n)) break; } renderer.screenshot(n); }
        glfwSwapBuffers(win_);
    }
    std::string here = demoList()[index_].id; demo_.reset(); setRumble(0, 0);
    renderer.shutdown();
    glfwTerminate();
    if (again_) { // a new build has been put in place
        auto dir = std::filesystem::absolute(root); auto exe = std::filesystem::absolute(argv[0]).filename();
        if (!startProgram((dir / exe).string(), dir.string(), isGame ? std::string() : "--demo " + here)) fprintf(stderr, "Updated. Please start Facet again\n");
    }
    return 0;
}
} // namespace facet

int main(int argc, char** argv) { facet::Engine e; return e.run(argc, argv); }
