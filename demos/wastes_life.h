// Dust and Blades - staying alive out there: work, building, food, prisoners, tribute, caravans and weather.
#pragma once
namespace wastes {

inline const std::vector<Node>& nodes() { // rocks you can mine, always in the same places
    static const std::vector<Node> v = [] {
        std::vector<Node> n; Rng r(77); auto flatness = [](vec3 p) { float y = ground(p.x, p.z), w = 0; for (int i = 0; i < 8; i++) w = std::max(w, std::fabs(ground(p.x + 2 * std::sin(i * 0.785f), p.z + 2 * std::cos(i * 0.785f)) - y)); return w; };
        auto fits = [&](vec3 p, float gap) { for (auto& s : places()) if (length(p.x - s.at.x, p.z - s.at.z) < s.r + 3) return false; for (auto& q : n) if (length(flat(q.at - p)) < gap) return false; return flatness(p) < 0.7f; };
        vec3 home = places()[7].at; for (int t = 0; t < 400 && n.size() < 3; t++) { float a = r.range(0, 2 * PI), d = r.range(24, 34); vec3 p = home + vec3(std::sin(a) * d, 0, std::cos(a) * d); if (fits(p, 9)) n.push_back({p, n.size() == 1 ? Iron : Stone}); }
        for (int t = 0; t < 3000 && n.size() < 21; t++) { float a = r.range(0, 2 * PI), d = r.range(34, 205); vec3 p(std::sin(a) * d, 0, std::cos(a) * d); if (fits(p, 26)) n.push_back({p, n.size() % 2 ? Iron : Stone}); }
        for (int t = 0; t < 6000 && n.size() < 90; t++) { float a = r.range(0, 2 * PI), d = r.range(200, 830); vec3 p(std::sin(a) * d, 0, std::cos(a) * d); if (fits(p, 48) && in(Greenwood, p.x, p.z) < 0.2f) n.push_back({p, n.size() % 2 ? Iron : Stone}); }
        for (auto& q : n) q.at.y = ground(q.at.x, q.at.z); return n;
    }();
    return v;
}
inline vec3 cageAt(int i) { const Place& p = places()[8]; float a = float(i) * PI / 3 + 0.4f; vec3 q = p.at + vec3(std::sin(a) * 7.5f, 0, std::cos(a) * 7.5f); q.y = ground(q.x, q.z); return q; }

// ===== building ==============================================================
inline Site* Game::site(int id) { for (auto& s : sites) if (s.id == id) return &s; return nullptr; }
inline Site* Game::nearSite(vec3 p) { Site* b = nullptr; float bd = 1e9f; for (auto& s : sites) if (float d = length(flat(s.at - p)) - plan(s.kind).r; d < bd) bd = d, b = &s; return b; }
inline int Game::count(int kind) const { int n = 0; for (auto& s : sites) n += s.kind == kind && s.done >= 1; return n; }
inline void Game::rebuild() { // buildings get in the way of feet, bolts and routes
    blocks.resize(std::min(blocks.size(), fixed)); for (auto& s : sites) {
        const Plan& p = plan(s.kind); vec3 r(std::cos(s.yaw), 0, -std::sin(s.yaw)); auto add = [&](vec3 at, float rad, float h, bool gate = false) { at.y = ground(at.x, at.z); blocks.push_back({at, rad, h, gate}); };
        if (s.kind == Wall) for (int i = 0; i < 5; i++) add(s.at + r * (float(i) * 0.9f - 1.8f), 0.5f, 2.6f); else if (s.kind == Gate) { for (int i : {-1, 1}) add(s.at + r * (2.35f * float(i)), 0.4f, 3); for (int i = -2; i <= 2; i++) add(s.at + r * (0.85f * float(i)), 0.5f, 2.6f, true); }
        else if (s.kind == Farm) continue; else if (s.kind == Yard) { for (int i = 0; i < 4; i++) add(s.at + r * (i % 2 ? 1.5f : -1.5f) + vec3(-r.z, 0, r.x) * (i / 2 ? 1.5f : -1.5f), 0.3f, 1.8f); } else add(s.at, p.r * 0.94f, 3.4f);
    }
    paths.block(blocks); grid.build(blocks); changed++;
}
inline bool Game::canPlace(int kind, vec3 at, float yaw, std::string& why) {
    const Plan& p = plan(kind); if (length(at.x, at.z) > WorldR - 18) { why = "Too close to the edge"; return false; }
    for (auto& s : places()) if (s.kind != Spot::Claim && length(flat(at - s.at)) < s.r + 9) { why = std::string("Too close to ") + s.name; return false; }
    float y = ground(at.x, at.z); for (int i = 0; i < 8; i++) { float a = float(i) * 0.785f; if (std::fabs(ground(at.x + std::sin(a) * p.r, at.z + std::cos(a) * p.r) - y) > 0.35f + p.r * 0.38f) { why = "The ground is too steep"; return false; } }
    bool thin = kind == Wall || kind == Gate; for (auto& s : sites) { bool t = s.kind == Wall || s.kind == Gate; float need = thin && t ? (kind == Gate || s.kind == Gate ? 4.3f : 2.6f) : thin || t ? (thin ? plan(s.kind).r : p.r) + 0.9f : p.r + plan(s.kind).r + 0.8f; if (length(flat(at - s.at)) < need) { why = "Something is already there"; return false; } }
    for (size_t i = 0; i < std::min(fixed, blocks.size()); i++) if (length(flat(at - blocks[i].at)) < blocks[i].r + p.r * (thin ? 0.4f : 0.9f)) { why = "A rock is in the way"; return false; }
    (void)yaw; if (goods[Stone] < p.stone || goods[Iron] < p.iron || goods[Parts_] < p.parts) { why = "You need " + costText(kind); return false; } return true;
}
inline int Game::place(int kind, vec3 at, float yaw) { std::string w; if (!canPlace(kind, at, yaw, w)) return 0; const Plan& p = plan(kind); goods[Stone] -= p.stone; goods[Iron] -= p.iron; goods[Parts_] -= p.parts; at.y = ground(at.x, at.z); Site s; s.id = nextId++; s.kind = kind; s.at = at; s.yaw = yaw; if (sites.empty()) raidIn = 600; sites.push_back(s); rebuild(); return s.id; }

// ===== work ==================================================================
inline bool Game::workAt(const Fighter& k, vec3& at, float& reach) {
    if (k.job == 0) { if (k.target < 0 || k.target >= int(nodes().size())) return false; at = nodes()[size_t(k.target)].at; reach = 2.2f; return true; }
    if (k.job == 1) { Site* s = site(k.target); if (!s) return false; bool todo = s->done < 1 || s->hp < plan(s->kind).hp - 0.5f || s->kind == Farm || s->kind == Workshop || s->kind == Yard || s->kind == Well || s->kind == Shop; at = s->at; reach = plan(s->kind).r + (s->kind == Farm || s->kind == Yard ? 0.f : 1.1f); return todo; }
    Fighter* t = find(k.target); if (!t || !t->caged) return false; at = t->pos; reach = 2.0f; return true;
}
inline void Game::toil(Fighter& k, float h) {
    k.working = 0.25f; float rate = (0.55f + k.skill[Labour] / 45) * h * (k.fed <= 0 ? 0.5f : 1) * (0.5f + 0.5f * k.arms()); if (k.job != 2) learn(k, Labour, 0.10f * h);
    auto make = [&](int g, float each) { if (load() >= room()) { if (fullSay <= 0) { fullSay = 150; say(Event::Say, {}, {}, 0, "No room left to store anything. Sell some, or build a storehouse"); } return false; } if ((k.toil += rate) < each) return false; k.toil = 0; goods[g]++; return true; };
    if (k.job == 0) { const Node& n = nodes()[size_t(k.target)]; if (make(n.good, n.good == Iron ? 9.f : 6.f)) learn(k, Strength, 0.08f); return; }
    if (k.job == 2) { Fighter* t = find(k.target); if (!t) return; k.toil += (0.6f + k.skill[Stealth] / 40) * h; learn(k, Stealth, 0.12f * h); if (k.toil > 5) { k.toil = 0; release(*t); } return; }
    Site* s = site(k.target); if (!s) return; const Plan& p = plan(s->kind);
    if (s->done < 1) { s->done = std::min(1.f, s->done + rate / p.time); if (s->done >= 1) { s->hp = p.hp; changed++; say(Event::Built, s->at, {}, s->kind, std::string(p.name) + " finished"); } }
    else if (s->hp < p.hp - 0.5f) s->hp = std::min(p.hp, s->hp + rate * 14);
    else if (s->kind == Farm) make(Food, 7); else if (s->kind == Well) make(Water, 7);
    else if (s->kind == Workshop) { if (goods[Iron] >= 2 && make(Parts_, 16)) goods[Iron] -= 2; }
    else if (s->kind == Shop) { if ((s->work += rate * (1 + clamp(rep[2], 0, 100) / 100)) > 11) { s->work = 0; int b = -1; for (int g = 0; g < Goods; g++) if (forSale[g] && goods[g] > 0 && (b < 0 || worth(g) * float(goods[g]) > worth(b) * float(goods[b]))) b = g; if (b >= 0) { int c = int(worth(b) * rng.range(0.95f, 1.35f)); goods[b]--; cats += c; takings += c; like(2, 0.05f); } } }
    else if (s->kind == Yard) for (int q : {Attack, Defence, Strength}) if (k.skill[q] < 40) learn(k, q, 0.045f * h);
}
inline void Game::release(Fighter& t) { t.caged = false; t.toil = 0; like(3, -3); like(2, 1.5f); if (t.team == Squad) { say(Event::Say, t.pos, {}, 0, does(t.name, "is", "are") + " out of the cage"); return; } if (int(squad().size()) >= most()) { t.team = Townsfolk; t.route = 1; say(Event::Say, t.pos, {}, 0, t.name + " runs for Last Well. You can't lead any more people"); return; } t.team = Squad; t.home = Spot::Town; t.order = Order::Follow; say(Event::Say, t.pos, {}, 0, t.name + " is free, and joins you"); }

// ===== sneaking, carrying ====================================================
inline bool Game::sees(const Fighter& m, const Fighter& k, float range) const {
    if (k.npc || k.caged || k.carried || !k.up()) return false; if (m.team == Hostile && k.team == Squad && peace(m.side)) return false; if (k.team == Hostile && m.team == Squad && peace(k.side)) return false;
    float d = length(k.pos - m.pos); if (d > range) return false; if (m.team != Hostile || m.lastHurt < 4) return true;
    if (!m.beast && night()) range = std::min(range, 13.f); range *= 1 - 0.5f * storm; if (k.sneak) { range *= 0.5f - k.skill[Stealth] * 0.0032f; if (d > 0.1f && dot(m.fwd(), flat(k.pos - m.pos) / d) < 0.1f) range *= 0.09f; } return d < range;
}
inline Fighter* Game::unaware(Fighter& k) { for (auto& e : f) if (e.team == Hostile && e.up() && !e.beast && !e.champion && length(e.pos - k.pos) < 1.9f && e.lastHurt > 4) { vec3 d = normalize(flat(e.pos - k.pos)); if (dot(e.fwd(), d) > 0.2f && !nearestFoe(e, 19)) return &e; } return nullptr; }
inline bool Game::takedown(Fighter& k) { Fighter* e = unaware(k); if (!e) return false; k.go(Act::Recover, 0.5f); if (rng.f() < 0.5f + (k.skill[Stealth] - e->level() * 0.4f) / 80) { e->hp[Head] = std::min(e->hp[Head], 2.f); down(*e, e->fwd()); learn(k, Stealth, 1.4f); say(Event::Say, e->pos, {}, 0, "Out cold. Nobody saw"); return true; } e->lastHurt = 0; learn(k, Stealth, 0.4f); say(Event::Say, e->pos, {}, 0, "They noticed you"); return false; }
inline void Game::lift(Fighter& k, Fighter& e) { if (k.carrying || e.up() || e.carried || k.beast) return; k.carrying = e.id; e.carried = true; }
inline void Game::drop(Fighter& k) { if (Fighter* e = find(k.carrying)) { e->carried = false; e->pos = k.pos + k.fwd() * 0.7f; e->pos.y = ground(e->pos.x, e->pos.z); place(*e); place(*e); } k.carrying = 0; }

// ===== being caught ==========================================================
inline void Game::capture() {
    vec3 at = player().pos; int slot = 0; f.erase(std::remove_if(f.begin(), f.end(), [](auto& k) { return k.team == Townsfolk && k.caged; }), f.end());
    for (auto& k : f) if (k.team == Squad && !k.dead) { k.carrying = 0; k.carried = false; if (slot >= 6 || length(k.pos - at) > 45) continue; k.pos = cageAt(slot++); k.caged = true; k.toil = 0; k.vel = {}; k.bleed = 0; k.blood = std::max(k.blood, 50.f); for (int i = 0; i < Parts; i++) if (!k.lost[i]) k.hp[i] = std::max(k.hp[i], 25.f); k.go(Act::Recover, 0.8f); k.fall = 0.99f; k.downFor = 0; k.order = Order::Follow; place(k); place(k); }
    for (auto& k : f) if (k.team == Hostile && k.home == Spot::Pens && k.up()) { k.lastHurt = 99; k.pos = k.post; place(k); place(k); } hour += 5; if (hour >= 24) { hour -= 24; newDay(); }
    say(Event::Captured, player().pos, {}, 0, "Slavers dragged you to The Pens");
}

// ===== caravans ==============================================================
inline void Game::caravan() { // buys where it is cheap, sells where it is dear, so towns feel it when one never arrives
    int from = int(rng.next() % Towns), to = int(rng.next() % (Towns - 1)); to += to >= from; if (owner[townPlace(from)] || owner[townPlace(to)]) return; const Place& home = places()[size_t(townPlace(from))]; vec3 at = home.at + vec3(3, 0, home.r - 8); auto add = [&](Fighter& k, int i) { k.route = to + 1; k.post = k.goal = k.pos = at + vec3(float(i % 2) * 2.2f, 0, float(i) * 1.8f); k.pos.y = ground(k.pos.x, k.pos.z); place(k); place(k); };
    { Fighter& t = person(Townsfolk, at, 18); t.name = "Nomad trader"; t.helm = 4; t.coat = 3; t.armour = {0.5f, 0.32f, 0.5f}; t.color = {1, 0.75f, 0.2f}; add(t, 0); loadUp(t.id, from, to); } { Fighter& b = beast(at, 24); b.team = Townsfolk; b.name = "Pack bull"; b.bull = true; b.scale = 1.5f; b.armour = {0.5f, 0.4f, 0.3f}; add(b, 1); }
    for (int i = 0; i < 3; i++) { Fighter& g = person(Townsfolk, at, 26); g.name = "Caravan guard"; g.color = {1, 0.75f, 0.2f}; g.armour = {0.45f, 0.35f, 0.22f}; g.helm = 1; g.suit = 1; g.grade = 1; g.weapon = int(rng.next() % 4); add(g, i + 2); }
}
inline void Game::loadUp(int trader, int from, int to) { int best = 0; float gain = -1e9f; for (int g = 0; g < Goods; g++) if (float d = float(price(to, g)) / float(price(from, g)); stock[from][g] > 8 && d > gain) gain = d, best = g; int n = std::min(16, int(stock[from][best] * 0.4f)); stock[from][best] -= float(n); cargo[trader] = {best, n}; }

// ===== time, hunger, raids ===================================================
inline void Game::feed(Fighter& k) { while (k.fed < 45 && goods[Food] > 0) { goods[Food]--; k.fed += 70; } }
inline void Game::world() {
    hour += Step / 60; if (hour >= 24) { hour -= 24; newDay(); } fullSay -= Step; for (float& t : truce) t = std::max(0.f, t - Step / 60);
    if ((stormIn -= Step) <= 0) { bool on = stormLeft <= 0; stormLeft = on ? rng.range(80, 170) : 0; stormIn = on ? stormLeft : rng.range(420, 1000); if (on) say(Event::Storm, {}, {}, 0, "A sandstorm is coming. Nobody sees far in it"); if (!on) stormLeft = 0; } storm += ((stormLeft > 0 ? 1.f : 0.f) - storm) * Step * 0.25f;
    if (hungry) { bool starving = false; for (auto& k : f) if (k.team == Squad && !k.dead) { if (k.race == 3) k.fed = 100; k.fed = std::max(0.f, k.fed - Step * 0.046f * race(k.race).hunger); if (k.fed < 45) feed(k); starving |= k.fed <= 0; } if (starving && (hungrySay -= Step) <= 0) { hungrySay = 90; say(Event::Say, {}, {}, 0, "Your people are starving. Buy or grow food"); } }
    bool gone = false; for (auto& s : sites) {
        if (s.hp <= 0) { gone = true; if (++wrecked >= 4) raidLeft = std::min(raidLeft, 6.f); say(Event::Broken, s.at, {}, s.kind, std::string("Raiders wrecked your ") + lower(plan(s.kind).name)); continue; } if (s.done < 1) continue;
        if (s.kind == House) for (auto& k : f) if (k.team == Squad && !k.dead && k.lastHurt > 8 && length(flat(k.pos - s.at)) < 7.5f) { float v = 1.5f * Step; for (int i = 0; i < Parts; i++) if ((!k.lost[i] || k.metal[i]) && k.race != 3) k.hp[i] = std::min(100.f, k.hp[i] + v); k.blood = std::min(100.f, k.blood + v); k.bleed *= 1 - 0.3f * Step; }
        if (s.kind == Well && (s.work += Step) > 90) { s.work = 0; if (load() < room()) goods[Water]++; }
        if (s.kind == Turret && (s.work -= Step) <= 0) { vec3 at = s.at + vec3(0, 2.6f, 0); Fighter* t = nullptr; float bd = 27; for (auto& k : f) if (k.team == Hostile && k.up() && !peace(k.side)) if (float d = length(k.pos - at); d < bd) bd = d, t = &k; s.work = 0.3f; if (t) { vec3 v = normalize(t->chest() + t->vel * (bd / 26) - at); s.yaw = std::atan2(v.x, v.z); bolts.push_back({at + v * 1.2f, v * 26, Squad, 0, 3, {0.3f, 0.8f, 1}}); say(Event::Bolt, at, v, 0); s.work = rng.range(0.9f, 1.5f); } }
    }
    if (gone) { sites.erase(std::remove_if(sites.begin(), sites.end(), [](auto& s) { return s.hp <= 0; }), sites.end()); rebuild(); }
    if (raidLeft > 0 && (raidLeft -= Step) <= 0) { for (auto& k : f) if (k.raider) k.raider = false, k.think = 0; } int ready = 0; for (auto& s : sites) ready += s.done >= 1 && s.kind != Wall && s.kind != Gate;
    if (demand > 0 && (demandLeft -= Step) <= 0) answer(false);
    if (ready >= 2 && demand == 0 && raidLeft <= 0 && (raidIn -= Step) <= 0) { // someone always wants what you built
        float lv = 0; int c = 0; for (auto& k : f) if (k.team == Squad && !k.dead) lv += k.level(), c++; lv /= float(std::max(c, 1)); demandBy = lv > 24 && rng.f() < 0.5f ? 1 : 0; if (peace(demandBy)) { raidIn = 300; return; }
        demand = int(60 + 22 * float(ready) + lv * 4); demandLeft = 75; say(Event::Demand, sites[0].at, {}, demandBy, "");
    }
}
inline void Game::answer(bool pay) { // tribute buys peace for three days; otherwise they come and take it
    if (demand <= 0) return; if (pay && cats >= demand) { cats -= demand; truce[demandBy] = 72; like(demandBy, 8); raidIn = rng.range(900, 1600); say(Event::Say, {}, {}, 0, "Paid. They will leave you alone for three days"); demand = 0; return; }
    like(demandBy, -3); demand = 0; wrecked = 0; raidIn = rng.range(900, 1700); raidLeft = 180; if (sites.empty()) return; float lv = 0; int c = 0, n = int(sites.size()); for (auto& k : f) if (k.team == Squad && !k.dead) lv += k.level(), c++; lv = std::max(9.f, lv / float(std::max(c, 1)) * 0.85f); vec3 b = sites[size_t(rng.next() % sites.size())].at, at;
    for (int t = 0; t < 12; t++) { float a = rng.range(0, 2 * PI); at = b + vec3(std::sin(a), 0, std::cos(a)) * 62; if (length(at) < WorldR - 25 && paths.reach(at, b)) break; } if (length(at) > WorldR - 25) at = b - flat(at - b);
    size_t from = f.size(); pack(3 + std::min(n / 3, 7) + int(rng.next() % 3), lv, at, demandBy == 1); for (size_t i = from; i < f.size(); i++) f[i].raider = true, f[i].goal = b; say(Event::Raid, b, {}, 0, demandBy ? "The Red Order is marching on your base" : "Raiders are heading for your base");
}

// ===== a world that remembers =================================================
inline void Game::openTown(int t) {
    const Place& m = places()[size_t(townPlace(t))]; for (int i = 0; i < 3; i++) guard(t, i); const char* all[] = {"Healer", "Smith", "Barkeep", "Trader", "Sheriff"}; const vec3 home[] = {{-9, 0, -7}, {9, 0, -7}, {-10, 0, 6}, {10, 0, 6}, {0, 0, -11}}, first[] = {{-10, 0, 2.5f}, {10.5f, 0, 1}, {0.5f, 0, -9.5f}, {7.5f, 0, 9}, {-8, 0, 9.5f}};
    for (int i = 0; i < 5; i++) { vec3 at = m.at + (t ? home[i] : first[i]); Fighter& n = person(Townsfolk, at, 20); n.name = all[i]; n.npc = true; n.armed = false; n.home = m.kind; n.helm = i == 3 ? 4 : i == 4 ? 1 : 5; n.coat = i == 4 ? 2 : i == 3 ? 3 : 1; n.armour = i == 3 ? vec3(0.62f, 0.42f, 0.2f) : i == 4 ? vec3(0.2f, 0.17f, 0.15f) : i == 0 ? vec3(0.8f, 0.8f, 0.75f) : i == 1 ? vec3(0.35f, 0.2f, 0.12f) : vec3(0.25f, 0.3f, 0.42f); vec3 c = m.at + (t ? vec3() : vec3(0, 0, 4)); n.yaw = std::atan2(c.x - at.x, at.z - c.z); }
}
inline void Game::outpost(int i) { const Place& p = places()[size_t(i)]; for (int n = 0; n < 4; n++) { float a = float(n) * 1.57f + 0.5f; Fighter& g = person(Townsfolk, p.at + vec3(std::sin(a) * p.r * 0.6f, 0, std::cos(a) * p.r * 0.6f), 38); g.name = "Settler guard"; g.home = p.kind; g.color = {0.2f, 1, 0.45f}; g.armour = {0.45f, 0.36f, 0.24f}; g.suit = 1; g.grade = 1; } }
inline void Game::siegeOn(int t, int side) { // somebody wants a whole town
    if (siegeTown >= 0 || owner[townPlace(t)]) return; const Place& p = places()[size_t(townPlace(t))]; vec3 at; for (int i = 0; i < 20; i++) { float a = rng.range(0, 2 * PI); at = p.at + vec3(std::sin(a), 0, std::cos(a)) * 85; if (paths.reach(at, p.at + vec3(3, 0, 12))) break; }
    size_t from = f.size(); pack(9 + int(rng.next() % 5), side ? 34 : 28, at, side == 1); for (size_t i = from; i < f.size(); i++) f[i].siege = true, f[i].goal = p.at + vec3(float(i % 5) * 2 - 4, 0, 5); siegeTown = t; siegeSide = side; siegeLeft = 300; fallen = 0; std::string s = std::string(side ? "The Red Order" : "Dust Reavers") + " are attacking " + p.name; tellNews(s); say(Event::Raid, p.at, {}, 0, s);
}
inline void Game::townFalls() {
    int t = siegeTown, i = townPlace(t); const Place& p = places()[size_t(i)]; owner[i] = 2 + siegeSide; f.erase(std::remove_if(f.begin(), f.end(), [&](auto& k) { return k.team == Townsfolk && !k.route && length(flat(k.pos - p.at)) < p.r + 12; }), f.end()); for (auto& k : f) if (k.siege) { k.siege = false; k.home = holdKind(t); k.post = k.goal = p.at + vec3(rng.range(-9, 9), 0, rng.range(-9, 9)); }
    std::string s = std::string(p.name) + " has fallen to the " + (siegeSide ? "Red Order" : "Dust Reavers"); tellNews(s); say(Event::Broken, p.at, {}, 0, s + ". Beat them all to free it"); siegeTown = -1;
}
inline void Game::townFreed(int t) { int i = townPlace(t); owner[i] = 0; like(2, 20); f.erase(std::remove_if(f.begin(), f.end(), [&](auto& k) { return k.team == Hostile && k.home == holdKind(t); }), f.end()); for (int g = 0; g < Goods; g++) stock[t][g] *= 0.5f; openTown(t); std::string s = std::string("You freed ") + townName(t); tellNews(s); say(Event::JobDone, townAt(t), {}, 0, s + ". They won't forget it"); }
inline void Game::world_day() {
    for (float& r : rep) r *= 0.985f; // people do forget, slowly
    for (size_t i = 0; i < parcels.size();) if (parcels[i].day <= day) { Parcel q = parcels[i]; parcels.erase(parcels.begin() + long(i)); goods[q.good] += q.n; say(Event::Say, {}, {}, 0, "Delivered to your base: " + std::to_string(q.n) + " " + lower(goodName(q.good))); } else i++;
    if (rng.f() < 0.5f) { int t = int(rng.next() % Towns), g = int(rng.next() % Goods); if (!owner[townPlace(t)]) { bool more = rng.f() < 0.4f; stock[t][g] *= more ? 2.4f : 0.15f; static const char* few[] = {"The wells are low in ", "Moths got the cloth in ", "Spice is running out in ", "Machine parts are scarce in ", "The harvest failed in ", "No iron has reached ", "Stone is short in "}; tellNews(more ? std::string("Too much ") + lower(goodName(g)) + " in " + townName(t) + ". It's going cheap" : std::string(few[g]) + townName(t)); } }
    if (day > 3 && rng.f() < 0.20f) siegeOn(int(rng.next() % Towns), !(won & 1) && rng.f() < 0.4f ? 1 : (won & 2) ? ((won & 1) ? 0 : 1) : 0);
    for (int s : {0, 1, 3}) if (rep[s] < -45 && rng.f() < 0.35f) { vec3 p = player().pos; float a = rng.range(0, 2 * PI); vec3 at = p + vec3(std::sin(a), 0, std::cos(a)) * 75; size_t from = f.size(); if (s == 3) for (int i = 0; i < 5; i++) foe(3, at + vec3(float(i) * 1.6f, 0, 0), std::max(16.f, player().level())); else pack(4 + int(squad().size() / 4), std::max(14.f, player().level()), at, s == 1); for (size_t i = from; i < f.size(); i++) f[i].hunter = true, f[i].home = Spot::Town; std::string who = s == 0 ? "The Dust Reavers have" : s == 1 ? "The Red Order has" : "Slavers have"; tellNews(who + " sent hunters after you"); say(Event::Raid, p, {}, 0, who + " sent hunters after you"); break; }
    static const int lair[] = {4, 1, 2, 6}; for (int b = 0; b < 4; b++) if ((won >> b & 1) && !owner[lair[b]]) { owner[lair[b]] = 1; respawn[lair[b]] = std::min(respawn[lair[b]], 30.f); tellNews(std::string("With ") + boss(b).name + " gone, settlers have moved into " + places()[size_t(lair[b])].name); }
}
inline void Game::begin(int s) { // the six ways to start
    Fighter& p = player(); auto level = [&](Fighter& k, float l) { for (int i = 0; i < 5; i++) k.skill[i] = l * rng.range(0.85f, 1.15f); };
    if (s == 1) { cats = 500; level(p, 4); goods[Water] = 14; goods[Cloth] = 6; goods[Food] = 10; Fighter& b = beast({4, 0, 16}, 20); b.team = Squad; b.bull = true; b.name = "Bull"; b.scale = 1.5f; b.cats = 0; b.armour = {0.5f, 0.4f, 0.3f}; }
    if (s == 2) { cats = 30; level(p, 28); p.suit = 2; p.grade = 2; p.lost[ArmL] = p.metal[ArmL] = true; rep[1] = -60; }
    if (s == 3) { cats = 60; goods[Stone] = 24; goods[Iron] = 11; goods[Parts_] = 3; goods[Food] = 20; for (int i = 0; i < 3; i++) { Fighter& k = person(Squad, places()[7].at + vec3(float(i) * 1.6f - 2, 0, 3), 7); k.skill[Labour] = 18; } travelTo(places()[7].at); }
    if (s == 4) { cats = 0; goods[Food] = 0; player().skill[Stealth] = 26; capture(); }
    if (s == 5) { cats = 0; goods[Food] = 1; level(p, 14); p.skill[Toughness] = 24; p.lost[LegL] = true; p.blood = 62; p.bleed = 0.7f; p.hp[Chest] = 55; vec3 at(zone(AshFields).x + 40, 0, zone(AshFields).z - 90); for (int i = 0; i < 200 && paths.find(at, places()[7].at).empty(); i++) at.x += 3; travelTo(at); }
}
inline void Game::travelTo(vec3 at) { int n = 0; for (auto& k : f) if (k.team == Squad) { k.pos = at + vec3(float(n % 3) * 1.6f, 0, float(n / 3) * 1.6f); n++; k.pos.y = ground(k.pos.x, k.pos.z); k.post = k.pos; k.path.clear(); place(k); place(k); } }
} // namespace wastes
