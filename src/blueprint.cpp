#include "blueprint.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace facet::bp {
// ===== keys ==================================================================
static const std::pair<const char*, int> kKeys[] = {{"Space", GLFW_KEY_SPACE}, {"Enter", GLFW_KEY_ENTER}, {"Left", GLFW_KEY_LEFT}, {"Right", GLFW_KEY_RIGHT}, {"Up", GLFW_KEY_UP}, {"Down", GLFW_KEY_DOWN}, {"Shift", GLFW_KEY_LEFT_SHIFT}, {"Ctrl", GLFW_KEY_LEFT_CONTROL}, {"Tab", GLFW_KEY_TAB}, {"Backspace", GLFW_KEY_BACKSPACE}};
std::string keyName(int c) {
    for (auto& k : kKeys) if (k.second == c) return k.first;
    if (c > 32 && c < 127) return std::string(1, char(c));
    return "Key " + std::to_string(c);
}
int keyCode(const std::string& n) {
    for (auto& k : kKeys) if (n == k.first) return k.second;
    if (n.size() == 1) return toupper(n[0]);
    return n.rfind("Key ", 0) == 0 ? atoi(n.c_str() + 4) : 32;
}

// ===== graph =================================================================
bool canConnect(Pin a, Pin b) {
    if (literalOnly(a) || literalOnly(b)) return false;
    if (a == b) return true;
    bool va = a == Pin::Vec || a == Pin::Color, vb = b == Pin::Vec || b == Pin::Color;
    return (va && vb) || ((a == Pin::Float || a == Pin::Bool) && vb) || (a == Pin::Bool && b == Pin::Float);
}
Node* Graph::find(int id) { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
const Link* Graph::into(int n, int p) const { for (auto& l : links) if (l.to == n && l.toPin == p) return &l; return nullptr; }
const Link* Graph::outOf(int n, int p) const { for (auto& l : links) if (l.from == n && l.fromPin == p) return &l; return nullptr; }
Node& Graph::add(const NodeDef* d, float x, float y) {
    Node n; n.id = nextId++; n.def = d; n.x = x; n.y = y;
    for (auto& p : d->in) { n.val.push_back(p.def); n.str.push_back(p.type == Pin::Text ? p.text : ""); }
    nodes.push_back(n);
    return nodes.back();
}
std::string Graph::connect(Link l) {
    Node *a = find(l.from), *b = find(l.to);
    if (!a || !b || l.fromPin < 0 || l.toPin < 0 || l.fromPin >= int(a->def->out.size()) || l.toPin >= int(b->def->in.size())) return "That pin does not exist";
    if (a == b) return "A node can't connect to itself";
    Pin pa = a->def->out[size_t(l.fromPin)].type, pb = b->def->in[size_t(l.toPin)].type;
    if (!canConnect(pa, pb)) return "Those pins are different types";
    if (pa != Pin::Exec) { // values can't depend on themselves. An action's outputs are remembered, so they are fine
        std::vector<int> todo{l.from}; std::set<int> seen;
        while (!todo.empty()) {
            int n = todo.back(); todo.pop_back();
            if (n == l.to) return "That would make a loop";
            Node* k = find(n); if (!seen.insert(n).second || !k || (kind == InLogic && k->def->kind != Kind::Value)) continue;
            for (auto& e : links) if (e.to == n) todo.push_back(e.from);
        }
    }
    links.erase(std::remove_if(links.begin(), links.end(), [&](const Link& k) { return pa == Pin::Exec ? k.from == l.from && k.fromPin == l.fromPin : k.to == l.to && k.toPin == l.toPin; }), links.end());
    links.push_back(l);
    return "";
}
void Graph::remove(int id) {
    links.erase(std::remove_if(links.begin(), links.end(), [&](const Link& l) { return l.from == id || l.to == id; }), links.end());
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const Node& n) { return n.id == id; }), nodes.end());
}

std::set<std::pair<int, int>> Graph::heldBy(int wait) const {
    std::set<std::pair<int, int>> r; std::set<int> seen; std::vector<int> todo;
    if (const Link* l = outOf(wait, 0)) todo.push_back(l->to);
    while (!todo.empty()) {
        int n = todo.back(); todo.pop_back(); if (!seen.insert(n).second) continue;
        const Node* k = find(n);
        for (auto& l : links) {
            if (l.from == n && k->def->out[size_t(l.fromPin)].type == Pin::Exec) todo.push_back(l.to);
            if (l.to == n && k->def->in[size_t(l.toPin)].type != Pin::Exec) { if (find(l.from)->def->kind == Kind::Value) todo.push_back(l.from); else r.insert({l.from, l.fromPin}); }
        }
    }
    return r;
}

// ===== saving: plain text, friendly to version control =======================
static std::string g(float f) { char b[32]; snprintf(b, sizeof b, "%.6g", double(f)); return b; }
std::string Graph::save() const {
    std::string s;
    for (auto& n : nodes) {
        s += "node " + std::to_string(n.id) + " " + g(std::round(n.x)) + " " + g(std::round(n.y)) + " " + n.def->name + "\n";
        if (n.def->kind == Kind::Comment) s += " size " + g(std::round(n.w)) + " " + g(std::round(n.h)) + "\n";
        for (size_t i = 0; i < n.def->in.size(); i++) {
            auto& p = n.def->in[i]; vec3 v = n.val[i];
            if (p.type == Pin::Text) { if (n.str[i] != p.text) s += std::string(" set ") + p.name + " = " + n.str[i] + "\n"; }
            else if (p.type == Pin::Type) { if (!n.str[i].empty()) s += std::string(" set ") + p.name + " = " + n.str[i] + "\n"; }
            else if (p.type != Pin::Exec && p.type != Pin::Shape && p.type != Pin::Object && (v.x != p.def.x || v.y != p.def.y || v.z != p.def.z)) {
                s += std::string(" set ") + p.name + " = ";
                if (p.type == Pin::Key) s += keyName(int(v.x));
                else if (p.type == Pin::Vec || p.type == Pin::Color) s += g(v.x) + " " + g(v.y) + " " + g(v.z);
                else s += g(v.x);
                s += "\n";
            }
        }
    }
    for (auto& l : links) s += "link " + std::to_string(l.from) + ":" + find(l.from)->def->out[size_t(l.fromPin)].name + " > " + std::to_string(l.to) + ":" + find(l.to)->def->in[size_t(l.toPin)].name + "\n";
    return s;
}
std::string Project::save() const {
    std::string s = "facet 1\nname " + name + "\n";
    for (auto& o : objects) s += "object " + o.name + "\n" + o.graph.save();
    return s + "logic\n" + logic.save();
}
int Project::indexOf(const std::string& n) const {
    for (size_t i = 0; i < objects.size(); i++) if (objects[i].name == n) return int(i);
    return n.empty() && !objects.empty() ? 0 : -1;
}
bool Project::load(const std::string& text, std::string& error) {
    Project p; p.logic.kind = InLogic;
    Graph* gr = nullptr; Node* node = nullptr; std::istringstream in(text); std::string line; int no = 0;
    std::string warn;
    auto pin = [](const std::vector<PinDef>& v, const std::string& n) { for (size_t i = 0; i < v.size(); i++) if (n == v[i].name) return int(i); return -1; };
    while (std::getline(in, line)) {
        no++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t a = line.find_first_not_of(' '); if (a == std::string::npos) continue;
        line = line.substr(a);
        auto starts = [&](const char* k) { return line.rfind(k, 0) == 0; };
        auto bad = [&](const std::string& m) { if (warn.empty()) warn = "Line " + std::to_string(no) + ": " + m; };
        if (no == 1) { if (!starts("facet ")) { error = "This is not a Facet project"; return false; } }
        else if (starts("name ")) p.name = line.substr(5);
        else if (starts("object ")) { p.objects.push_back({line.substr(7), {}}); gr = &p.objects.back().graph; node = nullptr; }
        else if (line == "logic") { gr = &p.logic; node = nullptr; }
        else if (starts("node ") && gr) {
            int id = 0, n = 0; float x = 0, y = 0;
            node = nullptr;
            if (sscanf(line.c_str(), "node %d %f %f %n", &id, &x, &y, &n) < 3 || gr->find(id)) { bad("can't read this node"); continue; }
            const NodeDef* d = findDef(line.substr(size_t(n)));
            if (!d || !(d->graphs & gr->kind)) { bad("unknown node '" + line.substr(size_t(n)) + "'"); continue; }
            node = &gr->add(d, x, y); node->id = id; gr->nextId = std::max(gr->nextId, id + 1);
        }
        else if (starts("size ") && node) sscanf(line.c_str(), "size %f %f", &node->w, &node->h);
        else if (starts("set ") && node) {
            size_t e = line.find(" ="); int i = e == std::string::npos ? -1 : pin(node->def->in, line.substr(4, e - 4));
            if (i < 0) { bad(std::string("unknown setting on ") + node->def->name); continue; }
            std::string v = e + 3 <= line.size() ? line.substr(e + 3) : "";
            Pin t = node->def->in[size_t(i)].type; vec3& o = node->val[size_t(i)];
            if (t == Pin::Text || t == Pin::Type) node->str[size_t(i)] = v;
            else if (t == Pin::Key) o = vec3(float(keyCode(v)));
            else if (t == Pin::Vec || t == Pin::Color) sscanf(v.c_str(), "%f %f %f", &o.x, &o.y, &o.z);
            else o = vec3(float(atof(v.c_str())));
        }
        else if (starts("link ") && gr) {
            size_t m = line.find(" > "); if (m == std::string::npos) { bad("can't read this link"); continue; }
            std::string l = line.substr(5, m - 5), r = line.substr(m + 3);
            int f = atoi(l.c_str()), t = atoi(r.c_str()); Node *nf = gr->find(f), *nt = gr->find(t); size_t c1 = l.find(':'), c2 = r.find(':');
            if (!nf || !nt || c1 == std::string::npos || c2 == std::string::npos) { bad("link to a missing node"); continue; }
            std::string why = gr->connect({f, pin(nf->def->out, l.substr(c1 + 1)), t, pin(nt->def->in, r.substr(c2 + 1))});
            if (!why.empty()) bad(why);
        }
        else bad("not understood");
    }
    error = warn;
    if (p.objects.empty()) p.objects = blankProject().objects;
    *this = std::move(p);
    return true;
}
Project blankProject() {
    Project p; std::string e;
    p.load("facet 1\nname Untitled\nobject Object1\nnode 1 60 80 Box\nnode 2 400 80 Paint\nnode 3 700 80 Shape Output\nlink 1:Shape > 2:Shape\nlink 2:Shape > 3:Shape\n"
           "logic\nnode 1 60 80 On Start\nnode 2 240 80 Spawn\n set Object = Object1\nnode 3 60 320 Every Frame\nnode 4 720 320 Rotate By\n set Degrees = 0 1 0\nlink 1: > 2:\nlink 2:Thing > 4:Thing\nlink 3: > 4:\n", e);
    return p;
}

// ===== shape graphs ==========================================================
std::shared_ptr<ShapeProgram> compileShape(const Graph& gr) {
    auto s = std::make_shared<ShapeProgram>();
    std::map<int, int> index;
    for (auto& n : gr.nodes) index[n.id] = int(index.size());
    for (auto& n : gr.nodes) {
        ShapeProgram::N k; k.def = n.def;
        for (size_t i = 0; i < n.def->in.size(); i++) {
            ShapeProgram::In in; in.val = n.val[i];
            if (const Link* l = gr.into(n.id, int(i))) { in.node = index[l->from]; in.pin = l->fromPin; }
            k.in.push_back(in);
        }
        if (n.def->kind == Kind::Output && s->root < 0) { s->root = k.in[0].node; s->mesher = Mesher(int(n.val[1].x)); s->detail = n.val[2].x; s->simplify = n.val[3].x; if (s->root < 0) s->root = -2; }
        s->nodes.push_back(std::move(k));
    }
    return s;
}
vec3 ShapeProgram::input(int n, int i, vec3 p) const { const In& k = nodes[size_t(n)].in[size_t(i)]; return k.node < 0 ? k.val : value(k.node, k.pin, p); }
vec3 ShapeProgram::value(int n, int pin, vec3 p) const {
    const N& k = nodes[size_t(n)];
    if (!k.def->value) return pin == 0 ? p : vec3(p[pin - 1]); // Position
    vec3 a[10], o[4];
    for (size_t i = 0; i < k.in.size(); i++) a[i] = input(n, int(i), p);
    k.def->value(a, o, nullptr);
    return o[pin];
}
shape::Sample ShapeProgram::sample(int n, vec3 p) const { return nodes[size_t(n)].def->shape(ShapeCtx{*this, n}, p); }

// ===== running logic =========================================================
void Runner::load(const Project& p) {
    g_ = p.logic; types_.clear(); error.clear(); errorNode = 0;
    for (size_t i = 0; i < p.objects.size(); i++) types_[p.objects[i].name] = int(i);
    if (!p.objects.empty()) types_[""] = 0;
}
vec3 Runner::input(int n, int i) {
    const Node* k = g_.find(n); Pin t = k->def->in[size_t(i)].type;
    if (t == Pin::Type) { auto f = types_.find(k->str[size_t(i)]); return vec3(f == types_.end() ? -1.f : float(f->second)); }
    const Link* l = g_.into(n, i);
    return l && t != Pin::Exec ? output(l->from, l->fromPin) : k->val[size_t(i)];
}
vec3 Runner::output(int n, int pin) {
    const Node* k = g_.find(n);
    if (k->def->kind != Kind::Value) { auto& o = out_[n]; return size_t(pin) < o.size() ? o[size_t(pin)] : vec3(); }
    if (!k->def->value) {
        const std::string& s = k->str[0]; char c = k->def->name[4]; // Get Number / Vector / Thing
        return c == 'N' ? vec3(w_->recall(s)) : c == 'V' ? w_->recallVec(s) : vec3(float(w_->recallObj(s)));
    }
    vec3 a[10], o[4];
    for (size_t i = 0; i < k->def->in.size(); i++) a[i] = input(n, int(i));
    k->def->value(a, o, w_);
    return o[pin];
}
vec3 Runner::peek(int n, int pin) {
    const Node* k = g_.find(n);
    if (!w_ || !k || size_t(pin) >= k->def->out.size()) return {};
    std::vector<int> todo{n}; // reading a random number would change the game
    while (!todo.empty()) { const Node* q = g_.find(todo.back()); todo.pop_back(); if (q->def->kind != Kind::Value) continue; if (q->def->random) return {}; for (auto& l : g_.links) if (l.to == q->id) todo.push_back(l.from); }
    return output(n, pin);
}
void Runner::run(int n) {
    if (++depth_ > 200) { error = "This runs itself forever"; errorNode = n; depth_--; return; }
    while (error.empty()) {
        const Node* k = g_.find(n);
        if (!k) break;
        if (++steps_ > 300000) { error = "Stopped: too many steps in one go. Is there a loop here?"; errorNode = n; break; }
        nodePulse[n] = w_->time;
        auto& out = out_[n]; out.resize(k->def->out.size());
        int next = 0;
        switch (k->def->op) {
        case Op::None: {
            vec3 a[10], o[4];
            for (size_t i = 1; i < k->def->in.size(); i++) a[i] = input(n, int(i));
            k->def->act(*w_, a, k->str.data(), o);
            for (size_t i = 0; i < out.size(); i++) out[i] = o[i];
            break; }
        case Op::Branch: next = input(n, 1).x > 0.5f ? 0 : 1; break;
        case Op::Sequence: for (int i = 0; i < 3; i++) fire(n, i); next = 3; break;
        case Op::For: for (int i = 0, c = int(input(n, 1).x); i < c && error.empty(); i++) { out_[n][1] = vec3(float(i)); fire(n, 0); } next = 2; break;
        case Op::ForEach: for (int id : w_->all(int(input(n, 1).x))) { if (!w_->exists(id)) continue; out_[n][1] = vec3(float(id)); fire(n, 0); } next = 2; break;
        case Op::Once: next = w_->once(n) ? 0 : -1; break;
        case Op::Flip: next = w_->flip(n) ? 0 : 1; break;
        case Op::Delay: {
            std::vector<std::pair<std::pair<int, int>, vec3>> kept;
            for (auto& h : g_.heldBy(n)) kept.push_back({h, output(h.first, h.second)});
            w_->after(input(n, 1).x, [this, n, kept] {
                steps_ = 0; if (!g_.find(n) || !error.empty()) return;
                for (auto& [h, v] : kept) { auto& o = out_[h.first]; if (size_t(h.second) < o.size()) o[size_t(h.second)] = v; }
                fire(n, 0);
            });
            next = -1; break; }
        default: next = -1;
        }
        const Link* l = next < 0 ? nullptr : g_.outOf(n, next);
        if (!l) break;
        pulse[{n, next}] = w_->time;
        n = l->to;
    }
    depth_--;
}
void Runner::bind(World& w) {
    w_ = &w; w.clearHandlers();
    for (auto& k : g_.nodes) {
        int n = k.id;
        if (k.def->kind != Kind::Event) continue;
        auto& o = out_[n]; o.resize(k.def->out.size());
        switch (k.def->op) {
        case Op::Start: w.onStart([this, n] { event(n); }); break;
        case Op::Frame: w.onFrame([this, n] { out_[n][1] = vec3(w_->dt); out_[n][2] = vec3(w_->time); event(n); }); break;
        case Op::Key: w.onKey(int(k.val[0].x), [this, n] { event(n); }); break;
        case Op::Held: w.onHeld(int(k.val[0].x), [this, n] { event(n); }); break;
        case Op::Click: w.onClick(int(input(n, 0).x), [this, n](int id) { out_[n][1] = vec3(float(id)); event(n); }); break;
        case Op::Touch: w.onTouch(int(input(n, 0).x), int(input(n, 1).x), [this, n](int a, int b) { out_[n][1] = vec3(float(a)); out_[n][2] = vec3(float(b)); event(n); }); break;
        case Op::Timer: w.onTimer(input(n, 0).x, [this, n] { event(n); }); break;
        case Op::Message: w.onMessage(k.str[0], [this, n] { int s = steps_; event(n); steps_ += s; }); break;
        default: break;
        }
    }
}

// ===== export to C++ =========================================================
std::string identifier(const std::string& s, bool upper) {
    std::string r; bool up = upper;
    for (char c : s) { if (isalnum(uint8_t(c))) { r += char(up ? toupper(c) : r.empty() ? tolower(c) : c); up = false; } else up = !r.empty() || upper; }
    if (r.empty() || isdigit(uint8_t(r[0]))) r = (upper ? "X" : "x") + r;
    return r;
}
namespace {
std::string num(float f) { std::string s = g(f); if (s.find_first_of(".en") == std::string::npos) s += ".0"; return s + "f"; }
std::string quoted(const std::string& s) { std::string r = "\""; for (char c : s) { if (c == '"' || c == '\\') r += '\\'; r += c; } return r + "\""; }
struct Writer {
    const Project& p; const Graph* gr; std::string members, methods; std::set<int> madeMethod; int temp = 0;
    std::vector<std::string> names; // object identifiers

    std::string nodeName(const Node& n) { return identifier(n.def->name, false) + std::to_string(n.id); }
    std::string outName(const Node& n, int pin) { std::string s = n.def->out[size_t(pin)].name; return nodeName(n) + "_" + identifier(s.empty() ? "out" : s, false); }
    std::string convert(std::string e, Pin from, Pin to) {
        bool v = to == Pin::Vec || to == Pin::Color;
        if (from == Pin::Float && v) return "vec3(" + e + ")";
        if (from == Pin::Bool && v) return "vec3(" + e + " ? 1.0f : 0.0f)";
        if (from == Pin::Bool && to == Pin::Float) return "(" + e + " ? 1.0f : 0.0f)";
        return e;
    }
    std::string literal(const Node& n, int i) {
        auto& d = n.def->in[size_t(i)]; vec3 v = n.val[size_t(i)];
        switch (d.type) {
        case Pin::Float: return num(v.x);
        case Pin::Bool: return v.x > 0.5f ? "true" : "false";
        case Pin::Vec: case Pin::Color: return "vec3(" + num(v.x) + ", " + num(v.y) + ", " + num(v.z) + ")";
        case Pin::Text: return quoted(n.str[size_t(i)]);
        case Pin::Choice: case Pin::Key: return std::to_string(int(v.x));
        case Pin::Type: { int k = p.indexOf(n.str[size_t(i)]); return k < 0 ? "-1" : names[size_t(k)]; }
        case Pin::Shape: return "nothing";
        default: return "0";
        }
    }
    // Lines that must run first (random numbers, so each is drawn exactly once and in order) go in `pre`.
    std::string input(const Node& n, int i, std::vector<std::string>& pre) {
        const Link* l = gr->into(n.id, i);
        if (!l) return literal(n, i);
        const Node& f = *gr->find(l->from); Pin ft = f.def->out[size_t(l->fromPin)].type;
        std::string e = f.def->kind == Kind::Value ? value(f, l->fromPin, pre) : ft == Pin::Shape ? nodeName(f) : outName(f, l->fromPin);
        return convert(e, ft, n.def->in[size_t(i)].type);
    }
    std::string fill(const Node& n, const std::string& code, std::vector<std::string>& pre, int first) {
        std::vector<std::string> a(n.def->in.size());
        for (size_t i = size_t(first); i < a.size(); i++) a[i] = input(n, int(i), pre);
        std::string r;
        for (size_t i = 0; i < code.size(); i++) {
            if (code[i] == '$' && i + 1 < code.size()) {
                if (code[i + 1] == 'o') { r += outName(n, code[i + 2] - '0'); i += 2; continue; }
                r += a[size_t(code[i + 1] - '0')]; i++; continue;
            }
            r += code[i];
        }
        return r;
    }
    std::string value(const Node& n, int pin, std::vector<std::string>& pre) {
        std::string c = n.def->code; for (int i = 0; i < pin; i++) c = c.substr(c.find('|') + 1);
        std::string e = fill(n, c.substr(0, c.find('|')), pre, 0);
        if (!n.def->random) return e;
        std::string t = "r" + std::to_string(++temp); pre.push_back("const float " + t + " = " + e + ";"); return t;
    }
    std::string shapes(const Graph& s, const std::string& ident, const std::string& title) {
        gr = &s; std::string r = "        { // " + title + "\n            auto nothing = [](vec3) { return Sample{}; };\n"; std::set<int> done; const Node* out = nullptr;
        for (auto& n : s.nodes) if (n.def->kind == Kind::Output) { out = &n; break; }
        std::function<void(int)> visit = [&](int id) {
            const Node& n = *s.find(id); if (!done.insert(id).second) return;
            for (auto& l : s.links) if (l.to == id) visit(l.from);
            if (n.def->kind != Kind::Shape) return;
            std::vector<std::string> pre;
            r += "            auto " + nodeName(n) + " = [=]([[maybe_unused]] vec3 p) { return " + fill(n, n.def->code, pre, 0) + "; };\n";
        };
        std::string root = "nothing"; int method = 3; float detail = 64, simp = 0;
        if (out) { if (const Link* l = s.into(out->id, 0)) { visit(l->from); root = nodeName(*s.find(l->from)); } method = int(out->val[1].x); detail = out->val[2].x; simp = out->val[3].x; }
        static const char* m[] = {"MarchingCubes", "MarchingTetrahedra", "SurfaceNets", "DualContouring", "GreedyVoxels"};
        r += "            (void)nothing;\n            " + ident + " = w.object(" + quoted(title) + ", " + root + ", Mesher::" + m[std::min(std::max(method, 0), 4)] + ", " + num(detail) + ", " + num(simp) + ");\n        }\n";
        return r;
    }
    std::string pad(int d) { return std::string(size_t(d) * 4, ' '); }
    std::string follow(const Node& n, int pin, int depth) {
        const Link* l = gr->outOf(n.id, pin); if (!l) return "";
        int into = 0; for (auto& k : gr->links) into += k.to == l->to && k.toPin == l->toPin;
        if (into > 1) { // several wires lead here, so it becomes a function
            const Node& t = *gr->find(l->to); std::string f = nodeName(t);
            if (madeMethod.insert(t.id).second) { std::string body = chain(t, 2); methods += "    void " + f + "() {\n" + body + "    }\n"; }
            return pad(depth) + f + "();\n";
        }
        return chain(*gr->find(l->to), depth);
    }
    std::string chain(const Node& n, int d) {
        std::string r, id = std::to_string(n.id); std::vector<std::string> pre;
        auto flush = [&] { for (auto& s : pre) r += pad(d) + s + "\n"; pre.clear(); };
        auto block = [&](const std::string& head, int pin) { r += pad(d) + head + (head.empty() ? "{\n" : " {\n") + follow(n, pin, d + 1) + pad(d) + "}\n"; };
        switch (n.def->op) {
        case Op::None: { std::string s = fill(n, n.def->code, pre, 1); flush(); r += pad(d) + s + "\n" + follow(n, 0, d); break; }
        case Op::Branch: { std::string c = input(n, 1, pre); flush(); block("if (" + c + ")", 0); if (gr->outOf(n.id, 1)) { r.pop_back(); r += " else {\n" + follow(n, 1, d + 1) + pad(d) + "}\n"; } break; }
        case Op::Sequence: for (int i = 0; i < 4; i++) if (gr->outOf(n.id, i)) block("", i); break;
        case Op::For: { std::string c = input(n, 1, pre), i = "i" + id; flush(); r += pad(d) + "for (int " + i + " = 0, n" + id + " = int(" + c + "); " + i + " < n" + id + "; " + i + "++) {\n" + pad(d + 1) + outName(n, 1) + " = float(" + i + ");\n" + follow(n, 0, d + 1) + pad(d) + "}\n" + follow(n, 2, d); break; }
        case Op::ForEach: r += pad(d) + "for (int t" + id + " : w.all(" + literal(n, 1) + ")) {\n" + pad(d + 1) + "if (!w.exists(t" + id + ")) continue;\n" + pad(d + 1) + outName(n, 1) + " = t" + id + ";\n" + follow(n, 0, d + 1) + pad(d) + "}\n" + follow(n, 2, d); break;
        case Op::Once: block("if (w.once(" + id + "))", 0); break;
        case Op::Flip: block("if (w.flip(" + id + "))", 0); r.pop_back(); r += " else {\n" + follow(n, 1, d + 1) + pad(d) + "}\n"; break;
        case Op::Delay: { std::string c = input(n, 1, pre); flush(); std::string cap, back; for (auto& h : gr->heldBy(n.id)) { std::string m = outName(*gr->find(h.first), h.second); cap += ", kept_" + m + " = " + m; back += pad(d + 1) + m + " = kept_" + m + ";\n"; }
            r += pad(d) + "w.after(" + c + ", [this" + cap + "] {\n" + back + follow(n, 0, d + 1) + pad(d) + "});\n"; break; }
        default: break;
        }
        return r;
    }
};
} // namespace

std::string exportCpp(const Project& p) {
    Writer w{p, nullptr, "", "", {}, 0, {}};
    std::set<std::string> used; std::string en, objs;
    for (auto& o : p.objects) { std::string b = identifier(o.name, true) + "Obj", n = b; for (int i = 2; !used.insert(n).second; i++) n = b + std::to_string(i); w.names.push_back(n); en += (en.empty() ? "" : ", ") + n + " = -1"; }
    for (size_t i = 0; i < p.objects.size(); i++) objs += w.shapes(p.objects[i].graph, w.names[i], p.objects[i].name);
    w.gr = &p.logic;
    std::string ev;
    for (auto& n : p.logic.nodes) {
        if (n.def->kind == Kind::Action || n.def->kind == Kind::Event || n.def->kind == Kind::Flow)
            for (size_t i = 0; i < n.def->out.size(); i++) {
                Pin t = n.def->out[i].type; if (t == Pin::Exec) continue;
                bool read = false; for (auto& l : p.logic.links) read |= l.from == n.id && l.fromPin == int(i);
                if (read || n.def->kind != Kind::Event) w.members += std::string("    ") + (t == Pin::Float ? "float " : t == Pin::Bool ? "bool " : t == Pin::Object ? "int " : "vec3 ") + w.outName(n, int(i)) + (t == Pin::Vec || t == Pin::Color ? ";\n" : " = 0;\n");
            }
        if (n.def->kind != Kind::Event) continue;
        std::string body = w.follow(n, 0, 3); if (body.empty()) continue;
        auto used2 = [&](int pin) { return p.logic.outOf(n.id, pin) != nullptr; };
        std::vector<std::string> pre;
        std::string head, set, a = "[this]";
        switch (n.def->op) {
        case Op::Start: head = "w.onStart([this] {"; break;
        case Op::Frame: head = "w.onFrame([this] {"; if (used2(1)) set += "            " + w.outName(n, 1) + " = w.dt;\n"; if (used2(2)) set += "            " + w.outName(n, 2) + " = w.time;\n"; break;
        case Op::Key: head = "w.onKey(" + w.literal(n, 0) + ", [this] { // " + keyName(int(n.val[0].x)); break;
        case Op::Held: head = "w.onHeld(" + w.literal(n, 0) + ", [this] { // " + keyName(int(n.val[0].x)); break;
        case Op::Click: head = "w.onClick(" + w.literal(n, 0) + ", [this]([[maybe_unused]] int thing) {"; if (used2(1)) set = "            " + w.outName(n, 1) + " = thing;\n"; break;
        case Op::Touch: head = "w.onTouch(" + w.literal(n, 0) + ", " + w.literal(n, 1) + ", [this]([[maybe_unused]] int thing, [[maybe_unused]] int other) {"; if (used2(1)) set += "            " + w.outName(n, 1) + " = thing;\n"; if (used2(2)) set += "            " + w.outName(n, 2) + " = other;\n"; break;
        case Op::Timer: head = "w.onTimer(" + w.input(n, 0, pre) + ", [this] {"; for (auto& s : pre) ev += "        " + s + "\n"; break;
        case Op::Message: head = "w.onMessage(" + w.literal(n, 0) + ", [this] {"; break;
        default: break;
        }
        ev += "        " + head + "\n" + set + body + "        });\n";
    }
    std::string cls = identifier(p.name, true) + "Demo", id = identifier(p.name, false);
    return "// Exported from the Facet blueprint \"" + p.name + "\". Drop it in demos/ and rebuild.\n// It is ordinary code: edit it freely, but exporting again will replace it.\n#include \"world.h\"\nusing namespace facet;\nusing namespace facet::shape;\n\nclass " + cls + " : public WorldDemo {\n" +
           (en.empty() ? "" : "    int " + en + ";\n") + w.members + "\n    void objects() override {\n" + objs + "    }\n\n    void events() override {\n" + ev + "    }\n" + (w.methods.empty() ? "" : "\n" + w.methods) + "};\nFACET_DEMO(" + cls + ", \"" + id + "\", " + quoted(p.name) + ", 50)\n";
}
} // namespace facet::bp

// ===== command line: export, and play without a window (for tests) ===========
namespace facet {
static void simulate(World& w, int frames) {
    Input in; w.input = &in;
    w.start();
    for (int f = 0; f < frames; f++) { // the same made-up player every time
        std::fill(std::begin(in.hit), std::end(in.hit), false);
        in.down[GLFW_KEY_D] = f % 240 < 70; in.down[GLFW_KEY_A] = f % 240 > 130; in.down[GLFW_KEY_W] = f % 90 < 20;
        for (int k : {GLFW_KEY_SPACE, GLFW_KEY_E, GLFW_KEY_ENTER, GLFW_KEY_R}) { in.hit[k] = f % 97 == k % 50; in.down[k] = f % 97 < 9; }
        w.step(1 / 60.f);
    }
    printf("%08x  %d frames, %zu things", w.fingerprint(), frames, w.things.size());
    for (auto& [k, v] : w.num) printf(", %s %g", k.c_str(), double(v));
    printf("\n");
    w.input = nullptr;
}
int blueprintTool(const std::string& mode, const std::string& file, const std::string& out) {
    using namespace bp;
    if (mode == "--sim-demo") {
        for (auto& d : demoList()) if (file == d.id) {
            std::unique_ptr<Demo> k(d.create()); auto* wd = dynamic_cast<WorldDemo*>(k.get()); if (!wd) break;
            wd->objects(); wd->events(); simulate(wd->w, out.empty() ? 600 : atoi(out.c_str())); return 0;
        }
        fprintf(stderr, "no exported demo called %s\n", file.c_str()); return 1;
    }
    std::ifstream f(file, std::ios::binary); std::stringstream s; s << f.rdbuf();
    Project p; std::string err;
    if (!f || !p.load(s.str(), err)) { fprintf(stderr, "%s: %s\n", file.c_str(), err.empty() ? "can't open" : err.c_str()); return 1; }
    if (!err.empty()) { fprintf(stderr, "%s: %s\n", file.c_str(), err.c_str()); return 1; }
    if (mode == "--export") { std::ofstream o(out, std::ios::binary); o << exportCpp(p); printf("wrote %s\n", out.c_str()); return o ? 0 : 1; }
    World w; Runner r;
    for (auto& ob : p.objects) { auto c = compileShape(ob.graph); w.object(ob.name, [c](vec3 q) { return c->eval(c->root, q); }, c->mesher, c->detail, c->simplify); }
    r.load(p); r.bind(w); simulate(w, out.empty() ? 600 : atoi(out.c_str()));
    if (!r.error.empty()) { fprintf(stderr, "node %d: %s\n", r.errorNode, r.error.c_str()); return 1; }
    return 0;
}
} // namespace facet
