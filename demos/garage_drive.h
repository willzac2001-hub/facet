// Garage - the car in motion, worked out a thousand times a second. Four tyres on springs, an engine with a real
// torque curve and turbo lag, a clutch, gears, a differential, brakes that heat up, and air pushing back.
#pragma once
#include "garage_track.h"

namespace garage {
struct Pedals { float steer = 0, gas = 0, brake = 0; bool hand = false, up = false, down = false; };
struct Aids { bool abs = true, traction = true, stability = true, automatic = true; };

struct Car {
    Spec s; Aids aids; bool wetRoad = false;
    struct Wheel { vec3 at; float ks, c, turn = 0, spin = 0, angle = 0, comp = 0, was = 0, slip = 0, slide = 0, load = 0, used = 0, temp = 60; vec3 hit, up; int kind = 0; bool front, down = false; } w[4]; // slip: along, slide: sideways
    vec3 pos, vel, X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1}, om; // axes: right, up, backwards. om: turning rate about each
    float engine = 90, clutchHold = 0, boost = 0, steer = 0, soak = 0, water = 85, oil = 80, torque = 0, burnt = 0, moved = 0, litresHour = 0, throttle = 0, Ix = 400, Iy = 1500, Iz = 1400, time = 0, crash = 0; int gear = 1; bool slipping = true, espOn = false, tcOn = false, absOn = false, reverse = false;
    vec3 gforce; Motor::Point point;

    void fit(const Spec& spec) { // new parts on the same car: keeps moving, so two builds can be compared mid-corner
        s = spec; float a = (1 - s.front) * s.base, b = s.front * s.base; for (int i = 0; i < 4; i++) { Wheel& q = w[i]; bool f = i < 2; q.front = f; q.at = {(i & 1 ? 1.f : -1.f) * (f ? s.trackF : s.trackR) / 2, 0, f ? -a : b}; q.ks = f ? s.kF : s.kR; q.ks = q.ks * s.tyreK / (q.ks + s.tyreK); q.c = f ? s.cF : s.cR; q.load = s.mass * G * (f ? s.front : 1 - s.front) / 2; }
        float L = s.base * 1.55f; Iy = s.mass * (L * L + 3.0f) / 12 * 0.92f; Ix = s.mass * (L * L + 2.0f) / 12 * 0.88f; Iz = s.mass * 0.30f; gear = std::clamp(gear, 1, std::max(1, s.gears)); }
    void place(vec3 p, vec3 dir) { Z = -facet::normalize(vec3(dir.x, 0, dir.z)); Y = {0, 1, 0}; X = facet::cross(Y, Z); pos = p + Y * (s.cg + 0.02f); vel = om = {}; gear = 1; engine = s.motor.idle * PI / 30; slipping = true; boost = 0; steer = 0; reverse = false; clutchHold = 0; for (auto& q : w) { q.spin = q.slip = q.slide = q.comp = q.was = 0; } }
    float speed() const { return -facet::dot(vel, Z); } float rpm() const { return engine * 30 / PI; }
    vec3 out(vec3 v) const { return X * v.x + Y * v.y + Z * v.z; } vec3 in(vec3 v) const { return {facet::dot(v, X), facet::dot(v, Y), facet::dot(v, Z)}; }
    float ratio() const { return (reverse ? -s.gear[1] * 1.05f : s.gear[gear]) * s.final_; }

    void step(float dt, Pedals p, const Track& T) {
        if (!s.drives) p.gas = 0; int n = std::max(1, int(std::ceil(dt / 0.001f))); float h = dt / float(n); vec3 v0 = vel; if (p.up) shift(1); if (p.down) shift(-1); for (int i = 0; i < n; i++) tick(h, p, T); gforce = in((vel - v0) / std::max(dt, 1e-4f)) / G; time += dt; }
    void shift(int d) { if (s.motor.kind == Electric) { if (d < 0 && speed() < 1) reverse = true; if (d > 0) reverse = false; return; } if (reverse && d > 0) { reverse = false; gear = 1; clutchHold = 0.2f; return; } if (gear == 1 && d < 0 && speed() < 1.5f) { reverse = true; clutchHold = 0.2f; return; } int g = std::clamp(gear + d, 1, std::max(1, s.gears)); if (g == gear || reverse) return; if (d < 0 && std::fabs(speed()) / s.radius * s.gear[g] * s.final_ * 30 / PI > s.motor.red + 150) return; gear = g; clutchHold = s.shift; slipping = true; }

private:
    void tick(float dt, const Pedals& p, const Track& T) {
        const Motor& M = s.motor; const bool elec = M.kind == Electric; float v = speed(), av = std::fabs(v); clutchHold = std::max(0.f, clutchHold - dt);
        if (aids.automatic && !elec && clutchHold <= 0 && !reverse && w[0].down) { // pick gears like a sensible driver
            float r = s.gear[gear] * s.final_, now = av / s.radius * r * 30 / PI, up = mix(M.red * 0.36f, M.red * 0.965f, std::pow(p.gas, 1.6f)), dn = mix(M.red * 0.20f, M.red * 0.50f, p.gas * p.gas); if (M.kind == Diesel) { up *= 0.92f; dn *= 1.1f; } if (p.brake > 0.3f) dn = std::max(dn, M.red * 0.34f);
            if (gear < s.gears && now > up && std::fabs(w[0].slip) < 0.3f) { if (now / s.gear[gear] * s.gear[gear + 1] > dn * 1.12f || p.gas > 0.9f) shift(1); } else if (gear > 1 && now < dn && now / s.gear[gear] * s.gear[gear - 1] < up * 0.93f) shift(-1); }
        // ---- steering: less lock at speed, as you would do yourself
        float limit = s.steer * PI / 180, comfy = std::atan(s.base * std::min(1.25f, s.mu(wetRoad) * 1.15f) * G / std::max(av * av, 4.f)) + 0.075f, target = p.steer * std::min(limit, comfy), rate = 2.6f / (1 + av * 0.035f); steer += clamp(target - steer, -rate * dt, rate * dt);
        float tanS = std::tan(steer), R = std::fabs(tanS) > 1e-4f ? s.base / tanS : 1e6f; for (int i = 0; i < 2; i++) w[i].turn = std::atan(s.base / (R - (i ? 1.f : -1.f) * s.trackF / 2)); // inner wheel turns more
        // ---- springs
        vec3 F(0, -s.mass * G, 0), Mo; float omY = om.y; for (auto& q : w) { vec3 a = out(q.at), P = pos + a - Y * s.cg; auto spot = T.at(P.x, P.z); q.kind = spot.kind; float gap = (P.y - spot.height) * Y.y; { float e = 0.12f, hx = T.height(P.x + e, P.z), hz = T.height(P.x, P.z + e); q.up = facet::normalize(vec3((spot.height - hx) / e, 1, (spot.height - hz) / e)); } q.was = q.comp; q.comp = clamp(-gap, -0.35f, 0.16f); q.hit = {P.x, spot.height, P.z}; }
        for (int i = 0; i < 4; i++) { Wheel &q = w[i], &o = w[i ^ 1]; float still = s.mass * G * (q.front ? s.front : 1 - s.front) / 2, speedC = clamp((q.comp - q.was) / dt, -3, 3), cs = q.c * (std::fabs(speedC) > 0.25f ? mix(s.sharp, 1.f, 0.3f) : 1); cs *= speedC > 0 ? 0.75f : 1.25f; float push = still + q.ks * q.comp + cs * clamp(speedC, -1.2f, 1.2f) + (q.front ? s.barF : s.barR) * (q.comp - o.comp); if (q.comp > 0.075f) push += 90000 * (q.comp - 0.075f); push -= q.front ? 0 : 0; q.down = push > 0 && q.comp > -still / q.ks; q.load = q.down ? std::min(push, still * 6) : 0; q.used = 0; }
        // ---- engine
        float r = ratio(), drivenSum = 0, share[4], sq2 = 0; for (int i = 0; i < 4; i++) { share[i] = (w[i].front ? s.share : 1 - s.share) / 2; drivenSum += share[i] * w[i].spin; sq2 += sq(share[i]); }
        float gas = p.gas; if (reverse) gas = std::min(gas, 0.6f); tcOn = false; float worst = 0; for (int i = 0; i < 4; i++) if (share[i] > 0) worst = std::max(worst, w[i].slip * (reverse ? -1.f : 1.f)); if (aids.traction && worst > 0.13f && av > 0.5f) { gas *= clamp(1 - (worst - 0.13f) * 7, 0.05f, 1); tcOn = true; } if (clutchHold > 0 && !s.autoBox) gas = 0; throttle += (gas - throttle) * std::min(1.f, dt / 0.05f);
        float rp = engine * 30 / PI; if (!elec && !reverse && slipping && av < 6 && p.gas > 0.05f) { float top = std::min(M.red * 0.62f, M.turbo ? 3300.f : 4200.f); throttle = std::min(throttle, 1.f); if (rp > top) throttle = std::min(throttle, 0.55f); }
        point = M.look(std::max(rp, 500.f), soak); float want = throttle; if (M.turbo) { float to = want > 0.25f ? smoothstep(0.25f, 0.75f, want) : 0; boost += (to - boost) * std::min(1.f, dt / (to > boost ? std::max(0.04f, M.lag * 2200 / std::max(rp, 800.f)) : 0.16f)); } else boost = 1;
        float full = point.na + (point.torque - point.na) * boost, Te; if (elec) { Te = full * want; if (want < 0.05f) Te = -std::min(M.limitT * 0.22f, av * 14) * (reverse ? -1.f : 1.f); } else { float fr = M.friction(rp) + 0.35e5f * M.e->litres * 1e-3f / (4 * PI); Te = -fr * (1 - want) + full * want; float idle = M.idle * PI / 30; if (engine < idle * 1.06f) Te += (idle - engine) * 2.2f + fr * (1 - want); if (rp > M.red) Te = -fr * 2; if (!M.ok) Te = -fr; } torque = Te;
        float use = std::max(0.f, Te); bool cut = !elec && want < 0.02f && rp > M.idle * 1.4f; float power = cut ? 0 : M.burn(use, std::max(rp, 300.f), std::max(full, 1.f)); if (M.ok) { burnt += power * dt; litresHour += (power / M.joules * 3600 - litresHour) * std::min(1.f, dt * 4); } float heat = use * engine / 1000 / std::max(20.f, M.cool); water += ((85 + 22 * std::max(0.f, heat - 0.55f) - av * 0.05f) - water) * dt * 0.02f; oil += ((80 + 45 * heat) - oil) * dt * 0.01f; soak += ((M.turbo && boost > 0.5f ? 1.f : 0.f) - soak) * dt * (boost > 0.5f ? 0.03f : 0.012f + av * 0.0005f);
        // ---- brakes, with ABS and stability control working on single wheels
        espOn = absOn = false; float brake[4], fade; for (int i = 0; i < 4; i++) { Wheel& q = w[i]; fade = 1 - 0.55f * smoothstep(380 * s.pad, 720 * s.pad, q.temp); brake[i] = p.brake * (q.front ? s.brakeF : s.brakeR) * fade; if (p.hand && !q.front) brake[i] = std::max(brake[i], 1600.f); }
        if (aids.stability && av > 8 && !reverse) { float wantYaw = clamp(-v * std::tan(steer) / (s.base * (1 + av * av / 900)), -s.mu(wetRoad) * G / av, s.mu(wetRoad) * G / av), err = omY - wantYaw; if (std::fabs(err) > 0.10f + 1.2f / av) { espOn = true; float push = std::min(1.f, (std::fabs(err) - 0.08f) * 4) * 1300; bool left = err > 0; bool over = err * omY > 0; int k = over ? (left ? 1 : 0) : (left ? 3 : 2); brake[k] += push; throttle *= 0.985f; } }
        if (aids.abs) for (int i = 0; i < 4; i++) if (w[i].slip * (v < 0 ? -1.f : 1.f) < -0.115f && av > 2 && !(p.hand && !w[i].front)) { float k = clamp(1 + (w[i].slip * (v < 0 ? -1.f : 1.f) + 0.115f) * 14, 0.12f, 1); brake[i] *= k; absOn |= brake[i] > 50 && p.brake > 0.1f; }
        // ---- tyres
        float along[4]; for (int i = 0; i < 4; i++) { Wheel& q = w[i]; along[i] = 0; if (!q.down) { q.slip *= 0.99f; q.slide *= 0.99f; continue; }
            vec3 arm = q.hit - pos, vp = vel + facet::cross(out(om), arm), fw = q.front ? -Z * std::cos(q.turn) + X * std::sin(q.turn) : -Z; fw = facet::normalize(fw - q.up * facet::dot(fw, q.up)); vec3 sd = facet::cross(fw, q.up); float vx = facet::dot(vp, fw), vy = facet::dot(vp, sd), ref = std::fabs(vx);
            q.slip += ((q.spin * s.radius - vx) - ref * q.slip) / 0.22f * dt; q.slide += (-vy - ref * q.slide) / 0.38f * dt; q.slip = clamp(q.slip, -3, 3); q.slide = clamp(q.slide, -1.6f, 1.6f); if (ref < 2) { q.slip *= 1 - dt * (2 - ref) * 3; q.slide *= 1 - dt * (2 - ref) * 3; }
            float grip = s.mu(wetRoad), stiff = 1; if (!q.kind) { grip = 0.52f * s.dirt * (wetRoad ? 0.75f : 1); stiff = 0.45f; } float mu = std::max(0.2f, grip * (1 - 0.13f * (q.load / s.nomF - 1))), N = q.load, cx = 21 * std::sqrt(s.hold) * stiff, cy = 14.5f * s.hold * stiff; float lean = (q.front ? s.camber : s.camber * 0.6f) * PI / 180 * (i & 1 ? -1.f : 1.f);
            float sx = q.slip * cx / mu / 1.12f, sy = (std::tan(q.slide) + lean * 0.05f) * cy / mu, t = std::sqrt(sx * sx + sy * sy) + 1e-6f, f = t < 3 ? t - t * t / 3 + t * t * t / 27 : 1; float past = std::max(0.f, t - 3); f *= 1 - (wetRoad ? 0.24f : 0.16f) * past / (past + 6); q.used = t / 3; float fx = mu * 1.12f * N * f * sx / t, fy = mu * N * f * sy / t; along[i] = fx + s.rolling * N * (q.kind ? 1.f : 6.f) * clamp(vx * 3, -1, 1);
            vec3 force = q.up * N + fw * (fx - s.rolling * N * (q.kind ? 1.f : 6.f) * clamp(vx * 3, -1, 1)) + sd * fy; F += force; Mo += facet::cross(arm, force); }
        // ---- clutch, gears and differential
        bool open = clutchHold > 0 && !elec; float input = drivenSum * r, Ie = M.inertia, I = s.wheelI, drive = 0, J = 0; if (elec) slipping = false; else if (!open && !slipping && engine < M.idle * PI / 30 * 0.95f) slipping = true; const float cap = s.clutch;
        if (open) { slipping = true; engine += Te / Ie * dt; if (gear > 0 && !reverse) engine += (std::max(input, M.idle * PI / 30) - engine) * std::min(1.f, dt / std::max(0.03f, s.shift * 0.35f)); }
        else if (slipping) { float idle = M.idle * PI / 30, bite = clamp((engine - idle * 0.98f) / (idle * (0.6f + 1.5f * p.gas)), 0, 1); if (p.gas < 0.02f && av < 1.5f) bite *= 0.12f; if (p.brake > 0.1f && av < 2) bite = 0; if (av > 5) bite = 1; float diff = engine - input, Tc = cap * bite * (diff > 0 ? 1.f : -1.f), before = diff; drive = Tc * r * (Tc > 0 ? s.eff : 1 / s.eff); engine += (Te - Tc) / Ie * dt; if ((engine - input) * before <= 0 && input > idle * 0.7f && std::fabs(Te) < cap) { slipping = false; } }
        else { drive = Te * r * (Te * r > 0 ? s.eff : 1 / s.eff); J = Ie * r * r; if (!elec && std::fabs(Te) > cap) slipping = true; }
        float side = 0; for (int i = 0; i < 4; i++) side += share[i] * along[i] * s.radius; float A = (drive * sq2 - side) / I / (1 + J * sq2 / I); for (int i = 0; i < 4; i++) { Wheel& q = w[i]; float Tq = share[i] * (drive - J * A) - along[i] * s.radius; if (s.lock > 0 && share[i] > 0) { float dw = w[i ^ 1].spin - q.spin, most = s.pre + s.lock * std::fabs(drive) * share[i]; Tq += clamp(dw * std::min(most * 4, 0.25f * I / dt), -most, most); } if (s.share > 0 && s.share < 1) { float dw = w[(i + 2) % 4].spin - q.spin; Tq += clamp(dw * 60, -500, 500); }
            q.spin += Tq / I * dt; float stop = brake[i] / I * dt; if (std::fabs(q.spin) <= stop) q.spin = 0; else q.spin -= q.spin > 0 ? stop : -stop; q.angle += q.spin * dt; float mass = s.brakeHeat / 2 * (q.front ? 0.62f : 0.38f) * 1.25f; q.temp += (brake[i] * std::fabs(q.spin) * dt / (mass * 460)) - (q.temp - 15) * dt * (0.006f + av * 0.0007f); }
        if (!open && !slipping) { float now = 0; for (int i = 0; i < 4; i++) now += share[i] * w[i].spin; engine = std::max(0.f, now * r); if (reverse && elec) engine = std::fabs(now * r); }
        engine = clamp(engine, 0, (M.red + 900) * PI / 30);
        // ---- air
        float d = 0.5f * Air * av; F -= vel * (0.5f * Air * s.cda * facet::length(vel)); float df = d * av; vec3 fa = -Y * (s.downF * df), ra = -Y * (s.downR * df); F += fa + ra; Mo += facet::cross(out(w[0].at + vec3(-w[0].at.x, 0, 0)), fa) + facet::cross(out(w[2].at + vec3(-w[2].at.x, 0, 0)), ra);
        // ---- if it rolls over, corners of the body touch the ground
        float squash = std::max({w[0].comp, w[1].comp, w[2].comp, w[3].comp}); if (Y.y < 0.9f || squash > 0.08f) for (int i = 0; i < 8; i++) { vec3 a = out({(i & 1 ? 0.8f : -0.8f), (i & 2 ? 0.85f : 0.f) + 0.18f - s.cg + 0.05f, (i & 4 ? s.base * 0.62f + 0.35f : -s.base * 0.62f - 0.35f)}), P = pos + a; float deep = T.height(P.x, P.z) - P.y; if (deep > 0) { vec3 vp = vel + facet::cross(out(om), a); float Fn = std::max(0.f, deep * 160000 - vp.y * 6000); vec3 fr(-vp.x, 0, -vp.z); float l = facet::length(fr); vec3 f = vec3(0, Fn, 0) + (l > 0.01f ? fr / l * std::min(Fn * 0.5f, l * 3000) : vec3()); F += f; Mo += facet::cross(a, f); } }
        // ---- move
        vel += F / s.mass * dt; vec3 m = in(Mo), a(m.x / Ix, m.y / Iy, m.z / Iz); a.x -= (Iz - Iy) * om.y * om.z / Ix; a.y -= (Ix - Iz) * om.z * om.x / Iy; a.z -= (Iy - Ix) * om.x * om.y / Iz; om += a * dt; if (av < 0.4f && p.gas < 0.02f && p.brake > 0.02f) { vel *= 1 - 6 * dt; om *= 1 - 3 * dt; }
        pos += vel * dt; moved += av * dt; vec3 wv = out(om) * dt; X += facet::cross(wv, X); Y += facet::cross(wv, Y); Y = facet::normalize(Y); X = facet::normalize(X - Y * facet::dot(X, Y)); Z = facet::cross(X, Y);
    }
};
} // namespace garage
