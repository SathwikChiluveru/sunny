#pragma once
// Internal: bridge between melonDS::Platform callbacks (which receive the
// `userdata` pointer given to melonDS::NDS / NDSCart::ParseROM) and the owner
// of the emulator instance. Pass `static_cast<EmuCallbacks*>(obj)` as userdata.
#include <cstdint>

namespace Sunny {

enum class EmuStopReason { Unknown, External, GBAModeNotSupported, BadExceptionRegion, PowerOff };

struct EmuCallbacks {
    virtual ~EmuCallbacks() = default;
    // Called on the emu thread (inside RunFrame / DoSavestate / SetSaveMemory).
    // `data` is the whole save memory of `len` bytes; [off, off+wlen) changed.
    virtual void onNDSSaveWrite(const std::uint8_t* data, std::uint32_t len,
                                std::uint32_t off, std::uint32_t wlen) = 0;
    // Core asked to stop (power off, fatal error, ...). Called on the emu thread.
    virtual void onStop(EmuStopReason reason) = 0;
    virtual void onGBASaveWrite(const std::uint8_t*, std::uint32_t, std::uint32_t, std::uint32_t) {}
    virtual void onDateTimeWrite(int /*y*/, int /*mo*/, int /*d*/, int /*h*/, int /*mi*/, int /*s*/) {}
};

} // namespace Sunny
