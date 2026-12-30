// Garage - sound, worked out live. Each cylinder fires a pulse into a pipe that rings and a silencer that muffles it, so
// a three cylinder sounds like one because it fires like one. Motors, tyres, wind and crunching metal are made the same way.
#pragma once
#include "audio.h"
#include "garage_sim.h"
#include <atomic>

namespace garage {
using facet::Sound; using facet::Audio;
struct Noise { uint32_t s = 12345; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(int32_t(s)) * 4.6566e-10f; } };
struct Low { float y = 0; float operator()(float x, float hz) { y += (x - y) * std::min(1.f, hz * 1.4248e-4f); return y; } };           // lets low notes through
struct Ring { float a = 0, b = 0; float operator()(float x, float hz, float q) { float f = std::min(0.9f, hz * 1.4248e-4f); a += f * b; b += f * (x - a - b / q); return b; } }; // rings at one note

struct EngineVoice { // filled in by the game, read by the sound thread
    std::atomic<float> rpm{900}, load{0}, loud{1}, open{0}, boost{0}, inside{0}, volume{0}, speed{0}, wear{1}; std::atomic<int> cylinders{4}, kind{0}, style{0}; // open: how free the exhaust is, 0..1. style, for motors: 0 car, 1 hub, 2 brushed, 3 geared bicycle
    std::atomic<bool> turbo{false}, straight{false};

    void operator()(float* out, int n) {
        const float dt = 1.f / Audio::Rate, R = rpm, L = load, op = open, in = inside, vol = volume * loud; const int c = std::clamp(cylinders.load(), 1, 12), k = kind; float bst = turbo ? boost.load() : 0;
        if (k == Electric) { motor(out, n, vol); return; }
        for (int i = 0; i < n; i++) {
            r_ += (R - r_) * 0.0012f; l_ += (L - l_) * 0.0016f; v_ += (vol - v_) * 0.0012f; b_ += (bst - b_) * 0.0004f; in_ += (in - in_) * 0.0005f; float hz = std::max(1.f, r_) / 60; phase_ += hz / 2 * dt; if (phase_ >= 1) phase_ -= 1; // one turn of phase is two of the crank: every cylinder fires once
            float at = phase_ * float(c); int f = int(at) % c; if (f != fired_) { fired_ = f; bool bank = c == 8 && (f == 1 || f == 2 || f == 4 || f == 7); float miss = wear < 0.45f && noise_() > 0.55f + wear.load() ? 0.25f : 1.f; power_ = (0.26f + 0.74f * std::pow(l_, 0.8f)) * (1 + 0.10f * noise_()) * (c == 8 ? bank ? 1.15f : 0.80f : c == 3 && f == 1 ? 1.12f : 1.f) * miss; kick_ = power_; hiss_ = power_; if (k == Diesel) knock_ = 0.55f + 0.45f * l_; if (l_ < 0.04f && op > 0.35f && r_ > 2600 && noise_() > 0.80f) pop_ = 0.8f + 0.4f * noise_(); }
            kick_ *= 1 - dt * (210 + 90 * hz / 10); hiss_ *= 1 - dt * (380 + hz * 4); knock_ *= 1 - dt * 900; pop_ *= 1 - dt * 260; float white = noise_();
            float pulse = kick_ * (0.80f + 0.20f * white) + hiss_ * white * (0.18f + 0.35f * op) * (0.4f + 0.6f * l_) + pop_ * white * 1.1f; pulse -= dc_(pulse, 14); // the bang leaving the port
            // the pipe: goes down, comes back upside down, a little duller each time
            int d = int(Audio::Rate * (0.0105f + 0.0016f * float(4 - std::min(c, 6)))); float back = pipe_[size_t((w_ - d) & 4095)], back2 = pipe_[size_t((w_ - d / 3) & 4095)]; float wall = dull_(back, 1500 + 2600 * op); pipe_[size_t(w_ & 4095)] = pulse - wall * 0.52f - back2 * 0.16f; float x = pipe_[size_t(w_ & 4095)] + back * 0.45f; w_++;
            float cut = 330 + 520 * op + (900 + 2600 * op) * l_ * std::min(1.f, r_ / 4500); float ex = tail_(tail2_(x, cut), cut * 1.6f); // silencer
            float suck = air_(white * (0.25f + pulse), 260 + r_ * 0.055f, 1.6f) * l_ * l_ * 0.55f, tick = 0; valve_ += hz / 2 * float(c) * 2 * dt; if (valve_ >= 1) { valve_ -= 1; click_ = 0.5f + 0.3f * noise_(); } click_ *= 1 - dt * 1800; tick = top_(click_ * white, 3400, 2.2f) * (0.05f + 0.05f * std::min(1.f, r_ / 3000)) * (1.6f - wear.load() * 0.6f); if (k == Diesel) tick += clat_(knock_ * white, 2300, 3) * 0.55f * (1.1f - 0.5f * l_) + clat2_(knock_ * white, 1150, 3) * 0.35f;
            spool_ += (0.18f + 0.82f * b_ - spool_) * dt * 2.5f; whistle_ += (2400 + 6800 * spool_) * dt; if (whistle_ > 1) whistle_ -= 1; float tb = b_ > 0.01f ? (std::sin(whistle_ * 6.2832f) * 0.020f + hush_(white, 5200, 1.2f) * 0.05f) * spool_ * spool_ * (0.35f + 0.65f * op) : 0; if (was_ - l_ > 0.0004f && b_ > 0.45f && puff_ < 0.05f) puff_ = b_; was_ = l_; puff_ *= 1 - dt * 5.5f; tb += puff_ > 0.03f ? sneeze_(white, 2600 + 1800 * puff_, 1.1f) * puff_ * (0.05f + 0.30f * op) : 0;
            gear_ += speed * 11.5f * dt; if (gear_ > 1) gear_ -= 1; float whine = straight ? (std::sin(gear_ * 6.2832f) + 0.4f * std::sin(gear_ * 12.566f)) * 0.05f * (0.4f + 0.6f * l_) * std::min(1.f, speed / 10) : 0;
            float outside = ex * 1.9f + suck + tick + tb + whine, cabin = cab_(outside, 420) * 1.35f + boom_(ex, 92, 2.5f) * 0.45f + outside * 0.10f; float y = mix(outside, cabin, in_) * (0.55f + 0.45f * l_ + 0.12f * r_ / 6000); out[i] = std::tanh(y * 1.25f) * v_; } }

private:
    void motor(float* out, int n, float vol) { const float dt = 1.f / Audio::Rate, R = rpm, L = load, v = speed, in = inside; const int st = style; for (int i = 0; i < n; i++) { r_ += (R - r_) * 0.0012f; l_ += (L - l_) * 0.0012f; v_ += (vol - v_) * 0.0012f; in_ += (in - in_) * 0.0005f; float white = noise_(), y = 0, hz = r_ / 60, go = std::min(1.f, hz * 0.6f); auto osc = [&](int j, float f, float p = 0) { float& q = o_[j]; q += f * dt; if (q > 1) q -= std::floor(q); return std::sin((q + p) * 6.2832f); };
            if (st == 0) { float e = hz * 24; y = osc(0, e) * 0.030f + osc(1, e * 2) * 0.014f + osc(2, hz * 48 + 7) * 0.010f; y *= 0.35f + 1.1f * l_; y += osc(3, 8000 + 90 * std::sin(o_[0] * 6.28f)) * 0.0035f * l_; y += osc(4, v * 34) * 0.022f * (0.3f + 0.7f * l_); y += air_(white, 700 + v * 22, 2) * 0.016f * std::min(1.f, v / 12); } // inverter song, reduction gear, a little rush
            else if (st == 1) { float e = hz * 23; float rough = 1 + 0.5f * osc(5, hz * 2); y = (osc(0, e) * 0.050f + osc(1, e * 3) * 0.020f + osc(2, e * 5) * 0.010f) * (0.25f + l_) * rough + boom_(white, e + 30, 5) * 0.03f * l_; } // hub: growls near a standstill
            else if (st == 2) { float e = hz * 8; brush_ += e * 6 * dt; if (brush_ > 1) { brush_ -= 1; click_ = 1; } click_ *= 1 - dt * 2600; y = (osc(0, e) * 0.05f + osc(1, e * 2.02f) * 0.04f) * (0.3f + 0.7f * l_) + top_(click_ * white, 2600, 2) * 0.09f * (0.4f + 0.6f * l_) + osc(4, v * 60) * 0.02f; } // brushed motor and a golf buggy axle
            else { float e = hz * 41; y = (osc(0, e) * 0.024f + osc(1, e * 2) * 0.016f) * (0.15f + l_) + (l_ < 0.02f && v > 0.5f ? freewheel(v, white) : 0.f); }
            y *= go; y *= 3.2f; out[i] = std::tanh(mix(y, cab_(y, 1400) * 0.8f, in_)) * v_; } }
    float freewheel(float v, float white) { valve_ += v / 2.1f * 24 / Audio::Rate; if (valve_ > 1) { valve_ -= 1; knock_ = 1; } knock_ *= 1 - 1500.f / Audio::Rate; return clat_(knock_ * white, 4200, 4) * 0.12f; } // the tick of a bicycle rolling
    Noise noise_; float r_ = 900, l_ = 0, v_ = 0, b_ = 0, in_ = 0, phase_ = 0, kick_ = 0, hiss_ = 0, knock_ = 0, pop_ = 0, power_ = 0, valve_ = 0, click_ = 0, whistle_ = 0, spool_ = 0, puff_ = 0, was_ = 0, gear_ = 0, brush_ = 0, o_[8] = {}; int fired_ = -1, w_ = 4096; float pipe_[4096] = {}; Low dc_, dull_, tail_, tail2_, cab_; Ring air_, top_, clat_, clat2_, hush_, sneeze_, boom_;
};

struct RoadVoice { // tyres, wind, squeal and rain
    std::atomic<float> speed{0}, squeal{0}, spin{0}, volume{0}, inside{0}, wet{0}, drag{0.7f}, squeak{0}, open{0}, rough{0}; std::atomic<int> ground{1}; // ground: 0 grass, 1 tarmac
    void operator()(float* out, int n) { const float dt = 1.f / Audio::Rate, vol = volume, in = inside, w = wet, dr = drag, sq_ = squeal, op = open, br = squeak, rg = rough; const int g = ground; float v = speed; for (int i = 0; i < n; i++) { v_ += (v - v_) * 0.0006f; q_ += (sq_ - q_) * 0.0022f; vol_ += (vol - vol_) * 0.001f; in_ += (in - in_) * 0.0005f; b2_ += (br - b2_) * 0.001f; float a = noise_(), b = noise_(), u = v_ / 30, y = 0;
            y += roar_(a, 720 + v_ * 6, 1.1f) * 0.20f * std::min(1.4f, u) * (g ? 1.f : 0.25f); y += rum_(b, 78 + v_, 2.2f) * 0.55f * std::min(1.3f, u) * (g ? 1 + rg : 2.6f); if (!g) y += grit_(a * (b > 0.6f ? 1.f : 0.1f), 2100, 0.8f) * 0.40f * std::min(1.f, u * 1.6f); if (w > 0) y += spray_(a, 3600, 0.7f) * 0.22f * w * std::min(1.5f, u * 1.4f);
            gust_ += (noise_() - gust_) * 0.00006f; float s = std::min(2.f, sq(v_ / 38)) * std::sqrt(dr / 0.7f) * (1 + gust_ * 30); y += wind_(wind2_(a, 260 + v_ * 16), 500 + v_ * 22) * 1.10f * s * (1 + 1.8f * op); 
            if (q_ > 0.01f) { float pitch = 640 + 260 * std::min(1.f, q_) + 40 * wob_(noise_(), 9) * 30; sing_ += pitch * dt; if (sing_ > 1) sing_ -= 1; float saw = 2 * sing_ - 1, t = howl_(saw + 0.5f * a, 980, 5) * 0.16f + howl2_(saw + 0.4f * b, 2250, 6) * 0.07f; y += t * q_ * (1 - 0.75f * w) * (0.75f + 0.25f * a); } if (b2_ > 0.01f) { pad_ += (2350 + 60 * wob2_(noise_(), 14) * 30) * dt; if (pad_ > 1) pad_ -= 1; y += std::sin(pad_ * 6.2832f) * 0.035f * b2_; }
            y = mix(y, cab_(y, 520) * 1.15f + y * 0.16f, in_); out[i] = std::tanh(y * 1.3f) * vol_; } }
private:
    Noise noise_; float v_ = 0, q_ = 0, vol_ = 0, in_ = 0, gust_ = 0, sing_ = 0, b2_ = 0, pad_ = 0; Ring roar_, rum_, grit_, spray_, howl_, howl2_; Low wind_, wind2_, cab_, wob_, wob2_;
};

struct Clips { Sound crunch[3], glass, ratchet, clunk, drop, tap, latch, gun, bump, cone, spark, plug, shut, scrape, bag, whoosh; // short sounds, each built from the notes the thing would ring at
    static Sound metal(float secs, std::initializer_list<float> notes, float decay, float grit, uint32_t seed, float hits = 1) { Noise q; q.s = seed; size_t n = size_t(secs * Audio::Rate); Sound s(n, 0.f); std::vector<Ring> r(notes.size()); float g = 0; Low body; for (size_t i = 0; i < n; i++) { float t = float(i) / Audio::Rate, w = q(); float h = 0; for (int k = 0; k < int(hits); k++) { float at = float(k) * float(k) * 0.011f + 0.017f * float(k); if (t >= at && t < at + 0.003f) h += (1 - 0.6f * float(k) / hits) * w; } g = grit * w * std::exp(-t * decay * 1.6f); float y = body(g, 1800) * 1.3f; size_t k = 0; for (float f : notes) { y += r[k](h + g * 0.10f, f, 24 / (0.3f + decay * 0.12f)) * 0.55f; k++; } s[i] = std::tanh(y * 1.4f) * std::exp(-t * decay * 0.35f); } for (size_t i = 0; i < 400; i++) s[n - 1 - i] *= float(i) / 400; return s; }
    void make() { crunch[0] = metal(1.1f, {92, 171, 318, 640, 1130, 2150}, 5, 1.1f, 77, 9); crunch[1] = metal(0.7f, {140, 260, 510, 980, 1900}, 8, 0.8f, 91, 6); crunch[2] = metal(0.45f, {190, 420, 860, 1700}, 13, 0.55f, 55, 3); glass = shards(); 
        ratchet = Audio::make(0.42f, [q = Noise{}, a = Ring{}, b = Ring{}](float t) mutable { float k = std::fmod(t, 0.052f), e = t < 0.36f ? std::exp(-k * 520) : 0; float w = q() * e; return a(w, 3100, 5) * 0.75f + b(w, 5200, 6) * 0.45f; });
        clunk = metal(0.30f, {210, 480, 1240}, 17, 0.35f, 13, 2); drop = metal(0.55f, {330, 720, 1510, 2890}, 10, 0.25f, 31, 4); tap = Audio::make(0.05f, [](float t) { return 0.35f * std::exp(-t * 130) * std::sin(2 * PI * 1450 * t); }); latch = metal(0.20f, {820, 1900, 3300}, 26, 0.3f, 5, 2);
        gun = Audio::make(0.65f, [q = Noise{}, a = Ring{}, l = Low{}](float t) mutable { float e = std::min(1.f, t * 30) * (t < 0.5f ? 1.f : std::exp(-(t - 0.5f) * 30)), k = std::fmod(t * (38 - 14 * t), 1.f); float w = q(); return (l(w, 2600) * 0.5f + a(k < 0.12f ? w : 0.f, 900, 3) * 1.6f) * e * 0.55f; });
        bump = Audio::make(0.35f, [q = Noise{}, l = Low{}](float t) mutable { float e = std::exp(-t * 16); return e * (0.75f * std::sin(2 * PI * (52 + 38 * std::exp(-t * 26)) * t) + 0.9f * l(q(), 380)); }); cone = Audio::make(0.2f, [q = Noise{}, a = Ring{}](float t) mutable { return a(q() * std::exp(-t * 60), 240, 3) * 1.5f * std::exp(-t * 18); });
        spark = Audio::make(0.18f, [q = Noise{}](float t) mutable { float w = q(); return (w > 0.72f ? w : 0.f) * std::exp(-t * 22) * 0.6f; }); plug = metal(0.22f, {520, 1150}, 24, 0.25f, 19, 2); shut = metal(0.35f, {74, 150, 390}, 15, 0.7f, 23, 2); scrape = Audio::make(0.9f, [q = Noise{}, a = Ring{}, b = Ring{}, g = Low{}](float t) mutable { float w = q() * (0.6f + 8 * std::fabs(g(q(), 30))); return (a(w, 1700, 3) + b(w, 3100, 4)) * 0.30f * std::exp(-t * 2.4f); });
        bag = Audio::make(0.4f, [q = Noise{}, l = Low{}](float t) mutable { return std::min(1.f, t * 900) * std::exp(-t * 17) * (l(q(), 2400) * 1.7f + 0.4f * std::sin(2 * PI * 85 * t)); }); whoosh = Audio::make(0.5f, [q = Noise{}, a = Ring{}](float t) mutable { return a(q(), 300 + 1500 * std::sin(PI * t * 2), 1.4f) * 0.4f * std::sin(PI * t * 2) * std::sin(PI * t * 2); }); }
    static Sound shards() { Noise q; q.s = 4242; size_t n = size_t(1.0f * Audio::Rate); Sound s(n, 0.f); for (int k = 0; k < 46; k++) { float at = k < 8 ? 0.002f * float(k) : 0.03f + 0.85f * std::pow(std::fabs(q()), 1.8f), f = 2600 + 5200 * std::fabs(q()), a = (k < 8 ? 0.30f : 0.10f) * (0.5f + std::fabs(q())), d = 30 + 60 * std::fabs(q()); for (size_t i = size_t(at * Audio::Rate); i < n; i++) { float t = float(i) / Audio::Rate - at; if (t * d > 7) break; s[i] += a * std::exp(-t * d) * std::sin(2 * PI * f * t); } } for (size_t i = 0; i < 6000; i++) s[i] += q() * 0.35f * std::exp(-float(i) / 1300); for (float& x : s) x = std::tanh(x); return s; }
};
} // namespace garage
