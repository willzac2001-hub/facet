// Facet - sound. Everything is synthesised from maths at start-up, so there are no sound files.
// Plays on Windows; elsewhere the calls do nothing.
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace facet {
enum class Channel { Swords, Hits, Powers, World, Music, Interface, Count };
using Sound = std::vector<float>; // mono, 44100 samples a second, -1..1

class Audio {
public:
    static constexpr int Rate = 44100;
    static Audio& get() { static Audio a; return a; }
    // Make a sound from a function of time in seconds.
    static Sound make(float seconds, const std::function<float(float)>& f, bool loops = false); // non-looping sounds end with a tiny fade
    // Returns a handle for set() and stop(). pan: -1 left, 1 right. The Sound must outlive the voice.
    int play(const Sound& s, float volume = 1, float pitch = 1, float pan = 0, bool loop = false, Channel channel = Channel::World);
    void set(int handle, float volume, float pitch, float pan = 0); // glides, so it never clicks
    void stop(int handle);
    void stopAll();
    // A sound worked out as it plays: fill(samples, count) is called on the sound thread. It must stay alive until unlive().
    int live(std::function<void(float*, int)> fill, Channel channel = Channel::World);
    void unlive(int handle); // after this returns, fill is never called again
    void volume(float v) { master_ = v; }
    float volume() const { return master_; }
    void channelVolume(Channel c, float v) { group_[int(c)] = v; } // each kind of sound has its own level
    void mix(float* stereo, int frames); // the mixer itself (also used by tests)
    ~Audio();

private:
    Audio();
    struct Voice { const Sound* s = nullptr; double at = 0; float vol = 0, pitch = 1, pan = 0, cv = 0, cp = 1, cn = 0; bool loop = false, ending = false; int id = 0, group = 0; };
    std::vector<Voice> voices_;
    struct Live { int id; int group; std::function<void(float*, int)> fill; }; std::vector<Live> lives_; std::vector<float> scratch_;
    std::mutex m_;
    std::atomic<float> master_{0.7f}, group_[int(Channel::Count)];
    std::atomic<bool> quit_{false};
    std::thread thread_;
    int next_ = 1;
};
} // namespace facet
