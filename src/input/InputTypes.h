#pragma once
// Shared input contract.
#include <QString>
#include <array>

namespace Sunny {

// Bit index in the melonDS key mask. Mask is ACTIVE-LOW: 0xFFF = nothing pressed.
// nds->SetKeyMask(mask) each frame (melonDS EmuThread.cpp does the same).
enum class DSKey : int {
    A = 0, B, Select, Start, Right, Left, Up, Down, R, L, X, Y,
    Count
};
inline constexpr std::array<const char*, 12> kDSKeyNames = {
    "A","B","Select","Start","Right","Left","Up","Down","R","L","X","Y"};

enum class Hotkey : int {
    ToggleSpeedLimit = 0,  // Ctrl+Z
    Turbo,                 // Tab (hold or toggle per settings)
    Pause,                 // F4
    Stop,                  // F5
    Restart,               // F6
    SwapScreens,           // F9
    ToggleLayout,          // F10
    Fullscreen,            // F11
    ExitFullscreen,        // Esc
    QuickSave,             // Ctrl+C
    QuickLoad,             // Ctrl+V
    SaveStateSlot,         // F1  save to currently selected slot
    LoadStateSlot,         // F2  load from currently selected slot
    NextSlot,              // F3  select next slot (wraps 1..10)
    PrevSlot,              // Shift+F3
    // Ctrl+Shift+1..0 (select slot N directly) are fixed menu shortcuts, not rebindable.
    Count
};

} // namespace Sunny
