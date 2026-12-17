#pragma once
// Pure frame pacing math. Unit-tested.
#include <cstdint>

namespace Sunny {

inline constexpr double kDSFrameRate = 59.8260982881; // 33513982 Hz / (6*355*263)

struct SpeedState {
    bool limitEnabled = true;
    int limitPercent = 100;
    bool turboActive = false;
    int turboPercent = 400;
};

// Effective target speed as a fraction (1.0 = 100%). 0 means unlimited.
double effectiveSpeed(const SpeedState& s);

// Target duration of one emulated frame in microseconds; 0 = don't wait.
std::int64_t targetFrameTimeUs(const SpeedState& s);

// Rolling stats for the status bar.
class FrameStats {
public:
    void addFrame(std::int64_t nowUs);          // call once per emulated frame
    double fps() const;                          // emulated frames/sec over last ~1s
    double speedPercent() const;                 // fps / kDSFrameRate * 100
    double frameTimeMs() const;                  // avg ms per frame
private:
    static constexpr int N = 64;
    std::int64_t t[N] = {};
    int count = 0, head = 0;
};

} // namespace Sunny
