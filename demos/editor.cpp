// The blueprint editor: wire up shapes and game logic, see them live, press Play, export to C++.
// The nodes themselves live in src/nodes.cpp; this file is only the user interface.
#include "blueprint.h"
#include "update.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
using namespace facet;
using namespace facet::bp;
namespace fs = std::filesystem;

namespace {
struct R { float x = 0, y = 0, w = 0, h = 0; bool has(float a, float b) const { return a >= x && b >= y && a < x + w && b < y + h; } };
constexpr float HEAD = 26, ROW = 24;
const vec4 kText(0.88f, 0.9f, 0.93f, 1), kDim(0.55f, 0.59f, 0.65f, 1), kPanel(0.105f, 0.11f, 0.125f, 1), kField(0.045f, 0.05f, 0.06f, 1), kAccent(1, 0.62f, 0.2f, 1);

vec4 pinColor(Pin p) {
    switch (p) {
    case Pin::Exec: return {0.95f, 0.95f, 0.95f, 1};
    case Pin::Float: return {0.45f, 0.95f, 0.3f, 1};
    case Pin::Bool: return {0.85f, 0.12f, 0.12f, 1};
    case Pin::Vec: return {1, 0.8f, 0.15f, 1};
    case Pin::Color: return {0.95f, 0.45f, 0.85f, 1};
    case Pin::Shape: return {0.25f, 0.85f, 0.85f, 1};
    case Pin::Object: return {0.25f, 0.6f, 1, 1};
    default: return {0.6f, 0.6f, 0.65f, 1};
    }
}
vec4 headColor(const NodeDef& d) {
    std::string c = d.category;
    if (d.kind == Kind::Event) return {0.55f, 0.09f, 0.08f, 1};
    if (d.kind == Kind::Flow) return {0.30f, 0.31f, 0.36f, 1};
    if (d.kind == Kind::Output) return {0.52f, 0.33f, 0.08f, 1};
    if (c == "Combine") return {0.10f, 0.36f, 0.42f, 1};
    if (c == "Arrange") return {0.16f, 0.30f, 0.52f, 1};
    if (c == "Change") return {0.30f, 0.22f, 0.52f, 1};
    if (c == "Look") return {0.50f, 0.16f, 0.40f, 1};
    if (d.kind == Kind::Shape) return {0.08f, 0.42f, 0.36f, 1};
    if (c == "Variables") return {0.12f, 0.42f, 0.22f, 1};
    if (d.kind == Kind::Value) return {0.17f, 0.36f, 0.17f, 1};
    return {0.10f, 0.28f, 0.52f, 1};
}
std::vector<std::string> split(const std::string& s, char c) { std::vector<std::string> r; std::istringstream i(s); std::string t; while (std::getline(i, t, c)) r.push_back(t); return r; }
std::string shortNum(float f) { char b[32]; snprintf(b, sizeof b, std::fabs(f) >= 1000 ? "%.0f" : std::fabs(f) >= 100 ? "%.4g" : "%.3g", double(f)); return b; }
std::string lower(std::string s) { for (char& c : s) c = char(tolower(c)); return s; }
vec3 toHSV(vec3 c) { float M = std::max({c.x, c.y, c.z}), m = std::min({c.x, c.y, c.z}), d = M - m, h = 0; if (d > 1e-5f) h = M == c.x ? (c.y - c.z) / d : M == c.y ? 2 + (c.z - c.x) / d : 4 + (c.x - c.y) / d; h /= 6; return {h < 0 ? h + 1 : h, M > 0 ? d / M : 0, M}; }
vec3 fromHSV(vec3 h) { auto f = [&](float n) { float k = std::fmod(n + h.x * 6, 6.f); return h.z - h.z * h.y * saturate(std::min(k, 4 - k)); }; return {f(5), f(3), f(1)}; }
vec3 shown(vec3 c) { return {std::sqrt(saturate(c.x)), std::sqrt(saturate(c.y)), std::sqrt(saturate(c.z))}; }
} // namespace

class Editor : public Demo {
    // ---- the document
    Project proj; std::string savedText;
    std::vector<std::string> undo, redo;
    int tab = 0; // object index, or objects.size() for logic
    struct View { float x = 30, y = 40, zoom = 0.8f; bool fit = true; };
    std::vector<View> views;
    std::set<int> sel; std::map<int, int> order; int top = 0;
    Graph clipboard;
    bool dirty = true;
    // ---- live meshes
    struct Job { std::atomic<bool> done{false}; shape::Built built; std::string key; };
    struct Asset { std::shared_ptr<Job> job; std::string key, shownKey = "?"; MeshRef mesh; AABB box; MeshStats stats; size_t tris = 0; bool cropped = false, empty = false; };
    std::vector<Asset> assets;
    // ---- playing
    World world; Runner runner; bool playing = false, gameFocus = false, maximised = false; Input gameInput;
    // ---- mouse and popups
    enum class Drag { None, Pan, Nodes, Wire, Box, Value, Orbit, Resize, SplitX, SplitY, SV, Hue } drag = Drag::None;
    float mx = 0, my = 0, pressX = 0, pressY = 0, lastX = 0, lastY = 0; bool moved = false;
    struct Wid { int node, pin, comp; R r; Pin type; };
    Wid hot{}; std::vector<Wid> panelWids;
    struct Wire { int node = 0, pin = 0; bool out = true; } wire;
    int resizing = 0;
    std::map<int, vec2> dragFrom;
    struct Edit { bool on = false, fresh = false; int what = 0; int node = 0, pin = 0, comp = 0; std::string s; size_t caret = 0; } edit; // what: 1 pin, 2 project, 3 object, 4 search
    enum class Pop { None, Search, List, Color, Open, History, Version } pop = Pop::None;
    R popR; float popGX = 0, popGY = 0; bool popWire = false; int popSel = 0, popScroll = 0; Wid popFor{}; std::vector<std::string> popList; std::vector<const NodeDef*> found; vec3 hsv;
    float splitX = 0.60f, splitY = 0.56f;
    std::string toast; vec4 toastColor = kText; float toastLeft = 0; std::vector<std::pair<std::string, vec4>> notes;
    Updater* updater = nullptr; bool autoCheck = true;
    Engine* en = nullptr; Renderer* r = nullptr; float W = 0, H = 0, now = 0;
    R graphR, viewR, sideR; bool autoPlay = false;
    std::vector<std::pair<R, std::function<void()>>> popButtons;
    std::vector<std::pair<R, std::function<void()>>> buttons; // rebuilt every frame while drawing

    bool logic() const { return tab >= int(proj.objects.size()); }
    Graph& graph() { return logic() ? proj.logic : proj.objects[size_t(tab)].graph; }
    View& view() { views.resize(proj.objects.size() + 1); return views[size_t(std::min(tab, int(proj.objects.size())))]; }
    void say(const std::string& s, vec4 c = kText) { toast = s; toastColor = c; toastLeft = 5; notes.push_back({s, c}); if (notes.size() > 100) notes.erase(notes.begin()); }
    fs::path folder() { return fs::path(en->root) / "projects"; }

    // ===== document ==========================================================
    void changed() { dirty = true; }
    void commit() { // call when an edit is finished, so one drag is one undo step
        std::string s = proj.save();
        if (undo.empty() || undo.back() != s) { undo.push_back(s); redo.clear(); if (undo.size() > 200) undo.erase(undo.begin()); }
        dirty = true;
    }
    void restore(const std::string& s) { std::string e; proj.load(s, e); tab = std::min(tab, int(proj.objects.size())); std::set<int> k; for (int i : sel) if (graph().find(i)) k.insert(i); sel = k; dirty = true; }
    void doUndo() { if (undo.size() > 1) { redo.push_back(undo.back()); undo.pop_back(); restore(undo.back()); say("Undo"); } }
    void doRedo() { if (!redo.empty()) { undo.push_back(redo.back()); redo.pop_back(); restore(undo.back()); say("Redo"); } }
    void adopt(Project p) { stop(); proj = std::move(p); undo = {proj.save()}; redo.clear(); savedText = undo[0]; tab = 0; sel.clear(); views.assign(proj.objects.size() + 1, {}); assets.clear(); dirty = true; pop = Pop::None; edit = {}; }
    bool openFile(const fs::path& f) {
        std::ifstream i(f, std::ios::binary); std::stringstream s; s << i.rdbuf(); Project p; std::string e;
        if (!i || !p.load(s.str(), e)) { say("Can't open " + f.filename().string() + (e.empty() ? "" : ": " + e), {1, 0.4f, 0.3f, 1}); return false; }
        adopt(p); say(e.empty() ? "Opened " + p.name : "Opened with a problem. " + e, e.empty() ? kText : vec4(1, 0.7f, 0.3f, 1));
        return true;
    }
    static std::string fileName(const std::string& n) { std::string r; for (char c : n) r += isalnum(uint8_t(c)) || c == ' ' || c == '-' || c == '_' ? c : '_'; return r.empty() ? "Untitled" : r; }
    bool write(const fs::path& f, const std::string& s) { std::error_code e; fs::create_directories(f.parent_path(), e); std::ofstream o(f, std::ios::binary); o << s; o.close(); return bool(o); }
    void save() { fs::path f = folder() / (fileName(proj.name) + ".facet"); if (write(f, proj.save())) { savedText = proj.save(); keepVersion(savedText); say("Saved to projects/" + f.filename().string(), {0.5f, 1, 0.6f, 1}); } else say("Could not save to " + f.string(), {1, 0.4f, 0.3f, 1}); }
    // Every save is also kept in projects/history, so an old version is never lost.
    fs::path historyFolder() { return folder() / "history" / fileName(proj.name); }
    std::vector<std::string> history() { std::vector<std::string> v; std::error_code e; for (auto i = fs::directory_iterator(historyFolder(), e); !e && i != fs::directory_iterator(); i.increment(e)) if (i->path().extension() == ".facet") v.push_back(i->path().stem().string()); std::sort(v.rbegin(), v.rend()); return v; }
    void keepVersion(const std::string& s) {
        auto v = history(); if (!v.empty()) { std::ifstream f(historyFolder() / (v[0] + ".facet"), std::ios::binary); std::stringstream b; b << f.rdbuf(); if (b.str() == s) return; }
        time_t t = time(nullptr); char n[64]; strftime(n, sizeof n, "%Y-%m-%d %H.%M.%S", localtime(&t)); write(historyFolder() / (std::string(n) + ".facet"), s);
        std::error_code e; for (size_t i = 99; i < v.size(); i++) fs::remove(historyFolder() / (v[i] + ".facet"), e); // the newest 100
    }
    void bringBack(const std::string& n) {
        std::ifstream f(historyFolder() / (n + ".facet"), std::ios::binary); std::stringstream b; b << f.rdbuf(); if (!f || b.str().empty()) { say("Can't read that version", {1, 0.4f, 0.3f, 1}); return; }
        commit(); restore(b.str()); commit(); pop = Pop::None; say("Back to the version from " + n + ". Undo returns to where you were");
    }
    void saveSettings() { write(fs::path(en->root) / "settings.txt", std::string("check for updates = ") + (autoCheck ? "yes" : "no") + "\n"); }
    void swapped(bool ok, const std::string& e) { if (ok) en->quit(true); else { pop = Pop::None; say(e, {1, 0.4f, 0.3f, 1}); } }
    void exportCode() {
        fs::path d = fs::path(en->root) / "demos"; std::error_code e; if (!fs::exists(d, e)) d = en->root;
        fs::path f = d / ("bp_" + identifier(proj.name, false) + ".cpp");
        if (write(f, exportCpp(proj))) say("Wrote " + (d / f.filename()).filename().string() + ". Rebuild Facet and it becomes a demo", {0.5f, 1, 0.6f, 1}); else say("Could not write " + f.string(), {1, 0.4f, 0.3f, 1});
    }
    std::string freeName(std::string n) { std::string t = n; for (int i = 2; std::any_of(proj.objects.begin(), proj.objects.end(), [&](auto& o) { return o.name == t; }); i++) t = n + std::to_string(i); return t; }

    // ===== live meshes =======================================================
    void refresh() {
        assets.resize(proj.objects.size()); views.resize(proj.objects.size() + 1); world.types.resize(proj.objects.size());
        if (dirty) {
            dirty = false;
            for (size_t i = 0; i < assets.size(); i++) assets[i].key = proj.objects[i].graph.save();
            if (playing) { runner.load(proj); runner.bind(world); } // edits apply while the game keeps running
        }
        for (size_t i = 0; i < assets.size(); i++) {
            Asset& a = assets[i];
            if (a.job && a.job->done) {
                auto& b = a.job->built;
                if (a.job->key == a.key || !a.mesh) { a.mesh = b.mesh.indices.empty() ? nullptr : r->createMesh(b.mesh); a.box = b.box; a.stats = b.stats; a.tris = b.mesh.triangles(); a.cropped = b.cropped; a.empty = b.mesh.indices.empty(); }
                a.shownKey = a.job->key; a.job.reset();
            }
            if (!a.job && a.shownKey != a.key) { // one build at a time per object, always of the newest version
                a.job = std::make_shared<Job>(); a.job->key = a.key;
                Jobs::get().async([j = a.job, c = compileShape(proj.objects[i].graph)] { j->built = shape::build([c](vec3 p) { return c->eval(c->root, p); }, c->mesher, c->detail, c->simplify); j->done = true; });
            }
            world.types[i].name = proj.objects[i].name; world.types[i].mesh = a.mesh; world.types[i].box = a.empty ? AABB{{0, 0, 0}, {0, 0, 0}} : a.box;
        }
    }
    bool built() { for (auto& a : assets) if (a.job || a.shownKey != a.key) return false; return !dirty; }
    void play() {
        if (playing) return;
        for (auto& a : assets) if (!a.mesh && !a.empty) { autoPlay = true; return; }
        endEdit(true); playing = gameFocus = true; world.engine = en; world.input = &gameInput; gameInput = {}; runner = {}; runner.load(proj); runner.bind(world); world.log.clear(); world.start();
        if (!maximised && !logic()) { tab = int(proj.objects.size()); sel.clear(); }
        say("Playing. Click the game to control it, Esc to stop");
    }
    void stop() { autoPlay = false; if (!playing) return; playing = gameFocus = maximised = false; world.clearHandlers(); say("Stopped"); }

    // ===== node layout =======================================================
    float widgetWidth(const Node& n, int i) {
        auto& p = n.def->in[size_t(i)];
        if (graph().into(n.id, i)) return 0;
        switch (p.type) {
        case Pin::Float: return 62;
        case Pin::Vec: return 3 * 56;
        case Pin::Color: return 40;
        case Pin::Bool: return 18;
        case Pin::Key: return 74;
        case Pin::Choice: { size_t m = 0; for (auto& o : split(p.text, '|')) m = std::max(m, o.size()); return float(m) * 9 + 26; }
        case Pin::Type: return float(std::max<size_t>(8, n.str[size_t(i)].size())) * 9 + 26;
        case Pin::Text: return clamp(float(n.str[size_t(i)].size()) * 9 + 16, 80, 240);
        default: return 0;
        }
    }
    static float labelW(const char* s) { return *s ? float(strlen(s)) * 9 + 8 : 0; }
    R nodeRect(const Node& n) { // in graph units
        if (n.def->kind == Kind::Comment) return {n.x, n.y, n.w, n.h};
        float l = 0, o = 0;
        for (size_t i = 0; i < n.def->in.size(); i++) l = std::max(l, 20 + labelW(n.def->in[i].name) + widgetWidth(n, int(i)));
        for (auto& p : n.def->out) o = std::max(o, 20 + labelW(p.name));
        float w = std::max({float(strlen(n.def->name)) * 9 + 30, l + o + 8, 110.f});
        return {n.x, n.y, std::ceil(w / 10) * 10, HEAD + 6 + ROW * float(std::max<size_t>(1, std::max(n.def->in.size(), n.def->out.size()))) + 4};
    }
    vec2 toScreen(float x, float y) { View& v = view(); return {graphR.x + (x + v.x) * v.zoom, graphR.y + (y + v.y) * v.zoom}; }
    vec2 toGraph(float x, float y) { View& v = view(); return {(x - graphR.x) / v.zoom - v.x, (y - graphR.y) / v.zoom - v.y}; }
    vec2 pinPos(const Node& n, int i, bool out) { R q = nodeRect(n); return toScreen(out ? q.x + q.w - 10 : q.x + 10, q.y + HEAD + 6 + ROW * (float(i) + 0.5f)); }
    void widgetParts(std::vector<Wid>& v, const Node& n, int i, R q) {
        Pin t = n.def->in[size_t(i)].type;
        if (t == Pin::Vec) for (int c = 0; c < 3; c++) v.push_back({n.id, i, c, {q.x + q.w / 3 * float(c), q.y, q.w / 3 - 2 * (q.h / 20), q.h}, t});
        else v.push_back({n.id, i, 0, q, t});
    }
    std::vector<Wid> widgets(const Node& n) {
        std::vector<Wid> v; if (n.def->kind == Kind::Comment) return v;
        float z = view().zoom; R q = nodeRect(n);
        for (size_t i = 0; i < n.def->in.size(); i++) {
            float w = widgetWidth(n, int(i)); if (w <= 0) continue;
            vec2 p = toScreen(q.x + 20 + labelW(n.def->in[i].name), q.y + HEAD + 6 + ROW * float(i) + 2);
            widgetParts(v, n, int(i), {p.x, p.y, w * z, 20 * z});
        }
        return v;
    }
    std::vector<Node*> drawOrder() { std::vector<Node*> v; for (auto& n : graph().nodes) v.push_back(&n); std::stable_sort(v.begin(), v.end(), [&](Node* a, Node* b) { bool ca = a->def->kind == Kind::Comment, cb = b->def->kind == Kind::Comment; return ca != cb ? ca : order[a->id] < order[b->id]; }); return v; }
    Node* nodeAt(float x, float y) {
        auto v = drawOrder(); vec2 g = toGraph(x, y);
        for (size_t i = v.size(); i-- > 0;) { R q = nodeRect(*v[i]); if (v[i]->def->kind == Kind::Comment) q.h = HEAD + 4; if (q.has(g.x, g.y)) return v[i]; }
        return nullptr;
    }
    bool pinAt(float x, float y, Wire& w) {
        float best = 13 * std::max(view().zoom, 0.7f); bool hit = false;
        for (auto& n : graph().nodes) for (int o = 0; o < 2; o++) for (size_t i = 0; i < (o ? n.def->out : n.def->in).size(); i++) {
            Pin t = (o ? n.def->out : n.def->in)[i].type; if (literalOnly(t) || n.def->kind == Kind::Comment) continue;
            vec2 p = pinPos(n, int(i), o); float d = std::hypot(p.x - x, p.y - y); if (d < best) { best = d; w = {n.id, int(i), o == 1}; hit = true; }
        }
        return hit;
    }
    Pin typeOf(const Wire& w) { Node* n = graph().find(w.node); return n ? (w.out ? n->def->out : n->def->in)[size_t(w.pin)].type : Pin::Float; }
    static void curve(vec2 a, vec2 b, float z, std::vector<vec2>& out) {
        float d = std::max(30 * z, std::min(std::fabs(b.x - a.x) * 0.5f + std::fabs(b.y - a.y) * 0.12f, 160 * z)); int n = 22;
        for (int i = 0; i <= n; i++) { float t = float(i) / float(n), u = 1 - t; out.push_back({u * u * u * a.x + 3 * u * u * t * (a.x + d) + 3 * u * t * t * (b.x - d) + t * t * t * b.x, u * u * u * a.y + 3 * u * u * t * a.y + 3 * u * t * t * b.y + t * t * t * b.y}); }
    }
    const Link* linkAt(float x, float y) {
        for (auto& l : graph().links) {
            Node *a = graph().find(l.from), *b = graph().find(l.to); std::vector<vec2> c; curve(pinPos(*a, l.fromPin, true), pinPos(*b, l.toPin, false), view().zoom, c);
            for (size_t i = 1; i < c.size(); i++) { float dx = c[i].x - c[i - 1].x, dy = c[i].y - c[i - 1].y, t = saturate(((x - c[i - 1].x) * dx + (y - c[i - 1].y) * dy) / (dx * dx + dy * dy + 1e-6f)); if (std::hypot(x - c[i - 1].x - dx * t, y - c[i - 1].y - dy * t) < 6) return &l; }
        }
        return nullptr;
    }
    void fitView() {
        View& v = view(); v.fit = false; AABB b; for (auto& n : graph().nodes) if (sel.empty() || sel.count(n.id)) { R q = nodeRect(n); b.add({q.x, q.y, 0}); b.add({q.x + q.w, q.y + q.h, 0}); }
        if (b.lo.x > b.hi.x) { v = {30, 40, 0.8f, false}; return; }
        float w = b.hi.x - b.lo.x + 60, h = b.hi.y - b.lo.y + 60; v.zoom = clamp(std::min(graphR.w / w, graphR.h / h), 0.6f, 1.0f);
        v.x = -b.lo.x + 30; v.y = -b.lo.y + 30;
        if (w * v.zoom < graphR.w) v.x += (graphR.w / v.zoom - w) / 2;
        if (h * v.zoom < graphR.h) v.y += (graphR.h / v.zoom - h) / 2;
    }

    // ===== editing ===========================================================
    Node& addNode(const NodeDef* d, float x, float y) {
        Node& n = graph().add(d, x, y); order[n.id] = ++top;
        for (size_t i = 0; i < d->in.size(); i++) if (d->in[i].type == Pin::Type && !proj.objects.empty()) n.str[i] = proj.objects[0].name;
        return n;
    }
    void tryConnect(Wire a, Wire b) {
        if (a.out == b.out) return;
        if (!a.out) std::swap(a, b);
        std::string e = graph().connect({a.node, a.pin, b.node, b.pin});
        if (!e.empty()) say(e, {1, 0.6f, 0.3f, 1}); else commit();
    }
    bool autoConnect(Wire w, Node& n) { // first pin that fits
        Pin t = typeOf(w); auto& v = w.out ? n.def->in : n.def->out;
        for (int pass = 0; pass < 2; pass++) for (size_t i = 0; i < v.size(); i++) {
            bool exact = v[i].type == t, ok = w.out ? canConnect(t, v[i].type) : canConnect(v[i].type, t);
            if (ok && (exact || pass) && (!w.out || t == Pin::Exec || !graph().into(n.id, int(i)))) { tryConnect(w, {n.id, int(i), !w.out}); return true; }
        }
        return false;
    }
    void disconnect(const Wire& w) { auto& l = graph().links; l.erase(std::remove_if(l.begin(), l.end(), [&](const Link& k) { return w.out ? k.from == w.node && k.fromPin == w.pin : k.to == w.node && k.toPin == w.pin; }), l.end()); commit(); }
    void deleteSelection() { if (sel.empty()) return; for (int i : sel) graph().remove(i); sel.clear(); commit(); }
    void copy() { clipboard = {}; clipboard.kind = graph().kind; for (auto& n : graph().nodes) if (sel.count(n.id)) clipboard.nodes.push_back(n); for (auto& l : graph().links) if (sel.count(l.from) && sel.count(l.to)) clipboard.links.push_back(l); if (!sel.empty()) say(std::to_string(sel.size()) + " nodes copied"); }
    void paste(float gx, float gy) {
        if (clipboard.nodes.empty()) return;
        float x0 = 1e9f, y0 = 1e9f; for (auto& n : clipboard.nodes) { x0 = std::min(x0, n.x); y0 = std::min(y0, n.y); }
        std::map<int, int> ids; sel.clear(); int skipped = 0;
        for (Node n : clipboard.nodes) { if (!(n.def->graphs & graph().kind)) { skipped++; continue; } int old = n.id; n.id = graph().nextId++; n.x += gx - x0; n.y += gy - y0; ids[old] = n.id; sel.insert(n.id); order[n.id] = ++top; graph().nodes.push_back(n); }
        for (auto& l : clipboard.links) if (ids.count(l.from) && ids.count(l.to)) graph().connect({ids[l.from], l.fromPin, ids[l.to], l.toPin});
        if (skipped) say(std::to_string(skipped) + " nodes don't work in this kind of graph", {1, 0.7f, 0.3f, 1});
        commit();
    }
    void addComment() {
        AABB b; for (int i : sel) if (Node* n = graph().find(i)) { R q = nodeRect(*n); b.add({q.x, q.y, 0}); b.add({q.x + q.w, q.y + q.h, 0}); }
        vec2 g = toGraph(mx, my); if (b.lo.x > b.hi.x) { b.add({g.x, g.y, 0}); b.add({g.x + 280, g.y + 140, 0}); }
        Node& n = addNode(findDef("Comment"), b.lo.x - 20, b.lo.y - 44); n.w = b.hi.x - b.lo.x + 40; n.h = b.hi.y - b.lo.y + 64; sel = {n.id}; commit(); beginEdit(1, n.id, 0, 0, n.str[0]);
    }
    void beginEdit(int what, int node, int pin, int comp, const std::string& s) { edit = {true, true, what, node, pin, comp, s, s.size()}; }
    void endEdit(bool keep) {
        if (!edit.on) return;
        Edit e = edit; edit.on = false; if (!keep) return;
        if (e.what == 1) if (Node* n = graph().find(e.node)) {
            Pin t = n->def->in[size_t(e.pin)].type;
            if (t == Pin::Text) n->str[size_t(e.pin)] = e.s;
            else { char* end; float f = strtof(e.s.c_str(), &end); if (end != e.s.c_str() && std::isfinite(f)) setNumber(*n, e.pin, e.comp, f); else say("That isn't a number", {1, 0.6f, 0.3f, 1}); }
            commit();
        }
        if (e.what == 2 && !e.s.empty()) { proj.name = e.s; commit(); }
        if (e.what == 3 && !e.s.empty() && !logic() && e.s != proj.objects[size_t(tab)].name) {
            std::string old = proj.objects[size_t(tab)].name; proj.objects[size_t(tab)].name = ""; std::string n = freeName(e.s); proj.objects[size_t(tab)].name = n;
            for (auto& k : proj.logic.nodes) for (size_t i = 0; i < k.str.size(); i++) if (k.def->in[i].type == Pin::Type && k.str[i] == old) k.str[i] = n;
            commit();
        }
    }
    void setNumber(Node& n, int pin, int comp, float f) { auto& p = n.def->in[size_t(pin)]; f = clamp(f, p.lo, p.hi); vec3& v = n.val[size_t(pin)]; if (p.type == Pin::Vec) v[comp] = f; else v = vec3(f); changed(); }
    void clickWidget(const Wid& w) {
        Node* n = graph().find(w.node); if (!n) return;
        auto& p = n->def->in[size_t(w.pin)]; vec3& v = n->val[size_t(w.pin)];
        switch (w.type) {
        case Pin::Float: case Pin::Vec: { char b[32]; snprintf(b, sizeof b, "%.6g", double(w.type == Pin::Vec ? v[w.comp] : v.x)); beginEdit(1, w.node, w.pin, w.comp, b); break; }
        case Pin::Text: beginEdit(1, w.node, w.pin, 0, n->str[size_t(w.pin)]); break;
        case Pin::Key: edit = {}; edit.on = true; edit.what = 5; edit.node = w.node; edit.pin = w.pin; say("Press the key you want"); break;
        case Pin::Bool: v = vec3(v.x > 0.5f ? 0.f : 1.f); commit(); break;
        case Pin::Color: hsv = toHSV(shown(v)); popFor = w; popR = place(w.r.x, w.r.y + w.r.h + 4, 236, 190); pop = Pop::Color; break;
        case Pin::Choice: popList = split(p.text, '|'); openList(w); break;
        case Pin::Type: popList.clear(); for (auto& o : proj.objects) popList.push_back(o.name); openList(w); break;
        default: break;
        }
    }
    R place(float x, float y, float w, float h) { return {clamp(x, 4, std::max(4.f, W - w - 4)), clamp(y, 4, std::max(4.f, H - h - 4)), w, h}; }
    void openList(const Wid& w) { popFor = w; size_t m = 8; for (auto& s : popList) m = std::max(m, s.size()); popR = place(w.r.x, w.r.y + w.r.h + 2, float(m) * 9 + 24, float(popList.size()) * 24 + 8); pop = Pop::List; }
    void openSearch(float x, float y, bool fromWire) { vec2 g = toGraph(x, y); popGX = g.x; popGY = g.y; popWire = fromWire; popR = place(x, y, 420, 432); pop = Pop::Search; popSel = popScroll = 0; edit = {true, false, 4, 0, 0, 0, "", 0}; filter(); }
    void filter() {
        found.clear(); std::vector<std::pair<int, const NodeDef*>> v; std::vector<std::string> words = split(lower(edit.s), ' ');
        for (auto& d : library()) {
            if (!(d.graphs & graph().kind)) continue;
            if (popWire) { Pin t = typeOf(wire); bool ok = false; for (auto& p : wire.out ? d.in : d.out) ok |= wire.out ? canConnect(t, p.type) : canConnect(p.type, t); if (!ok) continue; }
            std::string n = lower(d.name), all = n + " " + lower(d.category) + " " + lower(d.help); int score = 0; bool ok = true;
            for (auto& w : words) { if (w.empty()) continue; if (n.rfind(w, 0) == 0) score += 4; else if (n.find(" " + w) != std::string::npos) score += 3; else if (n.find(w) != std::string::npos) score += 2; else if (all.find(w) == std::string::npos) ok = false; }
            if (ok) v.push_back({-score, &d});
        }
        std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (auto& k : v) found.push_back(k.second);
        popSel = std::min(popSel, std::max(0, int(found.size()) - 1));
    }
    void choose(int i) {
        if (i < 0 || i >= int(found.size())) return;
        const NodeDef* d = found[size_t(i)]; pop = Pop::None; edit = {};
        Node& n = addNode(d, popGX, popGY - (popWire ? HEAD + ROW * 0.5f : 0)); int id = n.id;
        if (popWire && !wire.out) n.x -= nodeRect(n).w;
        sel = {id}; bool linked = popWire && autoConnect(wire, *graph().find(id)); if (!linked) commit();
    }

    // ===== input =============================================================
    void typing(Input& in) {
        if (!edit.on) return;
        if (edit.what == 5) { for (int k = 32; k < 512; k++) if (in.hit[k]) { edit.on = false; if (k != GLFW_KEY_ESCAPE) if (Node* n = graph().find(edit.node)) { n->val[size_t(edit.pin)] = vec3(float(k)); commit(); say("Key set to " + keyName(k)); } in.hit[k] = false; return; } return; }
        std::string before = edit.s; bool ctrl = in.down[GLFW_KEY_LEFT_CONTROL] || in.down[GLFW_KEY_RIGHT_CONTROL];
        if (!in.typed.empty() && !ctrl) { if (edit.fresh) { edit.s.clear(); edit.caret = 0; } edit.s.insert(edit.caret, in.typed); edit.caret += in.typed.size(); edit.fresh = false; }
        if (in.rep[GLFW_KEY_BACKSPACE]) { if (edit.fresh) { edit.s.clear(); edit.caret = 0; } else if (edit.caret) edit.s.erase(--edit.caret, 1); edit.fresh = false; }
        if (in.rep[GLFW_KEY_DELETE]) { if (edit.fresh) { edit.s.clear(); edit.caret = 0; } else if (edit.caret < edit.s.size()) edit.s.erase(edit.caret, 1); edit.fresh = false; }
        if (in.rep[GLFW_KEY_LEFT]) { edit.fresh = false; if (edit.caret) edit.caret--; }
        if (in.rep[GLFW_KEY_RIGHT]) { edit.fresh = false; if (edit.caret < edit.s.size()) edit.caret++; }
        if (in.hit[GLFW_KEY_HOME]) { edit.caret = 0; edit.fresh = false; }
        if (in.hit[GLFW_KEY_END]) { edit.caret = edit.s.size(); edit.fresh = false; }
        if (edit.what == 4) {
            if (edit.s != before) { popSel = popScroll = 0; filter(); }
            if (in.rep[GLFW_KEY_DOWN]) popSel = std::min(popSel + 1, int(found.size()) - 1);
            if (in.rep[GLFW_KEY_UP]) popSel = std::max(popSel - 1, 0);
            popScroll = std::clamp(popScroll, std::max(0, popSel - 13), std::max(0, popSel));
            if (in.hit[GLFW_KEY_ENTER] || in.hit[GLFW_KEY_KP_ENTER]) choose(popSel);
            return;
        }
        if (in.hit[GLFW_KEY_ENTER] || in.hit[GLFW_KEY_KP_ENTER]) endEdit(true);
        if (in.hit[GLFW_KEY_TAB]) { // on to the next number
            Edit e = edit; endEdit(true); Node* n = e.what == 1 ? graph().find(e.node) : nullptr;
            if (n) { auto w = widgets(*n); for (size_t i = 0; i + 1 < w.size(); i++) if (w[i].pin == e.pin && w[i].comp == e.comp) { Pin t = w[i + 1].type; if (t == Pin::Float || t == Pin::Vec || t == Pin::Text) clickWidget(w[i + 1]); break; } }
        }
    }
    void shortcuts(Input& in) {
        bool ctrl = in.down[GLFW_KEY_LEFT_CONTROL] || in.down[GLFW_KEY_RIGHT_CONTROL], shift = in.down[GLFW_KEY_LEFT_SHIFT] || in.down[GLFW_KEY_RIGHT_SHIFT];
        if (in.hit[GLFW_KEY_ESCAPE]) { if (pop != Pop::None) { pop = Pop::None; edit = {}; } else if (edit.on) edit.on = false; else if (playing) stop(); else sel.clear(); return; }
        if (in.hit[GLFW_KEY_F5]) { playing ? stop() : play(); return; }
        if (in.hit[GLFW_KEY_F11]) { maximised = !maximised; return; }
        if (edit.on) return;
        if (ctrl) {
            if (in.hit[GLFW_KEY_S]) save();
            if (in.rep[GLFW_KEY_Z]) shift ? doRedo() : doUndo();
            if (in.rep[GLFW_KEY_Y]) doRedo();
            if (gameFocus && playing) return;
            if (in.hit[GLFW_KEY_C]) copy();
            if (in.hit[GLFW_KEY_X]) { copy(); deleteSelection(); }
            if (in.hit[GLFW_KEY_V]) { vec2 g = toGraph(mx, my); if (!graphR.has(mx, my)) g = toGraph(graphR.x + 60, graphR.y + 60); paste(g.x, g.y); }
            if (in.hit[GLFW_KEY_D] && !sel.empty()) { Graph keep = clipboard; copy(); float x = 1e9f, y = 1e9f; for (auto& n : clipboard.nodes) { x = std::min(x, n.x); y = std::min(y, n.y); } paste(x + 30, y + 30); clipboard = keep; }
            if (in.hit[GLFW_KEY_A]) { sel.clear(); for (auto& n : graph().nodes) sel.insert(n.id); }
            return;
        }
        if (playing && gameFocus) return; // the game has the keyboard
        if (in.hit[GLFW_KEY_DELETE] || in.hit[GLFW_KEY_BACKSPACE]) deleteSelection();
        if (in.hit[GLFW_KEY_C]) addComment();
        if (in.hit[GLFW_KEY_F]) fitView();
        if (in.hit[GLFW_KEY_SPACE] && graphR.has(mx, my) && pop == Pop::None) { openSearch(mx, my, false); in.typed.clear(); }
    }
    void mouse(Input& in) {
        bool alt = in.down[GLFW_KEY_LEFT_ALT], shift = in.down[GLFW_KEY_LEFT_SHIFT], ctrl = in.down[GLFW_KEY_LEFT_CONTROL];
        float dx = mx - lastX, dy = my - lastY;
        if (std::hypot(mx - pressX, my - pressY) > 4) moved = true;
        // --- a popup takes everything
        if (pop != Pop::None && drag == Drag::None) {
            if (pop == Pop::History && in.wheel != 0) popScroll = std::clamp(popScroll - int(in.wheel * 3), 0, std::max(0, int(popList.size()) - 14));
            if (pop == Pop::Search && in.wheel != 0) popScroll = std::clamp(popScroll - int(in.wheel * 3), 0, std::max(0, int(found.size()) - 14));
            if (in.click[0] || in.click[1]) {
                if (!popR.has(mx, my)) { if (pop == Pop::Color) commit(); pop = Pop::None; edit = {}; return; }
                float ly = my - popR.y;
                if (pop == Pop::Search && ly > 34 && ly < 34 + 14 * 24) choose(popScroll + int((ly - 34) / 24));
                else if (pop == Pop::List) { int i = int((ly - 4) / 24); if (Node* n = graph().find(popFor.node); n && i >= 0 && i < int(popList.size())) { if (popFor.type == Pin::Type) n->str[size_t(popFor.pin)] = popList[size_t(i)]; else n->val[size_t(popFor.pin)] = vec3(float(i)); pop = Pop::None; commit(); } }
                else if (pop == Pop::Open) { int i = int((ly - 34) / 24); if (ly > 34 && i < int(popList.size())) openFile(folder() / popList[size_t(i)]); }
                else if (pop == Pop::History) { int i = int((ly - 34) / 24) + popScroll; if (ly > 34 && i < int(popList.size())) bringBack(popList[size_t(i)]); }
                else if (pop == Pop::Version) { for (auto& b : popButtons) if (b.first.has(mx, my)) { auto f = b.second; f(); break; } }
                else if (pop == Pop::Color) { pressX = mx; pressY = my; drag = mx < popR.x + 190 ? Drag::SV : Drag::Hue; }
            }
            if (drag == Drag::None) return;
        }
        // --- press
        if (drag == Drag::None && (in.click[0] || in.click[1] || in.click[2])) {
            pressX = mx; pressY = my; moved = false;
            bool overGraph = graphR.has(mx, my) && !maximised;
            if (edit.on) endEdit(true);
            gameFocus = playing && viewR.has(mx, my);
            for (auto& b : buttons) if (in.click[0] && b.first.has(mx, my)) { auto f = b.second; f(); return; }
            if (!maximised && std::fabs(mx - viewR.x) < 5 && my > viewR.y) { drag = Drag::SplitX; return; }
            if (!maximised && std::fabs(my - sideR.y) < 5 && mx > viewR.x) { drag = Drag::SplitY; return; }
            for (auto& w : panelWids) if (in.click[0] && w.r.has(mx, my)) { startWidget(w); return; }
            if (viewR.has(mx, my)) { if (!playing || !world.hasCamera()) drag = Drag::Orbit; return; }
            if (!overGraph) return;
            if (in.click[1] || in.click[2]) { drag = Drag::Pan; return; }
            Wire p;
            if (pinAt(mx, my, p)) {
                if (alt) { disconnect(p); return; }
                wire = p; drag = Drag::Wire;
                if (!p.out) if (const Link* l = graph().into(p.node, p.pin); l && typeOf(p) != Pin::Exec) { wire = {l->from, l->fromPin, true}; Link k = *l; auto& v = graph().links; v.erase(std::remove(v.begin(), v.end(), k), v.end()); changed(); } // pick up the existing wire
                return;
            }
            vec2 g = toGraph(mx, my);
            for (auto& n : graph().nodes) if (n.def->kind == Kind::Comment && std::fabs(g.x - n.x - n.w) < 14 && std::fabs(g.y - n.y - n.h) < 14) { resizing = n.id; drag = Drag::Resize; return; }
            if (Node* n = nodeAt(mx, my)) {
                for (auto& w : widgets(*n)) if (w.r.has(mx, my)) { sel = {n->id}; startWidget(w); return; }
                order[n->id] = ++top;
                if (shift || ctrl) { if (sel.count(n->id)) sel.erase(n->id); else sel.insert(n->id); } else if (!sel.count(n->id)) sel = {n->id};
                dragFrom.clear();
                for (int i : sel) if (Node* k = graph().find(i)) { dragFrom[i] = {k->x, k->y}; if (k->def->kind == Kind::Comment) for (auto& m : graph().nodes) { R q = nodeRect(m); if (q.x >= k->x && q.y >= k->y && q.x + q.w <= k->x + k->w + 1 && q.y + q.h <= k->y + k->h + 1) dragFrom[m.id] = {m.x, m.y}; } }
                drag = Drag::Nodes; return;
            }
            if (alt) { if (const Link* l = linkAt(mx, my)) { Link k = *l; auto& v = graph().links; v.erase(std::remove(v.begin(), v.end(), k), v.end()); commit(); return; } }
            if (!shift) sel.clear();
            drag = Drag::Box; return;
        }
        // --- drag
        float z = view().zoom; bool up = !in.mouse[0] && !in.mouse[1] && !in.mouse[2];
        switch (drag) {
        case Drag::Pan: if (moved) { view().x += dx / z; view().y += dy / z; } break;
        case Drag::Nodes: if (moved) { float gx = (mx - pressX) / z, gy = (my - pressY) / z; for (auto& [i, p] : dragFrom) if (Node* n = graph().find(i)) { n->x = std::round((p.x + gx) / 10) * 10; n->y = std::round((p.y + gy) / 10) * 10; } } break;
        case Drag::Resize: if (Node* n = graph().find(resizing)) { vec2 g = toGraph(mx, my); n->w = std::max(120.f, g.x - n->x); n->h = std::max(60.f, g.y - n->y); } break;
        case Drag::Value: if (Node* n = graph().find(hot.node); n && moved && (hot.type == Pin::Float || hot.type == Pin::Vec) && dx != 0) { vec3& v = n->val[size_t(hot.pin)]; float s = n->def->in[size_t(hot.pin)].step * (shift ? 10.f : ctrl ? 0.1f : 1.f); setNumber(*n, hot.pin, hot.comp, (hot.type == Pin::Vec ? v[hot.comp] : v.x) + dx * s); } break;
        case Drag::Orbit: world.orbitYaw -= dx * 0.4f; world.orbitPitch = clamp(world.orbitPitch + dy * 0.3f, -5, 88); break;
        case Drag::SplitX: splitX = clamp(mx / W, 0.25f, 0.8f); break;
        case Drag::SplitY: splitY = clamp((my - 40) / (H - 64), 0.2f, 0.85f); break;
        case Drag::SV: hsv.y = saturate((mx - popR.x - 10) / 170); hsv.z = 1 - saturate((my - popR.y - 10) / 170); setColor(); break;
        case Drag::Hue: hsv.x = std::min(saturate((my - popR.y - 10) / 170), 0.9999f); setColor(); break;
        default: break;
        }
        if (drag != Drag::None && up) {
            Drag d = drag; drag = Drag::None;
            if (d == Drag::Pan && !moved) openSearch(mx, my, false);
            if (d == Drag::Nodes || d == Drag::Resize) commit();
            if (d == Drag::Value) { if (moved) commit(); else clickWidget(hot); }
            if (d == Drag::Wire) {
                Wire q; if (pinAt(mx, my, q) && (q.node != wire.node)) tryConnect(wire, q);
                else if (Node* n = nodeAt(mx, my); n && n->id != wire.node && n->def->kind != Kind::Comment) { if (!autoConnect(wire, *n)) { say("Nothing on that node fits this wire", {1, 0.6f, 0.3f, 1}); commit(); } }
                else if (moved && graphR.has(mx, my) && (!n || n->id != wire.node)) openSearch(mx, my, true);
                else commit();
            }
            if (d == Drag::Box && moved) { vec2 a = toGraph(std::min(mx, pressX), std::min(my, pressY)), b = toGraph(std::max(mx, pressX), std::max(my, pressY)); for (auto& n : graph().nodes) { R q = nodeRect(n); bool c = n.def->kind == Kind::Comment; if (c ? q.x >= a.x && q.y >= a.y && q.x + q.w <= b.x && q.y + q.h <= b.y : q.x < b.x && q.x + q.w > a.x && q.y < b.y && q.y + q.h > a.y) sel.insert(n.id); } }
        }
        if (in.wheel != 0 && pop == Pop::None) {
            if (viewR.has(mx, my)) world.orbitDist = clamp(world.orbitDist * std::pow(0.88f, in.wheel), 0.8f, 150);
            else if (graphR.has(mx, my) && !maximised) { vec2 g = toGraph(mx, my); View& v = view(); v.zoom = clamp(v.zoom * std::pow(1.12f, in.wheel), 0.2f, 1.6f); if (std::fabs(v.zoom - 1) < 0.05f) v.zoom = 1; v.x = (mx - graphR.x) / v.zoom - g.x; v.y = (my - graphR.y) / v.zoom - g.y; }
        }
    }
    void startWidget(const Wid& w) { hot = w; drag = Drag::Value; }
    void setColor() { if (Node* n = graph().find(popFor.node)) { vec3 c = fromHSV(hsv); n->val[size_t(popFor.pin)] = c * c; changed(); } }

    // ===== drawing ===========================================================
    void button(R q, const std::string& s, std::function<void()> f, vec4 c = {0.18f, 0.19f, 0.22f, 1}, bool on = true) {
        bool h = on && q.has(mx, my) && pop == Pop::None && drag == Drag::None;
        if (h) c = {c.x + 0.07f, c.y + 0.07f, c.z + 0.07f, 1};
        r->rect(q.x, q.y, q.w, q.h, c, 5);
        r->text(q.x + (q.w - float(s.size()) * 9) / 2, q.y + (q.h - 18) / 2, s, on ? kText : vec4(0.4f, 0.42f, 0.46f, 1));
        if (on) buttons.push_back({q, std::move(f)});
    }
    void field(R q, const std::string& s, bool editing, float k = 1) {
        r->rect(q.x, q.y, q.w, q.h, editing ? vec4(0.02f, 0.09f, 0.16f, 1) : kField, 3 * k);
        if (!editing) { size_t fit = size_t(std::max(1.f, (q.w - 6 * k) / (9 * k))); r->text(q.x + 5 * k, q.y + (q.h - 18 * k) / 2, s.size() > fit ? s.substr(0, fit) : s, kText, k); return; }
        size_t fit = size_t(std::max(1.f, (q.w - 12 * k) / (9 * k))), from = edit.caret > fit ? edit.caret - fit : 0; std::string t = edit.s.substr(from, fit);
        if (edit.fresh) r->rect(q.x + 4 * k, q.y + 2 * k, float(t.size()) * 9 * k + 2, q.h - 4 * k, {0.15f, 0.35f, 0.65f, 1});
        r->text(q.x + 5 * k, q.y + (q.h - 18 * k) / 2, t, {1, 1, 1, 1}, k);
        if (std::fmod(now, 1.f) < 0.55f) r->rect(q.x + 5 * k + float(edit.caret - from) * 9 * k, q.y + 3 * k, 1.5f, q.h - 6 * k, kAccent);
    }
    void drawWidget(const Wid& w, float k) {
        Node* n = graph().find(w.node); if (!n) return;
        auto& p = n->def->in[size_t(w.pin)]; vec3 v = n->val[size_t(w.pin)]; R q = w.r; bool ed = edit.on && edit.what == 1 && edit.node == w.node && edit.pin == w.pin && edit.comp == w.comp;
        bool h = q.has(mx, my) && pop == Pop::None && drag == Drag::None;
        switch (w.type) {
        case Pin::Float: case Pin::Vec: field(q, shortNum(w.type == Pin::Vec ? v[w.comp] : v.x), ed, k); if (w.type == Pin::Vec) { const vec4 c[3] = {{0.9f, 0.25f, 0.2f, 1}, {0.4f, 0.85f, 0.3f, 1}, {0.3f, 0.5f, 1, 1}}; r->rect(q.x, q.y + 2 * k, 2 * k, q.h - 4 * k, c[w.comp]); } break;
        case Pin::Text: field(q, n->str[size_t(w.pin)], ed, k); break;
        case Pin::Bool: r->rect(q.x, q.y + 1 * k, 18 * k, 18 * k, kField, 3 * k); if (v.x > 0.5f) { r->line(q.x + 4 * k, q.y + 10 * k, q.x + 8 * k, q.y + 14 * k, 2.4f * k, kAccent); r->line(q.x + 8 * k, q.y + 14 * k, q.x + 14 * k, q.y + 5 * k, 2.4f * k, kAccent); } break;
        case Pin::Color: { vec3 c = shown(v); r->rect(q.x, q.y, q.w, q.h, {0, 0, 0, 1}, 4 * k); r->rect(q.x + 1, q.y + 1, q.w - 2, q.h - 2, {c, 1}, 3 * k); break; }
        case Pin::Key: field(q, edit.on && edit.what == 5 && edit.node == w.node ? "..." : keyName(int(v.x)), false, k); break;
        case Pin::Choice: case Pin::Type: {
            auto o = split(p.text, '|'); std::string s = w.type == Pin::Type ? n->str[size_t(w.pin)] : size_t(v.x) < o.size() ? o[size_t(v.x)] : "?";
            if (w.type == Pin::Type && proj.indexOf(s) < 0) s = "(missing)";
            field(q, s, false, k); float x = q.x + q.w - 11 * k, y = q.y + q.h / 2; r->line(x - 4 * k, y - 2 * k, x, y + 2 * k, 1.6f * k, kDim); r->line(x, y + 2 * k, x + 4 * k, y - 2 * k, 1.6f * k, kDim); break; }
        default: break;
        }
        if (h) r->rect(q.x, q.y + q.h - 1.5f, q.w, 1.5f, kAccent);
    }
    void drawPin(vec2 p, Pin t, bool on, float z, bool glow) {
        vec4 c = pinColor(t);
        if (glow) r->circle(p.x, p.y, 12 * z, {c.x, c.y, c.z, 0.28f});
        if (t == Pin::Exec) {
            float a = 4.5f * z, b = 5.5f * z;
            r->line(p.x - a, p.y - b, p.x + a, p.y, 1.6f * z, c); r->line(p.x + a, p.y, p.x - a, p.y + b, 1.6f * z, c); r->line(p.x - a, p.y + b, p.x - a, p.y - b, 1.6f * z, c);
            if (on) for (int i = 1; i < 5; i++) { float u = float(i) / 5; r->line(p.x - a, p.y - b * (1 - u), p.x + a * (2 * u - 1) + a * 0.4f, p.y - b * (1 - u) * 0.6f, 2 * z, c); r->line(p.x - a, p.y + b * (1 - u), p.x + a * (2 * u - 1) + a * 0.4f, p.y + b * (1 - u) * 0.6f, 2 * z, c); }
        } else { r->circle(p.x, p.y, 5.8f * z, c); if (!on) r->circle(p.x, p.y, 3.8f * z, {0.07f, 0.075f, 0.085f, 1}); }
    }
    void drawGraph() {
        View& v = view(); float z = v.zoom; Graph& gr = graph(); R q = graphR;
        r->clip(q.x, q.y, q.w, q.h); r->rect(q.x, q.y, q.w, q.h, {0.062f, 0.066f, 0.076f, 1});
        for (int big = 0; big < 2; big++) { float s = (big ? 160 : 20) * z; if (s < 9) continue; vec4 c = big ? vec4(0, 0, 0, 0.55f) : vec4(1, 1, 1, 0.022f); for (float x = std::fmod(v.x * z, s); x < q.w; x += s) r->rect(q.x + x, q.y, 1, q.h, c); for (float y = std::fmod(v.y * z, s); y < q.h; y += s) r->rect(q.x, q.y + y, q.w, 1, c); }
        auto nodes = drawOrder();
        for (Node* n : nodes) if (n->def->kind == Kind::Comment) {
            vec2 p = toScreen(n->x, n->y); vec3 c = shown(n->val[1]); bool s = sel.count(n->id), ed = edit.on && edit.what == 1 && edit.node == n->id;
            if (s) r->rect(p.x - 2, p.y - 2, n->w * z + 4, n->h * z + 4, kAccent, 8 * z);
            if (s) r->rect(p.x, p.y, n->w * z, n->h * z, {0.07f, 0.075f, 0.085f, 1}, 7 * z);
            r->rect(p.x, p.y, n->w * z, n->h * z, {c, 0.13f}, 7 * z); r->rect(p.x, p.y, n->w * z, (HEAD + 4) * z, {c * 0.75f, 0.85f}, 7 * z);
            if (ed) field({p.x + 6 * z, p.y + 4 * z, n->w * z - 12 * z, 22 * z}, "", true, z); else r->text(p.x + 11 * z, p.y + 6 * z, n->str[0], {1, 1, 1, 0.95f}, z);
            for (int i = 0; i < 3; i++) { float k = 4 + float(i) * 4; r->line(p.x + n->w * z - k * z, p.y + n->h * z - 3 * z, p.x + n->w * z - 3 * z, p.y + n->h * z - k * z, 1.2f, {c, 0.8f}); }
        }
        // wires
        std::vector<vec2> c;
        auto stroke = [&](float w, vec4 col) { for (size_t i = 1; i < c.size(); i++) r->line(c[i - 1].x, c[i - 1].y, c[i].x, c[i].y, w, col); };
        for (auto& l : gr.links) {
            Node *a = gr.find(l.from), *b = gr.find(l.to); if (!a || !b) continue;
            Pin t = a->def->out[size_t(l.fromPin)].type; vec4 col = pinColor(t); float w = t == Pin::Exec ? 2.8f : 2.0f, heat = 0;
            if (playing && logic() && t == Pin::Exec) { auto i = runner.pulse.find({l.from, l.fromPin}); if (i != runner.pulse.end() && i->second <= world.time) heat = saturate(1 - (world.time - i->second) / 0.45f); }
            bool lit = sel.count(l.from) || sel.count(l.to);
            c.clear(); curve(pinPos(*a, l.fromPin, true), pinPos(*b, l.toPin, false), z, c);
            stroke((w + 2.4f) * std::max(z, 0.6f), {0, 0, 0, 0.5f});
            if (!lit && t != Pin::Exec) col = {col.x * 0.78f, col.y * 0.78f, col.z * 0.78f, 1};
            stroke(w * std::max(z, 0.6f), col);
            if (heat > 0) { stroke((w + 1.6f) * z, {1, 0.55f, 0.12f, heat}); float f = std::fmod(now * 1.6f, 1.f) * float(c.size() - 1); size_t i = size_t(f); if (i + 1 < c.size()) r->circle(mix(c[i].x, c[i + 1].x, f - float(i)), mix(c[i].y, c[i + 1].y, f - float(i)), 5 * z, {1, 0.8f, 0.4f, heat}); }
        }
        Wire over; bool overPin = drag == Drag::None || drag == Drag::Wire ? graphR.has(mx, my) && pop == Pop::None && pinAt(mx, my, over) : false;
        for (Node* n : nodes) {
            if (n->def->kind == Kind::Comment) continue;
            R g = nodeRect(*n); vec2 p = toScreen(g.x, g.y); float w = g.w * z, h = g.h * z; if (p.x > q.x + q.w || p.y > q.y + q.h || p.x + w < q.x || p.y + h < q.y) continue;
            bool bad = playing && runner.errorNode == n->id; float heat = 0;
            if (playing && logic()) { auto i = runner.nodePulse.find(n->id); if (i != runner.nodePulse.end() && i->second <= world.time) heat = saturate(1 - (world.time - i->second) / 0.45f); }
            r->rect(p.x - 2, p.y + 2, w + 4, h + 6, {0, 0, 0, 0.45f}, 9 * z, 9);
            if (sel.count(n->id) || bad) r->rect(p.x - 2, p.y - 2, w + 4, h + 4, bad ? vec4(1, 0.15f, 0.1f, 1) : kAccent, 8 * z);
            else if (heat > 0) r->rect(p.x - 1.5f, p.y - 1.5f, w + 3, h + 3, {1, 0.6f, 0.2f, heat}, 8 * z);
            r->rect(p.x, p.y, w, h, {0.115f, 0.12f, 0.14f, 1}, 6 * z);
            vec4 hc = headColor(*n->def); r->rect(p.x, p.y, w, HEAD * z, hc, 6 * z); r->rect(p.x, p.y + HEAD * z * 0.5f, w, HEAD * z * 0.5f, hc);
            r->rect(p.x + 6 * z, p.y + 1, w - 12 * z, 1, {1, 1, 1, 0.18f});
            r->text(p.x + 10 * z, p.y + 4 * z, n->def->name, {1, 1, 1, 1}, z);
            if (z < 0.32f) continue;
            for (int o = 0; o < 2; o++) { auto& pins = o ? n->def->out : n->def->in; for (size_t i = 0; i < pins.size(); i++) {
                vec2 k = pinPos(*n, int(i), o); std::string name = pins[i].name; bool on = false; for (auto& l : gr.links) on |= o ? l.from == n->id && l.fromPin == int(i) : l.to == n->id && l.toPin == int(i);
                if (!literalOnly(pins[i].type)) {
                    bool can = drag == Drag::Wire && n->id != wire.node && (o == 1) != wire.out && (wire.out ? canConnect(typeOf(wire), pins[i].type) : canConnect(pins[i].type, typeOf(wire)));
                    drawPin(k, pins[i].type, on, z, (overPin && over.node == n->id && over.pin == int(i) && over.out == (o == 1)) || can);
                }
                r->text(o ? k.x - (12 + float(name.size()) * 9) * z : k.x + (literalOnly(pins[i].type) ? -2 : 11) * z, k.y - 9 * z, name, {0.78f, 0.81f, 0.86f, 1}, z);
            } }
            for (auto& wd : widgets(*n)) drawWidget(wd, z);
        }
        if (drag == Drag::Wire) if (Node* n = gr.find(wire.node)) { vec2 a = pinPos(*n, wire.pin, wire.out), b{mx, my}; c.clear(); if (wire.out) curve(a, b, z, c); else curve(b, a, z, c); stroke(2.6f, pinColor(typeOf(wire))); }
        if (drag == Drag::Box && moved) { float x = std::min(mx, pressX), y = std::min(my, pressY), w = std::fabs(mx - pressX), h = std::fabs(my - pressY); r->rect(x, y, w, h, {1, 0.62f, 0.2f, 0.12f}); r->rect(x, y, w, 1, kAccent); r->rect(x, y + h, w, 1, kAccent); r->rect(x, y, 1, h, kAccent); r->rect(x + w, y, 1, h, kAccent); }
        if (gr.nodes.empty()) r->text(q.x + q.w / 2 - 160, q.y + q.h / 2, "Right click to add your first node", kDim);
        if (overPin && drag == Drag::None) { // what is in this wire right now?
            Node* n = gr.find(over.node); Pin t = typeOf(over); static const char* names[] = {"Runs next", "Number", "True/false", "Vector", "Color", "Shape", "Thing"}; std::string s = names[int(t)];
            Wire src = over; if (!over.out) if (const Link* l = gr.into(over.node, over.pin)) src = {l->from, l->fromPin, true};
            if (playing && logic() && src.out && t != Pin::Exec && n) { vec3 x = runner.peek(src.node, src.pin); s += t == Pin::Bool ? (x.x > 0.5f ? " = true" : " = false") : t == Pin::Vec || t == Pin::Color ? " = " + shortNum(x.x) + ", " + shortNum(x.y) + ", " + shortNum(x.z) : t == Pin::Object ? (x.x > 0 ? " #" + shortNum(x.x) : " = nothing") : " = " + shortNum(x.x); }
            r->rect(mx + 14, my + 12, float(s.size()) * 9 + 16, 24, {0, 0, 0, 0.9f}, 4); r->text(mx + 22, my + 15, s, pinColor(t));
        }
        r->clip(0, 0, 0, 0);
    }
    float wrapped(float x, float y, float w, const std::string& s, vec4 c) { size_t n = size_t(std::max(8.f, w / 9)); std::istringstream i(s); std::string t, l; while (i >> t) { if (!l.empty() && l.size() + 1 + t.size() > n) { r->text(x, y, l, c); y += 19; l.clear(); } l += (l.empty() ? "" : " ") + t; } if (!l.empty()) { r->text(x, y, l, c); y += 19; } return y; }
    void pickBest(Goal goal) {
        auto c = compileShape(graph()); Asset& a = assets[size_t(tab)]; if (a.empty || !a.mesh) return;
        Field f; f.dist = [c](vec3 p) { return c->eval(c->root, p).d; }; f.material = [c](vec3 p, vec3) { return c->eval(c->root, p).m; }; f.lipschitz = 0;
        int best = 0; auto rows = benchmark(f, a.box, std::min(int(c->detail), 72), goal, &best, 1); if (best < 0) return;
        for (auto& n : graph().nodes) if (n.def->kind == Kind::Output) { n.val[1] = vec3(float(int(rows[size_t(best)].settings.mesher))); n.val[3] = vec3(rows[size_t(best)].settings.simplify); }
        commit(); say(std::string("Best for ") + lower(goalName(goal)) + ": " + rows[size_t(best)].name, {0.5f, 1, 0.6f, 1});
    }
    void drawSide() {
        R q = sideR; r->rect(q.x, q.y, q.w, q.h, kPanel); r->rect(q.x, q.y, q.w, 2, {0.03f, 0.03f, 0.035f, 1}); r->clip(q.x, q.y + 2, q.w, q.h - 2);
        float x = q.x + 14, y = q.y + 12, w = q.w - 28; panelWids.clear();
        Node* n = sel.size() == 1 ? graph().find(*sel.begin()) : nullptr;
        if (n) {
            vec4 hc = headColor(*n->def); r->rect(x, y + 3, 6, 14, {hc.x * 1.6f, hc.y * 1.6f, hc.z * 1.6f, 1}, 2); r->text(x + 14, y, n->def->name, {1, 1, 1, 1}); y = wrapped(x, y + 24, w, n->def->help, kDim) + 8;
            for (size_t i = 0; i < n->def->in.size(); i++) {
                auto& p = n->def->in[i]; if (p.type == Pin::Exec) continue;
                r->text(x, y + 2, p.name, kText); R f{x + w * 0.38f, y, w * 0.62f, 22};
                if (graph().into(n->id, int(i))) r->text(f.x, y + 2, "from a wire", kDim);
                else if (p.type == Pin::Shape || p.type == Pin::Object) r->text(f.x, y + 2, "nothing connected", {0.85f, 0.6f, 0.3f, 1});
                else { if (p.type == Pin::Bool) f.w = 18; if (p.type == Pin::Color) f.w = 60; size_t s = panelWids.size(); widgetParts(panelWids, *n, int(i), f); for (; s < panelWids.size(); s++) drawWidget(panelWids[s], 1); }
                y += 27;
            }
            if (n->def->kind == Kind::Output) { y += 6; r->text(x, y, "Test every method on this shape and use the best for:", kDim); y += 24; static const char* t[] = {"Speed", "Few tris", "Accuracy", "Balanced"}; for (int i = 0; i < 4; i++) button({x + float(i) * (w / 4), y, w / 4 - 6, 26}, t[i], [this, i] { pickBest(Goal(i)); }); y += 36; }
        } else if (sel.size() > 1) { r->text(x, y, std::to_string(sel.size()) + " nodes selected", kText); y += 26; y = wrapped(x, y, w, "Ctrl+C copy, Ctrl+D duplicate, C put a comment box around them, Del delete.", kDim); }
        else if (!logic()) {
            Object& o = proj.objects[size_t(tab)]; Asset& a = assets[size_t(tab)];
            r->text(x, y + 2, "Object name", kDim); R f{x + 120, y, w - 120, 24}; field(f, o.name, edit.on && edit.what == 3); buttons.push_back({f, [this] { beginEdit(3, 0, 0, 0, proj.objects[size_t(tab)].name); }}); y += 34;
            button({x, y, 110, 26}, "Duplicate", [this] { Object c = proj.objects[size_t(tab)]; c.name = freeName(c.name); proj.objects.insert(proj.objects.begin() + tab + 1, c); views.insert(views.begin() + tab + 1, view()); assets.insert(assets.begin() + tab + 1, Asset{}); tab++; commit(); });
            button({x + 118, y, 90, 26}, "Delete", [this] { stop(); proj.objects.erase(proj.objects.begin() + tab); views.erase(views.begin() + tab); assets.erase(assets.begin() + tab); tab = std::max(0, tab - 1); sel.clear(); commit(); }, {0.35f, 0.13f, 0.12f, 1}, proj.objects.size() > 1); y += 40;
            char b[128]; if (a.empty) y = wrapped(x, y, w, "This shape is empty. Wire a shape into the Shape Output node.", {1, 0.7f, 0.3f, 1}); else { snprintf(b, sizeof b, "%zu triangles, built in %.0f ms%s", a.tris, double(a.stats.totalMs()), a.job ? "..." : ""); r->text(x, y, b, kText); y += 22; }
            if (a.cropped) y = wrapped(x, y, w, "This shape is bigger than 64 units, so it was cropped. Build it smaller and use Scale when you Spawn it.", {1, 0.7f, 0.3f, 1});
            y = tips(x, y + 8, w);
        } else if (playing) {
            r->text(x, y, "Live values", {1, 1, 1, 1}); y += 24; char b[160]; snprintf(b, sizeof b, "%zu things, %.1f seconds", world.things.size(), double(world.time)); r->text(x, y, b, kDim); y += 22;
            for (auto& [k, v] : world.num) { r->text(x, y, k + " = " + shortNum(v), pinColor(Pin::Float)); y += 20; }
            for (auto& [k, v] : world.vec) { r->text(x, y, k + " = " + shortNum(v.x) + ", " + shortNum(v.y) + ", " + shortNum(v.z), pinColor(Pin::Vec)); y += 20; }
            for (auto& [k, v] : world.obj) { r->text(x, y, k + (world.exists(v) ? " = #" + std::to_string(v) : " = gone"), pinColor(Pin::Object)); y += 20; }
            y += 8; for (size_t i = world.log.size() > 8 ? world.log.size() - 8 : 0; i < world.log.size(); i++) { r->text(x, y, world.log[i], kDim); y += 19; }
        } else { y = wrapped(x, y, w, "Logic: what happens in your demo. Start from a red event node and follow the white wire.", kText); y = tips(x, y + 10, w); }
        r->clip(0, 0, 0, 0);
    }
    float tips(float x, float y, float w) {
        static const char* t[][2] = {{"Right click", "add a node"}, {"Right drag", "move around, wheel zooms"}, {"Drag a pin", "connect. Drop on empty space to pick a node"}, {"Alt+click", "cut a wire or pin"}, {"Drag a number", "change it. Click to type"}, {"C", "comment box"}, {"F", "fit to view"}, {"F5 / F11", "play / full window"}};
        for (auto& i : t) { r->text(x, y, i[0], {1, 0.8f, 0.5f, 1}); r->text(x + 135, y, std::string(i[1]).substr(0, size_t(std::max(4.f, (w - 135) / 9))), kDim); y += 20; }
        return y;
    }
    void drawBars() {
        r->rect(0, 0, W, 40, {0.085f, 0.09f, 0.1f, 1}); float x = 8;
        auto b = [&](const char* s, std::function<void()> f, vec4 c = {0.18f, 0.19f, 0.22f, 1}, bool on = true) { float w = float(strlen(s)) * 9 + 20; button({x, 6, w, 28}, s, std::move(f), c, on); x += w + 6; };
        if (playing) b("Stop", [this] { stop(); }, {0.6f, 0.15f, 0.1f, 1}); else b("Play", [this] { play(); }, {0.12f, 0.45f, 0.18f, 1});
        b("Save", [this] { save(); }); b("Open", [this] { popList.clear(); std::error_code e; for (auto& f : fs::directory_iterator(folder(), e)) if (f.path().extension() == ".facet") popList.push_back(f.path().filename().string()); std::sort(popList.begin(), popList.end()); popR = place(80, 42, 380, 42 + 24 * float(std::max<size_t>(1, popList.size()))); pop = Pop::Open; });
        b("History", [this] { popList = history(); popScroll = 0; popR = place(140, 42, 330, 42 + 24 * float(std::clamp<size_t>(popList.size(), 1, 14))); pop = Pop::History; });
        b("New", [this] { Project p = blankProject(); if (proj.save() != savedText) write(folder() / "autosave.facet", proj.save()); adopt(p); say("New project. Your last one is in autosave if you hadn't saved it"); });
        b("Undo", [this] { doUndo(); }, {0.18f, 0.19f, 0.22f, 1}, undo.size() > 1); b("Redo", [this] { doRedo(); }, {0.18f, 0.19f, 0.22f, 1}, !redo.empty());
        b("Export C++", [this] { exportCode(); }); b("Full", [this] { maximised = !maximised; }); b(Quality::name(en->quality()), [this] { en->setQuality((en->quality() + 1) % 4); }); b("Demos", [this] { en->nextDemo(); });
        auto us = updater->status(); bool fresh = us.state == Updater::State::Available || us.state == Updater::State::Ready;
        b((fresh ? "Update to " + us.version : "v" + facetVersion()).c_str(), [this] { popR = place(W - 460, 42, 440, 330); pop = Pop::Version; if (auto s = updater->status().state; s == Updater::State::Idle || s == Updater::State::Failed || s == Updater::State::UpToDate) updater->check(); }, fresh ? vec4(0.62f, 0.36f, 0.05f, 1) : vec4(0.18f, 0.19f, 0.22f, 1));
        float w = std::min(300.f, W - x - 16); if (w > 80) { R f{W - w - 8, 8, w, 24}; std::string s = proj.name + (undo.empty() || undo.back() != savedText ? " *" : ""); field(f, s, edit.on && edit.what == 2); buttons.push_back({f, [this] { beginEdit(2, 0, 0, 0, proj.name); }}); }
        if (!maximised) { // tabs
            float y = 40, tx = 6; r->rect(0, y, graphR.w, 32, {0.05f, 0.053f, 0.06f, 1});
            for (int i = 0; i <= int(proj.objects.size()); i++) {
                bool lg = i == int(proj.objects.size()); std::string s = lg ? "Logic" : proj.objects[size_t(i)].name; float tw = float(s.size()) * 9 + 26;
                if (lg) { button({tx, y + 5, 26, 24}, "+", [this] { Object o; o.name = freeName("Object" + std::to_string(proj.objects.size() + 1)); Project k = blankProject(); o.graph = k.objects[0].graph; proj.objects.push_back(o); views.insert(views.end() - 1, View{}); tab = int(proj.objects.size()) - 1; sel.clear(); commit(); }); tx += 40; }
                R t{tx, y + 4, tw, 28}; bool on = i == tab; r->rect(t.x, t.y, t.w, t.h + 6, on ? vec4(0.15f, 0.16f, 0.185f, 1) : vec4(0.08f, 0.085f, 0.095f, 1), 6); r->rect(t.x + 8, t.y, t.w - 16, 2, lg ? vec4(0.8f, 0.2f, 0.15f, on ? 1 : 0.4f) : vec4(0.2f, 0.75f, 0.7f, on ? 1 : 0.4f));
                r->text(t.x + 13, t.y + 6, s, on ? vec4(1, 1, 1, 1) : kDim); buttons.push_back({{t.x, t.y, t.w, 28}, [this, i] { if (tab != i) { tab = i; sel.clear(); } }}); tx += tw + 4;
            }
        }
        r->rect(0, H - 24, W, 24, {0.085f, 0.09f, 0.1f, 1});
        std::string s = toast; vec4 c = toastColor; if (toastLeft <= 0) { s = "Right click: add node   Drag from a pin: connect   F5: play   Ctrl+S: save   Ctrl+Z: undo"; c = kDim; }
        if (playing && !runner.error.empty()) { s = runner.error; c = {1, 0.4f, 0.3f, 1}; }
        r->text(10, H - 21, s, c);
    }
    void drawVersion(R q) {
        using S = Updater::State; auto st = updater->status(); popButtons.clear(); float x = q.x + 16, y = q.y + 14, w = q.w - 32;
        auto btn = [&](float bx, const std::string& s, std::function<void()> f, vec4 c = {0.22f, 0.24f, 0.28f, 1}) { R b{bx, y, float(s.size()) * 9 + 24, 28}; if (b.has(mx, my)) c = {c.x + 0.07f, c.y + 0.07f, c.z + 0.07f, 1}; r->rect(b.x, b.y, b.w, b.h, c, 5); r->text(b.x + 12, b.y + 5, s, kText); popButtons.push_back({b, std::move(f)}); return b.x + b.w + 8; };
        r->text(x, y, "Facet " + facetVersion(), {1, 1, 1, 1}); y += 28;
        if (updater->gitCopy()) { y = wrapped(x, y, w, "This folder is a git copy, so update it with git pull and rebuild.", kText); return; }
        const vec4 go(0.62f, 0.36f, 0.05f, 1);
        switch (st.state) {
        case S::Checking: r->text(x, y, "Checking GitHub...", kDim); y += 30; break;
        case S::UpToDate: r->text(x, y, "You have the newest version.", {0.5f, 1, 0.6f, 1}); y += 30; btn(x, "Check again", [this] { updater->check(); }); y += 40; break;
        case S::Available: { // the button comes first, so long notes can never push it out of reach
            r->text(x, y, "Version " + st.version + " is out", kAccent); y += 26; btn(x, "Update now", [this] { en->updateNow(); }, go); y += 38; r->clip(q.x, q.y, q.w, q.h - 84); std::istringstream n(st.notes); std::string l;
            while (std::getline(n, l)) y = wrapped(x, y, w, "- " + l, kDim); r->clip(0, 0, 0, 0); y = std::min(y + 8, q.y + q.h - 76); break; }
        case S::Downloading: { char b[64]; snprintf(b, sizeof b, "Downloading... %.1f MB", double(st.bytes) / 1e6); r->text(x, y, b, kText); y += 24; y = wrapped(x, y, w, "Facet will close and open again by itself. Your projects are not touched.", kDim) + 8; break; }
        case S::Ready: y = wrapped(x, y, w, "Version " + st.version + " is ready.", kText) + 8; btn(x, "Install and restart", [this] { en->updateNow(); }, go); y += 40; break;
        case S::Failed: y = wrapped(x, y, w, st.error, {1, 0.6f, 0.4f, 1}) + 8; btn(x, "Try again", [this] { en->updateNow(); }); y += 40; break;
        default: break;
        }
        std::string prev = updater->previousVersion();
        if (!prev.empty() && st.state != S::Downloading) { btn(x, "Switch back to " + prev, [this] { std::string e; bool ok = updater->goBack(e); swapped(ok, e); }); y += 40; }
        y = q.y + q.h - 36; R c{x, y, 18, 18}; r->rect(c.x, c.y, 18, 18, kField, 3); if (autoCheck) { r->line(x + 4, y + 10, x + 8, y + 14, 2.4f, kAccent); r->line(x + 8, y + 14, x + 14, y + 5, 2.4f, kAccent); }
        r->text(x + 27, y, "Look for updates when Facet starts", kDim); popButtons.push_back({{x, y - 3, w, 24}, [this] { autoCheck = !autoCheck; saveSettings(); }});
    }
    void drawPopup() {
        if (pop == Pop::None) return;
        R q = popR; r->rect(q.x - 3, q.y, q.w + 6, q.h + 8, {0, 0, 0, 0.6f}, 9, 14); r->rect(q.x - 1, q.y - 1, q.w + 2, q.h + 2, {0.32f, 0.34f, 0.38f, 1}, 7); r->rect(q.x, q.y, q.w, q.h, {0.09f, 0.095f, 0.11f, 1}, 6);
        if (pop == Pop::Search) {
            field({q.x + 6, q.y + 5, q.w - 12, 25}, "", true); if (edit.s.empty()) r->text(q.x + 18, q.y + 8, popWire ? "Search nodes that fit this wire" : "Search nodes", kDim);
            for (int i = 0; i < 14 && i + popScroll < int(found.size()); i++) {
                int k = i + popScroll; auto* d = found[size_t(k)]; R t{q.x + 4, q.y + 34 + float(i) * 24, q.w - 8, 24}; if (t.has(mx, my) && (mx != lastX || my != lastY)) popSel = k;
                if (k == popSel) r->rect(t.x, t.y, t.w, t.h, {0.2f, 0.23f, 0.29f, 1}, 4);
                vec4 hc = headColor(*d); r->rect(t.x + 7, t.y + 6, 5, 12, {hc.x * 1.7f, hc.y * 1.7f, hc.z * 1.7f, 1}, 2); r->text(t.x + 20, t.y + 3, d->name, kText); std::string cat = d->category; r->text(t.x + t.w - float(cat.size()) * 9 - 8, t.y + 3, cat, {0.42f, 0.46f, 0.52f, 1});
            }
            if (found.empty()) r->text(q.x + 18, q.y + 42, "Nothing matches", kDim);
            r->rect(q.x + 6, q.y + 374, q.w - 12, 1, {0.25f, 0.27f, 0.3f, 1}); if (popSel < int(found.size())) { r->clip(q.x, q.y + 374, q.w, q.h - 376); wrapped(q.x + 12, q.y + 378, q.w - 24, found[size_t(popSel)]->help, kDim); r->clip(0, 0, 0, 0); }
        } else if (pop == Pop::List || pop == Pop::Open) {
            float o = 4; if (pop == Pop::Open) { r->text(q.x + 12, q.y + 8, "Open a project", kDim); o = 34; if (popList.empty()) r->text(q.x + 12, q.y + 36, "Nothing saved yet", kDim); }
            for (size_t i = 0; i < popList.size(); i++) { R t{q.x + 4, q.y + o + float(i) * 24, q.w - 8, 24}; if (t.has(mx, my)) r->rect(t.x, t.y, t.w, t.h, {0.2f, 0.23f, 0.29f, 1}, 4); r->text(t.x + 8, t.y + 3, popList[i], kText); }
        } else if (pop == Pop::History) {
            r->text(q.x + 12, q.y + 8, "Earlier saves of this project", kDim); if (popList.empty()) r->text(q.x + 12, q.y + 36, "None yet. Each Save adds one", kDim);
            for (int i = 0; i < 14 && i + popScroll < int(popList.size()); i++) { R t{q.x + 4, q.y + 34 + float(i) * 24, q.w - 8, 24}; if (t.has(mx, my)) r->rect(t.x, t.y, t.w, t.h, {0.2f, 0.23f, 0.29f, 1}, 4); r->text(t.x + 8, t.y + 3, popList[size_t(i + popScroll)], kText); }
        } else if (pop == Pop::Version) drawVersion(q);
        else if (pop == Pop::Color) {
            const int N = 34; float s = 170.f / N; for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) r->rect(q.x + 10 + float(x) * s, q.y + 10 + float(y) * s, s, s, {fromHSV({hsv.x, (float(x) + .5f) / N, 1 - (float(y) + .5f) / N}), 1});
            for (int i = 0; i < 34; i++) r->rect(q.x + 194, q.y + 10 + float(i) * s, 30, s, {fromHSV({(float(i) + .5f) / 34, 1, 1}), 1});
            float px = q.x + 10 + hsv.y * 170, py = q.y + 10 + (1 - hsv.z) * 170; r->circle(px, py, 6, {0, 0, 0, 1}); r->circle(px, py, 4.5f, {1, 1, 1, 1}); r->circle(px, py, 3, {fromHSV(hsv), 1}); r->rect(q.x + 190, q.y + 8 + hsv.x * 170, 38, 4, {1, 1, 1, 1}, 2);
        }
    }

public:
    ~Editor() override { for (auto& a : assets) while (a.job && !a.job->done) std::this_thread::yield(); if (en && en->shotTime < 0 && proj.save() != savedText) write(folder() / "autosave.facet", proj.save()); }
    bool ownsInput() override { return true; }
    bool ownsScreen() override { return true; }
    bool ready() override { return built() && !autoPlay; }
    void init(Engine& e) override {
        en = &e; r = &e.renderer; world.engine = &e; world.reset(); r->uiScale = e.contentScale;
        updater = e.updater.get();
        if (e.shotTime < 0) {
            std::ifstream f(fs::path(e.root) / "settings.txt"); std::string l; while (std::getline(f, l)) if (l.rfind("check for updates = no", 0) == 0) autoCheck = false;
        }
        bool ok = !e.openFile.empty() && openFile(e.openFile); autoPlay = ok && e.openPlay; std::error_code c;
        fs::path a = folder() / "autosave.facet", ex = folder() / "Crystal Catcher.facet";
        if (!ok && e.shotTime < 0 && fs::exists(a, c) && openFile(a)) { ok = true; savedText.clear(); fs::remove(a, c); say("Picked up where you left off. Save to keep it"); }
        if (!ok && fs::exists(ex, c)) ok = openFile(ex);
        if (!ok) adopt(blankProject());
        if (autoPlay || e.openFile.empty()) tab = int(proj.objects.size());
        if (e.shotTime >= 0) maximised = !e.showHud;
        if (e.openFile.empty() && !undo.empty() && proj.name == "Crystal Catcher" && ok) say("Welcome. This is Crystal Catcher: press Play, then fly with WASD", kAccent);
    }
    void update(Engine& e, float dt) override {
        now += dt; toastLeft -= dt; float k = r->uiScale; W = float(r->width()) / k; H = float(r->height()) / k; mx = e.input.mx / k; my = e.input.my / k;
        float side = std::round(W * splitX), vh = std::round((H - 64) * splitY);
        graphR = {0, 72, side, H - 96}; viewR = {side + 1, 40, W - side - 1, vh}; sideR = {side + 1, 40 + vh, W - side - 1, H - 64 - vh};
        if (maximised) { viewR = {0, 40, W, H - 64}; graphR = sideR = {}; if (e.shotTime >= 0 && !e.showHud) viewR = {0, 0, W, H}; }
        if (graphR.w > 0 && view().fit) fitView();
        Input in = e.input;
        for (int m : {GLFW_KEY_LEFT_CONTROL, GLFW_KEY_RIGHT_CONTROL, GLFW_KEY_LEFT_SHIFT, GLFW_KEY_RIGHT_SHIFT, GLFW_KEY_LEFT_ALT}) in.down[m] |= in.hit[m]; // a fast tap can begin and end within one frame
        typing(in); shortcuts(in); mouse(in);
        lastX = mx; lastY = my;
        refresh();
        if (autoPlay && built()) { autoPlay = false; play(); if (e.shotTime >= 0) for (int i = 0; i < int(e.shotTime * 60); i++) world.step(1 / 60.f); }
        r->setViewport(int(viewR.x * k), int(viewR.y * k), int(viewR.w * k), int(viewR.h * k));
        if (playing) {
            gameInput = gameFocus && !edit.on && pop == Pop::None ? e.input : Input{}; if (!viewR.has(mx, my)) gameInput.click[0] = false;
            if (runner.error.empty()) world.step(dt);
        } else { // show the object being edited, or all of them side by side
            world.reset(); world.orbitTarget = {0, 1, 0}; float x = 0, widest = 1;
            for (size_t i = 0; i < assets.size(); i++) {
                if (!logic() && int(i) != tab) continue;
                if (!assets[i].mesh) continue;
                AABB b = assets[i].box; float w = b.hi.x - b.lo.x; int id = world.spawn(int(i), {logic() ? x - b.lo.x : 0, -b.lo.y, 0}, 1, {1, 1, 1}); x += w + 0.8f; widest = std::max(widest, b.hi.y - b.lo.y); (void)id;
            }
            if (logic()) for (auto& t : world.things) t.pos.x -= (x - 0.8f) / 2;
            world.orbitTarget.y = widest * 0.5f;
            if (shownTab != tab && built()) { shownTab = tab; float s = logic() ? std::max(widest, x * 0.75f) : assets[size_t(tab)].box.radius() * 1.7f; world.orbitDist = clamp(s * 1.45f + 0.6f, 1.5f, 120); }
        }
        world.draw();
        buttons.clear();
        bool bare = maximised && e.shotTime >= 0 && !e.showHud;
        if (!bare) {
            if (!maximised) { drawGraph(); r->rect(viewR.x - 1, 40, 2, H - 64, {0.03f, 0.03f, 0.035f, 1}); drawSide(); } else panelWids.clear();
            drawBars(); drawPopup();
            char b[96]; snprintf(b, sizeof b, "%s triangles   %.0f fps", shortTris().c_str(), double(1 / std::max(dt, 1e-3f))); r->text(viewR.x + viewR.w - float(strlen(b)) * 9 - 10, viewR.y + viewR.h - 22, b, {1, 1, 1, 0.55f});
            if (playing && !gameFocus) r->text(viewR.x + viewR.w / 2 - 110, viewR.y + 12, "Click here to control it", kAccent);
        }
    }

private:
    int shownTab = -1;
    std::string shortTris() { char b[32]; size_t t = r->stats.triangles; snprintf(b, sizeof b, t > 999999 ? "%.1fM" : t > 9999 ? "%.0fk" : "%.0f", double(t) / (t > 999999 ? 1e6 : t > 9999 ? 1e3 : 1)); return b; }
};
FACET_DEMO(Editor, "editor", "Blueprint Editor", 0)
