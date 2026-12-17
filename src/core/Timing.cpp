#include "core/Timing.h"

#include <chrono>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace Sunny {

std::int64_t nowUs()
{
    using namespace std::chrono;
    static const steady_clock::time_point epoch = steady_clock::now();
    return duration_cast<microseconds>(steady_clock::now() - epoch).count();
}

namespace {

#ifdef _WIN32
struct ThreadTimer {
    HANDLE h = nullptr;
    ThreadTimer()
    {
        h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                   TIMER_ALL_ACCESS);
        if (!h) // pre-1803 Windows: fall back to a normal timer
            h = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }
    ~ThreadTimer() { if (h) CloseHandle(h); }
};
#endif

void coarseSleepUs(std::int64_t us)
{
    if (us <= 0) return;
#ifdef _WIN32
    thread_local ThreadTimer timer;
    if (timer.h) {
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(us * 10); // relative, 100ns units
        if (SetWaitableTimer(timer.h, &due, 0, nullptr, nullptr, FALSE)) {
            WaitForSingleObject(timer.h, INFINITE);
            return;
        }
    }
#endif
    std::this_thread::sleep_for(std::chrono::microseconds(us));
}

} // namespace

void sleepUntilUs(std::int64_t deadlineUs)
{
    constexpr std::int64_t kSpinUs = 1000;
    std::int64_t remaining = deadlineUs - nowUs();
    if (remaining > kSpinUs)
        coarseSleepUs(remaining - kSpinUs);
    while (nowUs() < deadlineUs)
        std::this_thread::yield();
}

} // namespace Sunny
