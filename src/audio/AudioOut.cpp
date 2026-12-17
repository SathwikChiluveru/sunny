#include "audio/AudioOut.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cstring>

#include <QDebug>

namespace Sunny {

namespace {
std::mutex g_sdlInitMutex;
int g_sdlAudioRefs = 0;         // our own SDL_InitSubSystem calls
}

struct AudioOut::Impl {
    SDL_AudioDeviceID dev = 0;
    bool weInitedSDL = false;
    int sampleRate = 48000;

    mutable std::mutex m;
    std::vector<int16_t> ring;   // interleaved stereo
    size_t capFrames = 0;
    size_t readPos = 0;          // in frames
    size_t queued = 0;           // in frames
    size_t maxQueued = 0;        // ~100 ms

    std::atomic<int> volume{100};
    std::atomic<bool> muted{false};

    void resetBuffer(int rate)
    {
        std::lock_guard<std::mutex> lock(m);
        capFrames = static_cast<size_t>(rate) / 2;  // 500 ms of headroom
        maxQueued = static_cast<size_t>(rate) / 10; // 100 ms
        ring.assign(capFrames * 2, 0);
        readPos = 0;
        queued = 0;
    }

    static void SDLCALL callback(void* userdata, Uint8* stream, int len)
    {
        auto* self = static_cast<Impl*>(userdata);
        auto* out = reinterpret_cast<int16_t*>(stream);
        const size_t want = static_cast<size_t>(len) / (2 * sizeof(int16_t));
        size_t got = 0;
        {
            std::lock_guard<std::mutex> lock(self->m);
            if (self->capFrames) {
                const size_t n = std::min(want, self->queued);
                for (size_t i = 0; i < n; ++i) {
                    const size_t p = ((self->readPos + i) % self->capFrames) * 2;
                    out[i * 2] = self->ring[p];
                    out[i * 2 + 1] = self->ring[p + 1];
                }
                self->readPos = (self->readPos + n) % self->capFrames;
                self->queued -= n;
                got = n;
            }
        }
        if (got < want) {
            // Underrun: hold the last sample to avoid a click, then silence.
            int16_t l = 0, r = 0;
            if (got > 0) { l = out[(got - 1) * 2]; r = out[(got - 1) * 2 + 1]; }
            for (size_t i = got; i < want; ++i) {
                out[i * 2] = l;
                out[i * 2 + 1] = r;
                l = static_cast<int16_t>(l * 7 / 8);
                r = static_cast<int16_t>(r * 7 / 8);
            }
        }

        const int vol = self->muted.load() ? 0 : std::clamp(self->volume.load(), 0, 100);
        if (vol == 0) {
            std::memset(stream, 0, static_cast<size_t>(len));
        } else if (vol < 100) {
            for (size_t i = 0; i < want * 2; ++i)
                out[i] = static_cast<int16_t>(static_cast<int>(out[i]) * vol / 100);
        }
    }
};

AudioOut::AudioOut() : d(new Impl) {}

AudioOut::~AudioOut()
{
    close();
    delete d;
}

bool AudioOut::open(int sampleRate)
{
    close();

    {
        // SDL2 reference-counts subsystems, so pair every init with a quit.
        std::lock_guard<std::mutex> lock(g_sdlInitMutex);
        if (!SDL_WasInit(0))
            SDL_SetMainReady();
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            qWarning() << "SDL audio init failed:" << SDL_GetError();
            return false;
        }
        d->weInitedSDL = true;
        ++g_sdlAudioRefs;
    }

    d->sampleRate = sampleRate > 0 ? sampleRate : 48000;
    d->resetBuffer(d->sampleRate);

    SDL_AudioSpec want{};
    want.freq = d->sampleRate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 512;
    want.callback = &Impl::callback;
    want.userdata = d;

    SDL_AudioSpec have{};
    d->dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0); // SDL converts for us
    if (!d->dev) {
        qWarning() << "SDL_OpenAudioDevice failed:" << SDL_GetError();
        close();
        return false;
    }
    SDL_PauseAudioDevice(d->dev, 0);
    return true;
}

void AudioOut::close()
{
    if (d->dev) {
        SDL_CloseAudioDevice(d->dev);
        d->dev = 0;
    }
    if (d->weInitedSDL) {
        std::lock_guard<std::mutex> lock(g_sdlInitMutex);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        --g_sdlAudioRefs;
        d->weInitedSDL = false;
    }
}

void AudioOut::push(const int16_t* data, int frames)
{
    if (!data || frames <= 0) return;
    std::lock_guard<std::mutex> lock(d->m);
    if (!d->capFrames) return;

    size_t n = static_cast<size_t>(frames);
    if (n > d->capFrames) { // keep only the newest
        data += (n - d->capFrames) * 2;
        n = d->capFrames;
    }
    for (size_t i = 0; i < n; ++i) {
        const size_t w = ((d->readPos + d->queued) % d->capFrames) * 2;
        d->ring[w] = data[i * 2];
        d->ring[w + 1] = data[i * 2 + 1];
        if (d->queued < d->capFrames) {
            ++d->queued;
        } else {
            d->readPos = (d->readPos + 1) % d->capFrames; // overwrite oldest
        }
    }
    // Keep latency bounded: drop the oldest beyond ~100 ms.
    if (d->queued > d->maxQueued) {
        const size_t drop = d->queued - d->maxQueued;
        d->readPos = (d->readPos + drop) % d->capFrames;
        d->queued -= drop;
    }
}

int AudioOut::queuedFrames() const
{
    std::lock_guard<std::mutex> lock(d->m);
    return static_cast<int>(d->queued);
}

void AudioOut::setVolume(int percent)
{
    d->volume = std::clamp(percent, 0, 100);
}

void AudioOut::setMuted(bool m)
{
    d->muted = m;
}

void AudioOut::clear()
{
    std::lock_guard<std::mutex> lock(d->m);
    d->readPos = 0;
    d->queued = 0;
}

} // namespace Sunny
