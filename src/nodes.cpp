// Facet - the node library. To add a node, add an entry here: it appears in the editor's search,
// runs in the graph, and exports to C++ (from the code string) with nothing else to change.
#include "blueprint.h"

namespace facet::bp {
using namespace shape;
#define VALUE(...) [](const vec3* a, vec3* o, World* w) { (void)a; (void)o; (void)w; __VA_ARGS__; }
#define SHAPE(...) [](const ShapeCtx& c, vec3 p) -> Sample { (void)c; __VA_ARGS__; }
#define ACT(...) [](World& w, const vec3* a, const std::string* s, vec3* o) { (void)w; (void)a; (void)s; (void)o; __VA_ARGS__; }

static PinDef F(const char* n, float d = 0, float lo = -1e6f, float hi = 1e6f, float step = 0.02f) { return {n, Pin::Float, vec3(d), "", lo, hi, step}; }
static PinDef V(const char* n, vec3 d = {}) { return {n, Pin::Vec, d, "", -1e6f, 1e6f, 0.02f}; }
static PinDef C(const char* n, vec3 d = {1, 1, 1}) { return {n, Pin::Color, d}; }
static PinDef B(const char* n, bool d = false) { return {n, Pin::Bool, vec3(float(d))}; }
static PinDef S(const char* n) { return {n, Pin::Shape, {}}; }
static PinDef X(const char* n = "") { return {n, Pin::Exec, {}}; }
static PinDef I(const char* n = "Thing") { return {n, Pin::Object, {}}; }
static PinDef T(const char* n, const char* d = "") { return {n, Pin::Text, {}, d}; }
static PinDef Ch(const char* n, const char* opts, int d = 0) { return {n, Pin::Choice, vec3(float(d)), opts}; }
static PinDef K(const char* n, int d) { return {n, Pin::Key, vec3(float(d))}; }
static PinDef Ty(const char* n = "Object") { return {n, Pin::Type, {}}; }
static vec3 N(float f) { return vec3(f); }
static vec3 N(bool b) { return vec3(b ? 1.f : 0.f); }
static int id(vec3 v) { return int(v.x); }

const std::vector<NodeDef>& library() {
    static const std::vector<NodeDef> lib = [] {
        std::vector<NodeDef> l;
        auto shp = [&](const char* n, const char* cat, std::vector<PinDef> in, const char* code, Sample (*f)(const ShapeCtx&, vec3), const char* help) {
            NodeDef d{n, cat, Kind::Shape, InShape, std::move(in), {S("Shape")}, code}; d.shape = f; d.help = help; l.push_back(d);
        };
        auto val = [&](const char* n, const char* cat, int g, std::vector<PinDef> in, std::vector<PinDef> out, const char* code, void (*f)(const vec3*, vec3*, World*), const char* help) {
            NodeDef d{n, cat, Kind::Value, g, std::move(in), std::move(out), code}; d.value = f; d.help = help; l.push_back(d);
        };
        auto act = [&](const char* n, const char* cat, std::vector<PinDef> in, std::vector<PinDef> out, const char* code, void (*f)(World&, const vec3*, const std::string*, vec3*), const char* help) {
            in.insert(in.begin(), X()); out.insert(out.begin(), X());
            NodeDef d{n, cat, Kind::Action, InLogic, std::move(in), std::move(out), code}; d.act = f; d.help = help; l.push_back(d);
        };
        auto op = [&](const char* n, const char* cat, Kind k, Op o, std::vector<PinDef> in, std::vector<PinDef> out, const char* help) {
            NodeDef d{n, cat, k, InLogic, std::move(in), std::move(out), ""}; d.op = o; d.help = help; l.push_back(d);
        };

        // ===== shape graph =====
        l.push_back({"Shape Output", "Output", Kind::Output, InShape, {S("Shape"), Ch("Method", "Marching Cubes|Marching Tetrahedra|Surface Nets|Dual Contouring|Greedy Voxels", 3), F("Detail", 64, 8, 220, 0.4f), F("Simplify", 0.03f, 0, 1, 0.002f)}, {}, ""});
        l.back().help = "The finished object. Method is the maths that makes the polygons, Detail is how many cells across, Simplify removes polygons from flat areas.";

        shp("Sphere", "Basic shapes", {F("Radius", 1, 0)}, "solid(sdf::sphere(p, $0))", SHAPE(return solid(sdf::sphere(p, c.F(0, p)))), "A ball.");
        shp("Box", "Basic shapes", {V("Size", {1, 1, 1}), F("Rounding", 0, 0, 100, 0.005f)}, "solid(sdf::box(p, $0 * 0.5f, $1))", SHAPE(return solid(sdf::box(p, c.V(0, p) * 0.5f, c.F(1, p)))), "A block. Rounding softens the edges.");
        shp("Cylinder", "Basic shapes", {F("Radius", 0.5f, 0), F("Height", 1, 0)}, "solid(sdf::cylinder(p, $0, $1 * 0.5f))", SHAPE(return solid(sdf::cylinder(p, c.F(0, p), c.F(1, p) * 0.5f))), "An upright cylinder.");
        shp("Cone", "Basic shapes", {F("Radius", 0.6f, 0.01f), F("Height", 1.2f, 0.01f)}, "solid(cone(p, $0, $1))", SHAPE(return solid(cone(p, c.F(0, p), c.F(1, p)))), "A cone, point up.");
        shp("Torus", "Basic shapes", {F("Radius", 0.8f, 0), F("Thickness", 0.25f, 0)}, "solid(sdf::torus(p, $0, $1))", SHAPE(return solid(sdf::torus(p, c.F(0, p), c.F(1, p)))), "A ring lying flat.");
        shp("Capsule", "Basic shapes", {V("From", {0, -0.5f, 0}), V("To", {0, 0.5f, 0}), F("Radius", 0.3f, 0)}, "solid(sdf::capsule(p, $0, $1, $2))", SHAPE(return solid(sdf::capsule(p, c.V(0, p), c.V(1, p) + vec3(0, 1e-5f, 0), c.F(2, p)))), "A rounded rod between two points.");
        l.back().code = "solid(sdf::capsule(p, $0, $1 + vec3(0, 1e-5f, 0), $2))";
        shp("Prism", "Basic shapes", {F("Sides", 6, 3, 32, 0.05f), F("Radius", 0.6f, 0), F("Height", 1, 0)}, "solid(prism(p, $0, $1, $2 * 0.5f))", SHAPE(return solid(prism(p, c.F(0, p), c.F(1, p), c.F(2, p) * 0.5f))), "3 sides is a triangle, 6 a hexagon, and so on.");
        shp("Gyroid", "Basic shapes", {F("Scale", 6, 0.1f), F("Thickness", 0.05f, 0, 10, 0.004f)}, "solid(sdf::gyroid(p, $0, $1))", SHAPE(return solid(sdf::gyroid(p, c.F(0, p), c.F(1, p)))), "An endless curving wall. Use Overlap with another shape to give it an outline.");
        shp("Terrain", "Basic shapes", {F("Size", 40, 2, 60, 0.2f), F("Height", 7, 0), F("Hill Size", 14, 1, 200, 0.1f), F("Seed", 1, 0, 999, 0.05f)}, "solid(terrain(p, $0, $1, $2, $3))", SHAPE(return solid(terrain(p, c.F(0, p), c.F(1, p), std::max(c.F(2, p), 0.1f), c.F(3, p)))), "A mountainous island. Turn Detail up on the output for this one.");
        l.back().code = "solid(terrain(p, $0, $1, std::max($2, 0.1f), $3))";
        shp("Formula Shape", "Basic shapes", {F("Distance", 1)}, "solid($0)", SHAPE(return solid(c.F(0, p))), "Make your own shape: wire maths using Position in here. Below 0 is solid, above 0 is empty.");

        shp("Join", "Combine", {S("A"), S("B"), F("Blend", 0, 0, 5, 0.005f)}, "unite($0(p), $1(p), $2)", SHAPE(return unite(c.S(0, p), c.S(1, p), c.F(2, p))), "Both shapes together. Blend melts them into each other.");
        shp("Cut", "Combine", {S("Shape"), S("Cutter"), F("Blend", 0, 0, 5, 0.005f)}, "subtract($0(p), $1(p), $2)", SHAPE(return subtract(c.S(0, p), c.S(1, p), c.F(2, p))), "Carves the cutter out of the shape.");
        shp("Overlap", "Combine", {S("A"), S("B"), F("Blend", 0, 0, 5, 0.005f)}, "intersect($0(p), $1(p), $2)", SHAPE(return intersect(c.S(0, p), c.S(1, p), c.F(2, p))), "Keeps only where both shapes are.");
        shp("Morph", "Combine", {S("A"), S("B"), F("Amount", 0.5f, 0, 1, 0.005f)}, "morph($0(p), $1(p), $2)", SHAPE(return morph(c.S(0, p), c.S(1, p), c.F(2, p))), "Part way between two shapes.");

        shp("Move", "Arrange", {S("Shape"), V("By")}, "$0(p - $1)", SHAPE(return c.S(0, p - c.V(1, p))), "Shifts the shape.");
        shp("Rotate", "Arrange", {S("Shape"), V("Degrees")}, "$0(turnBack(p, $1))", SHAPE(return c.S(0, turnBack(p, c.V(1, p)))), "Turns the shape around each axis, in degrees.");
        shp("Resize", "Arrange", {S("Shape"), F("Scale", 1, 0.01f)}, "scaled($0(p / safeScale($1)), safeScale($1))", SHAPE(float k = safeScale(c.F(1, p)); return scaled(c.S(0, p / k), k)), "Makes the shape bigger or smaller.");
        shp("Grid", "Arrange", {S("Shape"), V("Count", {3, 1, 3}), V("Gap", {1.5f, 1.5f, 1.5f})}, "$0(repeat(p, $1, $2))", SHAPE(return c.S(0, repeat(p, c.V(1, p), c.V(2, p)))), "Rows of copies. They cost nothing extra, but each copy must fit inside the gap.");
        shp("Ring", "Arrange", {S("Shape"), F("Count", 8, 1, 200, 0.05f), F("Radius", 1.5f)}, "$0(ring(p, $1, $2))", SHAPE(return c.S(0, ring(p, c.F(1, p), c.F(2, p)))), "Copies in a circle, like gear teeth.");
        shp("Mirror", "Arrange", {S("Shape"), Ch("Axis", "Left/Right|Up/Down|Front/Back")}, "$0(mirror(p, $1))", SHAPE(return c.S(0, mirror(p, int(c.F(1, p))))), "Reflects the positive side onto the other.");

        shp("Twist", "Change", {S("Shape"), F("Degrees", 45, -720, 720, 0.5f)}, "$0(twist(p, $1))", SHAPE(return c.S(0, twist(p, c.F(1, p)))), "Winds the shape around the vertical, in degrees per unit of height.");
        shp("Bumps", "Change", {S("Shape"), F("Size", 0.4f, 0.01f), F("Height", 0.15f, -5, 5, 0.005f), F("Layers", 4, 1, 6, 0.03f), F("Seed", 1, 0, 999, 0.05f)}, "bumps($0(p), p, $1, $2, $3, $4)", SHAPE(return bumps(c.S(0, p), p, c.F(1, p), c.F(2, p), c.F(3, p), c.F(4, p))), "Adds natural lumps, for rock and anything organic.");
        shp("Hollow", "Change", {S("Shape"), F("Thickness", 0.05f, 0.001f, 10, 0.004f)}, "shell($0(p), $1)", SHAPE(return shell(c.S(0, p), c.F(1, p))), "Turns a solid into a thin skin. Cut it open to see inside.");
        shp("Grow", "Change", {S("Shape"), F("Amount", 0.1f, -10, 10, 0.004f)}, "grow($0(p), $1)", SHAPE(return grow(c.S(0, p), c.F(1, p))), "Fattens and rounds the shape. Negative shrinks it.");

        shp("Paint", "Look", {S("Shape"), C("Color", {0.8f, 0.25f, 0.1f}), F("Roughness", 0.4f, 0, 1, 0.005f), F("Metal", 0, 0, 1, 0.005f), F("Glow", 0, 0, 1, 0.005f), F("Texture", 0, 0, 1, 0.005f)}, "paint($0(p), $1, $2, $3, $4, $5)",
            SHAPE(return paint(c.S(0, p), c.V(1, p), c.F(2, p), c.F(3, p), c.F(4, p), c.F(5, p))), "Colour and finish. Glow makes it shine, Texture adds fine surface grain. Color can be driven by Position for gradients.");
        val("Position", "Maths", InShape, {}, {V("Point"), F("X"), F("Y"), F("Z")}, "p|p.x|p.y|p.z", nullptr, "Where on the shape is being worked out right now. Wire Y into a Mix Color to get a gradient by height.");

        // ===== maths, in both graphs =====
        const int both = InShape | InLogic;
        val("Number", "Maths", both, {F("Value", 1)}, {F("")}, "$0", VALUE(o[0] = N(a[0].x)), "A number you can wire into several places.");
        val("Make Vector", "Maths", both, {F("X"), F("Y"), F("Z")}, {V("")}, "vec3($0, $1, $2)", VALUE(o[0] = vec3(a[0].x, a[1].x, a[2].x)), "Three numbers into one vector.");
        val("Split Vector", "Maths", both, {V("Vector")}, {F("X"), F("Y"), F("Z")}, "$0.x|$0.y|$0.z", VALUE(o[0] = N(a[0].x); o[1] = N(a[0].y); o[2] = N(a[0].z)), "One vector into its three numbers.");
        val("Color", "Maths", both, {C("Value", {1, 0.4f, 0.1f})}, {C("")}, "$0", VALUE(o[0] = a[0]), "A colour you can wire into several places.");
        val("Add", "Maths", both, {F("A"), F("B")}, {F("")}, "($0 + $1)", VALUE(o[0] = N(a[0].x + a[1].x)), "A + B");
        val("Subtract", "Maths", both, {F("A"), F("B")}, {F("")}, "($0 - $1)", VALUE(o[0] = N(a[0].x - a[1].x)), "A - B");
        val("Multiply", "Maths", both, {F("A", 1), F("B", 1)}, {F("")}, "($0 * $1)", VALUE(o[0] = N(a[0].x * a[1].x)), "A x B");
        val("Divide", "Maths", both, {F("A", 1), F("B", 2)}, {F("")}, "safeDivide($0, $1)", VALUE(o[0] = N(safeDivide(a[0].x, a[1].x))), "A / B. Dividing by 0 gives 0.");
        val("Remainder", "Maths", both, {F("A", 5), F("B", 3)}, {F("")}, "remainder($0, $1)", VALUE(o[0] = N(remainder(a[0].x, a[1].x))), "What is left after dividing. Handy for grids and loops.");
        val("Sine", "Maths", both, {F("Value"), F("Speed", 1), F("Size", 1)}, {F("")}, "(std::sin($0 * $1) * $2)", VALUE(o[0] = N(std::sin(a[0].x * a[1].x) * a[2].x)), "A smooth wave. Feed it Time to make things bob or pulse.");
        val("Cosine", "Maths", both, {F("Value"), F("Speed", 1), F("Size", 1)}, {F("")}, "(std::cos($0 * $1) * $2)", VALUE(o[0] = N(std::cos(a[0].x * a[1].x) * a[2].x)), "Like Sine, a quarter turn ahead. Sine and Cosine together make circles.");
        val("Absolute", "Maths", both, {F("Value")}, {F("")}, "std::fabs($0)", VALUE(o[0] = N(std::fabs(a[0].x))), "Drops the minus sign.");
        val("Round Down", "Maths", both, {F("Value")}, {F("")}, "std::floor($0)", VALUE(o[0] = N(std::floor(a[0].x))), "The whole number below.");
        val("Smallest", "Maths", both, {F("A"), F("B")}, {F("")}, "std::min($0, $1)", VALUE(o[0] = N(std::min(a[0].x, a[1].x))), "The smaller of two numbers.");
        val("Largest", "Maths", both, {F("A"), F("B")}, {F("")}, "std::max($0, $1)", VALUE(o[0] = N(std::max(a[0].x, a[1].x))), "The larger of two numbers.");
        val("Limit", "Maths", both, {F("Value"), F("Min", 0), F("Max", 1)}, {F("")}, "clamp($0, $1, $2)", VALUE(o[0] = N(clamp(a[0].x, a[1].x, a[2].x))), "Keeps a number inside a range.");
        val("Map Range", "Maths", both, {F("Value"), F("From Low", 0), F("From High", 1), F("To Low", 0), F("To High", 1)}, {F("")}, "mapRange($0, $1, $2, $3, $4)", VALUE(o[0] = N(mapRange(a[0].x, a[1].x, a[2].x, a[3].x, a[4].x))), "Converts one range into another, and stops at the ends.");
        val("Mix", "Maths", both, {F("A", 0), F("B", 1), F("Amount", 0.5f, 0, 1, 0.005f)}, {F("")}, "mix($0, $1, $2)", VALUE(o[0] = N(mix(a[0].x, a[1].x, a[2].x))), "Part way from A to B.");
        val("Mix Color", "Maths", both, {C("A", {0.05f, 0.2f, 0.6f}), C("B", {1, 0.6f, 0.2f}), F("Amount", 0.5f, 0, 1, 0.005f)}, {C("")}, "mix($0, $1, saturate($2))", VALUE(o[0] = mix(a[0], a[1], saturate(a[2].x))), "Fades between two colours.");
        val("Noise", "Maths", both, {V("Point"), F("Size", 1, 0.01f)}, {F("")}, "noise($0 / std::max($1, 0.01f))", VALUE(o[0] = N(noise(a[0] / std::max(a[1].x, 0.01f)))), "Smooth randomness from about -1 to 1. The same point always gives the same answer.");
        val("Add Vectors", "Maths", both, {V("A"), V("B")}, {V("")}, "($0 + $1)", VALUE(o[0] = a[0] + a[1]), "A + B for positions and directions.");
        val("Subtract Vectors", "Maths", both, {V("A"), V("B")}, {V("")}, "($0 - $1)", VALUE(o[0] = a[0] - a[1]), "A - B. The direction from B to A.");
        val("Scale Vector", "Maths", both, {V("Vector"), F("By", 1)}, {V("")}, "($0 * $1)", VALUE(o[0] = a[0] * a[1].x), "Makes a vector longer or shorter.");
        val("Mix Vectors", "Maths", both, {V("A"), V("B"), F("Amount", 0.5f, 0, 1, 0.005f)}, {V("")}, "mix($0, $1, $2)", VALUE(o[0] = mix(a[0], a[1], a[2].x)), "Part way between two points. Good for a smooth follow camera.");
        val("Length", "Maths", both, {V("Vector")}, {F("")}, "length($0)", VALUE(o[0] = N(length(a[0]))), "How long a vector is.");
        val("Direction", "Maths", both, {V("Vector")}, {V("")}, "direction($0)", VALUE(o[0] = direction(a[0])), "The same direction with a length of 1.");
        val("Compare", "Logic", both, {F("A"), Ch("Is", "greater than|less than|equal to|not equal to"), F("B")}, {B("")}, "compare($0, $1, $2)", VALUE(o[0] = N(compare(a[0].x, int(a[1].x), a[2].x))), "True or false, for a Branch.");
        val("Choose", "Logic", both, {B("If"), F("Then", 1), F("Else", 0)}, {F("")}, "($0 ? $1 : $2)", VALUE(o[0] = N(a[0].x > 0.5f ? a[1].x : a[2].x)), "One number or another.");
        l.back().code = "choose($0, $1, $2)";
        val("And", "Logic", both, {B("A"), B("B")}, {B("")}, "both($0, $1)", VALUE(o[0] = N(a[0].x > 0.5f && a[1].x > 0.5f)), "True when both are.");
        val("Or", "Logic", both, {B("A"), B("B")}, {B("")}, "either($0, $1)", VALUE(o[0] = N(a[0].x > 0.5f || a[1].x > 0.5f)), "True when at least one is.");
        val("Not", "Logic", both, {B("A")}, {B("")}, "!$0", VALUE(o[0] = N(a[0].x < 0.5f)), "Flips true and false.");

        // ===== logic graph: events =====
        op("On Start", "Events", Kind::Event, Op::Start, {}, {X()}, "Runs once when you press Play.");
        op("Every Frame", "Events", Kind::Event, Op::Frame, {}, {X(), F("Delta"), F("Time")}, "Runs about 60 times a second. Multiply speeds by Delta so they match on every PC.");
        op("On Key Pressed", "Events", Kind::Event, Op::Key, {K("Key", 32)}, {X()}, "Runs once each time the key goes down.");
        op("While Key Held", "Events", Kind::Event, Op::Held, {K("Key", 32)}, {X()}, "Runs every frame while the key is down.");
        op("On Clicked", "Events", Kind::Event, Op::Click, {Ty()}, {X(), I("Thing")}, "Runs when the player clicks one of these.");
        op("On Touch", "Events", Kind::Event, Op::Touch, {Ty("Object"), Ty("Other")}, {X(), I("Thing"), I("Other")}, "Runs when the two kinds of object bump into each other. Uses the boxes around them.");
        op("On Timer", "Events", Kind::Event, Op::Timer, {F("Seconds", 1, 0.01f)}, {X()}, "Runs again and again, this many seconds apart.");
        op("On Message", "Events", Kind::Event, Op::Message, {T("Name", "my message")}, {X()}, "Runs when Send Message is used with the same name. Your own reusable event.");
        // ===== flow =====
        op("Branch", "Flow", Kind::Flow, Op::Branch, {X(), B("Condition", true)}, {X("True"), X("False")}, "Goes one way or the other.");
        op("Sequence", "Flow", Kind::Flow, Op::Sequence, {X()}, {X("1st"), X("2nd"), X("3rd"), X("4th")}, "Runs each wire in turn.");
        op("Repeat", "Flow", Kind::Flow, Op::For, {X(), F("Times", 10, 0, 100000, 0.1f)}, {X("Each"), F("Index"), X("After")}, "Runs Each this many times. Index counts from 0.");
        op("For Each", "Flow", Kind::Flow, Op::ForEach, {X(), Ty()}, {X("Each"), I("Thing"), X("After")}, "Runs Each for every spawned copy of an object.");
        op("Do Once", "Flow", Kind::Flow, Op::Once, {X()}, {X()}, "Lets the first run through and ignores the rest.");
        op("Flip Flop", "Flow", Kind::Flow, Op::Flip, {X()}, {X("A"), X("B")}, "Takes turns between two paths.");
        op("Wait", "Flow", Kind::Flow, Op::Delay, {X(), F("Seconds", 1, 0)}, {X("Then")}, "Carries on later. Everything else keeps running meanwhile.");
        // ===== things =====
        act("Spawn", "Things", {Ty(), V("Position", {0, 1, 0}), F("Scale", 1, 0.01f), C("Tint")}, {I("Thing")}, "$o1 = w.spawn($1, $2, $3, $4);", ACT(o[1] = N(float(w.spawn(id(a[1]), a[2], a[3].x, a[4])))), "Puts a copy of an object in the world. Keep Thing to change it later.");
        act("Destroy", "Things", {I()}, {}, "w.destroy($1);", ACT(w.destroy(id(a[1]))), "Removes a spawned thing.");
        act("Destroy All", "Things", {Ty()}, {}, "w.destroyAll($1);", ACT(w.destroyAll(id(a[1]))), "Removes every copy of an object.");
        act("Set Position", "Things", {I(), V("Position")}, {}, "w.setPosition($1, $2);", ACT(w.setPosition(id(a[1]), a[2])), "Places a thing.");
        act("Move By", "Things", {I(), V("Amount")}, {}, "w.moveBy($1, $2);", ACT(w.moveBy(id(a[1]), a[2])), "Nudges a thing. Multiply by Delta when used every frame.");
        act("Set Rotation", "Things", {I(), V("Degrees")}, {}, "w.setRotation($1, $2);", ACT(w.setRotation(id(a[1]), a[2])), "Turns a thing to an exact angle.");
        act("Rotate By", "Things", {I(), V("Degrees")}, {}, "w.rotateBy($1, $2);", ACT(w.rotateBy(id(a[1]), a[2])), "Turns a thing a bit more.");
        act("Set Scale", "Things", {I(), F("Scale", 1, 0.01f)}, {}, "w.setScale($1, $2);", ACT(w.setScale(id(a[1]), a[2].x)), "Resizes a thing.");
        act("Set Tint", "Things", {I(), C("Color"), F("Glow", 1, 0, 1, 0.005f)}, {}, "w.setColor($1, $2, $3);", ACT(w.setColor(id(a[1]), a[2], a[3].x)), "Tints a thing. Glow dims or restores parts painted with Glow.");
        act("Attach Light", "Things", {I(), C("Color", {1, 0.7f, 0.4f}), F("Brightness", 10, 0, 1000, 0.1f), F("Reach", 10, 0, 200, 0.1f)}, {}, "w.attachLight($1, $2, $3, $4);", ACT(w.attachLight(id(a[1]), a[2], a[3].x, a[4].x)), "A light that travels with a thing.");
        // ===== physics =====
        act("Set Velocity", "Physics", {I(), V("Per Second")}, {}, "w.setVelocity($1, $2);", ACT(w.setVelocity(id(a[1]), a[2])), "Keeps a thing moving by itself.");
        act("Push", "Physics", {I(), V("Per Second", {0, 5, 0})}, {}, "w.push($1, $2);", ACT(w.push(id(a[1]), a[2])), "Adds to the velocity. Good for jumps and hits.");
        act("Set Spin", "Physics", {I(), V("Degrees Per Second", {0, 90, 0})}, {}, "w.setSpin($1, $2);", ACT(w.setSpin(id(a[1]), a[2])), "Keeps a thing turning by itself.");
        act("Set Gravity", "Physics", {I(), F("Gravity", 9.8f), F("Bounce", 0.4f, 0, 1, 0.005f)}, {}, "w.setPhysics($1, $2, $3);", ACT(w.setPhysics(id(a[1]), a[2].x, a[3].x)), "Makes a thing fall and land on the ground. Things don't stack on each other yet.");
        // ===== questions about things =====
        val("Get Position", "Things", InLogic, {I()}, {V("")}, "w.position($0)", VALUE(o[0] = w->position(id(a[0]))), "Where a thing is.");
        val("Get Rotation", "Things", InLogic, {I()}, {V("")}, "w.rotation($0)", VALUE(o[0] = w->rotation(id(a[0]))), "Which way a thing is turned, in degrees.");
        val("Get Velocity", "Physics", InLogic, {I()}, {V("")}, "w.velocity($0)", VALUE(o[0] = w->velocity(id(a[0]))), "How fast a thing is moving.");
        val("Get Scale", "Things", InLogic, {I()}, {F("")}, "w.scaleOf($0)", VALUE(o[0] = N(w->scaleOf(id(a[0])))), "How big a thing is.");
        val("Exists", "Things", InLogic, {I()}, {B("")}, "w.exists($0)", VALUE(o[0] = N(w->exists(id(a[0])))), "False once a thing has been destroyed.");
        val("Distance", "Things", InLogic, {I("A"), I("B")}, {F("")}, "length(w.position($0) - w.position($1))", VALUE(o[0] = N(length(w->position(id(a[0])) - w->position(id(a[1]))))), "How far apart two things are.");
        val("Nearest", "Things", InLogic, {Ty(), V("To")}, {I("Thing")}, "w.nearest($0, $1)", VALUE(o[0] = N(float(w->nearest(id(a[0]), a[1])))), "The closest copy of an object to a point.");
        val("Count", "Things", InLogic, {Ty()}, {F("")}, "w.count($0)", VALUE(o[0] = N(w->count(id(a[0])))), "How many copies exist.");
        // ===== variables =====
        act("Set Number", "Variables", {T("Name", "score"), F("Value")}, {}, "w.num[$1] = $2;", ACT(w.num[s[1]] = a[2].x), "Remembers a number under a name.");
        act("Add To Number", "Variables", {T("Name", "score"), F("Amount", 1)}, {}, "w.num[$1] += $2;", ACT(w.num[s[1]] += a[2].x), "Adds to a remembered number.");
        act("Set Vector", "Variables", {T("Name", "target"), V("Value")}, {}, "w.vec[$1] = $2;", ACT(w.vec[s[1]] = a[2]), "Remembers a position or direction.");
        act("Set Thing", "Variables", {T("Name", "player"), I()}, {}, "w.obj[$1] = $2;", ACT(w.obj[s[1]] = id(a[2])), "Remembers a spawned thing.");
        // Get nodes read a name, so the runner handles them itself.
        val("Get Number", "Variables", InLogic, {T("Name", "score")}, {F("")}, "w.recall($0)", nullptr, "Reads a remembered number. 0 if never set.");
        val("Get Vector", "Variables", InLogic, {T("Name", "target")}, {V("")}, "w.recallVec($0)", nullptr, "Reads a remembered vector.");
        val("Get Thing", "Variables", InLogic, {T("Name", "player")}, {I("Thing")}, "w.recallObj($0)", nullptr, "Reads a remembered thing.");
        // ===== input =====
        val("Move Input", "Input", InLogic, {}, {V("")}, "w.moveInput()", VALUE(o[0] = w->moveInput()), "WASD or the arrow keys as a direction along the ground.");
        val("Is Key Down", "Input", InLogic, {K("Key", 32)}, {B("")}, "w.keyDown($0)", VALUE(o[0] = N(w->keyDown(id(a[0])))), "True while a key is held.");
        val("Mouse On Ground", "Input", InLogic, {F("Height", 0)}, {V("")}, "w.mouseOnGround($0)", VALUE(o[0] = w->mouseOnGround(a[0].x)), "Where the mouse points, on a flat plane at this height.");
        val("Time", "Input", InLogic, {}, {F("Seconds"), F("Delta")}, "w.time|w.dt", VALUE(o[0] = N(w->time); o[1] = N(w->dt)), "Seconds since Play, and the length of this frame.");
        val("Random", "Maths", InLogic, {F("Min", 0), F("Max", 1)}, {F("")}, "w.random($0, $1)", VALUE(o[0] = N(w->random(a[0].x, a[1].x))), "A new random number every time something reads it.");
        l.back().random = true;
        // ===== scene =====
        act("Set Camera", "Scene", {V("Position", {0, 4, 10}), V("Look At", {0, 1, 0}), F("Zoom", 55, 10, 120, 0.2f)}, {}, "w.setCamera($1, $2, $3);", ACT(w.setCamera(a[1], a[2], a[3].x)), "Places the camera. Lower Zoom is closer in.");
        act("Set Sky", "Scene", {Ch("Kind", "Day|Space|Neon night|Studio"), F("Clouds", 0.45f, 0, 1, 0.005f)}, {}, "w.setSky($1, $2);", ACT(w.setSky(id(a[1]), a[2].x)), "The backdrop. Use this before Set Sun, because some skies choose their own light.");
        act("Set Sun", "Scene", {F("Height", 32, -10, 90, 0.2f), F("Direction", 40, -360, 360, 0.5f), F("Brightness", 1, 0, 10, 0.01f)}, {}, "w.setSun($1, $2, $3);", ACT(w.setSun(a[1].x, a[2].x, a[3].x)), "Sun angles in degrees. A Height under 10 gives a sunset.");
        act("Set Ground", "Scene", {B("Show", true), C("Color", {0.11f, 0.115f, 0.13f}), F("Roughness", 0.45f, 0, 1, 0.005f)}, {}, "w.setGround($1, $2, $3);", ACT(w.setGround(a[1].x > 0.5f, a[2], a[3].x)), "The flat floor at height 0. Low Roughness makes it reflective.");
        act("Set Water", "Scene", {B("Show", true), F("Height", 0), F("Waves", 0.8f, 0, 3, 0.01f)}, {}, "w.setWater($1, $2, $3);", ACT(w.setWater(a[1].x > 0.5f, a[2].x, a[3].x)), "An endless sea. Hide the ground, or put it below the water.");
        act("Set Fog", "Scene", {F("Amount", 0.1f, 0, 10, 0.005f)}, {}, "w.setFog($1);", ACT(w.setFog(a[1].x)), "Mist. It is what makes light shafts visible.");
        act("Set Look", "Scene", {F("Exposure", 0.75f, 0.05f, 10, 0.01f), F("Bloom", 0.05f, 0, 1, 0.002f), F("Saturation", 1.08f, 0, 3, 0.01f)}, {}, "w.setLook($1, $2, $3);", ACT(w.setLook(a[1].x, a[2].x, a[3].x)), "Overall brightness, glow around bright things, and colour strength.");
        // ===== text and game =====
        act("Set Label", "Text", {T("Slot", "score"), T("Text", "Score "), F("Number"), B("Show Number", true), F("Across", 0.5f, 0, 1, 0.003f), F("Down", 0.08f, 0, 1, 0.003f), F("Size", 2, 0.5f, 10, 0.02f), C("Color")}, {}, "w.label($1, $2, $3, $4, $5, $6, $7, $8);",
            ACT(w.label(s[1], s[2], a[3].x, a[4].x > 0.5f, a[5].x, a[6].x, a[7].x, a[8])), "Text on the screen that stays. Using the same Slot again replaces it. Empty Text hides it.");
        act("Print", "Text", {T("Text", "Hello "), F("Number"), B("Show Number")}, {}, "w.print($1, $2, $3);", ACT(w.print(s[1], a[2].x, a[3].x > 0.5f)), "Shows a line for 3 seconds. The quickest way to see what a graph is doing.");
        act("Send Message", "Flow", {T("Name", "my message")}, {}, "w.sendMessage($1);", ACT(w.sendMessage(s[1])), "Runs every On Message with this name.");
        act("Restart Game", "Flow", {}, {}, "w.restart();", ACT(w.restart()), "Starts again from On Start.");

        l.push_back({"Comment", "Notes", Kind::Comment, InShape | InLogic, {T("Text", "Comment"), C("Color", {0.25f, 0.45f, 0.7f})}, {}, ""});
        l.back().help = "A titled box around nodes. Select some nodes and press C.";
        return l;
    }();
    return lib;
}
const NodeDef* findDef(const std::string& n) { for (auto& d : library()) if (n == d.name) return &d; return nullptr; }
} // namespace facet::bp
