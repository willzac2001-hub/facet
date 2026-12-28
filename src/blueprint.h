// Facet - visual scripting. A project holds objects (each a shape graph) and one logic graph.
// This file is the model: what nodes exist, saving, running, and exporting to C++. The editor is demos/editor.cpp.
#pragma once
#include "world.h"
#include <map>
#include <set>

namespace facet::bp {

enum class Pin { Exec, Float, Bool, Vec, Color, Shape, Object, Text, Choice, Key, Type };
inline bool literalOnly(Pin p) { return p == Pin::Text || p == Pin::Choice || p == Pin::Key || p == Pin::Type; }
bool canConnect(Pin from, Pin to);

struct PinDef {
    const char* name; Pin type;
    vec3 def; const char* text = "";  // default value; for Choice, the options split by '|'
    float lo = -1e6f, hi = 1e6f, step = 0.05f;
};
enum class Kind { Value, Shape, Action, Event, Flow, Output, Comment };
enum Graphs { InShape = 1, InLogic = 2 };
enum class Op { None, Start, Frame, Key, Held, Click, Touch, Timer, Message, Branch, Sequence, For, ForEach, Once, Flip, Delay };

struct ShapeCtx;
struct NodeDef {
    const char *name, *category; Kind kind; int graphs;
    std::vector<PinDef> in, out;
    const char* code;  // C++ for export. $1 = input 1, $o1 = output 1. Several outputs are split by '|'
    void (*value)(const vec3* a, vec3* o, World* w) = nullptr;
    shape::Sample (*shape)(const ShapeCtx& c, vec3 p) = nullptr;
    void (*act)(World& w, const vec3* a, const std::string* s, vec3* o) = nullptr;
    Op op = Op::None;
    const char* help = "";
    bool random = false;
};
const std::vector<NodeDef>& library();
const NodeDef* findDef(const std::string& name);

struct Node {
    int id = 0; const NodeDef* def = nullptr;
    float x = 0, y = 0, w = 300, h = 160; // size is only used by comments
    std::vector<vec3> val; std::vector<std::string> str;
};
struct Link { int from, fromPin, to, toPin; bool operator==(const Link& o) const { return from == o.from && fromPin == o.fromPin && to == o.to && toPin == o.toPin; } };
struct Graph {
    int kind = InShape, nextId = 1;
    std::vector<Node> nodes; std::vector<Link> links;
    Node* find(int id); const Node* find(int id) const { return const_cast<Graph*>(this)->find(id); }
    const Link* into(int node, int pin) const;
    const Link* outOf(int node, int pin) const;
    Node& add(const NodeDef* d, float x, float y);
    std::string connect(Link l); // returns why not, or empty when connected
    void remove(int id);
    // Remembered outputs that anything after this Wait will read. They are kept as they were when the wait
    // began, so spawning again meanwhile can't mix things up.
    std::set<std::pair<int, int>> heldBy(int waitNode) const;
    std::string save() const;
};
struct Object { std::string name; Graph graph; };
struct Project {
    std::string name = "Untitled";
    std::vector<Object> objects;
    Graph logic;
    int indexOf(const std::string& object) const;
    std::string save() const;
    bool load(const std::string& text, std::string& error);
};
Project blankProject();

// ---- a shape graph flattened for speed
struct ShapeProgram {
    struct In { int node = -1, pin = 0; Pin from = Pin::Float; vec3 val; };
    struct N { const NodeDef* def; std::vector<In> in; };
    std::vector<N> nodes; int root = -1;
    Mesher mesher = Mesher::DualContouring; float detail = 64, simplify = 0;
    vec3 value(int n, int pin, vec3 p) const;
    vec3 input(int n, int i, vec3 p) const;
    shape::Sample eval(int n, vec3 p) const { return n < 0 ? shape::Sample{} : nodes[size_t(n)].def->shape ? sample(n, p) : shape::Sample{}; }
private:
    shape::Sample sample(int n, vec3 p) const;
};
struct ShapeCtx {
    const ShapeProgram& g; int n;
    float F(int i, vec3 p) const { return g.input(n, i, p).x; }
    vec3 V(int i, vec3 p) const { return g.input(n, i, p); }
    shape::Sample S(int i, vec3 p) const { return g.eval(g.nodes[size_t(n)].in[size_t(i)].node, p); }
};
std::shared_ptr<ShapeProgram> compileShape(const Graph& g);

// ---- running the logic graph
class Runner {
public:
    void load(const Project& p);         // may be called again while playing: the world carries on
    void bind(World& w);
    std::map<std::pair<int, int>, float> pulse; // (node, exec output) -> when it last fired, for the wire glow
    std::map<int, float> nodePulse;
    vec3 peek(int node, int pin);        // last value on an output
    std::string error; int errorNode = 0;
private:
    vec3 input(int n, int i);
    vec3 output(int n, int pin);
    void run(int n);
    void fire(int n, int pin) { if (const Link* l = g_.outOf(n, pin)) { pulse[{n, pin}] = w_->time; run(l->to); } }
    void event(int n, int pin = 0) { steps_ = 0; error.empty() ? fire(n, pin) : void(); nodePulse[n] = w_->time; }
    Graph g_; std::map<std::string, int> types_; World* w_ = nullptr;
    std::map<int, std::vector<vec3>> out_;
    int steps_ = 0, depth_ = 0;
};

std::string exportCpp(const Project& p);
std::string identifier(const std::string& s, bool upperFirst);
int keyCode(const std::string& name); std::string keyName(int code);
} // namespace facet::bp

namespace facet { int blueprintTool(const std::string& mode, const std::string& file, const std::string& out); }
