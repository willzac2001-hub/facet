#include "world.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdio>

namespace facet {

// ===== shapes to meshes ======================================================
shape::Built shape::build(const std::function<Sample(vec3)>& f, Mesher mesher, float detail, float simplify) {
    Built b;
    Field fd;
    fd.dist = [&](vec3 p) { float d = f(p).d; return d == d ? clamp(d, -1e6f, 1e6f) : 1e6f; };
    fd.material = [&](vec3 p, vec3) { return f(p).m; };
    // Scan a coarse grid for cells the surface could pass through, then again inside what was found.
    AABB box{{-32, -32, -32}, {32, 32, 32}};
    float slope = 1;
    constexpr int N = 48;
    for (int pass = 0; pass < 3; pass++) {
        vec3 size = box.hi - box.lo, cell = size / float(N);
        std::vector<float> d(size_t(N) * N * N);
        auto at = [&](int x, int y, int z) -> float& { return d[size_t(x + N * (y + N * z))]; };
        auto pos = [&](int x, int y, int z) { return box.lo + vec3((x + .5f) * cell.x, (y + .5f) * cell.y, (z + .5f) * cell.z); };
        Jobs::get().parallelFor(N, 1, [&](int z) { for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) at(x, y, z) = fd.dist(pos(x, y, z)); });
        float half = length(cell) * 0.5f;
        slope = 1;
        for (int z = 1; z < N; z++) for (int y = 1; y < N; y++) for (int x = 1; x < N; x++) {
            float v = at(x, y, z); if (std::fabs(v) > half * 6) continue;
            vec3 g((v - at(x - 1, y, z)) / cell.x, (v - at(x, y - 1, z)) / cell.y, (v - at(x, y, z - 1)) / cell.z);
            slope = std::max(slope, std::min(length(g), 12.f));
        }
        AABB n;
        for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) if (at(x, y, z) < half * slope * 1.1f) { vec3 p = pos(x, y, z); n.add(p - cell * 0.5f); n.add(p + cell * 0.5f); }
        if (n.lo.x > n.hi.x) return b; // nothing there
        box = {max(n.lo - cell * 0.5f, {-32, -32, -32}), min(n.hi + cell * 0.5f, {32, 32, 32})};
    }
    b.cropped = std::min({box.lo.x, box.lo.y, box.lo.z}) < -31 || std::max({box.hi.x, box.hi.y, box.hi.z}) > 31;
    fd.lipschitz = slope > 1.02f ? slope * 1.35f : 1.0f;
    MeshSettings s; s.mesher = mesher; s.simplify = simplify;
    int res = int(clamp(detail, 8, 220));
    b.mesh = polygonize(fd, box, res, s, &b.stats);
    vec3 e = box.hi - box.lo;
    b.cell = std::max({e.x, e.y, e.z}) / float(res);
    b.box = b.mesh.vertices.empty() ? AABB{{0, 0, 0}, {0, 0, 0}} : b.mesh.bounds();
    return b;
}

int World::object(const std::string& name, const std::function<shape::Sample(vec3)>& f, Mesher m, float detail, float simplify) {
    auto b = shape::build(f, m, detail, simplify);
    ObjectType t; t.name = name; t.box = b.box;
    if (engine && !b.mesh.indices.empty()) t.mesh = engine->renderer.createMesh(b.mesh);
    types.push_back(std::move(t));
    return int(types.size()) - 1;
}

// ===== running ===============================================================
void World::clearHandlers() { start_.clear(); frame_.clear(); key_.clear(); held_.clear(); click_.clear(); touch_.clear(); timer_.clear(); message_.clear(); }
void World::reset() {
    things.clear(); num.clear(); vec.clear(); obj.clear(); later_.clear(); labels_.clear(); prints_.clear(); flags_.clear();
    for (auto& t : timer_) t.left = -1;
    for (auto& t : touch_) t.now.clear();
    time = dt = 0; frames = 0; hasCam_ = false; ground_ = true; groundColor_ = {0.11f, 0.115f, 0.13f}; groundRough_ = 0.45f; fov_ = 55; nextId_ = 1; rng_ = Rng(1); wantRestart_ = false; depth_ = 0;
    env = {}; env.sunElevation = 32; env.sunAzimuth = 40; env.shadowDistance = 160; env.exposure = 0.75f;
}
void World::start() { reset(); auto s = start_; for (auto& f : s) f(); }

AABB World::boundsOf(const Thing& t) const {
    if (t.type < 0 || t.type >= int(types.size())) return {t.pos, t.pos};
    const AABB& b = types[size_t(t.type)].box;
    return {t.pos + b.lo * t.scale, t.pos + b.hi * t.scale};
}
void World::step(float d) {
    dt = d; time += d; frames++;
    auto frame = frame_; for (auto& f : frame) f();
    if (input) {
        auto held = held_; for (auto& k : held) if (keyDown(k.key)) k.f();
        auto key = key_; for (auto& k : key) if (k.key > 0 && k.key < 512 && input->hit[k.key]) k.f();
        if (input->click[0] && engine && !click_.empty()) { // nearest thing under the mouse
            vec3 o = engine->camera.pos, r = engine->mouseRay(); int hit = 0, type = -1; float best = 1e9f;
            for (auto& t : things) {
                if (t.dead) continue;
                AABB b = boundsOf(t); float t0 = 0, t1 = best;
                for (int i = 0; i < 3; i++) { float k = 1 / (std::fabs(r[i]) < 1e-6f ? 1e-6f : r[i]), a = (b.lo[i] - o[i]) * k, c = (b.hi[i] - o[i]) * k; t0 = std::max(t0, std::min(a, c)); t1 = std::min(t1, std::max(a, c)); }
                if (t0 < t1) { best = t0; hit = t.id; type = t.type; }
            }
            auto click = click_; if (hit) for (auto& c : click) if (c.type == type) c.f(hit);
        }
    }
    for (size_t i = 0; i < timer_.size(); i++) {
        if (timer_[i].left < 0) timer_[i].left = timer_[i].every;
        timer_[i].left -= d;
        if (timer_[i].left <= 0) { timer_[i].left += timer_[i].every; if (timer_[i].left < 0) timer_[i].left = 0; auto f = timer_[i].f; f(); }
    }
    std::vector<Fn> due;
    for (auto& l : later_) if (l.at <= time) due.push_back(l.f);
    later_.erase(std::remove_if(later_.begin(), later_.end(), [&](auto& l) { return l.at <= time; }), later_.end());
    for (auto& f : due) f();

    float floorY = env.water ? -1e9f : 0;
    for (auto& t : things) { // simple motion: velocity, gravity, bouncing off the ground
        t.vel.y -= t.gravity * d; t.pos += t.vel * d; t.rot += t.spin * d;
        if (t.gravity > 0 && ground_ && t.type < int(types.size())) {
            float low = types[size_t(t.type)].box.lo.y * t.scale;
            if (t.pos.y + low < floorY) { t.pos.y = floorY - low; if (t.vel.y < 0) t.vel.y = -t.vel.y * t.bounce; if (std::fabs(t.vel.y) < t.gravity * d * 2) t.vel.y = 0; t.vel.x *= 1 - std::min(1.f, d * 1.5f); t.vel.z *= 1 - std::min(1.f, d * 1.5f); }
        }
    }
    for (size_t k = 0; k < touch_.size(); k++) { // fires once each time two things meet
        std::vector<std::pair<int, int>> now, fresh;
        for (auto& a : things) {
            if (a.dead || a.type != touch_[k].a) continue;
            AABB x = boundsOf(a);
            for (auto& b : things) {
                if (b.dead || b.type != touch_[k].b || a.id == b.id) continue;
                AABB y = boundsOf(b);
                if (x.lo.x < y.hi.x && y.lo.x < x.hi.x && x.lo.y < y.hi.y && y.lo.y < x.hi.y && x.lo.z < y.hi.z && y.lo.z < x.hi.z) now.push_back({a.id, b.id});
            }
        }
        for (auto& p : now) if (std::find(touch_[k].now.begin(), touch_[k].now.end(), p) == touch_[k].now.end()) fresh.push_back(p);
        touch_[k].now = std::move(now);
        auto f = touch_[k].f;
        for (auto& p : fresh) if (exists(p.first) && exists(p.second)) f(p.first, p.second);
    }
    things.erase(std::remove_if(things.begin(), things.end(), [](auto& t) { return t.dead; }), things.end());
    for (auto& p : prints_) p.second -= d;
    prints_.erase(std::remove_if(prints_.begin(), prints_.end(), [](auto& p) { return p.second <= 0; }), prints_.end());
    if (wantRestart_) start();
}

// ===== actions and questions =================================================
Thing* World::find(int id) { // ids only go up, so the list stays sorted
    auto i = std::lower_bound(things.begin(), things.end(), id, [](const Thing& t, int v) { return t.id < v; });
    return i != things.end() && i->id == id && !i->dead ? &*i : nullptr;
}
int World::spawn(int type, vec3 pos, float scale, vec3 color) {
    if (type < 0 || type >= int(types.size()) || things.size() >= 100000) return 0;
    Thing t; t.id = nextId_++; t.type = type; t.pos = pos; t.scale = scale; t.color = color;
    things.push_back(t);
    return t.id;
}
int World::nearest(int type, vec3 p) { int r = 0; float b = 1e30f; for (auto& t : things) if (!t.dead && t.type == type) { float d = length(t.pos - p); if (d < b) b = d, r = t.id; } return r; }
vec3 World::moveInput() const {
    auto k = [&](int a, int b) { return float(keyDown(a) || keyDown(b)); };
    vec3 v(k(GLFW_KEY_D, GLFW_KEY_RIGHT) - k(GLFW_KEY_A, GLFW_KEY_LEFT), 0, k(GLFW_KEY_S, GLFW_KEY_DOWN) - k(GLFW_KEY_W, GLFW_KEY_UP));
    return dot(v, v) > 0 ? normalize(v) : v;
}
vec3 World::mouseOnGround(float h) const {
    if (!engine) return {0, h, 0};
    vec3 o = engine->camera.pos, r = engine->mouseRay();
    if (r.y > -0.01f) r.y = -0.01f;
    return o + r * ((h - o.y) / r.y);
}
void World::setSky(int kind, float clouds) {
    env.clouds = clouds; env.exposure = 0.75f; env.sunTint = {1, 1, 1}; env.planetSize = 0;
    env.sky = kind == 1 ? SkyMode::Space : kind >= 2 ? SkyMode::Gradient : SkyMode::Atmosphere;
    if (kind == 1) { env.zenith = {0.05f, 0.13f, 0.34f}; env.horizon = {0.42f, 0.10f, 0.12f}; env.exposure = 1; env.fogDensity = 0; env.planetDir = {-0.42f, 0.17f, -1}; env.planetSize = 11; }
    if (kind == 2) { env.zenith = {0.010f, 0.012f, 0.032f}; env.horizon = {0.16f, 0.055f, 0.15f}; env.sunIntensity = 0.03f; env.sunTint = {0.5f, 0.65f, 1}; env.exposure = 1.6f; env.bloom = 0.1f; }
    if (kind == 3) { env.zenith = {0.03f, 0.04f, 0.07f}; env.horizon = {0.15f, 0.17f, 0.21f}; env.sunIntensity = 0.45f; }
}
static std::string withNumber(const std::string& s, float n, bool show) {
    if (!show) return s;
    char b[32]; snprintf(b, sizeof b, std::fabs(n - std::round(n)) < 1e-4f ? "%.0f" : "%.2f", double(n));
    return s + b;
}
void World::label(const std::string& slot, const std::string& text, float n, bool show, float x, float y, float size, vec3 c) {
    Label l{slot, withNumber(text, n, show), x, y, size, c};
    for (auto& k : labels_) if (k.slot == slot) { k = l; return; }
    labels_.push_back(l);
}
void World::print(const std::string& t, float n, bool show) {
    std::string s = withNumber(t, n, show);
    log.push_back(s); if (log.size() > 200) log.erase(log.begin(), log.begin() + 100);
    prints_.insert(prints_.begin(), {s, 3.f}); if (prints_.size() > 8) prints_.pop_back();
}
void World::sendMessage(const std::string& n) {
    if (depth_ > 40) { print("Message '" + n + "' keeps sending itself", 0, false); return; }
    depth_++; auto m = message_; for (auto& k : m) if (k.name == n) k.f(); depth_--;
}
uint32_t World::fingerprint() const {
    uint32_t h = 17;
    auto add = [&](float f) { uint32_t u; std::memcpy(&u, &f, 4); h = hash32(h * 31 + u); };
    for (auto& t : things) { add(float(t.id)); add(float(t.type)); for (vec3 v : {t.pos, t.rot, t.color, t.vel}) { add(v.x); add(v.y); add(v.z); } add(t.scale); add(t.glow); }
    for (auto& t : types) for (vec3 v : {t.box.lo, t.box.hi}) { add(v.x); add(v.y); add(v.z); }
    for (auto& [k, v] : num) add(v);
    for (auto& [k, v] : vec) add(v.x + v.y * 3 + v.z * 7);
    for (auto& l : labels_) for (char c : l.slot + l.text) add(c);
    add(camPos_.x + camPos_.y * 3 + camPos_.z * 7); add(env.sunElevation); add(float(env.sky));
    return h;
}

// ===== drawing ===============================================================
void World::draw() {
    if (!engine) return;
    Engine& e = *engine;
    e.env = env;
    e.camera.fov = fov_;
    if (hasCam_) { e.camera.pos = camPos_; e.camera.lookAtPoint(camTarget_); }
    else {
        float y = orbitYaw * PI / 180, p = orbitPitch * PI / 180;
        e.camera.pos = orbitTarget + vec3(std::sin(y) * std::cos(p), std::sin(p), std::cos(y) * std::cos(p)) * orbitDist;
        e.camera.lookAtPoint(orbitTarget);
    }
    if (ground_) {
        if (!groundMesh_ || length(groundMade_ - groundColor_) > 1e-4f || groundMadeRough_ != groundRough_) {
            Material m; m.color = groundMade_ = groundColor_; m.rough = groundMadeRough_ = groundRough_;
            groundMesh_ = e.renderer.createMesh(makePlane(2000, 40, m));
        }
        e.renderer.draw(groundMesh_, Instance{}, false);
    }
    inst_.resize(types.size());
    for (auto& i : inst_) i.clear();
    for (auto& t : things) {
        if (t.dead || t.type >= int(types.size())) continue;
        auto col = [&](vec3 v) { return sdf::rotZ(sdf::rotY(sdf::rotX(v, t.rot.x * PI / 180), t.rot.y * PI / 180), t.rot.z * PI / 180) * t.scale; };
        inst_[size_t(t.type)].push_back(Instance::make(t.pos, col({1, 0, 0}), col({0, 1, 0}), col({0, 0, 1}), t.color, t.glow));
        if (t.lightRadius > 0) e.renderer.light({t.pos, t.lightRadius, t.light, 0.01f});
    }
    for (size_t i = 0; i < types.size(); i++) e.renderer.draw(types[i].mesh, inst_[i].data(), inst_[i].size());
    Renderer& r = e.renderer;
    float k = r.uiScale, X = float(r.viewX()) / k, Y = float(r.viewY()) / k, W = float(r.viewW()) / k, H = float(r.viewH()) / k;
    r.clip(X, Y, W, H);
    for (auto& l : labels_) {
        float s = l.size, w = float(l.text.size()) * 9 * s, x = X + W * l.x - w / 2, y = Y + H * l.y - 9 * s;
        r.text(x + 1.5f * s, y + 1.5f * s, l.text, {0, 0, 0, 0.6f}, s); r.text(x, y, l.text, {l.color, 1}, s);
    }
    for (size_t i = 0; i < prints_.size(); i++) r.text(X + 14, Y + 12 + float(i) * 19, prints_[i].first, {0.4f, 0.85f, 1, std::min(1.f, prints_[i].second)});
    r.clip(0, 0, 0, 0);
}
} // namespace facet
