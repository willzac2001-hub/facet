#include "audio.h"
#include <algorithm>
#include <cmath>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace facet {
Sound Audio::make(float seconds, const std::function<float(float)>& f, bool loops) {
    Sound s(size_t(seconds * Rate));
    for (size_t i = 0; i < s.size(); i++) s[i] = std::clamp(f(float(i) / Rate), -1.f, 1.f);
    if (!loops) for (size_t i = 0, n = std::min<size_t>(s.size(), 400); i < n; i++) s[s.size() - 1 - i] *= float(i) / float(n);
    return s;
}
int Audio::play(const Sound& s, float vol, float pitch, float pan, bool loop, Channel ch) {
    if (s.empty()) return 0;
    std::lock_guard l(m_);
    Voice v; v.s = &s; v.vol = vol; v.pitch = v.cp = pitch; v.pan = v.cn = pan; v.loop = loop; v.id = next_++; v.group = int(ch); v.cv = loop ? 0 : vol;
    if (voices_.size() >= 40) { auto q = std::find_if(voices_.begin(), voices_.end(), [](auto& k) { return !k.loop; }); if (q == voices_.end()) return 0; voices_.erase(q); }
    voices_.push_back(v);
    return v.id;
}
void Audio::set(int h, float vol, float pitch, float pan) { std::lock_guard l(m_); for (auto& v : voices_) if (v.id == h && !v.ending) { v.vol = vol; v.pitch = pitch; v.pan = pan; } }
void Audio::stop(int h) { std::lock_guard l(m_); for (auto& v : voices_) if (v.id == h) { v.vol = 0; v.ending = true; } }
int Audio::live(std::function<void(float*, int)> f, Channel ch) { std::lock_guard l(m_); lives_.push_back({next_, int(ch), std::move(f)}); return next_++; }
void Audio::unlive(int h) { std::lock_guard l(m_); std::erase_if(lives_, [h](auto& v) { return v.id == h; }); }
void Audio::stopAll() { std::lock_guard l(m_); voices_.clear(); }
void Audio::mix(float* out, int n) {
    std::fill(out, out + n * 2, 0.f);
    std::lock_guard l(m_);
    float master = master_;
    for (auto& v : voices_) {
        const float level = group_[v.group]; const Sound& s = *v.s; double len = double(s.size());
        for (int i = 0; i < n; i++) {
            v.cv += (v.vol - v.cv) * 0.0015f; v.cp += (v.pitch - v.cp) * 0.0015f; v.cn += (v.pan - v.cn) * 0.0015f;
            if (v.at >= len) { if (!v.loop) break; v.at = std::fmod(v.at, len); }
            size_t a = size_t(v.at), b = a + 1 < s.size() ? a + 1 : v.loop ? 0 : a; float f = float(v.at - double(a)), x = (s[a] + (s[b] - s[a]) * f) * v.cv * level;
            out[i * 2] += x * std::min(1.f, 1 - v.cn); out[i * 2 + 1] += x * std::min(1.f, 1 + v.cn);
            v.at += v.cp;
        }
    }
    for (auto& v : lives_) { scratch_.assign(size_t(n), 0.f); v.fill(scratch_.data(), n); const float level = group_[v.group]; for (int i = 0; i < n; i++) { out[i * 2] += scratch_[size_t(i)] * level; out[i * 2 + 1] += scratch_[size_t(i)] * level; } }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](auto& v) { return (!v.loop && v.at >= double(v.s->size())) || (v.ending && v.cv < 0.001f); }), voices_.end());
    for (int i = 0; i < n * 2; i++) out[i] = std::tanh(out[i] * master); // gentle limit instead of harsh clipping
}
Audio::Audio() {
    for (auto& g : group_) g = 1.f;
#ifdef _WIN32
    thread_ = std::thread([this] {
        constexpr int N = 640, B = 4; // about 45 ms of delay in all
        WAVEFORMATEX f{}; f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 2; f.nSamplesPerSec = Rate; f.wBitsPerSample = 16; f.nBlockAlign = 4; f.nAvgBytesPerSec = Rate * 4;
        HWAVEOUT dev; HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (waveOutOpen(&dev, WAVE_MAPPER, &f, DWORD_PTR(ev), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { CloseHandle(ev); return; } // no speakers: stay silent
        std::vector<short> pcm[B]; WAVEHDR h[B] = {}; std::vector<float> mixed(N * 2);
        for (int i = 0; i < B; i++) { pcm[i].resize(N * 2); h[i].lpData = reinterpret_cast<LPSTR>(pcm[i].data()); h[i].dwBufferLength = N * 4; waveOutPrepareHeader(dev, &h[i], sizeof(WAVEHDR)); h[i].dwFlags |= WHDR_DONE; }
        while (!quit_) {
            for (int i = 0; i < B; i++) if (h[i].dwFlags & WHDR_DONE) {
                mix(mixed.data(), N);
                for (int k = 0; k < N * 2; k++) pcm[i][size_t(k)] = short(mixed[size_t(k)] * 32000);
                h[i].dwFlags &= ~DWORD(WHDR_DONE); waveOutWrite(dev, &h[i], sizeof(WAVEHDR));
            }
            WaitForSingleObject(ev, 50);
        }
        waveOutReset(dev);
        for (auto& k : h) waveOutUnprepareHeader(dev, &k, sizeof(WAVEHDR));
        waveOutClose(dev); CloseHandle(ev);
    });
#endif
}
Audio::~Audio() { quit_ = true; if (thread_.joinable()) thread_.join(); }
} // namespace facet
