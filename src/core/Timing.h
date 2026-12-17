#pragma once
// Internal: monotonic clock + precise sleeping (Windows high-resolution
// waitable timer, then a short spin). Kept in its own TU so <windows.h>
// never meets melonDS headers.
#include <cstdint>

namespace Sunny {

// Monotonic microseconds since an arbitrary process-wide epoch.
std::int64_t nowUs();

// Sleep until nowUs() >= deadlineUs. Coarse-sleeps until ~1 ms before the
// deadline, then spins.
void sleepUntilUs(std::int64_t deadlineUs);

} // namespace Sunny
