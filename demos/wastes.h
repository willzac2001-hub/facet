// Dust and Blades - the rules: people, swords, powers, wounds, skills, squads and the desert they live in.
// No drawing here, so it also runs without a window (that is how it is tested and balanced).
#pragma once
#include "vecmath.h"
#include <algorithm>
#include <string>
#include <vector>

namespace wastes {
using namespace facet;

inline float wrapAngle(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
inline float ease(float t) { t = saturate(t); return t * t * (3 - 2 * t); }
inline vec3 flat(vec3 v) { return {v.x, 0, v.z}; }

// ===== the land ==============================================================
enum class Spot { Town, Bandits, Gunners, Ruins, Order };
struct Place { const char* name; vec3 at; float r; Spot kind; float level; };
inline const std::vector<Place>& places() {
    static const std::vector<Place> p = {{"Last Well", {0, 0, 0}, 24, Spot::Town, 40}, {"Bandit Camp", {78, 0, -52}, 13, Spot::Bandits, 11}, {"Gun Post", {-86, 0, -84}, 14, Spot::Gunners, 18}, {"The Old Machine", {58, 0, 104}, 17, Spot::Ruins, 18}, {"Red Order Keep", {-118, 0, 62}, 20, Spot::Order, 40}};
    return p;
}
constexpr float WorldR = 190;
inline float ground(float x, float z) {
    float dune = 3.4f * fbm({x * 0.016f, 2, z * 0.022f}, 3) + 0.5f * std::sin(x * 0.11f + 2.5f * noise({x * 0.02f, 8, z * 0.02f})) + 0.35f * noise({x * 0.09f, 5, z * 0.09f});
    float m = noise({x * 0.013f + 7, 11, z * 0.013f}) + 0.35f * noise({x * 0.05f, 4, z * 0.05f}); // mesas: flat topped, too steep to walk up
    float rock = smoothstep(0.30f, 0.40f, m) * (9 + 6 * noise({x * 0.03f, 1, z * 0.03f})) + smoothstep(0.50f, 0.58f, m) * 7;
    float edge = length(x, z); rock = std::max(rock, smoothstep(WorldR - 14, WorldR + 14, edge) * (24 + 10 * noise({x * 0.04f, 6, z * 0.04f})));
    float keep = 1; for (auto& p : places()) keep = std::min(keep, smoothstep(p.r * 0.85f, p.r + 16, length(x - p.at.x, z - p.at.z)));
    return dune * (0.12f + 0.88f * keep) + rock * keep;
}
struct Block { vec3 at; float r, h; }; // things you can't walk through

// ===== swinging a sword ======================================================
struct Pose { vec3 hand{0.22f, 1.1f, 0.42f}, blade{-0.25f, 1, 0.3f}; float twist = 0, lean = 0; }; // x right, y up, z forward
inline Pose blend(const Pose& a, const Pose& b, float t) { return {mix(a.hand, b.hand, t), normalize(mix(a.blade, b.blade, t)), mix(a.twist, b.twist, t), mix(a.lean, b.lean, t)}; }
struct Swing { Pose from, mid, to; float damage; };
inline const Swing& swing(int i) {
    static const Swing s[] = {
        {{{0.50f, 1.38f, 0.02f}, {0.75f, 0.50f, -0.45f}, 0.75f, 0.02f}, {{0.12f, 1.2f, 0.62f}, {0.30f, 0.05f, 1}, 0, 0.12f}, {{-0.42f, 1.0f, 0.32f}, {-0.95f, -0.15f, 0.25f}, -0.7f, 0.1f}, 20},   // right to left
        {{{-0.42f, 1.3f, 0.10f}, {-0.80f, 0.45f, -0.40f}, -0.75f, 0.02f}, {{0.0f, 1.2f, 0.62f}, {-0.25f, 0.05f, 1}, 0, 0.12f}, {{0.50f, 1.05f, 0.32f}, {0.95f, -0.10f, 0.25f}, 0.7f, 0.1f}, 20},  // left to right
        {{{0.10f, 1.78f, -0.05f}, {0.08f, 0.65f, -0.75f}, 0.1f, -0.12f}, {{0.06f, 1.5f, 0.60f}, {0, 0.45f, 0.9f}, 0, 0.12f}, {{0.04f, 0.85f, 0.55f}, {0, -0.45f, 0.9f}, 0, 0.3f}, 27},              // overhead
        {{{0.36f, 0.80f, 0.05f}, {0.65f, -0.60f, -0.35f}, 0.6f, 0.15f}, {{0.08f, 1.0f, 0.62f}, {0.10f, -0.2f, 1}, 0, 0.1f}, {{-0.25f, 1.65f, 0.35f}, {-0.5f, 0.85f, 0.15f}, -0.5f, -0.05f}, 21},   // rising
        {{{0.32f, 1.15f, -0.18f}, {0.02f, 0.06f, 1}, 0.8f, 0}, {{0.12f, 1.24f, 0.45f}, {0, 0.03f, 1}, 0, 0.15f}, {{0.06f, 1.26f, 0.88f}, {0, 0, 1}, -0.35f, 0.28f}, 24},                          // thrust
    };
    return s[i % 5];
}
struct Stance { const char* name; float speed, damage, guard; };
inline const Stance& stance(int i) { static const Stance s[] = {{"Fast", 1.35f, 0.68f, 0.6f}, {"Medium", 1, 1, 1}, {"Strong", 0.68f, 1.75f, 2.1f}}; return s[i % 3]; }
constexpr float BladeLen = 1.12f;

// ===== people ================================================================
enum Part { Head, Chest, Belly, ArmL, ArmR, LegL, LegR, Parts };
enum Skill { Attack, Defence, Strength, Toughness, Athletics, Mind, Skills };
inline const char* partName(int i) { static const char* n[] = {"Head", "Chest", "Stomach", "Left arm", "Right arm", "Left leg", "Right leg"}; return n[i]; }
inline const char* skillName(int i) { static const char* n[] = {"Attack", "Defence", "Strength", "Toughness", "Athletics", "Mind"}; return n[i]; }
inline std::string does(const std::string& who, const char* they, const char* you) { return who + " " + (who == "You" ? you : they); }
inline const char* gradeName(int g) { static const char* n[] = {"Scrap", "Worn", "Standard", "Fine", "Master", "Legendary"}; return n[std::min(g, 5)]; }

struct Controls { vec3 move; float face = 0; bool turn = false, attack = false, thrown = false, jump = false, jumpHeld = false, roll = false, push = false, pull = false, haste = false, bolt = false, heal = false, aid = false; int swing = -1; vec3 aim{0, 0, -1}; };
enum class Act { Free, Windup, Strike, Recover, Recoil, Stagger, Roll, Lock, Down };
enum Team { Squad, Hostile, Townsfolk };
inline bool hostile(int a, int b) { return (a == Hostile) != (b == Hostile); }

struct Fighter {
    int id = 0, team = 0; std::string name; Spot home = Spot::Town;
    vec3 pos, vel; float yaw = 0, scale = 1; bool air = false; float airTime = 0, flip = 0, haste = 0;
    float hp[Parts], blood = 100, bleed = 0; bool lost[Parts] = {}, metal[Parts] = {}; float skill[Skills] = {10, 10, 10, 10, 10, 10};
    float guard = 100, mind = 100, rest = 0; int stance = 1, grade = 0, cats = 0;
    bool gun = false, npc = false, dead = false, armed = true, looted = false, champion = false, hold = false;
    Act act = Act::Free; float t = 0, len = 1; int move = 0, combo = 0, attackId = 0, lockId = 0; bool queued = false, landed = false;
    float invulnerable = 0, flash = 0, blockTime = 0, blockSide = 1, downFor = 0, zap = 0, powerPose = 0; vec3 rollDir;
    Pose pose; float fall = 0, fallDir = 1; vec3 color{0.2f, 0.55f, 1}, armour{0.7f, 0.72f, 0.78f};
    vec3 hilt, tip, oldHilt, oldTip;
    float think = 0, strafe = 1, wait = 1, fire = 1; int seen = -1, chain = 0; vec3 post, goal; float lastHurt = 99;
    Fighter() { for (float& h : hp) h = 100; }

    vec3 fwd() const { return {std::sin(yaw), 0, -std::cos(yaw)}; }
    vec3 right() const { return {std::cos(yaw), 0, std::sin(yaw)}; }
    vec3 world(vec3 l) const { return pos + (right() * l.x + vec3(0, l.y, 0) + fwd() * l.z) * scale; }
    vec3 dir(vec3 l) const { return normalize(right() * l.x + vec3(0, l.y, 0) + fwd() * l.z); }
    bool up() const { return act != Act::Down; }
    bool swinging() const { return act == Act::Windup || act == Act::Strike; }
    vec3 chest() const { return pos + vec3(0, 1.25f * scale, 0); }
    void go(Act a, float s) { act = a; t = 0; len = s; }
    bool bad(int p) const { return lost[p] ? !metal[p] : hp[p] <= 0; }
    float legs() const { int n = bad(LegL) + bad(LegR); return n == 2 ? 0.28f : n ? 0.6f : 1; }
    float arms() const { return bad(ArmR) ? (bad(ArmL) ? 0.35f : 0.6f) : 1; }
    float level() const { float s = 0; for (int i = 0; i < 4; i++) s += skill[i]; return s / 4; }
    bool canBlock() const { return up() && armed && !gun && !npc && guard > 0 && (act == Act::Free || act == Act::Recover) && !(length(vel) > 4.6f); }
};
struct Bolt { vec3 pos, vel; int team = 1, from = 0; float life = 3; vec3 color; };
struct Thrown { int owner = 0; vec3 pos, dir; float t = 0; std::vector<int> hit; bool back = false; };
struct Drone { int id = 0; vec3 pos, vel, home; float hp = 40, fire = 2, phase = 0, charge = 0, flash = 0, fall = 0; bool dead = false; };

struct Event { enum Kind { Swing, Clash, Hit, Sever, Down, Death, Bolt, Deflect, Roll, Jump, Land, Push, Pull, Haste, Heal, Throw, Catch, Break, Lock, LockEnd, DroneDown, Skill, Say, Robbed, Wake } kind; vec3 at, dir; int who; std::string text; };

inline float segments(vec3 a, vec3 b, vec3 c, vec3 d, vec3& mid) { // closest distance between two lines; mid is between them
    vec3 u = b - a, v = d - c, w = a - c; float A = dot(u, u), B = dot(u, v), C = dot(v, v), D = dot(u, w), E = dot(v, w), den = A * C - B * B;
    float s = den > 1e-6f ? saturate((B * E - C * D) / den) : 0, t = C > 1e-6f ? (B * s + E) / C : 0;
    if (t < 0) { t = 0; s = A > 1e-8f ? saturate(-D / A) : 0; } else if (t > 1) { t = 1; s = A > 1e-8f ? saturate((B - D) / A) : 0; }
    vec3 p = a + u * s, q = c + v * t; mid = (p + q) * 0.5f; return length(p - q);
}

class Game {
public:
    std::vector<Fighter> f; std::vector<Bolt> bolts; std::vector<Thrown> thrown; std::vector<Drone> drones; std::vector<Event> events; std::vector<Block> blocks;
    Rng rng{7}; int nextId = 1, me = 0, cats = 120, kills = 0; bool over = false, won = false, holdAll = false; float time = 0, lockMeter = 0, robbedWait = 0; float respawn[8] = {};

    Fighter* find(int id) { for (auto& k : f) if (k.id == id) return &k; return nullptr; }
    Fighter& player() { Fighter* p = find(me); return p ? *p : f[0]; }
    std::vector<Fighter*> squad() { std::vector<Fighter*> v; for (auto& k : f) if (k.team == Squad && !k.dead) v.push_back(&k); return v; }

    void start(uint32_t seed) {
        std::vector<Block> keep = blocks; *this = Game(); blocks = keep; rng = Rng(seed);
        Fighter& p = person(Squad, {2, 0, 14}, 9); p.name = "You"; p.yaw = 0; p.stance = 1; p.skill[Mind] = 15; me = p.id;
        for (int i = 0; i < 3; i++) { float a = 0.6f + float(i) * 2.1f; Fighter& g = person(Townsfolk, {std::sin(a) * 23, 0, -std::cos(a) * 23}, 42); g.name = "Guard"; g.color = {0.2f, 1, 0.45f}; g.armour = {0.45f, 0.36f, 0.24f}; g.grade = 2; }
        const char* jobs[] = {"Healer", "Smith", "Barkeep"}; const vec3 spots[] = {{-10, 0, 2.5f}, {10.5f, 0, 1}, {0.5f, 0, -9.5f}};
        for (int i = 0; i < 3; i++) { Fighter& n = person(Townsfolk, spots[i], 20); n.name = jobs[i]; n.npc = true; n.armed = false; n.armour = i == 0 ? vec3(0.8f, 0.8f, 0.75f) : i == 1 ? vec3(0.35f, 0.2f, 0.12f) : vec3(0.25f, 0.3f, 0.42f); n.yaw = std::atan2(-n.pos.x, n.pos.z - 4); }
        for (size_t i = 1; i < places().size(); i++) fill(int(i));
        pack(2, 8, {45, 0, 40}, false); pack(2, 26, {-60, 0, 10}, true);
    }
    Fighter& person(int team, vec3 at, float level) {
        static const char* names[] = {"Ruka", "Tam", "Oren", "Sable", "Hobb", "Mirel", "Kesh", "Dune", "Pike", "Vara", "Joss", "Ember", "Colt", "Nim", "Rook", "Isla"};
        Fighter k; k.id = nextId++; k.team = team; k.pos = at; k.pos.y = ground(at.x, at.z); k.post = k.goal = k.pos; k.name = names[rng.next() % 16]; k.yaw = rng.range(-PI, PI);
        for (float& s : k.skill) s = std::max(1.f, level * rng.range(0.8f, 1.2f));
        k.strafe = rng.f() < 0.5f ? -1.f : 1.f; k.wait = rng.range(0.4f, 1.6f); k.stance = int(rng.next() % 3);
        static const vec3 colors[] = {{0.15f, 0.5f, 1}, {0.2f, 1, 0.35f}, {1, 0.75f, 0.1f}, {0.65f, 0.25f, 1}, {0.1f, 0.9f, 0.9f}}; if (team == Squad) k.color = colors[squad().size() % 5];
        if (team == Squad && !squad().empty()) k.armour = vec3(rng.range(0.4f, 0.75f), rng.range(0.4f, 0.6f), rng.range(0.35f, 0.55f));
        place(k); k.oldHilt = k.hilt; k.oldTip = k.tip; f.push_back(k); return f.back();
    }
    Fighter& foe(int kind, vec3 at, float level) { // 0 bandit, 1 gunner, 2 Order
        Fighter& k = person(Hostile, at, level);
        if (kind == 0) { k.name = "Dust bandit"; k.color = {1, 0.45f, 0.05f}; k.armour = vec3(0.36f, 0.26f, 0.17f) * rng.range(0.7f, 1.2f); k.cats = int(rng.range(12, 38)); }
        if (kind == 1) { k.name = "Gunner"; k.gun = true; k.color = {1, 0.25f, 0.06f}; k.armour = {0.24f, 0.27f, 0.2f}; k.cats = int(rng.range(22, 50)); k.fire = rng.range(0.5f, 2); }
        if (kind == 2) { k.name = "Order blade"; k.color = {1, 0.06f, 0.04f}; k.armour = {0.12f, 0.10f, 0.11f}; k.cats = int(rng.range(60, 120)); k.grade = 2; }
        return k;
    }
    void fill(int i) {
        const Place& p = places()[size_t(i)]; auto at = [&](float r) { float a = rng.range(0, 2 * PI); return p.at + vec3(std::sin(a) * r, 0, std::cos(a) * r); };
        if (p.kind == Spot::Bandits) for (int n = 0; n < 5; n++) foe(0, at(rng.range(3, 9)), p.level).home = p.kind;
        if (p.kind == Spot::Gunners) { for (int n = 0; n < 3; n++) foe(1, at(rng.range(4, 10)), p.level).home = p.kind; for (int n = 0; n < 2; n++) foe(0, at(5), p.level).home = p.kind; }
        if (p.kind == Spot::Order) { for (int n = 0; n < 3; n++) foe(2, at(rng.range(6, 13)), p.level).home = p.kind; if (!won) { Fighter& c = foe(2, p.at, 52); c.name = "The Red Warden"; c.champion = true; c.scale = 1.2f; c.home = p.kind; c.cats = 600; c.grade = 4; c.stance = 2; } }
        if (p.kind == Spot::Ruins) for (int n = 0; n < 4; n++) { Drone d; d.id = nextId++; d.home = at(rng.range(3, 12)); d.home.y = ground(d.home.x, d.home.z) + 2; d.pos = d.home; d.phase = rng.range(0, 6); drones.push_back(d); }
    }
    void pack(int n, float level, vec3 at, bool order) { for (int i = 0; i < n; i++) { Fighter& k = foe(order ? 2 : i == n - 1 && level > 10 ? 1 : 0, at + vec3(float(i) * 1.6f, 0, 0), level); k.home = Spot::Town; k.goal = at; } }
    void learn(Fighter& k, int s, float amount) {
        float a = k.skill[s]; k.skill[s] = std::min(100.f, a + amount * std::pow(1 - a / 105, 1.4f) * (a < 30 ? 1.1f : 0.75f));
        if (k.team == Squad && int(k.skill[s]) > int(a)) say(Event::Skill, k.chest(), {}, k.id, std::string(skillName(s)) + " " + std::to_string(int(k.skill[s])));
    }
    void say(Event::Kind k, vec3 at, vec3 dir = {}, int who = 0, std::string s = "") { events.push_back({k, at, dir, who, std::move(s)}); }

    void update(float dt, const Controls& player) { events.clear(); left_ += std::min(dt, 0.1f); Controls c = player; while (left_ >= Step) { left_ -= Step; step(c); c.attack = c.thrown = c.jump = c.roll = c.push = c.pull = c.haste = c.heal = false; } }
    void mash() { if (player().act == Act::Lock) lockMeter += 0.085f + player().skill[Strength] * 0.0008f; } // clicking during a blade lock

    // ----- shops
    int healCost(Fighter& k) { float n = 0; for (int i = 0; i < Parts; i++) if (!k.lost[i]) n += (100 - k.hp[i]) * 0.10f; return int(n + (100 - k.blood) * 0.15f); }
    void healAll(Fighter& k) { for (int i = 0; i < Parts; i++) if (!k.lost[i] || k.metal[i]) k.hp[i] = 100; k.blood = 100; k.bleed = 0; }

    Controls think(Fighter& me);

private:
    static constexpr float Step = 1 / 120.f;
    float left_ = 0; vec3 aim_{0, 0, -1};

    static void place(Fighter& k) {
        k.oldHilt = k.hilt; k.oldTip = k.tip; float c = std::cos(k.pose.twist * 0.35f), s = std::sin(k.pose.twist * 0.35f); vec3 h = k.pose.hand;
        h = {h.x * c + h.z * s * 0.5f, h.y, h.z * c - h.x * s * 0.5f}; k.hilt = k.world(h); k.tip = k.hilt + k.dir(k.pose.blade) * (BladeLen * k.scale);
    }
    Fighter* nearestFoe(const Fighter& m, float range) { Fighter* b = nullptr; float bd = range; for (auto& k : f) if (hostile(k.team, m.team) && k.up() && !k.npc) { float d = length(k.pos - m.pos); if (d < bd) bd = d, b = &k; } return b; }
    void walk(Fighter& k, float h) { // over the ground, but not up cliffs or through walls
        vec3 n = k.pos + flat(k.vel) * h; float y0 = ground(k.pos.x, k.pos.z), y1 = ground(n.x, n.z), run = length(flat(n - k.pos));
        if (y1 - std::max(y0, k.pos.y) > run * 1.25f && y1 > k.pos.y + 0.02f) { // too steep: slide along it instead
            float e = 0.4f; vec3 g = normalize(vec3(ground(k.pos.x + e, k.pos.z) - ground(k.pos.x - e, k.pos.z), 0, ground(k.pos.x, k.pos.z + e) - ground(k.pos.x, k.pos.z - e))); vec3 v = flat(k.vel); v -= g * std::max(0.f, dot(v, g)); n = k.pos + v * h; y1 = ground(n.x, n.z);
            if (y1 - k.pos.y > length(v) * h * 1.25f + 0.02f) { n = k.pos; y1 = y0; }
        }
        for (auto& b : blocks) { vec3 d = flat(n - b.at); float l = length(d), r = b.r + 0.3f; if (l < r && k.pos.y < b.at.y + b.h) n += (l > 1e-3f ? d / l : vec3(1, 0, 0)) * (r - l); }
        y1 = ground(n.x, n.z); k.pos.x = n.x; k.pos.z = n.z;
        if (k.air) { k.vel.y -= 15 * h; k.pos.y += k.vel.y * h; k.airTime += h; if (k.pos.y <= y1) { k.pos.y = y1; k.air = false; if (k.vel.y < -5) say(Event::Land, k.pos, {}, k.id); k.vel.y = 0; } }
        else if (k.pos.y - y1 > 0.5f) { k.air = true; k.airTime = 0; k.flip = 0; } else { k.pos.y = y1; k.vel.y = 0; }
    }
    void act(Fighter& k, const Controls& c, float h);
    void begin(Fighter& k, int m) {
        const Stance& s = stance(k.stance); k.move = m % 5; k.combo = k.move == 0 ? 1 : k.move == 1 ? 2 : 0; k.queued = false; k.attackId++; k.guard = std::max(5.f, k.guard - 3 * s.guard); k.rest = 0.3f;
        float quick = s.speed * (0.85f + k.skill[Attack] * 0.004f) * (k.haste > 0 ? 1.5f : 1) * (k.arms() < 1 ? 0.8f : 1); k.go(Act::Windup, (k.team == Hostile ? 0.27f : 0.15f) / quick);
    }
    void hurt(Fighter& k, float dmg, vec3 dir, vec3 at, Fighter* by, bool blade);
    void down(Fighter& k, vec3 dir);
    void swords(); void flying(float h); void lockEnd(Fighter& a, Fighter& b, bool aWins); void powers(Fighter& k, const Controls& c, float h);
    bool tryBlock(Fighter& b, Fighter& a) {
        if (!b.canBlock() || dot(b.fwd(), normalize(flat(a.pos - b.pos))) < 0.1f) return false;
        float p = 0.60f + (b.skill[Defence] - a.skill[Attack]) * 0.011f - (a.stance == 2 ? 0.10f : 0) + (b.guard > 60 ? 0.08f : 0) + (b.id == me ? 0.06f : 0) - (length(b.vel) > 3 ? 0.12f : 0);
        return rng.f() < clamp(p, 0.08f, 0.95f);
    }
    void step(const Controls& c);
};
} // namespace wastes
#include "wastes_rules.h"
