#include "core/FramePacer.h"

#include <cmath>

namespace Sunny {

double effectiveSpeed(const SpeedState& s)
{
    // Turbo overrides both the limit percentage and a disabled limit.
    if (s.turboActive)
        return s.turboPercent > 0 ? s.turboPercent / 100.0 : 0.0;
    if (!s.limitEnabled)
        return 0.0;
    return s.limitPercent > 0 ? s.limitPercent / 100.0 : 0.0;
}

std::int64_t targetFrameTimeUs(const SpeedState& s)
{
    const double speed = effectiveSpeed(s);
    if (speed <= 0.0)
        return 0;
    return static_cast<std::int64_t>(std::llround(1.0e6 / (kDSFrameRate * speed)));
}

void FrameStats::addFrame(std::int64_t nowUs)
{
    t[head] = nowUs;
    head = (head + 1) % N;
    if (count < N)
        ++count;
}

double FrameStats::fps() const
{
    if (count < 2)
        return 0.0;
    const int newestIdx = (head - 1 + N) % N;
    const std::int64_t newest = t[newestIdx];
    // Walk back over at most ~1 second of samples.
    int frames = 0;
    std::int64_t oldest = newest;
    for (int i = 1; i < count; ++i) {
        const std::int64_t ti = t[(newestIdx - i + N) % N];
        if (newest - ti > 1000000 && frames > 0)
            break;
        oldest = ti;
        frames = i;
    }
    const std::int64_t span = newest - oldest;
    if (frames <= 0 || span <= 0)
        return 0.0;
    return frames * 1.0e6 / static_cast<double>(span);
}

double FrameStats::speedPercent() const
{
    return fps() / kDSFrameRate * 100.0;
}

double FrameStats::frameTimeMs() const
{
    const double f = fps();
    return f > 0.0 ? 1000.0 / f : 0.0;
}

} // namespace Sunny
