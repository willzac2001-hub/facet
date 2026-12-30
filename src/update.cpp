#include "update.h"
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace facet {
std::string facetVersion() { return FACET_VERSION; }
bool newerVersion(const std::string& a, const std::string& b) {
    int x[3] = {}, y[3] = {};
    if (sscanf(a.c_str(), "%d.%d.%d", &x[0], &x[1], &x[2]) < 1) return false;
    sscanf(b.c_str(), "%d.%d.%d", &y[0], &y[1], &y[2]);
    for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] > y[i];
    return false;
}

std::string sha256(const std::string& in) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    auto rot = [](uint32_t v, int n) { return v >> n | v << (32 - n); };
    auto block = [&](const uint8_t* p) {
        uint32_t w[64], v[8];
        for (int i = 0; i < 16; i++) w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ w[i - 2] >> 10);
        for (int i = 0; i < 8; i++) v[i] = h[i];
        for (int i = 0; i < 64; i++) {
            uint32_t a = v[7] + (rot(v[4], 6) ^ rot(v[4], 11) ^ rot(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
            uint32_t b = (rot(v[0], 2) ^ rot(v[0], 13) ^ rot(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int j = 7; j > 0; j--) v[j] = v[j - 1];
            v[4] += a; v[0] = a + b;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    };
    const auto* d = reinterpret_cast<const uint8_t*>(in.data());
    size_t n = in.size(), i = 0;
    for (; i + 64 <= n; i += 64) block(d + i);
    uint8_t t[128] = {}; size_t r = n - i; for (size_t j = 0; j < r; j++) t[j] = d[i + j];
    t[r] = 0x80; size_t len = r < 56 ? 64 : 128; for (int j = 0; j < 8; j++) t[len - 1 - size_t(j)] = uint8_t(uint64_t(n) * 8 >> (8 * j));
    block(t); if (len == 128) block(t + 64);
    char out[65]; for (int j = 0; j < 8; j++) snprintf(out + j * 8, 9, "%08x", h[j]);
    return out;
}

// ===== fetching ==============================================================
#ifndef FACET_PROGRAM
#define FACET_PROGRAM "facet"
#endif
#ifdef FACET_GAME // a game has its own shelf in the same repo, so Facet and the game update separately
static std::string newestUrl(const std::string& base) { return base + "/download/" FACET_GAME "-latest/"; }
static std::string buildUrl(const std::string& base, const std::string&) { return newestUrl(base); }
#else
static std::string newestUrl(const std::string& base) { return base + "/latest/download/"; }
static std::string buildUrl(const std::string& base, const std::string& v) { return base + "/download/v" + v + "/"; }
#endif
static std::string baseUrl() {
    const char* e = getenv("FACET_UPDATE_URL"); // for testing
    return e && *e ? e : "https://github.com/" FACET_REPO "/releases";
}
static bool fetch(const std::string& url, std::string& out, std::string& error, std::atomic<size_t>* progress) {
    out.clear();
#ifdef _WIN32
    std::wstring w(url.begin(), url.end());
    URL_COMPONENTS u{}; wchar_t host[256], path[2048]; u.dwStructSize = sizeof u; u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &u)) { error = "Bad address"; return false; }
    HINTERNET s = WinHttpOpen(L"Facet", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0), c = s ? WinHttpConnect(s, host, u.nPort, 0) : nullptr;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path, nullptr, nullptr, nullptr, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    bool ok = false;
    if (r) {
        WinHttpSetTimeouts(r, 10000, 10000, 20000, 30000);
        if (WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
            DWORD code = 0, size = sizeof code; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &size, nullptr);
            if (code != 200) error = code == 404 ? "No published builds found" : "The server answered " + std::to_string(code);
            else {
                std::vector<char> buf(65536); DWORD got = 0; ok = true;
                while ((ok = WinHttpReadData(r, buf.data(), DWORD(buf.size()), &got) != 0) && got) { out.append(buf.data(), got); if (progress) *progress = out.size(); if (out.size() > 512u << 20) { ok = false; break; } }
                if (!ok) error = "The download was cut off";
            }
        } else error = "Can't reach GitHub. Are you online?";
        WinHttpCloseHandle(r);
    } else error = "Can't start a connection";
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return ok;
#else
    for (char c : url) if (!isalnum(uint8_t(c)) && !strchr(":/._-", c)) { error = "Bad address"; return false; }
    FILE* p = popen(("curl -fsSL --max-time 300 '" + url + "' 2>/dev/null").c_str(), "r");
    if (!p) { error = "curl is not installed"; return false; }
    char buf[65536]; for (size_t n; (n = fread(buf, 1, sizeof buf, p)) > 0;) { out.append(buf, n); if (progress) *progress = out.size(); }
    int code = pclose(p) >> 8;
    if (code) error = code == 22 ? "No published builds found" : "Can't reach GitHub. Are you online?";
    return code == 0;
#endif
}
bool startProgram(const std::string& exe, const std::string& folder, const std::string& options) {
#ifdef _WIN32
    std::wstring cmd = L"\"" + fs::path(exe).wstring() + L"\" " + std::wstring(options.begin(), options.end()), dir = fs::path(folder).wstring(); STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.empty() ? nullptr : dir.c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
#else
    pid_t p = fork(); if (p == 0) { if (!folder.empty() && chdir(folder.c_str())) _exit(1); std::string a, b; std::istringstream i(options); i >> a >> b; if (b.empty()) execl(exe.c_str(), exe.c_str(), (char*)nullptr); else execl(exe.c_str(), exe.c_str(), a.c_str(), b.c_str(), (char*)nullptr); _exit(1); }
    return p > 0;
#endif
}

// ===== files =================================================================
static bool readAll(const fs::path& p, std::string& s) { std::ifstream f(p, std::ios::binary); if (!f) return false; std::stringstream b; b << f.rdbuf(); s = b.str(); return true; }
static bool writeAll(const fs::path& p, const std::string& s) { std::error_code e; fs::create_directories(p.parent_path(), e); std::ofstream f(p, std::ios::binary); f.write(s.data(), std::streamsize(s.size())); f.close(); return bool(f); }

// A package is: "facetpkg 1", then for each file "size sha256 path" and its bytes, then "end".
bool unpack(const std::string& k, const std::string& to, std::string& error) {
    size_t at = 0; bool first = true;
    while (true) {
        size_t nl = k.find('\n', at); if (nl == std::string::npos) { error = "The download is incomplete"; return false; }
        std::string line = k.substr(at, nl - at); at = nl + 1;
        if (first) { if (line != "facetpkg 1") { error = "That isn't a Facet package"; return false; } first = false; continue; }
        if (line == "end") return true;
        size_t a = line.find(' '), b = a == std::string::npos ? a : line.find(' ', a + 1);
        if (b == std::string::npos) { error = "The package is damaged"; return false; }
        size_t size = size_t(strtoull(line.c_str(), nullptr, 10)); std::string hash = line.substr(a + 1, b - a - 1), path = line.substr(b + 1);
        bool safe = !path.empty() && path[0] != '/' && path.find('\\') == std::string::npos && path.find(':') == std::string::npos; // stay inside our folder
        for (auto& part : fs::path(path)) safe &= part != "..";
        if (!safe || size > k.size() - at) { error = "The package is damaged"; return false; }
        std::string data = k.substr(at, size); at += size;
        if (sha256(data) != hash) { error = "A file was damaged on the way: " + path; return false; }
        if (!writeAll(fs::path(to) / path, data)) { error = "Can't write to the Facet folder"; return false; }
    }
}
#ifdef _WIN32
static const char* kExe = FACET_PROGRAM ".exe"; static const char* kOld = FACET_PROGRAM ".old.exe"; static const char* kPackage = FACET_PROGRAM "-windows.pkg";
#else
static const char* kExe = FACET_PROGRAM; static const char* kOld = FACET_PROGRAM ".old.exe"; static const char* kPackage = FACET_PROGRAM "-linux.pkg";
#endif

static bool copyFile(const fs::path& a, const fs::path& b) { std::string s; return readAll(a, s) && writeAll(b, s); } // fs::copy_file can't overwrite with some Windows compilers

// Copies `from` over `root`, putting whatever it replaces into `keep`. If anything fails, everything goes back.
static bool swapIn(const fs::path& root, const fs::path& from, const fs::path& keep, std::string& error) {
    std::error_code e; std::vector<fs::path> done, added;
    auto undo = [&] {
        for (auto& p : done) { std::error_code i; fs::remove(root / p, i); copyFile(keep / p, root / p); }
        for (auto& p : added) { std::error_code i; fs::remove(root / p, i); }
    };
    std::vector<fs::path> files;
    for (auto i = fs::recursive_directory_iterator(from, e); !e && i != fs::recursive_directory_iterator(); i.increment(e)) if (i->is_regular_file()) files.push_back(fs::relative(i->path(), from, e));
    if (e || files.empty()) { error = "The new files are missing"; return false; }
    for (auto& p : files) {
        fs::path dst = root / p; bool exists = fs::exists(dst, e);
        if (exists && p.begin()->string() == "projects") continue; // your projects are never touched
        fs::create_directories(dst.parent_path(), e);
        if (exists) {
            std::string a, b; if (readAll(dst, a) && readAll(from / p, b) && a == b) continue;
            if (!copyFile(dst, keep / p)) { error = "Can't back up " + p.string(); undo(); return false; }
            if (p == kExe) { fs::remove(root / kOld, e); e.clear(); fs::rename(dst, root / kOld, e); if (e) { error = "Can't replace " + p.string(); undo(); return false; } }
            done.push_back(p);
        } else added.push_back(p);
        if (!copyFile(from / p, dst)) { error = "Can't write " + p.string() + ". Is it open in another program?"; undo(); return false; }
#ifndef _WIN32
        if (p == kExe) fs::permissions(dst, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, e);
#endif
    }
    return true;
}

// ===== updater ===============================================================
struct Updater::Shared { mutable std::mutex m; Status st; std::string hash; std::atomic<size_t> bytes{0}; };
Updater::Updater(std::string root) : s_(std::make_shared<Shared>()), root_(std::move(root)) {}
Updater::Status Updater::status() const { std::lock_guard l(s_->m); Status r = s_->st; r.bytes = s_->bytes; return r; }
bool Updater::gitCopy() const { std::error_code e; return fs::exists(fs::path(root_) / ".git", e); }
void Updater::check() {
    { std::lock_guard l(s_->m); if (s_->st.state == State::Checking || s_->st.state == State::Downloading || s_->st.state == State::Ready) return; s_->st = {}; s_->st.state = State::Checking; }
    std::thread([s = s_] { // detached and self contained, so quitting never waits for the network
        std::string t, err; bool ok = fetch(newestUrl(baseUrl()) + "version.txt", t, err, nullptr);
        std::lock_guard l(s->m); Status& st = s->st;
        if (!ok) { st.state = State::Failed; st.error = err; return; }
        std::istringstream in(t); std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("version ", 0) == 0) st.version = line.substr(8);
            else if (line.rfind(std::string("sha256 ") + kPackage + " ", 0) == 0) s->hash = line.substr(8 + strlen(kPackage));
            else if (line.rfind("note ", 0) == 0) st.notes += (st.notes.empty() ? "" : "\n") + line.substr(5);
        }
        bool plain = !st.version.empty(); for (char c : st.version) plain &= isdigit(uint8_t(c)) || c == '.';
        if (!plain) { st.state = State::Failed; st.error = "The version file makes no sense"; }
        else if (!newerVersion(st.version, facetVersion())) st.state = State::UpToDate;
        else if (s->hash.size() != 64) { st.state = State::Failed; st.error = "Version " + st.version + " has no build for this system"; }
        else st.state = State::Available;
    }).detach();
}
void Updater::download() {
    std::string ver;
    { std::lock_guard l(s_->m); if (s_->st.state != State::Available) return; s_->st.state = State::Downloading; ver = s_->st.version; s_->bytes = 0; }
    std::thread([s = s_, root = root_, ver] {
        std::string data, err; bool ok = fetch(buildUrl(baseUrl(), ver) + kPackage, data, err, &s->bytes);
        std::string want; { std::lock_guard l(s->m); want = s->hash; }
        if (ok && sha256(data) != want) { ok = false; err = "The download doesn't match what was published, so it was thrown away"; }
        fs::path tmp = fs::path(root) / "update.tmp"; std::error_code e; fs::remove_all(tmp, e);
        if (ok) ok = unpack(data, tmp.string(), err);
        if (ok && !fs::exists(tmp / kExe, e)) { ok = false; err = "The package has no program in it"; }
        if (!ok) fs::remove_all(tmp, e);
        std::lock_guard l(s->m); s->st.state = ok ? State::Ready : State::Failed; s->st.error = err;
    }).detach();
}
bool Updater::install(std::string& error) {
    if (status().state != State::Ready) return false;
    fs::path root(root_), keep = root / "backup"; std::error_code e;
    fs::remove_all(keep, e);
    if (!swapIn(root, root / "update.tmp", keep / "files", error)) return false;
    writeAll(keep / "version.txt", facetVersion());
    fs::remove_all(root / "update.tmp", e);
    return true;
}
std::string Updater::previousVersion() const { std::string v; std::error_code e; if (!fs::exists(fs::path(root_) / "backup" / "files" / kExe, e) || !readAll(fs::path(root_) / "backup" / "version.txt", v)) return ""; return v; }
bool Updater::goBack(std::string& error) {
    fs::path root(root_), b = root / "backup", t = root / "backup.new"; std::error_code e;
    if (previousVersion().empty()) { error = "There is no earlier version to go back to"; return false; }
    fs::remove_all(t, e);
    if (!swapIn(root, b / "files", t / "files", error)) { fs::remove_all(t, e); return false; }
    writeAll(t / "version.txt", facetVersion()); // so going back can itself be undone
    fs::remove_all(b, e); fs::rename(t, b, e);
    return true;
}
void Updater::tidy() { std::error_code e; fs::remove(fs::path(root_) / kOld, e); fs::remove_all(fs::path(root_) / "update.tmp", e); }
} // namespace facet
