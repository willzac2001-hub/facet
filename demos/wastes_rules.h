// Dust and Blades - the longer functions of the rules. Included by wastes.h.
#pragma once
namespace wastes {

// ===== how computer people decide ============================================
inline Controls Game::think(Fighter& m) {
    Controls c; if (m.npc || m.carried) return c; if (m.caged) { c.work = m.team == Squad; return c; }
    auto walkTo = [&](vec3 to, float stop, float pace) { vec3 d = flat(to - m.pos); float l = length(d); if (l > stop) { d = flat(steer(m, to) - m.pos); d = d / std::max(length(d), 0.01f); c.move = d * std::min(pace, (l - stop) * 1.2f + 0.15f); c.face = std::atan2(d.x, -d.z); c.turn = true; } };
    float sight = m.team == Hostile ? 19.f : 17.f; if (m.lastHurt < 4) sight = 40; Fighter* foe = nearestFoe(m, sight);
    m.think -= Step; m.wait -= Step; m.fire -= Step;
    m.repath -= Step; 
    if (m.team == Squad) {
        Fighter& p = player(); bool lead = m.id == me; float d = length(flat(p.pos - m.pos)), run = 1.35f; auto still = [&] { if (length(flat(m.pos - m.post)) > 1.3f) walkTo(m.post, 1, 1); };
        auto care = [&] { // look after the hurt when nobody is attacking
            for (auto& k : f) if (k.team == Squad && !k.dead && !k.carried && !k.caged && &k != &m && (!k.up() || k.bleed > 0.25f) && length(k.pos - m.pos) < 14) { walkTo(k.pos, 1.3f, 1); if (length(k.pos - m.pos) < 1.8f) c.aid = true; return true; }
            if (m.bleed > 0.15f || m.hp[Chest] < 50 || m.hp[Belly] < 50 || m.hp[Head] < 50) { c.aid = true; return true; } return false; };
        c.sneak = m.order == Order::Follow && !lead && p.sneak && !foe;
        if (m.order == Order::Work) { if (foe && length(foe->pos - m.pos) > 11 && m.lastHurt > 4) foe = nullptr; if (!foe) { vec3 at; float reach; if (!workAt(m, at, reach)) { if (Site* old = m.job == 1 ? site(m.target) : nullptr) { Site* next = nullptr; float bd = 40; for (auto& s : sites) if (s.done < 1) if (float l = length(s.at - old->at); l < bd) bd = l, next = &s; if (next) tellWork(m, 1, next->id); else tell(m, Order::Hold); } // on to the next thing that needs building
                else tell(m, m.job == 2 ? Order::Follow : Order::Hold); return c; } if (m.bleed > 0.3f) { c.aid = true; return c; } vec3 q = flat(at - m.pos); if (length(q) > reach) walkTo(at, std::max(0.1f, reach - 0.25f), 1.15f); else { c.work = true; c.face = std::atan2(q.x, -q.z); c.turn = length(q) > 0.3f; } return c; } }
        if (m.order == Order::Attack) { Fighter* t = find(m.target); if (t && t->up() && !t->dead) { foe = t; if (float l = length(flat(t->pos - m.pos)); l > 7) { walkTo(t->pos, 1, run); return c; } } else tell(m, Order::Hold); }
        if (m.order == Order::Go) { if (length(flat(m.post - m.pos)) > 1.3f) { walkTo(m.post, 0.8f, run); return c; } tell(m, Order::Hold); }
        if (m.order == Order::Sweep && !foe) { if (length(flat(m.post - m.pos)) > 1.5f) { walkTo(m.post, 0.8f, run); return c; } tell(m, Order::Hold); }
        if (m.order == Order::Hold) { if (foe && length(flat(foe->pos - m.post)) > 13 && length(foe->pos - m.pos) > 4) foe = nullptr; if (!foe) { if (!care()) still(); return c; } }
        if (m.order == Order::Follow) { // keep up with the leader; don't run off after everyone
            if (foe && !lead && length(foe->pos - p.pos) > 22 && d > 12) foe = nullptr;
            if (!foe) { if (lead || d < 9) if (care()) return c; if (lead) return c; int slot = 0; for (auto& k : f) { if (&k == &m) break; slot += k.team == Squad && !k.dead && k.id != me && k.order == Order::Follow; } int row = slot / 5; float a = p.yaw + PI + (float(slot % 5) - 2) * (0.62f - 0.08f * float(std::min(row, 3))); walkTo(p.pos + vec3(std::sin(a), 0, -std::cos(a)) * (2.8f + 1.6f * float(row)), d > 8 ? 0.8f : 1.4f, run); return c; }
        }
    }
    if (!foe) {
        if (m.raider) { Site* s = nearSite(m.pos); if (!s) { m.raider = false; return c; } vec3 q = flat(s->at - m.pos); float reach = plan(s->kind).r + 1.2f; if (length(q) > reach) walkTo(s->at, reach - 0.3f, 0.9f); else { c.face = std::atan2(q.x, -q.z); c.turn = true; c.attack = !m.gun && m.wait <= 0; if (c.attack) m.wait = 0.9f; s->hp -= 3.6f * Step; } return c; }
        if (m.hunter || m.siege) { if (m.hunter) m.goal = player().pos; if (length(flat(m.goal - m.pos)) > 4) walkTo(m.goal, 3, 0.95f); return c; }
        if (m.route) { int t = clamp(float(m.route - 1), 0, Towns - 1); const Place& tp = places()[size_t(townPlace(t))]; vec3 to = tp.at + vec3(3, 0, tp.r - 9); if (length(flat(to - m.pos)) < 6) { if ((m.toil += Step) > 40) { m.toil = 0; int next = (t + 1 + (m.caravanTurn++ % (Towns - 1))) % Towns; if (auto q = cargo.find(m.id); q != cargo.end()) { stock[t][q->second.good] += float(q->second.n); loadUp(m.id, t, next); } m.route = next + 1; } return c; } walkTo(to + vec3(float(m.id % 3) - 1, 0, float(m.id % 4)) * 1.4f, 3, 0.48f); return c; }
        if (m.team == Hostile && m.home == Spot::Town) { // roaming packs head from place to place
            if (length(flat(m.goal - m.pos)) < 5 || m.think <= 0) { m.think = rng.range(25, 50); float a = rng.range(0, 2 * PI), r = rng.range(20, 130); vec3 mid = anySquad(); m.goal = mid + vec3(std::sin(a) * r, 0, std::cos(a) * r); if (length(m.goal) > WorldR - 70) m.goal = m.goal * 0.8f; for (auto& k : f) if (k.team == Hostile && k.home == Spot::Town && k.beast == m.beast && !k.raider && !k.siege && !k.hunter && length(k.pos - m.pos) < 14) k.goal = m.goal + vec3(rng.range(-2, 2), 0, rng.range(-2, 2)), k.think = m.think; }
            walkTo(m.goal, 2, 0.5f);
        } else { if (m.think <= 0) { m.think = rng.range(4, 10); m.goal = m.post + vec3(rng.range(-3, 3), 0, rng.range(-3, 3)); } walkTo(m.goal, 0.8f, 0.4f); }
        if (m.bleed > 0.2f) c.aid = true;
        return c;
    }
    vec3 to = flat(foe->pos - m.pos); float d = length(to); to = to / std::max(d, 0.01f); vec3 side(-to.z, 0, to.x); c.face = std::atan2(to.x, -to.z); c.turn = true; c.aim = normalize(foe->chest() - m.chest());
    if (m.think <= 0) { m.think = rng.range(0.7f, 1.9f); if (rng.f() < 0.45f) m.strafe = -m.strafe; }
    for (auto& k : f) if (&k != &m && k.team == m.team && k.up()) { vec3 a = flat(m.pos - k.pos); float q = length(a); if (q < 1.7f && q > 0.01f) c.move += a / q * (1.7f - q); }
    float skill = saturate(m.level() / 60);
    if (m.gun) {
        c.move += to * clamp((d - 9) * 0.5f, -1, 1) + side * (m.strafe * 0.35f);
        if (m.fire <= 0 && d < 24 && m.act == Act::Free) { m.fire = m.boss == 2 ? (++m.chain % 5 ? 0.16f : 1.7f) : rng.range(0.9f, 2.1f) * (1.3f - 0.5f * skill); vec3 at = m.world({0.12f, 1.32f, 0.75f}); float sp = 0.10f * (1.25f - skill); vec3 v = normalize(foe->chest() + foe->vel * (d / 26) - at + vec3(rng.range(-sp, sp), rng.range(-sp, sp), rng.range(-sp, sp)) * d); bolts.push_back({at, v * 24, m.team, m.id, 3, m.color}); say(Event::Bolt, at, v, m.id); }
        return c;
    }
    int busy = 0; for (auto& k : f) busy += &k != &m && k.team == m.team && k.swinging() && length(k.pos - foe->pos) < 3.5f; // a crowd takes turns, mostly
    bool turn = m.wait <= 0 && busy < (m.team == Hostile ? 2 + (m.id % 2) : 3); float ideal = m.swinging() ? 1.1f : turn ? 1.45f : 2.7f + 0.4f * float(m.id % 3);
    c.move += to * clamp((d - ideal) * 1.6f, -0.8f, 1.2f) + side * (m.strafe * (d < 4.5f ? 0.45f : 0.1f));
    if (foe->swinging() && d < 3 && m.seen != foe->attackId * 1000 + foe->id) { m.seen = foe->attackId * 1000 + foe->id; if (!m.beast && rng.f() < 0.05f + 0.14f * skill) { c.roll = true; c.move = side * m.strafe - to * 0.5f; } }
    if (turn && d < 1.55f + 0.42f * weapon(m.weapon).len * m.scale) { c.attack = true; c.swing = int(rng.next() % 5); if (m.act == Act::Free) m.chain = 1 + int(rng.f() * (1.3f + 2.5f * skill)); if (--m.chain <= 0) m.wait = rng.range(0.4f, 1.3f) * (1.4f - 0.7f * skill); }
    if (m.act == Act::Strike && m.chain > 0) { c.attack = true; c.swing = m.move == 0 ? 1 : m.move == 1 ? 0 : int(rng.next() % 5); if (!m.queued) m.chain--; if (m.chain <= 0) m.wait = rng.range(0.4f, 1.2f) * (1.4f - 0.7f * skill); }
    if (!m.beast && m.skill[Mind] > 24 && m.mind > 45 && rng.f() < 0.002f) { if (d > 4 && d < 10) (m.team == Squad ? c.pull : c.pull) = true; else if (d < 5) c.push = true; } // trained minds use powers too
    if (m.champion && !m.beast && d > 6 && d < 13 && rng.f() < 0.004f) c.thrown = true;
    return c;
}

// ===== moving and swinging ===================================================
inline void Game::act(Fighter& k, const Controls& c, float h) {
    k.flash = std::max(0.f, k.flash - h * 4); k.invulnerable -= h; k.rest -= h; k.haste -= h; k.lastHurt += h; k.zap = std::max(0.f, k.zap - h * 3); k.powerPose -= h; k.working -= h; k.t += h;
    if (k.carried) { k.t = 0; k.vel = {}; k.oldHilt = k.hilt; k.oldTip = k.tip; k.blood -= k.bleed * h * 0.5f; k.bleed = std::max(0.f, k.bleed - 0.1f * h); if (k.blood <= 0) k.dead = true; for (int p : {Head, Chest, Belly}) if (k.team == Squad && k.hp[p] < 14) k.hp[p] += 1.6f * h; return; } // over somebody's shoulder
    if (k.caged && k.up()) { // work at the lock while nobody looks
        k.vel = {}; k.fall = std::max(0.f, k.fall - h * 1.6f); if (k.act != Act::Free && k.t > k.len) k.go(Act::Free, 1); bool watched = false; for (auto& e : f) if (e.team == Hostile && e.up() && length(e.pos - k.pos) < 6.5f && dot(e.fwd(), normalize(flat(k.pos - e.pos))) > 0.35f) watched = true; k.queued = false; if (c.turn) k.yaw = c.face;
        if (k.team == Squad && c.work && !watched) { k.toil += (0.55f + k.skill[Stealth] / 35) * h * (k.id == me && !command ? 1.f : 0.35f); learn(k, Stealth, 0.16f * h); if (k.toil > 9) release(k); } else if (c.work && watched) k.toil = std::max(0.f, k.toil - 1.5f * h); k.blockTime = watched ? 0.1f : 0; k.pose = blend(k.pose, {}, 0.1f); walk(k, h); place(k); return;
    }
    k.sneak = c.sneak && k.act == Act::Free && !k.air; if (k.sneak && k.team == Squad && length(k.vel) > 0.5f) for (auto& e : f) if (e.team == Hostile && e.up() && length(e.pos - k.pos) < 15 && !sees(e, k, 19)) { learn(k, Stealth, 0.09f * h); break; }
    if (k.carrying) { Fighter* e = find(k.carrying); if (!e || e->dead || !k.up() || c.attack || k.act == Act::Stagger || (e->team == Squad && e->hp[Head] > 12 && e->hp[Chest] > 12 && e->hp[Belly] > 12 && e->blood > 30 && (e->downFor += h) > 9)) drop(k); }
    if (c.work && k.act == Act::Free && !k.carrying) toil(k, h);
    // ----- wounds
    k.blood -= k.bleed * h; k.bleed *= std::exp(-h * 0.045f); if (k.bleed < 0.02f) { k.bleed = 0; if (k.fed > 0) k.blood = std::min(100.f, k.blood + 0.5f * h); }
    float knit = k.fed <= 0 ? 0 : k.race == 3 ? 0.04f : (k.lastHurt > 8 ? 0.35f : 0.05f) * (1 + k.skill[Toughness] / 50); for (int i = 0; i < Parts; i++) if (!k.lost[i] && k.hp[i] < 100) k.hp[i] = std::min(100.f, k.hp[i] + knit * h);
    if (k.blood <= 0 && !k.dead) { k.dead = true; if (k.act != Act::Down) down(k, k.fwd()); say(Event::Death, k.chest(), {}, k.id, k.name); }
    if (k.act == Act::Down) {
        k.fall = std::min(1.f, k.fall + h * (0.8f + k.fall * 4)); k.vel.x *= 0.96f; k.vel.z *= 0.96f; walk(k, h); place(k); if (k.dead) return;
        k.downFor += h; float mend = (1.6f + k.skill[Toughness] * 0.05f) * h; for (int p : {Head, Chest, Belly}) if (k.hp[p] < 14) k.hp[p] += mend; // coming round
        if (k.downFor > 7 && k.hp[Head] > 8 && k.hp[Chest] > 8 && k.hp[Belly] > 8 && k.blood > 28 && (k.team != Hostile || k.downFor > 40)) { k.go(Act::Recover, 0.8f); k.fall = 0.99f; k.downFor = 0; k.guard = 60; if (k.team == Squad) say(Event::Wake, k.chest(), {}, k.id, does(k.name, "gets", "get") + " back up"); }
        return;
    }
    if (k.fall > 0) k.fall = std::max(0.f, k.fall - h * 1.6f);
    if (k.rest <= 0) k.guard = std::min(100.f, k.guard + (17 + k.skill[Defence] * 0.18f) * h);
    k.mind = std::min(100.f, k.mind + (5.5f + k.skill[Mind] * 0.07f) * h);
    bool free = k.act == Act::Free, can = free || k.act == Act::Recover;
    if (free && !c.aid) powers(k, c, h);
    if (c.aid && free && length(k.vel) < 1.5f) { // bandage yourself, or whoever needs it more
        Fighter* w = &k; for (auto& o : f) if (o.team == k.team && !o.dead && &o != &k && length(o.pos - k.pos) < 2.4f && (!o.up() || o.bleed > w->bleed)) w = &o;
        w->bleed = std::max(0.f, w->bleed - 1.1f * h); for (int i = 0; i < Parts; i++) if (!w->lost[i] && w->hp[i] < 45) w->hp[i] += 7 * h; k.powerPose = 0.2f;
    }
    // ----- start something
    if (can && c.roll && !k.air && k.guard > 12 && k.legs() > 0.5f) { k.guard -= 12; k.rest = 0.4f; vec3 d = flat(c.move); k.rollDir = dot(d, d) > 0.01f ? normalize(d) : k.fwd(); k.go(Act::Roll, 0.5f); k.invulnerable = 0.32f; learn(k, Athletics, 0.12f); say(Event::Roll, k.chest(), k.rollDir, k.id); }
    else if (can && c.jump && !k.air && k.legs() > 0.5f) { k.air = true; k.airTime = 0; k.vel.y = 5.2f; k.flip = length(flat(k.vel)) > 2.5f ? 1.f : 0.f; learn(k, Athletics, 0.10f); say(Event::Jump, k.pos, {}, k.id); }
    else if (c.attack && k.act == Act::Strike) { k.queued = true; if (c.swing >= 0) k.combo = c.swing; }
    else if (c.thrown && free && k.armed && !k.gun && k.mind > 12) { k.mind -= 12; k.armed = false; Thrown t; t.owner = k.id; t.pos = k.world({0.2f, 1.35f, 0.7f}); t.dir = c.aim; thrown.push_back(t); k.powerPose = 0.35f; say(Event::Throw, t.pos, c.aim, k.id); }
    else if (k.armed && !k.gun && !k.carrying && (free || (k.act == Act::Recover && k.t > 0.05f)) && (c.attack || k.queued)) begin(k, c.attack && c.swing >= 0 ? c.swing : k.combo);
    if (k.air && c.jumpHeld && k.vel.y > 0 && k.airTime < 0.38f && k.mind > 1) { k.vel.y += 21 * h; k.mind -= 26 * h; } // hold jump to leap
    // ----- move
    vec3 want = flat(c.move); float wl = length(want), pace = 4.4f * (k.beast ? 1.22f : 1 - 0.012f * float(k.suit)) * (0.9f + k.skill[Athletics] * 0.004f) * k.legs() * (k.sneak ? 0.56f : 1) * (k.carrying ? 0.72f : 1) * (k.fed <= 0 ? 0.82f : 1) * (k.bull ? 0.85f : race(k.race).speed) * (k.haste > 0 ? 1.55f : 1) * (k.act == Act::Windup ? 0.7f : k.act == Act::Recover ? 0.6f : c.aid ? 0.2f : 1); if (wl > 1.5f) want = want * (1.5f / wl);
    if (k.act == Act::Strike) { want = want * 0.5f + k.fwd() * 0.55f; pace = 4.2f; for (auto& e : f) if (hostile(e.team, k.team) && e.up() && length(e.pos - k.pos) < 1.0f * k.scale) want = want * 0.2f; }
    if (k.act == Act::Stagger || k.act == Act::Recoil || k.act == Act::Lock) want = {};
    float vy = k.vel.y;
    if (k.act == Act::Roll) k.vel = k.rollDir * (8.2f * (1 - 0.5f * k.t / k.len)); else { float grip = k.air ? 2.2f : k.act == Act::Stagger || k.act == Act::Recoil ? 5.f : 13.f; vec3 v = mix(flat(k.vel), want * pace, 1 - std::exp(-h * grip)); k.vel = v; }
    k.vel.y = vy; walk(k, h); if (wl > 0.8f && !k.air) learn(k, Athletics, 0.012f * h);
    if (c.turn && k.act != Act::Stagger && k.act != Act::Roll && k.act != Act::Lock) k.yaw = wrapAngle(k.yaw + wrapAngle(c.face - k.yaw) * (1 - std::exp(-h * (k.act == Act::Strike ? 6.f : 14.f))));
    // ----- hold the sword
    const Swing& s = swing(k.move); Pose p; float follow = 16, breathe = std::sin(time * 1.8f + float(k.id)) * 0.015f; p.hand.y += breathe; float speed = length(flat(k.vel));
    if (k.stance == 0) { p.hand = {0.26f, 1.02f + breathe, 0.40f}; p.blade = normalize({-0.45f, 0.75f, 0.55f}); } if (k.stance == 2) { p.hand = {0.24f, 1.42f + breathe, 0.12f}; p.blade = normalize({0.10f, 0.90f, -0.45f}); }
    if (speed > 3.4f && free) { p.hand = {0.36f, 0.98f + breathe, 0.10f}; p.blade = normalize({0.35f, 0.45f, -0.8f}); p.lean = 0.14f; }
    if (k.gun) { p.hand = {0.13f, 1.27f, 0.34f}; p.blade = {0, 0.02f, 1}; }
    if (k.blockTime > 0) { k.blockTime -= h; p.hand = {0.10f * k.blockSide, 1.24f, 0.50f}; p.blade = normalize({-0.75f * k.blockSide, 0.70f, 0.22f}); follow = 45; }
    float quick = stance(k.stance).speed * weapon(k.weapon).speed * (0.85f + k.skill[Attack] * 0.004f) * (k.haste > 0 ? 1.5f : 1);
    switch (k.act) {
    case Act::Windup: p = s.from; follow = 22; if (k.t >= k.len) { k.go(Act::Strike, 0.18f / quick); k.landed = false; say(Event::Swing, k.chest(), k.fwd(), k.id); } break;
    case Act::Strike: { float u = k.t / k.len; p = u < 0.5f ? blend(s.from, s.mid, ease(u * 2)) : blend(s.mid, s.to, ease(u * 2 - 1)); follow = 90; if (u >= 1) k.go(Act::Recover, (k.queued ? 0.09f : 0.26f) / quick); break; }
    case Act::Recover: if (k.fall <= 0) p = blend(s.to, p, ease(k.t / k.len) * 0.6f); if (k.t >= k.len) k.go(Act::Free, 1); break;
    case Act::Recoil: p = s.from; p.lean = -0.18f; follow = 18; if (k.t >= k.len) k.go(Act::Free, 1); break;
    case Act::Stagger: p.hand = {0.45f, 0.85f, 0.1f}; p.blade = normalize({0.7f, -0.35f, 0.35f}); p.lean = -0.25f + 0.1f * std::sin(k.t * 14); follow = 10; if (k.t >= k.len) k.go(Act::Free, 1); break;
    case Act::Roll: p.hand = {0.25f, 0.95f, 0.25f}; p.blade = normalize({0.8f, 0.3f, 0.2f}); if (k.t >= k.len) k.go(Act::Free, 1); break;
    case Act::Lock: p.hand = {0.02f, 1.30f + 0.01f * std::sin(k.t * 50), 0.46f}; p.blade = normalize({k.lockId > k.id ? -0.5f : -0.5f, 0.9f, 0.15f}); p.lean = 0.16f; follow = 25; break;
    default: break;
    }
    if (k.working > 0 && k.act == Act::Free) { float w = std::sin(time * 7 + float(k.id)); p.hand = {0.10f, 1.18f + 0.34f * w, 0.46f}; p.blade = normalize({0, 0.15f + 0.75f * w, 1}); p.lean = 0.16f - 0.08f * w; follow = 20; } else if (k.sneak) { p.hand = {0.30f, 0.80f, 0.12f}; p.blade = normalize({0.35f, 0.1f, -0.9f}); p.lean = 0.30f; }
    k.pose = blend(k.pose, p, 1 - std::exp(-h * follow)); place(k);
}

// ===== powers of the mind ====================================================
inline void Game::powers(Fighter& k, const Controls& c, float h) {
    auto spend = [&](float n) { n *= 1 - k.skill[Mind] * 0.004f; if (k.mind < n) return false; k.mind -= n; return true; }; float reach = 6 + k.skill[Mind] * 0.05f;
    auto resist = [&](Fighter& e) { return e.skill[Mind] > 22 && dot(e.fwd(), normalize(flat(k.pos - e.pos))) > 0.2f && rng.f() < 0.35f + (e.skill[Mind] - k.skill[Mind]) * 0.012f; };
    vec3 a = flat(c.aim); a = dot(a, a) > 0.001f ? normalize(a) : k.fwd(); auto ahead = [&](vec3 p, float r) { vec3 d = flat(p - k.pos); float l = length(d); return l < r && (l < 0.3f || dot(d / l, a) > 0.55f); };
    if (c.push && spend(22)) {
        k.powerPose = 0.4f; learn(k, Mind, 0.35f); say(Event::Push, k.chest(), a, k.id);
        for (auto& e : f) if (hostile(e.team, k.team) && e.up() && !e.npc && !e.caged && ahead(e.pos, reach) && !resist(e)) { vec3 d = normalize(flat(e.pos - k.pos) + a * 0.5f); e.vel = d * 12; e.vel.y = 3.5f; e.air = true; e.airTime = 0; e.flip = 0; e.go(Act::Stagger, 1.2f); }
        for (auto& b : bolts) if (b.team != k.team && length(b.pos - k.pos) < reach) { b.vel = -b.vel; b.team = k.team; b.from = k.id; b.color = k.color; b.life = 3; }
        for (auto& d : drones) if (length(d.pos - k.pos) < reach + 2) d.vel += normalize(d.pos - k.pos) * 10;
    }
    if (c.pull && spend(20)) {
        k.powerPose = 0.4f; learn(k, Mind, 0.35f); say(Event::Pull, k.chest(), a, k.id); Fighter* t = nullptr; float best = reach + 5; for (auto& e : f) if (hostile(e.team, k.team) && e.up() && !e.npc && ahead(e.pos, reach + 5)) { float d = length(e.pos - k.pos); if (d < best) best = d, t = &e; }
        if (t && !resist(*t)) { t->vel = normalize(flat(k.pos - t->pos)) * std::min(13.f, best * 1.9f); t->vel.y = 3; t->air = true; t->airTime = 0; t->flip = 0; t->go(Act::Stagger, 1.1f); if (t->gun) { t->gun = false; say(Event::Say, t->chest(), {}, t->id, "You tore the gun away"); } }
        for (auto& d : drones) if (!d.dead && ahead(d.pos, reach + 6)) { d.vel += normalize(k.chest() - d.pos) * 11; break; }
    }
    if (c.haste && spend(35)) { k.haste = 5 + k.skill[Mind] * 0.05f; learn(k, Mind, 0.4f); say(Event::Haste, k.chest(), {}, k.id); }
    if (c.heal && spend(45)) { for (int i = 0; i < Parts; i++) if (!k.lost[i]) k.hp[i] = std::min(100.f, k.hp[i] + 14 + k.skill[Mind] * 0.25f); k.bleed *= 0.25f; k.blood = std::min(100.f, k.blood + 8); k.powerPose = 0.5f; learn(k, Mind, 0.4f); say(Event::Heal, k.chest(), {}, k.id); }
    if (c.bolt && k.mind > 2) { // lightning, for as long as it is held
        k.mind -= 26 * h; k.powerPose = 0.15f; learn(k, Mind, 0.25f * h);
        for (auto& e : f) if (hostile(e.team, k.team) && e.up() && !e.npc && ahead(e.pos, reach + 1)) { e.zap = 1; hurt(e, (15 + k.skill[Mind] * 0.3f) * h, {}, e.chest() + vec3(0, rng.range(-0.8f, 0.35f), 0), &k, false); }
        for (auto& d : drones) if (!d.dead && ahead(d.pos, reach + 1)) { d.hp -= 40 * h; d.flash = 1; if (d.hp <= 0) { scrap(d, a); } }
    }
}

// ===== getting hurt ==========================================================
inline void Game::down(Fighter& k, vec3 dir) {
    k.fallDir = dot(k.fwd(), dir) < 0 ? 1.f : -1.f; k.go(Act::Down, 1); k.downFor = 0; k.queued = false; k.fall = std::max(k.fall, 0.01f); say(Event::Down, k.chest(), dir, k.id, k.name);
    if (k.team == Hostile && k.side != 2) { like(k.side, k.champion ? -12.f : -0.55f); like(2, k.champion ? 12.f : 0.25f); } if (k.champion && k.team == Hostile && k.boss >= 0) tellNews(std::string(boss(k.boss).name) + " has been beaten");
    if (k.team == Hostile) { kills++; if (k.champion) { won |= 1 << k.boss; say(Event::Say, k.chest(), {}, k.id, k.name + " has fallen"); } credit(k.beast ? Hound : k.side == 3 ? Slaver : k.side == 1 ? OrderBlade : k.gun || k.boss == 2 ? Gunner : Bandit); }
}
inline void Game::hurt(Fighter& k, float dmg, vec3 dir, vec3 at, Fighter* by, bool blade) {
    if (k.invulnerable > 0 || !k.up() || k.npc || k.caged) return; if (by && by->team == Squad && k.team == Hostile && peace(k.side)) { if (k.side < 2) truce[k.side] = 0; rep[k.side] = std::min(rep[k.side], 0.f) - 25; say(Event::Say, {}, {}, 0, "You broke the peace"); }
    float y = (at.y - k.pos.y) / k.scale, side = dot(at - k.pos, k.right()); int p = y > 1.5f ? Head : y > 1.08f ? (std::fabs(side) > 0.15f ? (side < 0 ? ArmL : ArmR) : Chest) : y > 0.8f ? (std::fabs(side) > 0.2f ? (side < 0 ? ArmL : ArmR) : Belly) : side < 0 ? LegL : LegR;
    if (k.beast) p = rng.f() < 0.3f ? Head : Chest;
    else if (blade && rng.f() < 0.35f) p = int(rng.next() % Parts);
    if (k.lost[p] && !k.metal[p]) p = Chest;
    dmg *= race(k.race).hurt; dmg /= (1 + k.skill[Toughness] / 55) * (1 + 0.17f * float(k.suit)); if (k.team == Squad) dmg *= harsh * 0.74f; if (k.beast) dmg *= 1.25f / k.scale; if (k.metal[p]) dmg *= 0.55f; if (p == Head) dmg *= 1.15f; if (p >= ArmL) dmg *= 1.7f;
    k.hp[p] -= dmg; k.lastHurt = 0; if (!k.metal[p]) k.bleed = std::min(4.5f, k.bleed + dmg * (blade ? 0.018f : 0.007f) * race(k.race).blood); learn(k, Toughness, dmg * 0.045f);
    if (blade) {
        k.flash = 1; k.vel = flat(dir) * 3.6f; k.queued = false; say(Event::Hit, at, dir, k.id, partName(p)); if (k.act == Act::Lock) if (Fighter* o = find(k.lockId)) o->go(Act::Free, 1);
        if (p >= ArmL && !k.lost[p] && k.hp[p] < 0 && dmg > 9 && rng.f() < 0.55f) { k.lost[p] = true; k.metal[p] = false; k.bleed += 1.2f; say(Event::Sever, at, dir, k.id, partName(p)); if (p == ArmR && k.gun) k.gun = false; }
        if (k.act != Act::Down) k.go(Act::Stagger, 0.32f);
    }
    if (k.hp[Head] <= 0 || k.hp[Chest] <= 0 || k.hp[Belly] <= 0 || k.blood < 22) { down(k, dir); if (k.hp[Head] < -90 || k.hp[Chest] < -100) k.blood = 0; if (by && by->team == Squad) learn(*by, Attack, 0.5f); }
}

// ===== blades meeting blades and people ======================================
inline void Game::lockEnd(Fighter& a, Fighter& b, bool aWins) {
    Fighter &w = aWins ? a : b, &l = aWins ? b : a; vec3 d = normalize(flat(l.pos - w.pos)); w.go(Act::Free, 1); w.lockId = l.lockId = 0; l.go(Act::Stagger, 1.25f); l.vel = d * 6; l.guard = std::max(0.f, l.guard - 35); learn(w, Strength, 0.6f); say(Event::LockEnd, (w.hilt + l.hilt) * 0.5f, d, w.id);
}
inline void Game::swords() {
    for (auto& a : f) {
        if (a.act != Act::Strike || a.landed || !a.armed) continue;
        const Stance& st = stance(a.stance); vec3 h = a.hilt, t = a.tip, at; float force = st.damage * weapon(a.weapon).damage * (0.62f + a.skill[Strength] * 0.011f) * (1 + 0.14f * float(a.grade)) * a.arms() * (a.air && a.vel.y < 0 ? 1.4f : 1) * (a.champion ? 1.1f : 1);
        for (auto& b : f) {
            if (!hostile(a.team, b.team) || !b.up() || b.npc || b.caged || a.landed || length(b.pos - a.pos) > 3.7f * a.scale) continue;
            vec3 dir = normalize(flat(b.pos - a.pos)), lo, hi, body, q; b.middle(lo, hi);
            bool blades = b.armed && !b.gun && !b.beast && !a.beast && segments(h, t, b.hilt, b.tip, at) < 0.17f; float d = segments(h, t, lo, hi, body);
            for (int i = 1; i <= 2; i++) { float k = float(i) * 0.5f; float e = segments(mix(h, a.oldHilt, k), mix(t, a.oldTip, k), lo, hi, q); if (e < d) d = e, body = q; } // the blade sweeps between steps
            bool reach = d < (b.beast ? 0.36f : 0.30f) * b.scale;
            if (blades && b.act == Act::Strike) {
                a.landed = b.landed = true; learn(a, Attack, 0.10f); learn(b, Attack, 0.10f); a.queued = b.queued = false;
                if (!a.air && !b.air && rng.f() < 0.4f) { a.go(Act::Lock, 2); b.go(Act::Lock, 2); a.lockId = b.id; b.lockId = a.id; a.yaw = std::atan2(dir.x, -dir.z); b.yaw = wrapAngle(a.yaw + PI); vec3 m = (a.pos + b.pos) * 0.5f; a.pos.x = m.x - dir.x * 0.52f; a.pos.z = m.z - dir.z * 0.52f; b.pos.x = m.x + dir.x * 0.52f; b.pos.z = m.z + dir.z * 0.52f; lockMeter = 0.5f; say(Event::Lock, at, dir, a.id == me ? b.id : a.id); }
                // the random waits stop two fighters falling into step
                else { for (Fighter* k : {&a, &b}) { k->go(Act::Recoil, 0.3f); k->wait = rng.range(0, 1.1f); k->chain = 0; } a.vel = -dir * 3.4f; b.vel = dir * 3.4f; say(Event::Clash, at, dir, a.id); }
            } else if ((blades || reach) && tryBlock(b, a)) {
                a.landed = true; vec3 p = blades ? at : (b.hilt + b.tip) * 0.5f; b.blockSide = -b.blockSide; b.blockTime = 0.28f; b.rest = 0.6f; learn(b, Defence, 0.30f); learn(a, Attack, 0.08f); if (a.stance == 2) learn(a, Strength, 0.15f);
                b.guard -= 21 * st.guard * weapon(a.weapon).guard * (0.7f + a.skill[Strength] * 0.012f) / (1 + b.skill[Defence] * 0.012f); b.vel = dir * (1.4f * st.guard); a.go(Act::Recover, 0.2f / st.speed); if (b.act == Act::Free) b.wait = rng.f() < 0.55f ? 0 : b.wait; say(Event::Clash, p, dir, a.id);
                if (b.guard <= 0) { b.guard = 0; b.go(Act::Stagger, 1.0f); say(Event::Break, b.chest(), dir, b.id); }
            } else if (reach && a.t > a.len * 0.2f) { a.landed = true; if (b.invulnerable <= 0) { learn(a, Attack, 0.28f); learn(a, Strength, 0.09f * st.damage); hurt(b, swing(a.move).damage * force * (b.act == Act::Stagger ? 1.35f : 1), dir, body, &a, true); } }
        }
        if (a.team != Hostile) for (auto& d : drones) { vec3 q; if (!d.dead && segments(h, t, d.pos, d.pos + vec3(0, 0.01f, 0), q) < 0.48f) { a.landed = true; d.hp -= 24 * force; d.flash = 1; d.vel += a.fwd() * 5; learn(a, Attack, 0.15f); say(Event::Hit, d.pos, a.fwd(), -1); if (d.hp <= 0) { scrap(d, a.fwd()); } } }
    }
}

inline void Game::flying(float h) {
    for (auto& t : thrown) { // the sword spins out and comes back to the hand
        Fighter* o = find(t.owner); t.t += h; if (!o || !o->up()) { if (o) o->armed = true; t.owner = 0; continue; }
        vec3 home = o->world({0.25f, 1.25f, 0.4f}); if (t.t > 0.62f || t.pos.y < ground(t.pos.x, t.pos.z) + 0.1f) { if (!t.back) { t.back = true; t.hit.clear(); } }
        if (t.back) { vec3 d = home - t.pos; float l = length(d); if (l < 0.7f) { o->armed = true; t.owner = 0; say(Event::Catch, home, {}, o->id); continue; } t.pos += d / l * (22 * h); } else t.pos += t.dir * (19 * h);
        for (auto& e : f) if (hostile(e.team, o->team) && e.up() && !e.npc && std::find(t.hit.begin(), t.hit.end(), e.id) == t.hit.end()) { vec3 q, lo, hi; e.middle(lo, hi); if (segments(t.pos, t.pos + vec3(0, 0.01f, 0), lo, hi, q) < 0.75f) { t.hit.push_back(e.id); if (tryBlock(e, *o)) { e.blockTime = 0.3f; e.guard -= 12; t.back = true; t.hit.clear(); t.hit.push_back(e.id); say(Event::Clash, t.pos, t.dir, o->id); } else { learn(*o, Attack, 0.25f); hurt(e, 17 * (0.7f + o->skill[Strength] * 0.01f) * (1 + 0.14f * float(o->grade)), t.dir, q, o, true); } } }
        for (auto& d : drones) if (!d.dead && length(d.pos - t.pos) < 0.7f && std::find(t.hit.begin(), t.hit.end(), d.id) == t.hit.end()) { t.hit.push_back(d.id); d.hp -= 25; d.flash = 1; say(Event::Hit, d.pos, t.dir, -1); if (d.hp <= 0) { scrap(d, t.dir); } }
    }
    thrown.erase(std::remove_if(thrown.begin(), thrown.end(), [](auto& t) { return !t.owner; }), thrown.end());
    for (auto& d : drones) {
        d.flash = std::max(0.f, d.flash - h * 4); d.phase += h; if (d.dead) { d.vel.y -= 9 * h; d.pos += d.vel * h; d.fall += h; float g = ground(d.pos.x, d.pos.z) + 0.2f; if (d.pos.y < g) { d.pos.y = g; d.vel = d.vel * 0.9f; d.vel.y = 0; } continue; }
        Fighter* t = nullptr; float bd = 20; for (auto& k : f) if (k.team != Hostile && k.up() && !k.npc && !k.caged) { float l = length(k.pos - d.pos); if (l < bd) bd = l, t = &k; }
        vec3 goal = d.home; if (t) { vec3 out = flat(d.pos - t->pos); float l = std::max(length(out), 0.01f); out = out / l; vec3 side(-out.z, 0, out.x); goal = t->pos + out * (4.4f + 1.9f * std::sin(d.phase * 0.7f)) + side * (d.id % 2 ? 2.2f : -2.2f) + vec3(0, 1.8f, 0); } goal.y += 0.3f * std::sin(d.phase * 1.7f);
        d.vel += (goal - d.pos) * (2.2f * h); d.vel *= 1 - 1.9f * h; d.pos += d.vel * h; d.pos.y = std::max(d.pos.y, ground(d.pos.x, d.pos.z) + 0.6f); d.fire -= h; d.charge = t ? saturate(1 - d.fire / 0.55f) : 0; if (!t) d.fire = std::max(d.fire, 1.f);
        if (d.fire <= 0 && t) { d.fire = rng.range(1.5f, 2.8f); vec3 v = normalize(t->chest() + t->vel * 0.15f - d.pos + vec3(rng.range(-0.3f, 0.3f), rng.range(-0.3f, 0.3f), rng.range(-0.3f, 0.3f))); bolts.push_back({d.pos + v * 0.4f, v * 20, Hostile, d.id, 3, {1, 0.3f, 0.1f}}); d.vel -= v * 1.5f; say(Event::Bolt, d.pos, v, d.id); }
    }
    drones.erase(std::remove_if(drones.begin(), drones.end(), [](auto& d) { return d.dead && d.fall > 20; }), drones.end());
    for (auto& b : bolts) {
        vec3 a = b.pos; b.pos += b.vel * h; b.life -= h; if (b.pos.y < ground(b.pos.x, b.pos.z)) b.life = 0;
        grid.at(blocks, b.pos, [&](const Block& w) { if (length(flat(b.pos - w.at)) < w.r && b.pos.y < w.at.y + w.h) b.life = 0; });
        for (auto& k : f) {
            if (b.life <= 0 || !hostile(k.team, b.team) || !k.up() || k.npc || length(k.pos - b.pos) > 3) continue;
            vec3 q, lo, hi; k.middle(lo, hi); bool body = segments(a, b.pos, lo, hi, q) < 0.33f * k.scale, blade = k.armed && !k.gun && !k.beast && k.act == Act::Strike && segments(a, b.pos, k.hilt, k.tip, q) < 0.25f; if (!body && !blade) continue;
            if (blade || (k.canBlock() && dot(k.fwd(), normalize(flat(-b.vel))) > 0.25f && rng.f() < 0.72f + k.skill[Defence] * 0.004f + (k.id == me ? 0.08f : 0))) { // swords bat bolts away; skill sends them where you look
                vec3 v = normalize(-b.vel + vec3(rng.range(-1, 1), rng.range(-0.1f, 0.7f), rng.range(-1, 1)) * (18.f)); if (rng.f() < 0.22f + k.skill[Defence] * 0.011f) { if (k.id == me) v = aim_; else if (Fighter* s = find(b.from)) v = normalize(s->chest() - k.chest()); }
                b.pos = k.chest() + k.fwd() * 0.6f; b.vel = v * 26; b.team = k.team == Hostile ? Hostile : k.team; b.from = k.id; b.color = k.color; b.life = 2; k.guard = std::max(1.f, k.guard - 4); k.rest = 0.25f; k.blockSide = -k.blockSide; k.blockTime = 0.2f; learn(k, Defence, 0.12f); say(Event::Deflect, b.pos, v, k.id); break;
            }
            b.life = 0; if (k.invulnerable > 0) break; Fighter* by = find(b.from); say(Event::Hit, q, normalize(b.vel), k.id); hurt(k, 13, normalize(b.vel), q, by, false); k.flash = 1; if (k.up() && k.act == Act::Free) k.vel += normalize(flat(b.vel)) * 1.5f;
        }
        if (b.team != Hostile) for (auto& d : drones) { vec3 q; if (b.life > 0 && !d.dead && segments(a, b.pos, d.pos, d.pos + vec3(0, 0.01f, 0), q) < 0.45f) { b.life = 0; d.hp -= 30; d.flash = 1; if (d.hp <= 0) { scrap(d, normalize(b.vel)); } } }
    }
    bolts.erase(std::remove_if(bolts.begin(), bolts.end(), [](auto& b) { return b.life <= 0; }), bolts.end());
}

// ===== one tick ==============================================================
// ===== one tick ==============================================================
inline void Game::step(const Controls& c) {
    if (over) { time += Step; for (auto& k : f) act(k, k.team == Squad ? Controls{} : think(k), Step); return; }
    time += Step; aim_ = c.aim; world(); Fighter& p = player(); bool slow = p.haste > 0 && !command;
    steps++; if (steps % 60 == 0) for (auto& k : f) { float d = 1e9f; for (auto& q : f) if (q.team == Squad && !q.dead) d = std::min(d, length(q.pos - k.pos)); k.tick = k.team == Squad || d < 140 ? 0.f : 1.f; }
    for (size_t i = 0; i < f.size(); i++) { Fighter& k = f[i]; if (k.tick > 0) { if ((steps + uint32_t(k.id)) % 6 == 0) { Controls m = k.up() ? think(k) : Controls{}; act(k, m, Step * 6); } continue; } Controls m = k.id == me && !command ? c : k.up() ? think(k) : Controls{}; act(k, m, k.haste > 0 || !slow ? Step : Step * 0.5f); } // far from you, life runs in bigger steps
    for (size_t i = 0; i < f.size(); i++) for (size_t j = i + 1; j < f.size(); j++) { Fighter &a = f[i], &b = f[j]; if (!a.up() || !b.up() || a.caged || b.caged || std::fabs(a.pos.y - b.pos.y) > 1.4f) continue; vec3 d = flat(b.pos - a.pos); float l = length(d), m = 0.40f * (a.scale + b.scale); if (l < m && l > 1e-4f) { d = d / l * ((m - l) * 0.5f); if (!a.npc) a.pos -= d; if (!b.npc) b.pos += d; } }
    for (auto& a : f) if (a.act == Act::Lock) { // blade locks: click fast, or let strength decide
        Fighter* b = find(a.lockId); if (!b || b->act != Act::Lock) { a.go(Act::Free, 1); continue; }
        if (a.id == me && !command) { lockMeter -= Step * (0.42f + (b->skill[Strength] - a.skill[Strength]) * 0.006f + (b->champion ? 0.1f : 0)); if (lockMeter >= 1 || lockMeter <= 0) lockEnd(a, *b, lockMeter >= 1); }
        else if ((b->id != me || command) && a.id < b->id && a.t > 1) lockEnd(a, *b, rng.f() < 0.5f + (a.skill[Strength] - b->skill[Strength]) * 0.015f);
    }
    for (auto& k : f) if (k.carrying) if (Fighter* e = find(k.carrying)) { e->yaw = k.yaw + PI / 2; e->fallDir = 1; e->fall = 1; e->pos = k.pos + vec3(0, 1.32f * k.scale, 0) + e->fwd() * 0.85f - k.fwd() * 0.05f; }
    for (auto& k : f) if (k.carried) { bool held = false; for (auto& o : f) held |= o.carrying == k.id; if (!held) { k.carried = false; k.pos.y = ground(k.pos.x, k.pos.z); } }
    swords(); flying(slow ? Step * 0.5f : Step);
    // the desert refills once you have moved on
    for (size_t i = 1; i < places().size(); i++) { const Place& s = places()[i]; bool any = false; for (auto& k : f) any |= (k.team == Hostile && k.home == s.kind && k.up()) || (k.caged && k.team == Squad && s.kind == Spot::Pens); if (s.kind == Spot::Ruins || s.kind == Spot::Spire) for (auto& d : drones) any |= !d.dead && length(flat(d.home - s.at)) < 40; if (s.kind == Spot::Claim) continue; bool town = s.kind == Spot::Market || s.kind == Spot::Salt || s.kind == Spot::Green; if (town) continue; if (owner[i] == 1) { int g = 0; for (auto& k : f) g += k.team == Townsfolk && k.home == s.kind && !k.caged && !k.npc; if (g == 0 && (respawn[i] -= Step) <= 0) { f.erase(std::remove_if(f.begin(), f.end(), [&](auto& k) { return k.team == Hostile && k.home == s.kind; }), f.end()); fill(int(i)); respawn[i] = 400; break; } continue; } float near = 1e9f; for (auto& k : f) if (k.team == Squad && !k.dead) near = std::min(near, length(flat(k.pos - s.at))); if (any || near < 60) { respawn[i] = any ? 240.f : std::max(respawn[i], 60.f); continue; } if ((respawn[i] -= Step) <= 0) { f.erase(std::remove_if(f.begin(), f.end(), [&](auto& k) { return k.team == Hostile && k.home == s.kind; }), f.end()); cleared[i]++; fill(int(i)); break; } }
    int roam = 0; for (auto& k : f) roam += k.team == Hostile && k.home == Spot::Town && !k.raider && !k.siege && !k.hunter && k.up(); if (steps % 240 == 0) for (auto& k : f) if (k.team == Hostile && k.home == Spot::Town && !k.siege && !k.hunter && !k.raider) { float d = 1e9f; for (auto& q : f) if (q.team == Squad && !q.dead) d = std::min(d, length(q.pos - k.pos)); if (d > 260) k.dead = true, k.t = 99, k.act = Act::Down; }
    if (roam < (night() ? 8 : 6) && rng.f() < Step / 26) { // who you meet depends on where you are
        vec3 mid = anySquad(); float a = rng.range(0, 2 * PI), far = rng.range(75, 150); vec3 at = mid + vec3(std::sin(a) * far, 0, std::cos(a) * far); bool seen_ = length(at) > WorldR - 90; for (auto& k : f) seen_ |= k.team != Hostile && length(flat(at - k.pos)) < 50; for (auto& s : places()) seen_ |= length(flat(at - s.at)) < s.r + 20;
        if (!seen_) { int where = regionAt(at); float lv = std::max(6.f, player().level() * rng.range(0.6f, 1.05f)); if (where) lv = std::max(lv, 17.f); int n = 2 + int(rng.next() % 3) + int(squad().size() / 5); float q = rng.f(); if (where == Greenwood) hounds(n + 2, lv, at); else if (where == AshFields) pack(n, lv + 5, at, true); else if (where == SaltFlats && q < 0.5f) { for (int i = 0; i < n + 1; i++) { Fighter& k = foe(3, at + vec3(float(i) * 1.6f, 0, 0), lv); k.home = Spot::Town; k.goal = at; } } else if (night() ? q < 0.65f : q < 0.25f) hounds(n + 1, lv * 0.8f, at); else pack(n, lv, at, lv > 26 && rep[0] > -20); }
    }
    if (siegeTown >= 0) { const Place& p = places()[size_t(townPlace(siegeTown))]; int in_ = 0, held = 0, left = 0; bool you = false; for (auto& k : f) { if (k.siege && k.up()) { left++; if (length(flat(k.pos - p.at)) < p.r + 6) in_++; } if (k.up() && k.armed && !k.npc && k.team != Hostile && length(flat(k.pos - p.at)) < p.r + 14) held++, you |= k.team == Squad; } siegeLeft -= Step; if (in_ >= 3 && !held) fallen += Step; if (fallen > 25) townFalls(); else if (left == 0 || siegeLeft <= 0) { std::string s = std::string(p.name) + (left ? " held out" : " beat off the attack") + (you ? ", with your help" : ""); tellNews(s); say(Event::Say, {}, {}, 0, s); if (you) like(2, 9); for (auto& k : f) k.siege = false; siegeTown = -1; } }
    if (steps % 120 == 0) for (int t = 0; t < Towns; t++) if (owner[townPlace(t)] >= 2) { const Place& p = places()[size_t(townPlace(t))]; bool foes = false, you = false; for (auto& k : f) { foes |= k.team == Hostile && k.up() && k.home == holdKind(t); you |= k.team == Squad && k.up() && length(flat(k.pos - p.at)) < p.r + 10; } if (!foes && you) { townFreed(t); break; } }
    if ((lookWait -= Step) <= 0) { lookWait = 0.7f; for (auto& k : f) if (k.team == Squad && !k.dead) { int cx = int((k.pos.x / WorldR + 1) * 32), cz = int((k.pos.z / WorldR + 1) * 32); for (int j = -4; j <= 4; j++) for (int i = -4; i <= 4; i++) if (i * i + j * j < 17 && cx + i >= 0 && cz + j >= 0 && cx + i < 64 && cz + j < 64) explored[size_t((cz + j) * 64 + cx + i)] = 1; } }
    int keep = me; f.erase(std::remove_if(f.begin(), f.end(), [&](auto& k) { return k.team == Hostile && !k.up() && !k.carried && ((k.looted && k.downFor > 25) || k.dead || k.beast || k.downFor > 240) && k.t > 30; }), f.end()); me = keep;
    // everybody down? then you get robbed, and wake up later
    bool standing = false, alive = false; for (auto& k : f) if (k.team == Squad) { standing |= k.up() || k.caged; alive |= !k.dead; }
    if (!alive) { over = true; say(Event::Say, {}, {}, 0, "Everyone is dead"); return; }
    if (!standing && robbedWait <= 0) { bool people = false, slavers = false; for (auto& k : f) if (k.team == Hostile && k.up() && length(k.pos - player().pos) < 32) people |= !k.beast, slavers |= k.side == 3; if (slavers || (people && rng.f() < 0.35f)) { cats -= cats / 2; robbedWait = 60; capture(); return; } }
    if (!standing) { if (robbedWait <= 0 && cats > 0) { int took = cats * 3 / 5; cats -= took; for (int& g : goods) g /= 2; robbedWait = 60; say(Event::Robbed, player().pos, {}, 0, "They took " + std::to_string(took) + " cats and left you in the dirt"); for (auto& k : f) if (k.team == Hostile && length(k.pos - player().pos) < 30) { k.pos = k.post; k.lastHurt = 99; if (k.home == Spot::Town) k.goal = k.pos = k.pos + normalize(flat(k.pos - player().pos) + vec3(0.1f, 0, 0)) * 45; k.pos.y = ground(k.pos.x, k.pos.z); place(k); place(k); } } }
    robbedWait -= Step;
}
} // namespace wastes
