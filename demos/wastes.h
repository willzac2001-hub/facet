// Dust and Blades - the rules: people, swords, powers, wounds, skills, squads and the desert they live in.
// No drawing here, so it also runs without a window (that is how it is tested and balanced).
#pragma once
#include "vecmath.h"
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace wastes {
using namespace facet;

inline float wrapAngle(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
inline float ease(float t) { t = saturate(t); return t * t * (3 - 2 * t); }
inline vec3 flat(vec3 v) { return {v.x, 0, v.z}; }

} // namespace wastes
#include "wastes_world.h"
#include "wastes_paths.h"
namespace wastes {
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
enum Skill { Attack, Defence, Strength, Toughness, Athletics, Mind, Labour, Stealth, Skills };
inline const char* partName(int i) { static const char* n[] = {"Head", "Chest", "Stomach", "Left arm", "Right arm", "Left leg", "Right leg"}; return n[i]; }
inline const char* skillName(int i) { static const char* n[] = {"Attack", "Defence", "Strength", "Toughness", "Athletics", "Mind", "Labour", "Stealth"}; return n[i]; }
inline std::string does(const std::string& who, const char* they, const char* you) { return who + " " + (who == "You" ? you : they); }
inline const char* gradeName(int g) { static const char* n[] = {"Scrap", "Worn", "Standard", "Fine", "Master", "Legendary"}; return n[std::min(g, 5)]; }

inline const char* suitName(int g) { static const char* n[] = {"Rags", "Leather", "Plate", "Order plate", "Warlord plate"}; return n[std::min(g, 4)]; }

struct Race { const char *name, *what; float learn[8], hurt, speed, hunger, blood, size; }; // learn: Attack Defence Strength Toughness Athletics Mind Labour Stealth
inline const Race& race(int i) { static const Race r[] = {
    {"Drifter", "Ordinary people. They learn everything a little faster", {1.1f, 1.1f, 1.1f, 1.1f, 1.1f, 1.1f, 1.1f, 1.1f}, 1, 1, 1, 1, 1},
    {"Stoneborn", "Horned and huge. Tough and strong, slow, always hungry", {1.1f, 0.9f, 1.4f, 1.4f, 0.75f, 0.8f, 1.1f, 0.6f}, 0.82f, 0.94f, 1.35f, 0.8f, 1.09f},
    {"Reedfolk", "Tall insects. Quick, quiet and hard-working, but fragile", {0.9f, 1, 0.8f, 0.8f, 1.35f, 1.1f, 1.35f, 1.45f}, 1.18f, 1.10f, 0.6f, 1, 1.05f},
    {"Tin", "Old machines that woke up. They never eat or bleed, and only smiths can mend them", {1, 1.15f, 1.2f, 0.9f, 0.8f, 1.2f, 1, 0.8f}, 0.88f, 0.97f, 0, 0, 1.02f}}; return r[i & 3]; }
struct Start { const char *name, *what; };
inline const Start& start(int i) { static const Start s[] = {{"Nobody", "A scrap sword, 120 cats, and a town that doesn't know you"}, {"Trader", "500 cats, a loaded pack bull, and no idea how to fight"}, {"Old soldier", "Good armour, real skill, a metal arm, and the Red Order wants you dead"}, {"Settlers", "Four of you at Broken Wells with stone, iron and food. Build something"}, {"Runaway", "You wake up in a slaver's cage with nothing"}, {"Left for dead", "Bleeding in the Ash Fields with one leg. Good luck"}}; return s[i]; }
constexpr int Starts = 6;

// ===== trade, work and building ==============================================
enum Good { Water, Cloth, Spice, Parts_, Food, Iron, Stone, Goods };
inline const char* goodName(int i) { static const char* n[] = {"Water", "Cloth", "Spice", "Machine parts", "Food", "Iron", "Stone"}; return n[i]; }
enum Build { House, Well, Yard, Turret, Workshop, Farm, Store, Wall, Gate, Shop, Builds };
struct Plan { const char *name, *what; float r; int stone, iron, parts; float hp, time; };
inline const Plan& plan(int i) { static const Plan p[] = {{"House", "Heals people near it. Room for 4 more in your squad", 3.4f, 12, 3, 0, 260, 26}, {"Well", "Gives water, more if someone works it", 1.7f, 10, 0, 0, 200, 16}, {"Training yard", "People who work here learn to fight", 2.8f, 4, 4, 0, 140, 14}, {"Turret", "Shoots at raiders", 0.9f, 6, 6, 2, 200, 18}, {"Workshop", "A worker turns 2 iron into machine parts. Smiths charge less", 2.3f, 10, 6, 0, 200, 22}, {"Farm", "A worker grows food", 3.2f, 6, 0, 0, 90, 14}, {"Storehouse", "Room for 60 more goods", 2.2f, 10, 2, 0, 220, 18}, {"Wall", "Keeps raiders out until they break it", 2.1f, 3, 0, 0, 240, 7}, {"Gate", "Your people walk through, raiders can't", 2.75f, 4, 4, 0, 260, 10}, {"Shop", "A worker sells your goods to passing travellers", 1.6f, 8, 4, 0, 160, 16}}; return p[i]; }
inline std::string costText(int i) { const Plan& p = plan(i); std::string s; auto add = [&](int n, const char* w) { if (n) s += (s.empty() ? "" : ", ") + std::to_string(n) + " " + w; }; add(p.stone, "stone"); add(p.iron, "iron"); add(p.parts, "parts"); return s; }
struct Site { int id = 0, kind = 0; vec3 at; float yaw = 0, done = 0, hp = 60, work = 0; }; // something you built, or are building
struct Node { vec3 at; int good; }; // a rock worth mining
struct Weapon { const char* name; float len, speed, damage, guard; };
inline const Weapon& weapon(int i) { static const Weapon w[] = {{"Sabre", 1, 1, 1, 1}, {"Cleaver", 1.18f, 0.80f, 1.38f, 1.5f}, {"Short blade", 0.74f, 1.27f, 0.80f, 0.75f}, {"Glaive", 1.45f, 0.86f, 0.95f, 1.1f}}; return w[i % 4]; }
inline std::string lower(std::string s) { for (char& c : s) c = char(tolower(c)); return s; }
enum Prey { Bandit, Gunner, OrderBlade, Hound, Machine, Slaver, Preys };
struct Job { int prey = 0, need = 0, have = 0, pay = 0; bool taken = false; };
inline const char* preyName(int i) { static const char* n[] = {"dust bandits", "gunners", "Order blades", "dust hounds", "old machines", "slavers"}; return n[i]; }
struct Boss { const char* name; Spot at; const char* hint; };
inline const Boss& boss(int i) { static const Boss b[] = {{"The Red Warden", Spot::Order, "waits in the Red Order Keep"}, {"Grinder", Spot::Bandits, "comes to the Bandit Camp once you have cleared it"}, {"Long Eye", Spot::Gunners, "comes to the Gun Post once you have cleared it"}, {"Old Mother", Spot::Nest, "comes to the Hound Nest once you have cleared it"}}; return b[i]; }
enum class Order { Follow, Go, Sweep, Attack, Hold, Work }; // what you told somebody to do

struct Controls { vec3 move; float face = 0; bool turn = false, attack = false, thrown = false, jump = false, jumpHeld = false, roll = false, push = false, pull = false, haste = false, bolt = false, heal = false, aid = false, work = false, sneak = false; int swing = -1; vec3 aim{0, 0, -1}; };
enum class Act { Free, Windup, Strike, Recover, Recoil, Stagger, Roll, Lock, Down };
enum Team { Squad, Hostile, Townsfolk };
inline bool hostile(int a, int b) { return (a == Hostile) != (b == Hostile); }

struct Fighter {
    int id = 0, team = 0; std::string name; Spot home = Spot::Town;
    vec3 pos, vel; float yaw = 0, scale = 1; bool air = false; float airTime = 0, flip = 0, haste = 0;
    float hp[Parts], blood = 100, bleed = 0; bool lost[Parts] = {}, metal[Parts] = {}; float skill[Skills] = {10, 10, 10, 10, 10, 10, 5, 5};
    float guard = 100, mind = 100, rest = 0; int stance = 1, grade = 0, cats = 0;
    bool gun = false, npc = false, dead = false, armed = true, looted = false, champion = false, beast = false, raider = false;
    int suit = 0, boss = -1, helm = 0, coat = 1, hiltKind = 0; Order order = Order::Follow; int target = 0, job = 0;
    int race = 0; float wide = 1, tick = 0; vec3 skin{0.55f, 0.36f, 0.25f}; bool hunter = false, siege = false; int caravanTurn = 0;
    int side = 0, weapon = 0, route = 0, carrying = 0; bool bull = false, caged = false, carried = false, sneak = false; float fed = 100, toil = 0, working = 0; /* side: 0 reavers, 1 the Order, 2 animals, 3 slavers */ std::vector<vec3> path; vec3 pathTo; float repath = 0;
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
    void middle(vec3& lo, vec3& hi) const { if (beast) { lo = pos + vec3(0, 0.55f * scale, 0) - fwd() * (0.5f * scale); hi = pos + vec3(0, 0.65f * scale, 0) + fwd() * (0.6f * scale); } else { lo = pos + vec3(0, 0.2f, 0); hi = pos + vec3(0, 1.72f * scale, 0); } } // the line that swords try to hit
    void go(Act a, float s) { act = a; t = 0; len = s; }
    bool bad(int p) const { return lost[p] ? !metal[p] : hp[p] <= 0; }
    float legs() const { int n = bad(LegL) + bad(LegR); return n == 2 ? 0.28f : n ? 0.6f : 1; }
    float arms() const { return bad(ArmR) ? (bad(ArmL) ? 0.35f : 0.6f) : 1; }
    float level() const { float s = 0; for (int i = 0; i < 4; i++) s += skill[i]; return s / 4; }
    bool canBlock() const { return up() && !carrying && !caged && armed && !gun && !npc && !beast && guard > 0 && (act == Act::Free || act == Act::Recover) && !(length(vel) > 4.6f); }
};
struct Bolt { vec3 pos, vel; int team = 1, from = 0; float life = 3; vec3 color; };
struct Thrown { int owner = 0; vec3 pos, dir; float t = 0; std::vector<int> hit; bool back = false; };
struct Drone { int id = 0; vec3 pos, vel, home; float hp = 40, fire = 2, phase = 0, charge = 0, flash = 0, fall = 0; bool dead = false; };

struct Event { enum Kind { Swing, Clash, Hit, Sever, Down, Death, Bolt, Deflect, Roll, Jump, Land, Push, Pull, Haste, Heal, Throw, Catch, Break, Lock, LockEnd, DroneDown, Skill, Say, Robbed, Wake, Growl, Raid, Dawn, JobDone, Broken, Built, Demand, Captured, Storm } kind; vec3 at, dir; int who; std::string text; };

inline float segments(vec3 a, vec3 b, vec3 c, vec3 d, vec3& mid) { // closest distance between two lines; mid is between them
    vec3 u = b - a, v = d - c, w = a - c; float A = dot(u, u), B = dot(u, v), C = dot(v, v), D = dot(u, w), E = dot(v, w), den = A * C - B * B;
    float s = den > 1e-6f ? saturate((B * E - C * D) / den) : 0, t = C > 1e-6f ? (B * s + E) / C : 0;
    if (t < 0) { t = 0; s = A > 1e-8f ? saturate(-D / A) : 0; } else if (t > 1) { t = 1; s = A > 1e-8f ? saturate((B - D) / A) : 0; }
    vec3 p = a + u * s, q = c + v * t; mid = (p + q) * 0.5f; return length(p - q);
}

inline const std::vector<Node>& nodes();
inline vec3 cageAt(int i);
class Game {
public:
    std::vector<Fighter> f; std::vector<Bolt> bolts; std::vector<Thrown> thrown; std::vector<Drone> drones; std::vector<Event> events; std::vector<Block> blocks;
    Rng rng{7}; int nextId = 1, me = 0, cats = 120, kills = 0, won = 0; bool over = false, command = false; float time = 0, lockMeter = 0, robbedWait = 0; float respawn[MaxPlaces] = {}; int cleared[MaxPlaces] = {}; Nearby grid;
    // ----- the wider world: who likes you, who owns what, and what everything is worth
    float rep[4] = {-10, -20, 0, -10}, stock[Towns][Goods] = {}, seen[Towns][Goods] = {}; int seenDay[Towns] = {}, owner[MaxPlaces] = {}, owes[Towns] = {}; std::vector<std::string> news; struct Parcel { int good, n, day; }; std::vector<Parcel> parcels; bool forSale[Goods] = {true, true, true, true, false, false, false}; int takings = 0; // rep: Reavers, the Order, townspeople, slavers
    int siegeTown = -1, siegeSide = 0; float siegeLeft = 0, fallen = 0; std::vector<uint8_t> explored = std::vector<uint8_t>(64 * 64, 0); float lookWait = 0; uint32_t steps = 0;
    struct Cargo { int good = 0, n = 0; }; std::map<int, Cargo> cargo; // what each caravan carries, by its trader
    float hour = 7, harsh = 1; int day = 1, goods[Goods] = {}; float raidIn = 900, raidLeft = 0, demandLeft = 0, truce[2] = {}, storm = 0, stormIn = 400, stormLeft = 0, fullSay = 0, hungrySay = 0; int demand = 0, demandBy = 0, changed = 0, wrecked = 0; bool hungry = true; std::vector<Site> sites; size_t fixed = 0; std::vector<Job> jobs; // the world outside the fight
    Paths paths; int pathBudget = 0;

    bool night() const { return hour < 5.7f || hour > 20.3f; }
    bool allWon() const { return (won & 15) == 15; }
    int most() const { return 12 + 4 * std::min(count(House), 4); } // how many you can lead
    int room() { int n = 60 * count(Store); for (auto& k : f) if (k.team == Squad && !k.dead) n += k.bull ? 40 : 15; return n; }
    int count(int kind) const; Site* site(int id); Site* nearSite(vec3 p); void rebuild(); bool canPlace(int kind, vec3 at, float yaw, std::string& why); int place(int kind, vec3 at, float yaw);
    bool workAt(const Fighter& k, vec3& at, float& reach); void toil(Fighter& k, float h); void release(Fighter& t); Fighter* unaware(Fighter& k); bool takedown(Fighter& k); void lift(Fighter& k, Fighter& e); void drop(Fighter& k); void capture(); void caravan(); void loadUp(int trader, int from, int to); void travelTo(vec3 at); void feed(Fighter& k); void answer(bool pay); bool sees(const Fighter& m, const Fighter& k, float range) const;
    int load() const { int n = 0; for (int g : goods) n += g; return n; }
    float target(int t, int g) const { static const float n[Towns][Goods] = {{60, 14, 8, 26, 30, 16, 40}, {14, 40, 26, 10, 18, 26, 26}, {16, 18, 44, 14, 14, 12, 50}, {46, 22, 8, 10, 60, 10, 14}}; return n[t][g]; }
    static float worth(int g) { static const float b[] = {11, 24, 50, 34, 12, 17, 7}; return b[g]; }
    // Supply and demand. Each town makes some things and needs others; its price depends on what is on the shelf right now.
    int price(int t, int g) const { static const float need[Goods] = {30, 24, 20, 18, 30, 18, 34}; float p = worth(g) * std::pow(need[g] / std::max(stock[t][g], 1.5f), 0.62f); return std::max(1, int(p * (1 - clamp(rep[2], -60, 80) / 450) + 0.5f)); }
    int sellPrice(int t, int g) const { return std::max(1, int(float(price(t, g)) * (0.86f + clamp(rep[2], -60, 80) / 900))); }
    int buy(int t, int g, int n) { int got = 0; for (; n > 0; n--) { int c = price(t, g); if (cats < c || load() >= room() || stock[t][g] < 1) break; cats -= c; goods[g]++; stock[t][g]--; got++; } look(t); return got; }
    int sell(int t, int g, int n) { int got = 0; for (; n > 0 && goods[g] > 0; n--) { int c = sellPrice(t, g); cats += c; got += c; goods[g]--; stock[t][g]++; } if (got) rep[2] = std::min(100.f, rep[2] + float(got) * 0.004f); look(t); return got; }
    void look(int t) { for (int g = 0; g < Goods; g++) seen[t][g] = float(sellPrice(t, g)); seenDay[t] = day; } // you only know the prices you have seen
    void market() { for (int t = 0; t < Towns; t++) for (int g = 0; g < Goods; g++) { float n = target(t, g); stock[t][g] = std::max(0.f, stock[t][g] + (n - stock[t][g]) * 0.22f + n * rng.range(-0.12f, 0.12f)); } }
    bool peace(int side) const { return side != 2 && side >= 0 && ((side < 2 && truce[side] > 0) || rep[side] >= 35); }
    void like(int side, float n) { rep[side] = clamp(rep[side] + n, -100, 100); }
    void tellNews(const std::string& s) { news.insert(news.begin(), "Day " + std::to_string(day) + ": " + s); if (news.size() > 40) news.pop_back(); }
    void world_day(); void townFalls(); void townFreed(int t); void openTown(int t); void siegeOn(int t, int side); void begin(int start); void outpost(int i); vec3 anySquad() { vec3 p = player().pos; auto q = squad(); if (!q.empty()) p = q[rng.next() % q.size()]->pos; return p; }
    void newJobs() { jobs.erase(std::remove_if(jobs.begin(), jobs.end(), [](auto& j) { return !j.taken; }), jobs.end()); static const int pay[] = {14, 24, 48, 13, 22, 30}; for (int i = 0; i < 4; i++) { Job j; j.prey = int(rng.next() % (day < 3 ? 2 : Preys)); if (i == 0) j.prey = Bandit; if (i == 1) j.prey = Hound; j.need = 3 + int(rng.next() % 5); j.pay = j.need * int(float(pay[j.prey]) * rng.range(0.85f, 1.25f)); jobs.push_back(j); } }
    void credit(int prey) { for (auto& j : jobs) if (j.taken && j.prey == prey && j.have < j.need && ++j.have == j.need) say(Event::JobDone, player().pos, {}, 0, "Bounty done. Any sheriff will pay you"); }
    void newDay() {
        day++; market(); newJobs(); f.erase(std::remove_if(f.begin(), f.end(), [](auto& k) { return k.team == Townsfolk && (k.dead || (k.route && !k.up())); }), f.end());
        for (int t = 0; t < Towns; t++) { if (owner[townPlace(t)]) continue; vec3 at = townAt(t); int n = 0; for (auto& k : f) n += k.team == Townsfolk && k.name == "Guard" && length(flat(k.post - at)) < 40; for (; n < 3; n++) guard(t, n); } int any = 0; for (auto& k : f) any += k.route && k.name == "Nomad trader"; for (; any < 3; any++) caravan(); world_day();
        say(Event::Dawn, player().pos, {}, 0, "Day " + std::to_string(day));
    }
    void guard(int t, int i) { const Place& p = places()[size_t(townPlace(t))]; float a = (t ? 0.4f : 0.6f) + float(i) * 2.1f, d = t ? 22.f : 23.f; Fighter& g = person(Townsfolk, p.at + vec3(std::sin(a) * d, 0, -std::cos(a) * d), t ? 46 : 42); g.name = "Guard"; g.color = {0.2f, 1, 0.45f}; static const vec3 coat[] = {{0.45f, 0.36f, 0.24f}, {0.3f, 0.38f, 0.42f}, {0.72f, 0.70f, 0.66f}, {0.22f, 0.34f, 0.18f}}; g.armour = coat[t]; g.grade = 2; if (t) g.suit = 2, g.helm = 3; }
    void pass(float hours) { // time goes by while people rest near the leader
        float to = hour + hours; while (to >= 24) { to -= 24; hour = 0; newDay(); } hour = to; vec3 at = player().pos; for (auto& k : f) if (k.team == Squad && !k.dead && length(k.pos - at) < 45) { for (int i = 0; i < Parts; i++) if (!k.lost[i] || k.metal[i]) k.hp[i] = std::min(100.f, std::max(k.hp[i], 5.f) + hours * 9); k.blood = std::min(100.f, k.blood + hours * 9); k.bleed = 0; k.guard = k.mind = 100; if (!k.up()) { k.go(Act::Recover, 0.5f); k.fall = 0; k.downFor = 0; } } if (hungry) for (auto& k : f) if (k.team == Squad && !k.dead) { k.fed = std::max(5.f, k.fed - hours * 2.7f * race(k.race).hunger); feed(k); } for (auto& s : sites) if (s.kind == Well && s.done >= 1) goods[Water] += std::max(0, std::min(int(hours * 0.67f), room() - load())); truce[0] = std::max(0.f, truce[0] - hours); truce[1] = std::max(0.f, truce[1] - hours); raidIn = std::max(raidIn - hours * 60, 20.f); }
    void travel(vec3 to) { vec3 at = player().pos; int n = 0; for (auto& k : f) if (k.team == Squad && !k.dead && length(k.pos - at) < 45) { float a = float(n) * 2.4f, r = 0.8f * std::sqrt(float(n)); n++; k.pos = to + vec3(std::sin(a) * r, 0, std::cos(a) * r); k.pos.y = ground(k.pos.x, k.pos.z); k.vel = {}; k.post = k.pos; k.path.clear(); k.order = Order::Follow; place(k); place(k); } }
    void tell(Fighter& k, Order o, vec3 to = {}, int target = 0) { k.order = o; k.target = target; k.post = o == Order::Hold ? k.pos : to; k.path.clear(); k.repath = 0; k.pathTo = {1e6f, 0, 0}; }
    void tellWork(Fighter& k, int job, int target) { tell(k, Order::Work, k.pos, target); k.job = job; k.toil = 0; }
    bool near(const Fighter& k) { return k.team == Squad && !k.dead && k.id != me && k.order != Order::Work && length(k.pos - player().pos) < 45; }
    bool ordered() { for (auto& k : f) if (near(k) && k.order != Order::Follow) return true; return false; }

    Fighter* find(int id) { for (auto& k : f) if (k.id == id) return &k; return nullptr; }
    Fighter& player() { Fighter* p = find(me); return p ? *p : f[0]; }
    std::vector<Fighter*> squad() { std::vector<Fighter*> v; for (auto& k : f) if (k.team == Squad && !k.dead) v.push_back(&k); return v; }

    void start(uint32_t seed) {
        std::vector<Block> keep = blocks; size_t n0 = fixed; bool eat = hungry; int was = changed; *this = Game(); blocks = keep; fixed = n0; hungry = eat; changed = was + 1; blocks.resize(std::min(blocks.size(), fixed)); goods[Food] = 5; for (int t = 0; t < Towns; t++) for (int g = 0; g < Goods; g++) stock[t][g] = target(t, g); paths.block(blocks); grid.build(blocks); rng = Rng(seed);
        Fighter& p = person(Squad, {2, 0, 14}, 9); p.name = "You"; p.yaw = 0; p.stance = 1; p.skill[Mind] = 15; me = p.id;
        for (int t = 0; t < Towns; t++) openTown(t);
        for (size_t i = 1; i < places().size(); i++) fill(int(i));
        newJobs(); for (int i = 0; i < 3; i++) caravan(); market(); look(0); hounds(3, 9, {30, 0, -78}); pack(2, 8, {45, 0, 40}, false); pack(2, 26, {-60, 0, 10}, true);
    }
    Fighter& person(int team, vec3 at, float level) {
        static const char* names[] = {"Ruka", "Tam", "Oren", "Sable", "Hobb", "Mirel", "Kesh", "Dune", "Pike", "Vara", "Joss", "Ember", "Colt", "Nim", "Rook", "Isla"};
        Fighter k; k.id = nextId++; k.team = team; k.pos = at; k.pos.y = ground(at.x, at.z); k.post = k.goal = k.pos; k.name = names[rng.next() % 16]; if (float q = rng.f(); q > 0.6f) k.race = q > 0.92f ? 3 : q > 0.76f ? 2 : 1; k.scale = race(k.race).size * rng.range(0.96f, 1.04f); k.wide = (k.race == 1 ? 1.16f : k.race == 2 ? 0.86f : 1.f) * rng.range(0.94f, 1.06f); static const vec3 skins[4][3] = {{{0.55f, 0.36f, 0.25f}, {0.30f, 0.17f, 0.10f}, {0.72f, 0.52f, 0.40f}}, {{0.42f, 0.40f, 0.38f}, {0.52f, 0.36f, 0.28f}, {0.30f, 0.32f, 0.36f}}, {{0.36f, 0.44f, 0.22f}, {0.52f, 0.42f, 0.18f}, {0.22f, 0.36f, 0.36f}}, {{0.55f, 0.56f, 0.60f}, {0.60f, 0.42f, 0.25f}, {0.25f, 0.28f, 0.32f}}}; k.skin = skins[k.race][rng.next() % 3]; k.yaw = rng.range(-PI, PI);
        for (float& s : k.skill) s = std::max(1.f, level * rng.range(0.8f, 1.2f));
        k.strafe = rng.f() < 0.5f ? -1.f : 1.f; k.wait = rng.range(0.4f, 1.6f); k.stance = int(rng.next() % 3); k.skill[Labour] = rng.range(4, 14); k.skill[Stealth] = rng.range(3, 12);
        static const vec3 colors[] = {{0.15f, 0.5f, 1}, {0.2f, 1, 0.35f}, {1, 0.75f, 0.1f}, {0.65f, 0.25f, 1}, {0.1f, 0.9f, 0.9f}}; if (team == Squad) k.color = colors[squad().size() % 5];
        if (team == Squad && !squad().empty()) k.armour = vec3(rng.range(0.4f, 0.75f), rng.range(0.4f, 0.6f), rng.range(0.35f, 0.55f));
        place(k); k.oldHilt = k.hilt; k.oldTip = k.tip; f.push_back(k); return f.back();
    }
    Fighter& foe(int kind, vec3 at, float level) { // 0 bandit, 1 gunner, 2 Order
        Fighter& k = person(Hostile, at, level);
        if (kind == 0) { k.name = "Dust bandit"; k.color = {1, 0.45f, 0.05f}; k.armour = vec3(0.36f, 0.26f, 0.17f) * rng.range(0.7f, 1.2f); k.cats = int(rng.range(12, 38)); k.helm = rng.f() < 0.5f ? 4 : rng.f() < 0.4f ? 1 : 0; k.coat = int(rng.next() % 3); k.suit = level > 16; k.weapon = int(rng.next() % 3); }
        if (kind == 1) { k.name = "Gunner"; k.gun = true; k.color = {1, 0.25f, 0.06f}; k.armour = {0.24f, 0.27f, 0.2f}; k.cats = int(rng.range(22, 50)); k.fire = rng.range(0.5f, 2); k.helm = rng.f() < 0.6f ? 1 : 3; k.suit = level > 14; }
        if (kind == 2) { k.name = "Order blade"; k.race = 0; k.wide = 1; k.scale = 1; k.color = {1, 0.06f, 0.04f}; k.armour = {0.12f, 0.10f, 0.11f}; k.cats = int(rng.range(60, 120)); k.grade = 2; k.suit = 2; k.helm = 3; k.coat = 2; k.side = 1; k.weapon = rng.f() < 0.4f ? 3 : 0; }
        if (kind == 3) { k.name = "Slaver"; k.color = {1, 0.15f, 0.55f}; k.armour = {0.42f, 0.33f, 0.14f}; k.cats = int(rng.range(25, 60)); k.side = 3; k.helm = rng.f() < 0.5f ? 3 : 4; k.suit = 1; k.weapon = rng.f() < 0.5f; }
        return k;
    }
    Fighter& beast(vec3 at, float level) { Fighter& k = person(Hostile, at, level); k.name = "Dust hound"; k.beast = true; k.race = 0; k.side = 2; k.stance = 0; k.color = {1, 0.75f, 0.2f}; k.armour = vec3(0.42f, 0.27f, 0.16f) * rng.range(0.7f, 1.15f); k.cats = int(rng.range(6, 18)); k.scale = rng.range(0.9f, 1.12f); place(k); place(k); return k; }
    void hounds(int n, float level, vec3 at) { for (int i = 0; i < n; i++) { Fighter& k = beast(at + vec3(float(i) * 1.7f, 0, float(i % 2) * 1.5f), level); k.home = Spot::Town; k.goal = at; } }
    void fill(int i) {
        const Place& p = places()[size_t(i)]; auto at = [&](float r) { float a = rng.range(0, 2 * PI); return p.at + vec3(std::sin(a) * r, 0, std::cos(a) * r); };
        auto chief = [&](int b, Fighter& c, float scale, int cats_) { c.name = boss(b).name; c.boss = b; c.champion = true; c.scale = scale; c.home = p.kind; c.cats = cats_; c.suit = 3; };
        bool again = cleared[i] > 0; if (p.kind == Spot::Bandits) { for (int n = 0; n < 5; n++) foe(0, at(rng.range(3, 9)), p.level + 3 * float(std::min(cleared[i], 5))).home = p.kind; if (again && !(won & 2)) { Fighter& c = foe(0, p.at + vec3(1.5f, 0, 1.5f), 27); chief(1, c, 1.28f, 260); c.weapon = 1; c.stance = 2; c.grade = 2; c.helm = 2; c.color = {1, 0.3f, 0.02f}; } }
        if (owner[i] == 1) { outpost(i); return; }
        if (p.kind == Spot::Cinder) for (int n = 0; n < 7; n++) foe(2, at(rng.range(5, 14)), p.level * (n ? 0.85f : 1.1f)).home = p.kind;
        if (p.kind == Spot::Gallows) for (int n = 0; n < 8; n++) foe(n % 3 == 2, at(rng.range(4, 12)), p.level).home = p.kind;
        if (p.kind == Spot::Thorn) for (int n = 0; n < 7; n++) { Fighter& k = beast(at(rng.range(3, 11)), p.level); k.home = p.kind; k.scale *= n ? 1.15f : 1.6f; }
        if (p.kind == Spot::Pens) { for (int n = 0; n < 5; n++) foe(3, at(rng.range(3, 11)), p.level).home = p.kind; bool ours = false; for (auto& k : f) ours |= k.caged && k.team == Squad; if (!ours) { f.erase(std::remove_if(f.begin(), f.end(), [](auto& k) { return k.caged; }), f.end()); for (int n = 0; n < 3; n++) { Fighter& k = person(Townsfolk, cageAt(n * 2), rng.range(6, 24)); k.home = Spot::Pens; k.caged = true; k.armour = {0.5f, 0.42f, 0.32f}; k.coat = 0; k.helm = 4; k.color = vec3(rng.f(), rng.f(), rng.f()) * 0.6f + vec3(0.25f); } } }
        if (p.kind == Spot::Nest) { for (int n = 0; n < 6; n++) beast(at(rng.range(3, 10)), p.level).home = p.kind; if (again && !(won & 8)) { Fighter& c = beast(p.at, 38); chief(3, c, 2.1f, 340); c.armour = {0.5f, 0.45f, 0.42f}; } }
        if (p.kind == Spot::Gunners) { for (int n = 0; n < 3; n++) foe(1, at(rng.range(4, 10)), p.level).home = p.kind; for (int n = 0; n < 2; n++) foe(0, at(5), p.level).home = p.kind; if (again && !(won & 4)) { Fighter& c = foe(1, p.at + vec3(2, 0, 3), 40); chief(2, c, 1.12f, 380); c.helm = 1; c.coat = 2; c.color = {0.9f, 0.2f, 1}; } }
        if (p.kind == Spot::Order) { for (int n = 0; n < 3; n++) foe(2, at(rng.range(6, 13)), p.level).home = p.kind; if (!(won & 1)) { Fighter& c = foe(2, p.at, 52); chief(0, c, 1.2f, 600); c.weapon = 3; c.grade = 4; c.stance = 2; c.helm = 2; c.coat = 3; c.hiltKind = 2; } }
        if (p.kind == Spot::Ruins || p.kind == Spot::Spire) for (int n = 0; n < (p.kind == Spot::Spire ? 9 : 4); n++) { Drone d; d.id = nextId++; d.home = at(rng.range(3, 12)); d.home.y = ground(d.home.x, d.home.z) + 2; d.pos = d.home; d.phase = rng.range(0, 6); drones.push_back(d); }
    }
    void pack(int n, float level, vec3 at, bool order) { for (int i = 0; i < n; i++) { Fighter& k = foe(order ? 2 : i == n - 1 && level > 10 ? 1 : 0, at + vec3(float(i) * 1.6f, 0, 0), level); k.home = Spot::Town; k.goal = at; } }
    void learn(Fighter& k, int s, float amount) {
        float a = k.skill[s]; k.skill[s] = std::min(100.f, a + amount * race(k.race).learn[s] * std::pow(1 - a / 105, 1.4f) * (a < 30 ? 1.1f : 0.75f));
        if (k.team == Squad && int(k.skill[s]) > int(a)) say(Event::Skill, k.chest(), {}, k.id, std::string(skillName(s)) + " " + std::to_string(int(k.skill[s])));
    }
    void say(Event::Kind k, vec3 at, vec3 dir = {}, int who = 0, std::string s = "") { events.push_back({k, at, dir, who, std::move(s)}); }

    void update(float dt, const Controls& player) { events.clear(); left_ += std::min(dt, 0.4f); pathBudget = 2; if (paths.stale(blocks.size())) paths.block(blocks), grid.build(blocks); Controls c = player; while (left_ >= Step) { left_ -= Step; step(c); c.attack = c.thrown = c.jump = c.roll = c.push = c.pull = c.haste = c.heal = false; } }
    void mash() { if (player().act == Act::Lock) lockMeter += 0.085f + player().skill[Strength] * 0.0008f; } // clicking during a blade lock

    // ----- shops
    int healCost(Fighter& k) { float n = 0; for (int i = 0; i < Parts; i++) if (!k.lost[i]) n += (100 - k.hp[i]) * 0.10f; return int(n + (100 - k.blood) * 0.15f); }
    void healAll(Fighter& k) { for (int i = 0; i < Parts; i++) if (!k.lost[i] || k.metal[i]) k.hp[i] = 100; k.blood = 100; k.bleed = 0; }

    Controls think(Fighter& me);

private:
    static constexpr float Step = 1 / 120.f;
    float left_ = 0; vec3 aim_{0, 0, -1};

    static void place(Fighter& k) {
        k.oldHilt = k.hilt; k.oldTip = k.tip; if (k.beast) { float out = k.act == Act::Strike ? 0.35f * std::sin(PI * saturate(k.t / k.len)) : 0; k.hilt = k.world({0, 0.75f, 0.45f + out}); k.tip = k.world({0, 0.7f, 1.05f + out}); return; } // teeth
        float c = std::cos(k.pose.twist * 0.35f), s = std::sin(k.pose.twist * 0.35f); vec3 h = k.pose.hand;
        h = {h.x * c + h.z * s * 0.5f, h.y, h.z * c - h.x * s * 0.5f}; k.hilt = k.world(h); k.tip = k.hilt + k.dir(k.pose.blade) * (BladeLen * weapon(k.weapon).len * k.scale);
    }
    Fighter* nearestFoe(const Fighter& m, float range) { Fighter* b = nullptr; float bd = range; for (auto& k : f) if (hostile(k.team, m.team) && k.up() && sees(m, k, range)) { float d = length(k.pos - m.pos); if (d < bd) bd = d, b = &k; } return b; }
    vec3 steer(Fighter& m, vec3 to) { // the next point to walk towards
        if (length(flat(to - m.pos)) < 4) { m.path.clear(); return to; } while (!m.path.empty() && length(flat(m.path.front() - m.pos)) < 1.1f) m.path.erase(m.path.begin());
        bool same = length(flat(m.pathTo - to)) < 3; if ((!same || m.repath <= 0) && pathBudget > 0) { m.repath = rng.range(1.2f, 2); m.pathTo = to; if (paths.straight(m.pos, to)) m.path.clear(); else { pathBudget--; m.path = paths.find(m.pos, to); if (m.path.size() > 1) m.path.erase(m.path.begin()); m.repath = rng.range(3, 5); } }
        return m.path.empty() ? to : m.path.front();
    }
    void scrap(Drone& d, vec3 dir) { d.dead = true; cats += 25; credit(Machine); say(Event::DroneDown, d.pos, dir, d.id); }
    void world();
    void walk(Fighter& k, float h) { // over the ground, but not up cliffs or through walls
        vec3 n = k.pos + flat(k.vel) * h; float y0 = ground(k.pos.x, k.pos.z), y1 = ground(n.x, n.z), run = length(flat(n - k.pos));
        if (y1 - std::max(y0, k.pos.y) > run * 1.25f && y1 > k.pos.y + 0.02f) { // too steep: slide along it instead
            float e = 0.4f; vec3 g = normalize(vec3(ground(k.pos.x + e, k.pos.z) - ground(k.pos.x - e, k.pos.z), 0, ground(k.pos.x, k.pos.z + e) - ground(k.pos.x, k.pos.z - e))); vec3 v = flat(k.vel); v -= g * std::max(0.f, dot(v, g)); n = k.pos + v * h; y1 = ground(n.x, n.z);
            if (y1 - k.pos.y > length(v) * h * 1.25f + 0.02f) { n = k.pos; y1 = y0; }
        }
        grid.at(blocks, n, [&](const Block& b) { vec3 d = flat(n - b.at); float l = length(d), r = b.r + 0.3f; if (l < r && k.pos.y < b.at.y + b.h && !(b.gate && k.team != Hostile)) n += (l > 1e-3f ? d / l : vec3(1, 0, 0)) * (r - l); });
        y1 = ground(n.x, n.z); k.pos.x = n.x; k.pos.z = n.z;
        if (k.air) { k.vel.y -= 15 * h; k.pos.y += k.vel.y * h; k.airTime += h; if (k.pos.y <= y1) { k.pos.y = y1; k.air = false; if (k.vel.y < -5) say(Event::Land, k.pos, {}, k.id); k.vel.y = 0; } }
        else if (k.pos.y - y1 > 0.5f) { k.air = true; k.airTime = 0; k.flip = 0; } else { k.pos.y = y1; k.vel.y = 0; }
    }
    void act(Fighter& k, const Controls& c, float h);
    void begin(Fighter& k, int m) {
        const Stance& s = stance(k.stance); k.move = m % 5; k.combo = k.move == 0 ? 1 : k.move == 1 ? 2 : 0; k.queued = false; k.attackId++; k.guard = std::max(5.f, k.guard - 3 * s.guard); k.rest = 0.3f;
        float quick = s.speed * weapon(k.weapon).speed * (0.85f + k.skill[Attack] * 0.004f) * (k.haste > 0 ? 1.5f : 1) * (k.arms() < 1 ? 0.8f : 1); k.go(Act::Windup, (k.team == Hostile ? 0.33f : k.id == me && !command ? 0.15f : 0.30f) / quick);
    }
    void hurt(Fighter& k, float dmg, vec3 dir, vec3 at, Fighter* by, bool blade);
    void down(Fighter& k, vec3 dir);
    void swords(); void flying(float h); void lockEnd(Fighter& a, Fighter& b, bool aWins); void powers(Fighter& k, const Controls& c, float h);
    bool tryBlock(Fighter& b, Fighter& a) {
        if (!b.canBlock() || dot(b.fwd(), normalize(flat(a.pos - b.pos))) < 0.1f) return false;
        float p = 0.53f + (b.skill[Defence] - a.skill[Attack]) * 0.011f - (a.stance == 2 ? 0.10f : 0) + (b.guard > 60 ? 0.08f : 0) + (b.id == me && !command ? 0.13f : 0) - (length(b.vel) > 3 ? 0.12f : 0);
        return rng.f() < clamp(p, 0.08f, 0.95f);
    }
    void step(const Controls& c);
};
} // namespace wastes
#include "wastes_life.h"
#include "wastes_rules.h"
