// Dust and Blades - settings and controls. Kept in dust-and-blades.settings, a text file you can edit.
#pragma once
#include "engine.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <fstream>
#include <map>
#include <sstream>
namespace wastes {
enum Action { Forward, Backward, Left, Right, Slash, ThrowIt, Jump, Roll, StanceKey, PushIt, PullIt, Speed, Lightning, Heal, Bandage, Use, Orders, Command, MapKey, SkillsKey, NextOne, PauseKey, SneakKey, BuildKey, SpyKey, Actions };
inline const char* actionName(int a) { static const char* n[] = {"Forward", "Back", "Left", "Right", "Swing", "Throw sword", "Jump, hold to leap", "Roll", "Change stance", "Push", "Pull", "Speed", "Lightning", "Heal", "Bandage", "Talk, search, use", "Squad wait or follow", "Command view", "Map", "Skills", "Next person", "Pause", "Sneak", "Build", "Spyglass"}; return n[a]; }
inline const char* actionId(int a) { static const char* n[] = {"forward", "back", "left", "right", "swing", "throw", "jump", "roll", "stance", "push", "pull", "speed", "lightning", "heal", "bandage", "use", "orders", "command", "map", "skills", "next", "pause", "sneak", "build", "spyglass"}; return n[a]; }
// A key is its GLFW code; mouse buttons are 1000-1002, the wheel is 1010 (up) and 1011 (down).
// A controller button is 0-16 (see engine.h); add 32 for "while holding LB".
constexpr int LB = 4, WithLB = 32;

inline std::string keyName(int k) {
    if (k < 0) return "none"; if (k == 1000) return "Left mouse"; if (k == 1001) return "Right mouse"; if (k == 1002) return "Middle mouse"; if (k == 1010) return "Wheel up"; if (k == 1011) return "Wheel down";
    static const std::map<int, const char*> n = {{GLFW_KEY_SPACE, "Space"}, {GLFW_KEY_ESCAPE, "Esc"}, {GLFW_KEY_ENTER, "Enter"}, {GLFW_KEY_TAB, "Tab"}, {GLFW_KEY_BACKSPACE, "Backspace"}, {GLFW_KEY_INSERT, "Insert"}, {GLFW_KEY_DELETE, "Delete"}, {GLFW_KEY_RIGHT, "Right arrow"}, {GLFW_KEY_LEFT, "Left arrow"}, {GLFW_KEY_DOWN, "Down arrow"}, {GLFW_KEY_UP, "Up arrow"}, {GLFW_KEY_PAGE_UP, "Page up"}, {GLFW_KEY_PAGE_DOWN, "Page down"}, {GLFW_KEY_HOME, "Home"}, {GLFW_KEY_END, "End"}, {GLFW_KEY_CAPS_LOCK, "Caps lock"}, {GLFW_KEY_LEFT_SHIFT, "Shift"}, {GLFW_KEY_LEFT_CONTROL, "Ctrl"}, {GLFW_KEY_LEFT_ALT, "Alt"}, {GLFW_KEY_RIGHT_SHIFT, "Right shift"}, {GLFW_KEY_RIGHT_CONTROL, "Right ctrl"}, {GLFW_KEY_RIGHT_ALT, "Right alt"}, {GLFW_KEY_KP_ENTER, "Pad enter"}};
    if (auto i = n.find(k); i != n.end()) return i->second; if (k >= GLFW_KEY_F1 && k <= GLFW_KEY_F25) return "F" + std::to_string(k - GLFW_KEY_F1 + 1); if (k >= GLFW_KEY_KP_0 && k <= GLFW_KEY_KP_9) return "Pad " + std::to_string(k - GLFW_KEY_KP_0);
    if (k < 512) if (const char* s = glfwGetKeyName(k, 0); s && *s && !(*s & 0x80)) { std::string r = s; for (char& c : r) c = char(toupper(c)); return r; }
    return k > 32 && k < 127 ? std::string(1, char(k)) : "Key " + std::to_string(k);
}
inline std::string padName(int b) { static const char* n[] = {"A", "B", "X", "Y", "LB", "RB", "View", "Menu", "Guide", "L3", "R3", "D-pad up", "D-pad right", "D-pad down", "D-pad left", "LT", "RT"}; return b < 0 ? "none" : (b & WithLB) ? std::string("LB + ") + n[std::min(b & 31, 16)] : n[std::min(b, 16)]; }

struct Settings {
    float volume[7] = {0.7f, 0.9f, 0.9f, 0.9f, 0.8f, 0.55f, 0.6f}; // everything, then one for each audio channel
    float mouseX = 1, mouseY = 1, padX = 1, padY = 1, dead = 0.16f, aimHelp = 0.5f, vibrate = 1, shake = 1, flashes = 1, fov = 62, camera = 3.1f, textSize = 1, bright = 1, panSpeed = 1, detail = 1;
    int invertMouse = 0, invertPad = 0, difficulty = 1, names = 1, edgeScroll = 1, tips = 1, quality = -1, hunger = 1;
    int keys[Actions], pads[Actions];
    Settings() { defaults(); }
    void defaults() {
        const int k[] = {GLFW_KEY_W, GLFW_KEY_S, GLFW_KEY_A, GLFW_KEY_D, 1000, 1001, GLFW_KEY_SPACE, GLFW_KEY_LEFT_SHIFT, GLFW_KEY_X, GLFW_KEY_E, GLFW_KEY_Q, GLFW_KEY_R, GLFW_KEY_C, GLFW_KEY_V, GLFW_KEY_H, GLFW_KEY_F, GLFW_KEY_G, GLFW_KEY_T, GLFW_KEY_M, GLFW_KEY_K, GLFW_KEY_N, GLFW_KEY_ESCAPE, GLFW_KEY_Z, GLFW_KEY_B, 1002};
        const int p[] = {-1, -1, -1, -1, 16, 5, 0, 1, 3, WithLB | 0, WithLB | 1, WithLB | 3, 15, WithLB | 2, 13, 2, 14, 11, 6, WithLB | 6, 12, 7, 9, WithLB | 9, 10}; std::copy(std::begin(k), std::end(k), keys); std::copy(std::begin(p), std::end(p), pads);
    }
    template <class F> void each(F f) { // every plain setting with its name and limits
        static const char* v[] = {"volume", "volume-swords", "volume-hits", "volume-powers", "volume-world", "volume-music", "volume-interface"}; for (int i = 0; i < 7; i++) f(v[i], volume[i], 0.f, 1.f);
        f("mouse-x", mouseX, 0.1f, 4.f); f("mouse-y", mouseY, 0.1f, 4.f); f("pad-x", padX, 0.1f, 4.f); f("pad-y", padY, 0.1f, 4.f); f("dead-zone", dead, 0.02f, 0.5f); f("aim-help", aimHelp, 0.f, 1.f); f("vibration", vibrate, 0.f, 1.f); f("shake", shake, 0.f, 1.5f); f("flashes", flashes, 0.f, 1.f); f("view-angle", fov, 45.f, 100.f); f("camera-distance", camera, 2.f, 6.f); f("text-size", textSize, 0.7f, 1.6f); f("brightness", bright, 0.6f, 1.8f); f("pan-speed", panSpeed, 0.3f, 3.f); f("distance-detail", detail, 0.4f, 2.f);
        f("invert-mouse", invertMouse, 0, 1); f("invert-pad", invertPad, 0, 1); f("difficulty", difficulty, 0, 2); f("names", names, 0, 1); f("edge-scroll", edgeScroll, 0, 1); f("tips", tips, 0, 1); f("hunger", hunger, 0, 1); f("quality", quality, -1, 3);
    }
    void save(const std::string& path) { std::ofstream o(path); each([&](const char* n, auto& v, auto, auto) { o << n << ' ' << v << '\n'; }); for (int i = 0; i < Actions; i++) o << "key-" << actionId(i) << ' ' << keys[i] << "\npad-" << actionId(i) << ' ' << pads[i] << '\n'; }
    void load(const std::string& path) { read(path); for (int a : {SneakKey, BuildKey, SpyKey}) for (int i = 0; i < SneakKey; i++) { if (keys[i] == keys[a]) keys[a] = a == SneakKey ? GLFW_KEY_J : a == BuildKey ? GLFW_KEY_O : GLFW_KEY_Y; if (pads[i] == pads[a]) pads[a] = -1; } } // keys that older versions didn't have
    void read(const std::string& path) {
        std::ifstream f(path); std::string line, n; double x; while (std::getline(f, line)) { // bad or unknown lines are skipped
            std::istringstream l(line); if (!(l >> n >> x) || !std::isfinite(x)) continue; each([&](const char* m, auto& v, auto lo, auto hi) { if (n == m) v = decltype(lo)(std::clamp(x, double(lo), double(hi))); });
            for (int i = 0; i < Actions; i++) { int c = int(std::clamp(x, -1.0, 2000.0)); if (n == std::string("key-") + actionId(i) && ((c >= 0 && c < 512) || (c >= 1000 && c <= 1002) || c == 1010 || c == 1011)) keys[i] = c; if (n == std::string("pad-") + actionId(i) && c < 64 && (c < 0 || (c & 31) <= 16)) pads[i] = c; }
        }
    }
    bool code(const Input& in, int k, bool edge) const { if (k < 0) return false; if (k >= 1010) return k == 1010 ? in.wheel > 0 : in.wheel < 0; if (k >= 1000) return edge ? in.click[k - 1000] : in.mouse[k - 1000]; return edge ? in.hit[k] : in.down[k]; }
    bool pad(const Input& in, int b, bool edge) const { if (b < 0 || !in.padOn || bool(b & WithLB) != in.pad[LB]) return false; return edge ? in.padHit[b & 31] : in.pad[b & 31]; }
    bool down(const Input& in, int a) const { return code(in, keys[a], false) || pad(in, pads[a], false); }
    bool hit(const Input& in, int a) const { return code(in, keys[a], true) || pad(in, pads[a], true); }
    // Give an action a new key. If another action had it, the two swap.
    std::string bind(int a, int code, bool isPad) { int* t = isPad ? pads : keys; std::string s; for (int i = 0; i < Actions; i++) if (i != a && t[i] == code) { t[i] = t[a]; s = std::string(actionName(i)) + " is now " + (isPad ? padName(t[i]) : keyName(t[i])); } t[a] = code; return s; }
};

// ===== music, also from maths ================================================
struct Music {
    Sound calm, night, battle, wind; std::atomic<bool> ready{false}; std::thread worker; int voice[4] = {}; float level[4] = {};
    void start() { worker = std::thread([this] { compose(); ready = true; }); }
    ~Music() { if (worker.joinable()) worker.join(); }
    static float hz(int note) { return 440 * std::pow(2.f, float(note - 69) / 12); }
    static void add(Sound& s, float at, float len, float vol, const std::function<float(float)>& f) { size_t a = size_t(at * Audio::Rate), n = size_t(len * Audio::Rate); for (size_t i = 0; i < n; i++) { float t = float(i) / Audio::Rate, e = std::min(1.f, float(n - i) / 900.f); s[(a + i) % s.size()] += vol * e * f(t); } } // wraps, so the loop has no seam
    static void pluck(Sound& s, Rng& r, float at, int note, float vol, float ring) { // a string: noise going round a short loop
        size_t n = size_t(Audio::Rate / hz(note)); std::vector<float> b(n); for (float& x : b) x = r.range(-1, 1); for (int k = 0; k < 2; k++) for (size_t i = 0; i < n; i++) b[i] = 0.5f * (b[i] + b[(i + 1) % n]); size_t i = 0; add(s, at, ring, vol, [&](float) { float v = b[i]; size_t j = (i + 1) % n; b[i] = 0.4985f * (b[i] + b[j]); i = j; return v; }); }
    static void echo(Sound& s, float delay, float amount) { size_t d = size_t(delay * Audio::Rate); Sound o = s; float g = amount; for (int k = 1; k <= 4; k++, g *= amount) for (size_t i = 0; i < s.size(); i++) s[(i + d * size_t(k)) % s.size()] += o[i] * g; }
    static void even(Sound& s, float peak) { float m = 0.01f; for (float x : s) m = std::max(m, std::fabs(x)); for (float& x : s) x *= peak / m; }
    void compose() {
        const int scale[] = {50, 51, 54, 55, 57, 58, 60, 62, 63, 66, 67, 69}; Rng r(21); auto blank = [](float s) { return Sound(size_t(s * Audio::Rate), 0.f); }; auto S = [](float f, float t) { return std::sin(2 * PI * f * t); };
        auto drone = [&](Sound& s, float len, std::initializer_list<int> notes, float vol) { for (int n : notes) { float f = std::round(hz(n) * len) / len, w = std::round(0.12f * len) / len; add(s, 0, len, vol, [=](float t) { return (0.65f + 0.35f * std::sin(2 * PI * w * t + float(n))) * (S(f, t) + 0.35f * S(f * 2, t) + 0.12f * S(f * 3, t)); }); } };
        calm = blank(36); int at = 4; for (float t = 0.5f; t < 34; t += r.f() < 0.35f ? 1.5f : r.f() < 0.5f ? 0.75f : 0.375f) { at = clamp(at + int(r.range(-2.6f, 2.7f)), 0, 11); pluck(calm, r, t, scale[at], 0.5f, 3); if (r.f() < 0.2f) pluck(calm, r, t + 0.09f, scale[std::min(at + 1, 11)], 0.25f, 1.5f); if (r.f() < 0.16f) t += 2.2f; } echo(calm, 0.375f, 0.42f); even(calm, 0.55f); drone(calm, 36, {38, 45}, 0.09f); even(calm, 0.6f);
        night = blank(40); for (float t = 1; t < 37; t += r.range(1.6f, 4)) { int n = scale[int(r.next() % 12)] + 12; add(night, t, 4, 0.3f, [=](float x) { return std::min(1.f, x * 30) * std::exp(-x * 1.3f) * (S(hz(n), x) + 0.3f * S(hz(n) * 2.01f, x)); }); } echo(night, 0.62f, 0.5f); even(night, 0.4f); drone(night, 40, {38, 41, 45}, 0.10f); even(night, 0.55f);
        const float beat = 60 / 132.f, bar = beat * 4; battle = blank(bar * 8); auto drum = [&](float t, float f, float v) { float ph = 0; add(battle, t, 0.5f, v, [=](float x) mutable { ph += f * (1 + 1.6f * std::exp(-x * 30)) / Audio::Rate; return std::exp(-x * 9) * std::sin(2 * PI * ph); }); }; auto tick = [&](float t, float v) { Rng q(uint32_t(t * 999) + 3); add(battle, t, 0.09f, v, [=](float x) mutable { return std::exp(-x * 60) * q.range(-1, 1); }); };
        for (int b = 0; b < 8; b++) { float t0 = float(b) * bar; for (int i : {0, 3, 6, 8, 11, 14}) drum(t0 + float(i) * beat / 4, i % 8 ? 74.f : 52.f, i % 8 ? 0.6f : 1); if (b % 4 == 3) for (int i = 8; i < 16; i++) drum(t0 + float(i) * beat / 4, 90 + float(i) * 5, 0.45f); for (int i = 0; i < 16; i++) tick(t0 + float(i) * beat / 4, i % 4 == 2 ? 0.22f : 0.1f); const int bass[] = {38, 38, 41, 39}; for (int i = 0; i < 8; i++) { int n = bass[b / 2] + (i == 5 ? 12 : i == 7 ? 7 : 0); add(battle, t0 + float(i) * beat / 2, beat * 0.45f, 0.42f, [=](float x) { float s = S(hz(n), x); return std::exp(-x * 5) * (s + 0.4f * std::tanh(3 * s)); }); } if (b % 2) for (int i : {0, 6, 12}) pluck(battle, r, t0 + float(i) * beat / 4, scale[(b * 3 + i) % 7] + 12, 0.35f, 1.2f); } even(battle, 0.75f);
        wind = blank(17); float a = 0, b = 0; Sound raw(wind.size() + Audio::Rate); for (size_t i = 0; i < raw.size(); i++) { float t = float(i) / Audio::Rate, g = 0.5f + 0.3f * std::sin(t * 0.74f) + 0.2f * std::sin(t * 1.9f + 1); a += (r.range(-1, 1) - a) * (0.01f + 0.03f * g); b += (a - b) * 0.05f; raw[i] = (a - b * 0.6f) * g; } for (size_t i = 0; i < wind.size(); i++) { float k = i < size_t(Audio::Rate) ? float(i) / Audio::Rate : 1; wind[i] = raw[i] * k + (k < 1 ? raw[i + wind.size()] * (1 - k) : 0); } even(wind, 0.5f);
    }
    void play(float dt, const float (&want)[4]) { // slides between calm, night and battle; the fourth is the wind
        if (!ready) return; const Sound* s[] = {&calm, &night, &battle, &wind}; for (int i = 0; i < 4; i++) { if (!voice[i]) voice[i] = Audio::get().play(*s[i], 0, 1, 0, true, i == 3 ? Channel::World : Channel::Music); level[i] += (want[i] - level[i]) * std::min(1.f, dt * (want[i] > level[i] ? 1.6f : 0.5f)); Audio::get().set(voice[i], level[i], 1); }
    }
};
} // namespace wastes
