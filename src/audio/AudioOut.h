#pragma once
// SDL2 audio output. EmuThread pushes samples after each frame.
#include <cstdint>
#include <mutex>
#include <vector>

namespace Sunny {
class AudioOut {
public:
    AudioOut();
    ~AudioOut();
    bool open(int sampleRate = 48000);   // stereo s16
    void close();
    // Push interleaved stereo s16 frames. Drops oldest if buffer > ~100ms.
    void push(const int16_t* data, int frames);
    int queuedFrames() const;            // for audio-sync pacing
    void setVolume(int percent);         // 0..100
    void setMuted(bool m);
    void clear();
private:
    struct Impl; Impl* d;
};
}
