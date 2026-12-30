#define GLAD_GL_IMPLEMENTATION
#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "font.h"
#include "jobs.h"
#include "renderer.h"
#include <cstdio>
#include <fstream>
#include <sstream>

namespace facet {

struct FrameBlock { // must match common.glsl
    mat4 view, proj, vp, invVP, shadow[4];
    vec4 splits, texel, cam, sun, sunCol, fog, fogCol, water, waterCol, res, clip, quality, skyA, zenith, horizon, planet, post, room[7], sh[9];
};

Quality Quality::preset(int l) {
    Quality q;
    if (l <= 0) { q.renderScale = 0.7f; q.shadowSize = 1024; q.shadowTaps = 4; q.reflectionSteps = 0; q.fogSteps = 12; q.aoSamples = 6; q.skyWidth = 1024; q.cloudSteps = 28; }
    if (l == 1) { q.shadowTaps = 8; q.reflectionSteps = 24; q.fogSteps = 18; q.aoSamples = 8; q.skyWidth = 1536; q.cloudSteps = 36; }
    if (l >= 3) { q.renderScale = 1.4f; q.shadowSize = 4096; q.shadowTaps = 20; q.reflectionSteps = 72; q.fogSteps = 48; q.aoSamples = 20; q.skyWidth = 4096; q.cloudSteps = 72; }
    return q;
}
const char* Quality::name(int l) { static const char* n[] = {"Low", "Medium", "High", "Ultra"}; return n[std::min(std::max(l, 0), 3)]; }

Instance Instance::make(vec3 p, float s, float yaw, vec3 tint, float glow) {
    float c = std::cos(yaw) * s, k = std::sin(yaw) * s;
    return make(p, {c, 0, -k}, {0, s, 0}, {k, 0, c}, tint, glow);
}
Instance Instance::make(vec3 p, vec3 x, vec3 y, vec3 z, vec3 tint, float glow) {
    Instance i;
    i.r0 = {x.x, y.x, z.x, p.x}; i.r1 = {x.y, y.y, z.y, p.y}; i.r2 = {x.z, y.z, z.z, p.z};
    i.tint = packColor(tint, glow);
    i.phase = float(hash3i(int(p.x * 16), int(p.y * 16), int(p.z * 16)) & 1023) / 1024.f;
    return i;
}

Mesh::~Mesh() { if (vao) { glDeleteVertexArrays(1, &vao); glDeleteBuffers(1, &vbo); glDeleteBuffers(1, &ibo); } }

// ===== shaders ===============================================================
static bool readFile(const std::string& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream s; s << f.rdbuf(); out = s.str();
    return true;
}
bool Renderer::build(const char* name, const char* file, const char* defines, bool full, bool gs) {
    std::string common, src, shadow, bend;
    if (!readFile(dir_ + "/common.glsl", common) || !readFile(dir_ + "/" + file, src) || !readFile(dir_ + "/shadow.glsl", shadow) || !readFile(dir_ + "/bend.glsl", bend)) { error = "Cannot read shaders in " + dir_; return false; }
    if (size_t p = src.find("#include shadow"); p != std::string::npos) src.replace(p, 15, shadow);
    for (size_t p; (p = src.find("#include bend")) != std::string::npos;) src.replace(p, 13, bend);
    unsigned id = glCreateProgram();
    bool ok = true;
    auto stage = [&](GLenum type, std::string def) {
        std::string head = "#version 330 core\n" + def + defines;
        const char* parts[] = {head.c_str(), "\n#line 1 1\n", common.c_str(), "\n#line 1 2\n", src.c_str()};
        unsigned s = glCreateShader(type);
        glShaderSource(s, 5, parts, nullptr);
        glCompileShader(s);
        int st = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &st);
        if (!st) { char log[4096]; glGetShaderInfoLog(s, sizeof log, nullptr, log); error = std::string(file) + " (" + name + "):\n" + log; ok = false; }
        glAttachShader(id, s); glDeleteShader(s);
    };
    stage(GL_VERTEX_SHADER, full ? "#define VS_FULLSCREEN\n" : "#define VS\n");
    if (gs) stage(GL_GEOMETRY_SHADER, "#define GS\n");
    stage(GL_FRAGMENT_SHADER, "#define FS\n");
    if (ok) {
        glLinkProgram(id);
        int st = 0; glGetProgramiv(id, GL_LINK_STATUS, &st);
        if (!st) { char log[4096]; glGetProgramInfoLog(id, sizeof log, nullptr, log); error = std::string(file) + " link: " + log; ok = false; }
    }
    if (!ok) { glDeleteProgram(id); fprintf(stderr, "%s\n", error.c_str()); return false; }
    unsigned b = glGetUniformBlockIndex(id, "Frame");
    if (b != GL_INVALID_INDEX) glUniformBlockBinding(id, b, 0);
    Program& p = prog_[name];
    if (p.id) glDeleteProgram(p.id);
    p = {id, {}};
    return true;
}
bool Renderer::reloadShaders() { // a broken edit keeps the last working version running
    error.clear();
    bool ok = true;
    auto b = [&](const char* n, const char* f, const char* d, bool full, bool gs = false) { ok &= build(n, f, d, full, gs); };
    b("gbuffer", "gbuffer.glsl", "", false);
    b("dissolve", "gbuffer.glsl", "#define FADE\n", false);
    b("wire", "gbuffer.glsl", "#define WIRE\n", false, true);
    b("depth", "gbuffer.glsl", "#define DEPTH_ONLY\n", false);
    b("atmo", "sky.glsl", "#define PASS 0\n", true);
    b("sky", "sky.glsl", "#define PASS 1\n", true);
    b("ao", "ao.glsl", "#define PASS 0\n", true);
    b("aoblur", "ao.glsl", "#define PASS 1\n", true);
    b("lighting", "lighting.glsl", "", true);
    b("light", "light.glsl", "", false);
    b("fog", "fog.glsl", "", true);
    b("reflect", "composite.glsl", "#define PASS 0\n", true);
    b("composite", "composite.glsl", "#define PASS 1\n", true);
    b("down", "bloom.glsl", "#define PASS 0\n", true);
    b("up", "bloom.glsl", "#define PASS 1\n", true);
    b("tone", "post.glsl", "#define PASS 0\n", true);
    b("fxaa", "post.glsl", "#define PASS 1\n", true);
    b("glow", "glow.glsl", "", false);
    b("glass", "glass.glsl", "", false);
    b("text", "text.glsl", "", false);
    skyKey_.clear();
    return ok;
}
int Renderer::Program::at(const char* n) { auto it = loc.find(n); if (it == loc.end()) it = loc.emplace(n, glGetUniformLocation(id, n)).first; return it->second; }
Renderer::Program& Renderer::use(const char* n) { cur_ = &prog_[n]; glUseProgram(cur_->id); return *cur_; }
void Renderer::bind(int unit, const char* s, unsigned tex, unsigned target) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(target, tex); glUniform1i(cur_->at(s), unit); }
void Renderer::fullscreen() { glBindVertexArray(emptyVao_); glDrawArrays(GL_TRIANGLES, 0, 3); }
void Renderer::pass(const Target& t) { glBindFramebuffer(GL_FRAMEBUFFER, t.fbo); glViewport(0, 0, t.w, t.h); }

// ===== setup =================================================================
static unsigned makeTex(int w, int h, GLenum fmt, bool linear, int levels = 1) {
    unsigned t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    bool depth = fmt == GL_DEPTH_COMPONENT24;
    glTexImage2D(GL_TEXTURE_2D, 0, GLint(fmt), w, h, 0, depth ? GL_DEPTH_COMPONENT : GL_RGBA, depth ? GL_UNSIGNED_INT : GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
bool Renderer::init(const std::string& dir) {
    if (!gladLoadGL(glfwGetProcAddress)) { error = "OpenGL 3.3 is not available"; return false; }
    dir_ = dir;
    glGenVertexArrays(1, &emptyVao_);
    glGenBuffers(1, &frameUbo_); glGenBuffers(1, &instVbo_);
    glGenFramebuffers(1, &skyFbo_); glGenFramebuffers(1, &shadowFbo_);
    // font
    std::vector<uint8_t> px(size_t(kFontW) * 32 * kFontH * 18); // small letters on top, double size below
    for (int b = 0; b < 2; b++) {
        int W = kFontW * 16 * (b + 1), n = 0;
        for (const char* c = b ? kFontHex2 : kFontHex; *c; c++, n++) px[size_t(n / W + (b ? kFontH * 6 : 0)) * kFontW * 32 + n % W] = uint8_t((*c <= '9' ? *c - '0' : *c - 'a' + 10) * 17);
    }
    glGenTextures(1, &fontTex_); glBindTexture(GL_TEXTURE_2D, fontTex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kFontW * 32, kFontH * 18, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D); glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, -0.35f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 2);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenVertexArrays(1, &textVao_); glGenBuffers(1, &textVbo_);
    glBindVertexArray(textVao_); glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
    for (int i = 0; i < 3; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, GL_FLOAT, 0, 48, (void*)(size_t(i) * 16)); }
    glGenVertexArrays(1, &glowVao_); glGenBuffers(1, &glowVbo_);
    glBindVertexArray(glowVao_); glBindBuffer(GL_ARRAY_BUFFER, glowVbo_);
    const int gs[3] = {3, 2, 3}, go[3] = {0, 12, 20};
    for (int i = 0; i < 3; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, gs[i], GL_FLOAT, 0, 32, (void*)size_t(go[i])); }
    // light volumes
    sphere_ = createMesh(makeIcosphere(2, 1, {}));
    glGenVertexArrays(1, &lightVao_); glGenBuffers(1, &lightVbo_);
    glBindVertexArray(lightVao_); glBindBuffer(GL_ARRAY_BUFFER, sphere_->vbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sphere_->ibo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(Vertex), nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, lightVbo_);
    for (int i = 0; i < 3; i++) { glEnableVertexAttribArray(4 + i); glVertexAttribPointer(4 + i, 4, GL_FLOAT, 0, 48, (void*)(size_t(i) * 16)); glVertexAttribDivisor(4 + i, 1); }
    glBindVertexArray(0);
    setQuality(q_);
    return reloadShaders();
}
void Renderer::setQuality(const Quality& q) {
    q_ = q;
    if (shadowTex_) glDeleteTextures(1, &shadowTex_);
    glGenTextures(1, &shadowTex_); glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTex_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, q.shadowSize, q.shadowSize, 4, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float one[4] = {1, 1, 1, 1}; glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, one);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    shadowReset_ = true;
    skyKey_.clear();
    if (winW_) makeTargets();
}
std::string Renderer::card() const { auto s = reinterpret_cast<const char*>(glGetString(GL_RENDERER)); return s ? s : ""; }
void Renderer::freeTargets() {
    auto kill = [](Target& t) { if (!t.fbo) return; glDeleteFramebuffers(1, &t.fbo); glDeleteTextures(int(t.tex.size()), t.tex.data()); t = {}; };
    for (Target* t : {&gbuf_, &ao_[0], &ao_[1], &hdr_[0], &hdr_[1], &fog_, &refl_, &ldr_}) kill(*t);
    for (auto& t : bloom_) kill(t);
    bloom_.clear();
    if (depthTex_) glDeleteTextures(1, &depthTex_);
    depthTex_ = 0;
}
void Renderer::makeTargets() {
    freeTargets();
    w_ = std::max(16, int(vw_ * q_.renderScale)); h_ = std::max(16, int(vh_ * q_.renderScale));
    auto make = [](int w, int h, std::vector<GLenum> fmts, bool linear) {
        Target t; t.w = std::max(1, w); t.h = std::max(1, h);
        glGenFramebuffers(1, &t.fbo); glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        std::vector<GLenum> bufs;
        for (size_t i = 0; i < fmts.size(); i++) {
            t.tex.push_back(makeTex(t.w, t.h, fmts[i], linear));
            glFramebufferTexture2D(GL_FRAMEBUFFER, GLenum(GL_COLOR_ATTACHMENT0 + i), GL_TEXTURE_2D, t.tex[i], 0);
            bufs.push_back(GLenum(GL_COLOR_ATTACHMENT0 + i));
        }
        glDrawBuffers(int(bufs.size()), bufs.data());
        return t;
    };
    depthTex_ = makeTex(w_, h_, GL_DEPTH_COMPONENT24, false);
    gbuf_ = make(w_, h_, {GL_RGBA8, GL_RGBA8}, false);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTex_, 0);
    for (auto& t : ao_) t = make(w_ / 2, h_ / 2, {GL_R8}, true);
    for (auto& t : hdr_) t = make(w_, h_, {GL_R11F_G11F_B10F}, true);
    fog_ = make(w_ / 2, h_ / 2, {GL_RGBA16F}, true);
    refl_ = make(w_ / 2, h_ / 2, {GL_RGBA16F}, true);
    ldr_ = make(w_, h_, {GL_RGBA8}, true);
    for (int w = w_ / 2, h = h_ / 2; w > 8 && h > 8 && bloom_.size() < 7; w /= 2, h /= 2) bloom_.push_back(make(w, h, {GL_R11F_G11F_B10F}, true));
}
void Renderer::resize(int w, int h) {
    if (w <= 0 || h <= 0) return;
    int v[4] = {0, 0, w, h};
    if (wantV_[2] > 0) { v[0] = std::clamp(wantV_[0], 0, w - 1); v[1] = std::clamp(wantV_[1], 0, h - 1); v[2] = std::clamp(wantV_[2], 1, w - v[0]); v[3] = std::clamp(wantV_[3], 1, h - v[1]); }
    bool same = v[2] == vw_ && v[3] == vh_ && winW_;
    winW_ = w; winH_ = h; vx_ = v[0]; vy_ = v[1]; vw_ = v[2]; vh_ = v[3];
    if (!same) makeTargets();
}
void Renderer::shutdown() { freeTargets(); sphere_.reset(); for (auto& [k, p] : prog_) glDeleteProgram(p.id); prog_.clear(); }

MeshRef Renderer::createMesh(const std::vector<const MeshData*>& lods) {
    auto m = std::make_shared<Mesh>();
    size_t nv = 0, ni = 0;
    for (auto* l : lods) { nv += l->vertices.size(); ni += l->indices.size(); }
    if (!ni) return nullptr;
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    v.reserve(nv); idx.reserve(ni);
    AABB b = lods[0]->bounds();
    m->center = b.center();
    for (auto& k : lods[0]->vertices) m->radius = std::max(m->radius, length(k.p - m->center));
    for (auto* l : lods) {
        uint32_t base = uint32_t(v.size());
        m->lods.push_back({uint32_t(idx.size()), uint32_t(l->indices.size())});
        v.insert(v.end(), l->vertices.begin(), l->vertices.end());
        for (uint32_t i : l->indices) idx.push_back(i + base);
    }
    glGenVertexArrays(1, &m->vao); glGenBuffers(1, &m->vbo); glGenBuffers(1, &m->ibo);
    glBindVertexArray(m->vao);
    glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(Vertex)), v.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m->ibo);
    if (nv < 65536) { // half the index memory whenever it fits
        std::vector<uint16_t> s(idx.begin(), idx.end());
        m->indexType = GL_UNSIGNED_SHORT;
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(s.size() * 2), s.data(), GL_STATIC_DRAW);
    } else {
        m->indexType = GL_UNSIGNED_INT;
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
    }
    for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glVertexAttribPointer(1, 4, GL_INT_2_10_10_10_REV, GL_TRUE, sizeof(Vertex), (void*)12);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)16);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)20);
    for (int i = 4; i < 9; i++) { glEnableVertexAttribArray(i); glVertexAttribDivisor(i, 1); }
    glBindVertexArray(0);
    return m;
}

// ===== queueing ==============================================================
void Renderer::draw(const MeshRef& m, const Instance* inst, size_t n, bool sh) { if (m && n) items_.push_back({m.get(), inst, 0, n, sh, bending}); }
void Renderer::draw(const MeshRef& m, const Instance& i, bool sh) { if (m) { items_.push_back({m.get(), nullptr, singles_.size(), 1, sh, bending}); singles_.push_back(i); } }
void Renderer::bendData(int x, int y, int z, const float* d) {
    if (!bendTex_) { glGenTextures(1, &bendTex_); glBindTexture(GL_TEXTURE_3D, bendTex_); for (GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_3D, k, GL_LINEAR); for (GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, k, GL_CLAMP_TO_EDGE); }
    glBindTexture(GL_TEXTURE_3D, bendTex_); if (bendN_[0] != x || bendN_[1] != y || bendN_[2] != z) { glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16F, x, y, z, 0, GL_RGBA, GL_FLOAT, d); bendN_[0] = x; bendN_[1] = y; bendN_[2] = z; } else glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, x, y, z, GL_RGBA, GL_FLOAT, d);
}
void Renderer::bendFrame(vec3 o, vec3 X, vec3 Y, vec3 Z, vec3 lo, vec3 hi) { bendAxis_[0] = {X, -dot(X, o)}; bendAxis_[1] = {Y, -dot(Y, o)}; bendAxis_[2] = {Z, -dot(Z, o)}; bendLo_ = lo; bendHi_ = hi; }
void Renderer::bindBend() { // for the shader in use
    glUniform1i(cur_->at("uBend"), 0); if (!bendTex_) { const float none[4] = {}; bendData(1, 1, 1, none); } bind(9, "tBend", bendTex_, GL_TEXTURE_3D); glActiveTexture(GL_TEXTURE0); const char* n[] = {"uCarX", "uCarY", "uCarZ"}; for (int i = 0; i < 3; i++) glUniform4f(cur_->at(n[i]), bendAxis_[i].x, bendAxis_[i].y, bendAxis_[i].z, bendAxis_[i].w); glUniform3f(cur_->at("uBendLo"), bendLo_.x, bendLo_.y, bendLo_.z); glUniform3f(cur_->at("uBendHi"), bendHi_.x, bendHi_.y, bendHi_.z);
}
void Renderer::glowQuad(const vec3 (&p)[4], const vec3 (&c)[4], const vec2 (&uv)[4]) {
    for (int i : {0, 1, 2, 0, 2, 3}) glow_.insert(glow_.end(), {p[i].x, p[i].y, p[i].z, uv[i].x, uv[i].y, c[i].x, c[i].y, c[i].z});
}
void Renderer::glowLine(vec3 a, vec3 b, float w, vec3 c, vec3 eye) { // a strip that always faces the camera, with round ends
    vec3 d = normalize(b - a), sa = normalize(cross(d, eye - a)) * w, sb = normalize(cross(d, eye - b)) * w, e = d * w;
    glowQuad({a - sa, a + sa, b + sb, b - sb}, {c, c, c, c}, {{-1, 0}, {1, 0}, {1, 0}, {-1, 0}});
    glowQuad({a - e - sa, a - e + sa, a + sa, a - sa}, {c, c, c, c}, {{-1, -1}, {1, -1}, {1, 0}, {-1, 0}});
    glowQuad({b - sb, b + sb, b + e + sb, b + e - sb}, {c, c, c, c}, {{-1, 0}, {1, 0}, {1, 1}, {-1, 1}});
}
void Renderer::glowSprite(vec3 p, float s, vec3 c, vec3 eye) {
    vec3 f = normalize(eye - p), x = normalize(cross(std::fabs(f.y) > 0.99f ? vec3(1, 0, 0) : vec3(0, 1, 0), f)) * s, y = cross(f, x);
    glowQuad({p - x - y, p + x - y, p + x + y, p - x + y}, {c, c, c, c}, {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}});
}
void Renderer::quad2D(const float (&p)[4][2], const float (&uv)[4][2], vec4 c, vec4 b) {
    for (int i : {0, 1, 2, 0, 2, 3}) text_.insert(text_.end(), {p[i][0], p[i][1], uv[i][0], uv[i][1], c.x, c.y, c.z, c.w, b.x, b.y, b.z, b.w});
}
void Renderer::rect(float x, float y, float w, float h, vec4 c, float round, float soft) {
    float k = uiScale, hx = w * k / 2, hy = h * k / 2, e = soft * k * 0.5f + 0.5f, cx = x * k + hx, cy = y * k + hy, X = hx + e, Y = hy + e;
    if (!round && soft == 1) { cx = std::round(x * k) + std::round(w * k) / 2; cy = std::round(y * k) + std::round(h * k) / 2; hx = std::round(w * k) / 2; hy = std::round(h * k) / 2; X = hx + e; Y = hy + e; } // crisp edges
    quad2D({{cx - X, cy - Y}, {cx + X, cy - Y}, {cx + X, cy + Y}, {cx - X, cy + Y}}, {{-X, -Y}, {X, -Y}, {X, Y}, {-X, Y}}, c, {hx, hy, std::min(round * k, std::min(hx, hy)), soft == 1 ? 1 : soft * k});
}
void Renderer::line(float x0, float y0, float x1, float y1, float w, vec4 c) {
    float k = uiScale; x0 *= k; y0 *= k; x1 *= k; y1 *= k; w *= k * 0.5f;
    float dx = x1 - x0, dy = y1 - y0, l = std::sqrt(dx * dx + dy * dy); if (l < 1e-4f) return;
    dx /= l; dy /= l;
    float X = l / 2 + w + 1, Y = w + 1, cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    auto P = [&](float a, float b, int i) { return i ? cy + dy * a + dx * b : cx + dx * a - dy * b; };
    quad2D({{P(-X, -Y, 0), P(-X, -Y, 1)}, {P(X, -Y, 0), P(X, -Y, 1)}, {P(X, Y, 0), P(X, Y, 1)}, {P(-X, Y, 0), P(-X, Y, 1)}}, {{-X, -Y}, {X, -Y}, {X, Y}, {-X, Y}}, c, {l / 2 + w, w, w, 1});
}
void Renderer::clip(float x, float y, float w, float h) {
    float k = uiScale;
    if (w <= 0) clips_.push_back({text_.size(), 0, 0, 1 << 20, 1 << 20});
    else clips_.push_back({text_.size(), int(x * k), int(y * k), int(w * k), std::max(0, int(h * k))});
}
void Renderer::setViewport(int x, int y, int w, int h) { wantV_[0] = x; wantV_[1] = y; wantV_[2] = w; wantV_[3] = h; resize(winW_, winH_); }
void Renderer::text(float x, float y, const std::string& s, vec4 c, float size) {
    float k = size * uiScale; x *= uiScale; y *= uiScale;
    if (std::fabs(k - 1) < 0.02f) { x = std::round(x); y = std::round(y); }
    bool big = std::fabs(k - 1) >= 0.02f; // a second, larger set of letters keeps scaled text sharp
    const float TW = kFontW * 32, TH = kFontH * 18, cw = kFontW * (big ? 2.f : 1.f), ch = kFontH * (big ? 2.f : 1.f), top = big ? kFontH * 6.f : 0;
    float x0 = x;
    for (char q : s) {
        if (q == '\n') { x = x0; y += kFontH * k; continue; }
        int g = (q < 32 || q > 126 ? '?' : q) - 32;
        if (g) {
            float u = float(g % 16) * cw, v = top + float(g / 16) * ch, w = kFontW * k, h = kFontH * k;
            quad2D({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}, {{u / TW, v / TH}, {(u + cw) / TW, v / TH}, {(u + cw) / TW, (v + ch) / TH}, {u / TW, (v + ch) / TH}}, c, {});
        }
        x += kFontW * k;
    }
}

// ===== culling: every copy is tested and given its own level of detail ========
void Renderer::cull(View& v, const mat4& vp, bool shadow, vec3 eye, float pixelScale) {
    Frustum f = Frustum::from(vp, shadow);
    std::vector<std::pair<float, Batch>> sorted;
    for (auto& it : items_) {
        if (shadow && !it.shadows) continue;
        const Mesh& m = *it.mesh;
        const Instance* src = it.inst ? it.inst : &singles_[it.single];
        int nl = int(m.lods.size());
        constexpr size_t block = 2048;
        size_t blocks = (it.count + block - 1) / block;
        const float finer = detail * m.detail, limit[] = {160 / finer, 55 / finer, 18 / finer}; std::vector<std::vector<Instance>> out(blocks * nl * 2); // the second half is dissolving between two levels
        std::vector<float> nearest(blocks, 1e30f);
        Jobs::get().parallelFor(int(blocks), 1, [&](int b) {
            for (size_t i = b * block, e = std::min(it.count, i + block); i < e; i++) {
                const Instance& n = src[i];
                float s = std::sqrt(std::max({n.r0.x * n.r0.x + n.r1.x * n.r1.x + n.r2.x * n.r2.x, n.r0.y * n.r0.y + n.r1.y * n.r1.y + n.r2.y * n.r2.y, n.r0.z * n.r0.z + n.r1.z * n.r1.z + n.r2.z * n.r2.z}));
                vec3 c(dot(n.r0.xyz(), m.center) + n.r0.w, dot(n.r1.xyz(), m.center) + n.r1.w, dot(n.r2.xyz(), m.center) + n.r2.w);
                float r = m.radius * s;
                if (!f.sphere(c, r)) continue;
                float d = std::max(0.01f, length(c - eye) - r), px = r / d * pixelScale; // rough radius in pixels
                if (px < (shadow ? 1.6f : 0.6f)) continue;
                int l = px > limit[0] ? 0 : px > limit[1] ? 1 : px > limit[2] ? 2 : 3;
                if (shadow) l += nl > 3 ? 2 : 1;
                auto to = [&](int k, bool fading) -> std::vector<Instance>& { return out[(size_t(b) * nl + size_t(std::min(k, nl - 1))) * 2 + fading]; };
                if (n.phase >= 1 && !shadow) to(l, true).push_back(n); // somebody else is dissolving it
                else if (float t = shadow || l >= nl - 1 ? 1.f : (px / limit[l] - 1) / 0.09f; t < 1) { Instance a = n, c = n; a.fade(std::max(t, 0.03f)); c.fade(std::max(t, 0.03f), true); to(l, true).push_back(a); to(l + 1, true).push_back(c); }
                else to(l, false).push_back(n);
                nearest[b] = std::min(nearest[b], d);
            }
        });
        float dist = 1e30f; for (float d : nearest) dist = std::min(dist, d);
        for (int l = 0; l < nl; l++) for (int fading = 0; fading < 2; fading++) {
            size_t first = stream_.size();
            for (size_t b = 0; b < blocks; b++) { auto& o = out[(b * nl + l) * 2 + fading]; stream_.insert(stream_.end(), o.begin(), o.end()); }
            size_t n = stream_.size() - first;
            if (!n) continue;
            sorted.push_back({dist + l * 1e-3f, {&m, l, first, n, fading > 0, it.bend}});
            (shadow ? stats.shadowTriangles : stats.triangles) += n * m.lods[l].count / 3;
            if (!shadow) stats.instances += n;
        }
        if (!shadow) stats.instancesTotal += it.count;
    }
    std::sort(sorted.begin(), sorted.end(), [](auto& a, auto& b) { return a.first < b.first; }); // near first, so far pixels fail the depth test early
    for (auto& s : sorted) v.batches.push_back(s.second);
}
void Renderer::drawView(const View& v, bool fading) {
    glBindBuffer(GL_ARRAY_BUFFER, instVbo_); int bend = 0; bindBend();
    for (auto& b : v.batches) {
        if (b.fading != fading) continue;
        if (b.bend != bend) { bend = b.bend; glUniform1i(cur_->at("uBend"), bend); }
        glBindVertexArray(b.mesh->vao);
        size_t o = b.first * sizeof(Instance);
        for (int i = 0; i < 3; i++) glVertexAttribPointer(4 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), (void*)(o + size_t(i) * 16));
        glVertexAttribPointer(7, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Instance), (void*)(o + 48));
        glVertexAttribPointer(8, 1, GL_FLOAT, GL_FALSE, sizeof(Instance), (void*)(o + 52));
        auto& l = b.mesh->lods[b.lod];
        size_t isz = b.mesh->indexType == GL_UNSIGNED_SHORT ? 2 : 4;
        glDrawElementsInstanced(GL_TRIANGLES, int(l.count), b.mesh->indexType, (void*)(l.offset * isz), int(b.count));
        stats.drawCalls++;
    }
}

// ===== sky ===================================================================
static vec3 sunTransmittance(vec3 s) { // same model as sky.glsl, for the light that reaches the ground
    const float Rg = 6371e3f, Rt = 6471e3f;
    vec3 p(0, Rg + 60, 0);
    float b = dot(p, s), c = dot(p, p);
    if (b < 0 && b * b - c + Rg * Rg > 0) return {};
    float t = (-b + std::sqrt(b * b - c + Rt * Rt)) / 32, r = 0, m = 0, o = 0;
    for (int i = 0; i < 32; i++) { float h = length(p + s * t * (i + 0.5f)) - Rg; r += std::exp(-h / 8000) * t; m += std::exp(-h / 1200) * t; o += std::max(0.f, 1 - std::fabs(h - 25e3f) / 15e3f) * t; }
    auto e = [&](float br, float bo) { return std::exp(-(br * r + 6e-6f * 1.1f * m + bo * o)); };
    return {e(5.5e-6f, 0.65e-6f), e(13e-6f, 1.88e-6f), e(22.4e-6f, 0.085e-6f)};
}
void Renderer::bakeSky(const Environment& e) {
    char key[512];
    snprintf(key, sizeof key, "%d %g %g %g %g %g %g %g %g %g %g %g", int(e.sky), e.skyOverFrames ? std::round(e.sunElevation) : e.sunElevation, e.skyOverFrames ? std::round(e.sunAzimuth) : e.sunAzimuth, e.clouds, e.cloudSeed, e.skyOverFrames ? std::round(e.skyBrightness * 80) / 80 : e.skyBrightness, e.zenith.x, e.zenith.y, e.zenith.z, e.horizon.x, e.horizon.y, e.horizon.z);
    int W = q_.skyWidth, H = W / 2;
    auto newSky = [&] { unsigned t = makeTex(W, H, GL_RGBA16F, true, 2); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); return t; };
    auto air = [&] {
        if (!atmoTex_) { atmoTex_ = makeTex(256, 256, GL_RGBA16F, true); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); }
        glBindFramebuffer(GL_FRAMEBUFFER, skyFbo_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, atmoTex_, 0); glViewport(0, 0, 256, 256); use("atmo"); fullscreen();
    };
    auto strips = [&](unsigned tex, int from, int to, int of) { // in strips, so slow GPUs never hit the driver's timeout
        glBindFramebuffer(GL_FRAMEBUFFER, skyFbo_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glViewport(0, 0, W, H); use("sky"); bind(0, "tAtmo", atmoTex_); glUniform1i(cur_->at("uCloudSteps"), q_.cloudSteps); glEnable(GL_SCISSOR_TEST);
        for (int i = from; i < to; i++) { glScissor(0, H * i / of, W, H * (i + 1) / of - H * i / of); fullscreen(); glFlush(); }
        glDisable(GL_SCISSOR_TEST);
    };
    if (bakeRow_ >= 0 && (nextW_ != W || skyKey_.empty())) bakeRow_ = -1;
    if (skyKey_ == key && bakeRow_ < 0) return;
    if (e.skyOverFrames && !skyKey_.empty()) {
        constexpr int Rows = 32;
        if (bakeRow_ < 0) { if (nextSky_ && nextW_ != W) { glDeleteTextures(1, &nextSky_); nextSky_ = 0; } if (!nextSky_) nextSky_ = newSky(); nextW_ = W; nextKey_ = key; bakeRow_ = 0; air(); return; }
        strips(nextSky_, bakeRow_, bakeRow_ + 1, Rows); if (++bakeRow_ < Rows) return;
        std::swap(skyTex_, nextSky_); skyKey_ = nextKey_; bakeRow_ = -1; finishSky(W); return;
    }
    skyKey_ = key; bakeRow_ = -1;
    if (skyTex_) glDeleteTextures(1, &skyTex_);
    skyTex_ = newSky(); air(); strips(skyTex_, 0, 16, 16); finishSky(W);
}
void Renderer::finishSky(int W) {
    int H = W / 2;
    glBindTexture(GL_TEXTURE_2D, skyTex_); glGenerateMipmap(GL_TEXTURE_2D);
    // Project a tiny mip onto spherical harmonics: smooth ambient light in 9 numbers.
    int lv = 0; while ((W >> lv) > 64) lv++;
    int w = W >> lv, h = H >> lv;
    std::vector<float> px(size_t(w) * h * 4);
    glGetTexImage(GL_TEXTURE_2D, lv, GL_RGBA, GL_FLOAT, px.data());
    for (auto& s : sh_) s = {};
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float a = ((x + .5f) / w - .5f) * 2 * PI, t = (y + .5f) / h * PI, dw = std::sin(t) * (2 * PI / w) * (PI / h);
        vec3 d(std::cos(a) * std::sin(t), std::cos(t), std::sin(a) * std::sin(t)); const float* c = &px[(size_t(y) * w + x) * 4];
        const float f[9] = {1, d.y, d.z, d.x, d.x * d.y, d.y * d.z, 3 * d.z * d.z - 1, d.x * d.z, d.x * d.x - d.y * d.y};
        const float k[9] = {.0795775f, .1591549f, .1591549f, .1591549f, .2984155f, .2984155f, .0248680f, .2984155f, .0746039f};
        for (int i = 0; i < 9; i++) { float s = f[i] * k[i] * dw; sh_[i].x += c[0] * s; sh_[i].y += c[1] * s; sh_[i].z += c[2] * s; }
    }
}

void Renderer::mark(const char* n) {
    Timer& t = timers_[frame_ & 3];
    size_t i = t.names.size();
    if (t.q.size() <= i) { unsigned q; glGenQueries(1, &q); t.q.push_back(q); }
    glQueryCounter(t.q[i], GL_TIMESTAMP);
    t.names.push_back(n);
}

// ===== the frame =============================================================
void Renderer::render(const Camera& cam, const Environment& env, float time) {
    frame_++;
    stats = {};
    Timer& tm = timers_[frame_ & 3]; // results from 4 frames ago, so reading them never stalls
    for (size_t i = 1; i < tm.names.size(); i++) {
        GLuint64 a = 0, b = 0;
        int ready = 0; glGetQueryObjectiv(tm.q[i], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) break;
        glGetQueryObjectui64v(tm.q[i - 1], GL_QUERY_RESULT, &a); glGetQueryObjectui64v(tm.q[i], GL_QUERY_RESULT, &b);
        float& s = smooth_[tm.names[i - 1]]; s += (float(b - a) * 1e-6f - s) * 0.1f;
        stats.gpuMs.push_back({tm.names[i - 1], s});
    }
    tm.names.clear();

    float aspect = float(w_) / float(h_), fov = cam.fov * PI / 180;
    vec3 sun = env.sunDir(), fwd = cam.forward();
    FrameBlock fb;
    fb.view = lookAt(cam.pos, cam.pos + fwd, {0, 1, 0});
    fb.proj = perspective(fov, aspect, cam.zNear, cam.zFar);
    fb.vp = fb.proj * fb.view; fb.invVP = inverse(fb.vp);
    vec3 sunCol = env.sky == SkyMode::Atmosphere ? sunTransmittance(sun) * 22.f : vec3(12);
    sunCol = sunCol * env.sunTint * env.sunIntensity;
    bool shadows = env.shadows && length(sunCol) > 0.01f;

    // Shadow cascades: four boxes, each covering a longer slice of the view.
    float tanY = std::tan(fov / 2), prev = cam.zNear, splits[4];
    vec3 up = std::fabs(sun.y) > 0.98f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    bool redraw[4];
    for (int c = 0; c < 4; c++) {
        float f = (c + 1) / 4.f, end = mix(cam.zNear + env.shadowDistance * f, 1.0f * std::pow(env.shadowDistance, f), 0.75f);
        splits[c] = end;
        redraw[c] = shadows && (shadowReset_ || c < 2 || ((frame_ + c) & 1) == 0); // the two far ones take turns
        if (redraw[c]) {
            float k = (1 + aspect * aspect) * tanY * tanY, mid = std::min(end, (prev + end) * 0.5f * (1 + k));
            float r = std::max(std::sqrt(sq(end - mid) + end * end * k), std::sqrt(sq(mid - prev) + prev * prev * k));
            if (c >= 2) r *= 1.08f; // slack for the frame they are reused
            r = std::ceil(r * 8) / 8;
            vec3 ctr = cam.pos + fwd * mid;
            mat4 lv = lookAt(vec3(0, 0, 0), -sun, up);
            float texel = 2 * r / float(q_.shadowSize);
            vec4 lc = lv * vec4(ctr, 1); // snap to whole texels so edges do not crawl
            vec3 s(std::floor(lc.x / texel) * texel, std::floor(lc.y / texel) * texel, lc.z);
            mat4 t; t.at(3, 0) = -s.x; t.at(3, 1) = -s.y; t.at(3, 2) = -s.z;
            float reach = r + std::max(120.f, r * 2);
            shadowVP_[c] = ortho(r, r, -reach, r) * t * lv;
            shadowTexel_[c] = texel;
        }
        prev = end;
    }
    shadowReset_ = !shadows;

    for (int i = 0; i < 4; i++) fb.shadow[i] = shadowVP_[i];
    fb.splits = {splits[0], splits[1], splits[2], splits[3]};
    fb.texel = {shadowTexel_[0], shadowTexel_[1], shadowTexel_[2], shadowTexel_[3]};
    fb.cam = {cam.pos, time}; fb.sun = {sun, shadows ? 1.f : 0.f}; fb.sunCol = {sunCol, env.shadowSoft};
    fb.fog = {env.fogDensity, env.fogFalloff, env.fogBase, env.fogForward}; fb.fogCol = {env.fogTint, env.fogDistance};
    fb.water = {env.waterHeight, env.water ? 1.f : 0.f, env.waves, env.waterClarity}; fb.waterCol = {env.waterColor, 0};
    fb.res = {float(w_), float(h_), 1.f / w_, 1.f / h_}; fb.clip = {cam.zNear, cam.zFar, env.wetness, float(frame_)};
    fb.quality = {float(q_.shadowTaps), float(q_.reflectionSteps), float(q_.fogSteps), float(q_.aoSamples)};
    fb.skyA = {float(env.sky), env.clouds, env.cloudSeed, env.skyBrightness};
    fb.zenith = {env.zenith, 0}; fb.horizon = {env.horizon, 0};
    fb.planet = {normalize(env.planetDir), env.planetSize * PI / 180};
    fb.post = {env.exposure, env.bloom, env.saturation, env.vignette};
    const auto& ro = env.room;
    fb.room[0] = {ro.lo, ro.on ? 1.f : 0.f}; fb.room[1] = {ro.hi, ro.bandTop}; fb.room[2] = {ro.wall, float(ro.rows)}; fb.room[3] = {ro.on ? ro.band : env.treeline, ro.on ? ro.spacing : env.treeHeight};
    fb.room[4] = {ro.floor, ro.halfWidth}; fb.room[5] = {ro.ceiling, ro.halfLength}; fb.room[6] = {ro.light, ro.lampY + 100 * std::round(ro.middle * 10)}; // two numbers in one: height and middle
    auto upload = [&] {
        for (int i = 0; i < 9; i++) fb.sh[i] = sh_[i];
        glBindBuffer(GL_UNIFORM_BUFFER, frameUbo_); glBufferData(GL_UNIFORM_BUFFER, sizeof fb, &fb, GL_STREAM_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, 0, frameUbo_);
    };
    upload();
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDepthMask(GL_TRUE);
    std::string before = skyKey_;
    bakeSky(env);
    if (before != skyKey_) upload(); // ambient light changed with the sky

    // Decide what is visible for all views, then send every instance in one upload.
    stream_.clear();
    View main, casc[4];
    float px = float(h_) * 0.5f / tanY;
    cull(main, fb.vp, false, cam.pos, px);
    for (int c = 0; c < 4; c++) if (redraw[c]) cull(casc[c], shadowVP_[c], true, cam.pos, px);
    glBindBuffer(GL_ARRAY_BUFFER, instVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(std::max<size_t>(1, stream_.size()) * sizeof(Instance)), stream_.data(), GL_STREAM_DRAW);

    mark("shadows");
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
    if (shadows) {
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
        glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
        glViewport(0, 0, q_.shadowSize, q_.shadowSize);
        glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.5f, 2.f);
        glEnable(GL_DEPTH_CLAMP);
        Program& p = use("depth");
        for (int c = 0; c < 4; c++) if (redraw[c]) {
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTex_, 0, c);
            glClear(GL_DEPTH_BUFFER_BIT);
            glUniformMatrix4fv(p.at("uPassVP"), 1, 0, shadowVP_[c].m);
            drawView(casc[c], false);
        }
        glDisable(GL_DEPTH_CLAMP);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    mark("geometry");
    pass(gbuf_);
    glClear(GL_DEPTH_BUFFER_BIT); // colour is never read where nothing was drawn
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    Program& gp = use(wireframe ? "wire" : "gbuffer");
    glUniformMatrix4fv(gp.at("uPassVP"), 1, 0, fb.vp.m);
    drawView(main, false);
    if (!wireframe) { Program& fp = use("dissolve"); glUniformMatrix4fv(fp.at("uPassVP"), 1, 0, fb.vp.m); } // things changing level of detail
    drawView(main, true);
    glDisable(GL_CULL_FACE); glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE);

    mark("occlusion");
    for (int i = 0; i < 2; i++) {
        pass(ao_[i]); use(i ? "aoblur" : "ao");
        bind(0, "tDepth", depthTex_); bind(1, "tB", gbuf_.tex[1]); if (i) bind(2, "tAO", ao_[0].tex[0]);
        glUniform2f(cur_->at("uProjScale"), fb.proj.at(0, 0) * 0.5f, fb.proj.at(1, 1) * 0.5f);
        fullscreen();
    }
    mark("lighting");
    pass(hdr_[0]); use("lighting");
    bind(0, "tDepth", depthTex_); bind(1, "tA", gbuf_.tex[0]); bind(2, "tB", gbuf_.tex[1]); bind(3, "tSky", skyTex_); bind(4, "tAO", ao_[1].tex[0]); bind(5, "tShadow", shadowTex_, GL_TEXTURE_2D_ARRAY);
    fullscreen();
    if (!lights_.empty()) {
        mark("point lights");
        Frustum fr = Frustum::from(fb.vp);
        std::vector<float> d;
        for (auto& l : lights_) if (fr.sphere(l.pos, l.radius)) d.insert(d.end(), {l.pos.x, l.pos.y, l.pos.z, l.radius, l.color.x, l.color.y, l.color.z, l.glow, l.dir.x, l.dir.y, l.dir.z, l.beam});
        glBindBuffer(GL_ARRAY_BUFFER, lightVbo_); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(d.size() * 4), d.data(), GL_STREAM_DRAW);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); glEnable(GL_CULL_FACE); glCullFace(GL_FRONT); glEnable(GL_DEPTH_CLAMP); // back faces, so it works from inside too
        use("light"); bind(0, "tDepth", depthTex_); bind(1, "tA", gbuf_.tex[0]); bind(2, "tB", gbuf_.tex[1]);
        glBindVertexArray(lightVao_);
        glDrawElementsInstanced(GL_TRIANGLES, int(sphere_->lods[0].count), sphere_->indexType, nullptr, int(d.size() / 12));
        glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_DEPTH_CLAMP);
    }
    mark("fog");
    pass(fog_); use("fog"); bind(0, "tDepth", depthTex_); bind(5, "tShadow", shadowTex_, GL_TEXTURE_2D_ARRAY); fullscreen();
    if (q_.reflectionSteps > 0) {
        mark("reflections");
        pass(refl_); use("reflect"); bind(0, "tHDR", hdr_[0].tex[0]); bind(1, "tDepth", depthTex_); bind(2, "tA", gbuf_.tex[0]); bind(3, "tB", gbuf_.tex[1]); fullscreen();
    }
    mark("water+composite");
    pass(hdr_[1]); use("composite"); bind(7, "tRefl", refl_.tex[0]);
    bind(0, "tHDR", hdr_[0].tex[0]); bind(1, "tDepth", depthTex_); bind(2, "tA", gbuf_.tex[0]); bind(3, "tB", gbuf_.tex[1]); bind(4, "tSky", skyTex_); bind(5, "tShadow", shadowTex_, GL_TEXTURE_2D_ARRAY); bind(6, "tFog", fog_.tex[0]);
    fullscreen();
    if (!glass_.empty()) {
        mark("glass");
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_SRC_ALPHA); glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
        use("glass"); bind(0, "tDepth", depthTex_); bind(1, "tSky", skyTex_); bind(5, "tShadow", shadowTex_, GL_TEXTURE_2D_ARRAY);
        glBindBuffer(GL_ARRAY_BUFFER, instVbo_); glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(glassInst_.size() * sizeof(Instance)), glassInst_.data(), GL_STREAM_DRAW);
        View v; for (size_t i = 0; i < glass_.size(); i++) v.batches.push_back({glass_[i].mesh, 0, i, 1, false, glass_[i].bend});
        drawView(v, false);
        glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    }
    if (!glow_.empty()) {
        mark("glow");
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
        use("glow"); bind(0, "tDepth", depthTex_);
        glBindVertexArray(glowVao_); glBindBuffer(GL_ARRAY_BUFFER, glowVbo_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(glow_.size() * 4), glow_.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, int(glow_.size() / 8));
        glDisable(GL_BLEND);
    }
    mark("bloom");
    unsigned src = hdr_[1].tex[0];
    for (size_t i = 0; i < bloom_.size(); i++) { pass(bloom_[i]); use("down"); bind(0, "tIn", src); glUniform1f(cur_->at("uFirst"), i == 0); fullscreen(); src = bloom_[i].tex[0]; }
    glEnable(GL_BLEND); glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA); glBlendColor(0, 0, 0, 0.6f);
    for (size_t i = bloom_.size() - 1; i > 0; i--) { pass(bloom_[i - 1]); use("up"); bind(0, "tIn", bloom_[i].tex[0]); fullscreen(); }
    glDisable(GL_BLEND);
    mark("tone+fxaa");
    pass(ldr_); use("tone"); bind(0, "tHDR", hdr_[1].tex[0]); bind(1, "tBloom", bloom_[0].tex[0]); fullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, winW_, winH_);
    if (vw_ != winW_ || vh_ != winH_) { glClearColor(0.05f, 0.05f, 0.055f, 1); glClear(GL_COLOR_BUFFER_BIT); }
    glViewport(vx_, winH_ - vy_ - vh_, vw_, vh_);
    use("fxaa"); bind(0, "tHDR", ldr_.tex[0]); glUniform1f(cur_->at("uSharp"), q_.renderScale < 0.985f ? 0.55f : 0.f); fullscreen();
    glViewport(0, 0, winW_, winH_);
    if (!text_.empty()) {
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        use("text"); bind(0, "tFont", fontTex_); glUniform2f(cur_->at("uScreen"), float(winW_), float(winH_));
        glBindVertexArray(textVao_); glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(text_.size() * 4), text_.data(), GL_STREAM_DRAW);
        glEnable(GL_SCISSOR_TEST);
        clips_.insert(clips_.begin(), {0, 0, 0, 1 << 20, 1 << 20});
        for (size_t i = 0; i < clips_.size(); i++) {
            const Clip& c = clips_[i]; size_t end = i + 1 < clips_.size() ? clips_[i + 1].start : text_.size();
            if (end == c.start) continue;
            glScissor(c.x, std::max(0, winH_ - c.y - c.h), c.w, c.h == 1 << 20 ? c.h : std::min(c.h, std::max(0, winH_ - c.y)));
            glDrawArrays(GL_TRIANGLES, int(c.start / 12), int((end - c.start) / 12));
        }
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
    }
    mark("end");
    glDepthMask(GL_TRUE);
    items_.clear(); singles_.clear(); lights_.clear(); text_.clear(); clips_.clear(); glow_.clear(); glass_.clear(); glassInst_.clear();
}

// ===== PNG (stored, not compressed: tiny code, no library) ===================
bool writePNG(const std::string& path, int w, int h, const std::vector<uint8_t>& rgb) {
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; y++) { raw.push_back(0); raw.insert(raw.end(), rgb.begin() + y * w * 3, rgb.begin() + (y + 1) * w * 3); }
    auto be = [](std::vector<uint8_t>& o, uint32_t v) { for (int s = 24; s >= 0; s -= 8) o.push_back(uint8_t(v >> s)); };
    static uint32_t table[256];
    if (!table[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; }
    std::vector<uint8_t> z = {0x78, 1};
    for (size_t p = 0; p < raw.size();) {
        size_t n = std::min<size_t>(65535, raw.size() - p);
        z.insert(z.end(), {uint8_t(p + n == raw.size()), uint8_t(n), uint8_t(n >> 8), uint8_t(~n), uint8_t(~n >> 8)});
        z.insert(z.end(), raw.begin() + long(p), raw.begin() + long(p + n)); p += n;
    }
    uint32_t a = 1, b = 0; for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    be(z, b << 16 | a);
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    auto chunk = [&](const char* t, const std::vector<uint8_t>& d) {
        be(out, uint32_t(d.size())); size_t s = out.size(); out.insert(out.end(), t, t + 4); out.insert(out.end(), d.begin(), d.end());
        uint32_t c = ~0u; for (size_t i = s; i < out.size(); i++) c = table[(c ^ out[i]) & 255] ^ (c >> 8); be(out, ~c);
    };
    std::vector<uint8_t> hd; be(hd, uint32_t(w)); be(hd, uint32_t(h)); hd.insert(hd.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", hd); chunk("IDAT", z); chunk("IEND", {});
    std::ofstream f(path, std::ios::binary); f.write((const char*)out.data(), std::streamsize(out.size()));
    return bool(f);
}
bool Renderer::screenshot(const std::string& path) {
    std::vector<uint8_t> px(size_t(winW_) * winH_ * 3), flip(px.size());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadPixels(0, 0, winW_, winH_, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    size_t row = size_t(winW_) * 3;
    for (int y = 0; y < winH_; y++) std::copy_n(px.begin() + long(y * row), row, flip.begin() + long((winH_ - 1 - y) * row));
    return writePNG(path, winW_, winH_, flip);
}
} // namespace facet
