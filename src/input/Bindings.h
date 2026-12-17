#pragma once
// Input binding model, input profiles and their (de)serialisation.
//
// A Binding is one physical input: a keyboard key, a gamepad button, or one
// direction of a gamepad axis. A Profile holds, for every DS key, one keyboard
// binding (primary) and one gamepad binding (secondary), plus a "touch at
// point" binding, the gamepad device choice and the analog deadzone.
//
// Settings layout (see app/Settings.h):
//   input/profiles                      QStringList of profile names
//   input/currentProfile                QString
//   input/profile/<name>/key_<DSKey>    Binding::toString()   e.g. "key:88"
//   input/profile/<name>/pad_<DSKey>    Binding::toString()   e.g. "button:1"
//   input/profile/<name>/touch_key      Binding::toString()
//   input/profile/<name>/touch_pad      Binding::toString()
//   input/profile/<name>/touch_x        int 0..255
//   input/profile/<name>/touch_y        int 0..191
//   input/profile/<name>/turbo_pad      Binding::toString()   (keyboard turbo is a hotkey)
//   input/profile/<name>/device         "" = any controller, "none" = keyboard only,
//                                       otherwise an SDL joystick GUID string
//   input/profile/<name>/deadzone       int percent 0..90
//   input/profile/<name>/stickDpad      bool: left stick also drives the D-pad
//
// Right Shift: Qt reports both Shift keys as Qt::Key_Shift. On Windows we tell
// them apart with QKeyEvent::nativeScanCode() (0x36 = right shift) and fall back
// to nativeVirtualKey() == VK_RSHIFT (0xA1). A right shift press is normalised
// to the pseudo key code kKeyRightShift; Qt::Key_Shift then means LEFT shift
// only. On platforms where the scan code is unknown, right shift reads as
// Qt::Key_Shift, so the default Select binding (Right Shift) would not fire
// there; users can rebind it.
#include "input/InputTypes.h"

#include <QPoint>
#include <QString>
#include <QStringList>
#include <array>

class QKeyEvent;

namespace Sunny {

// Pseudo Qt key code for Right Shift (outside the range Qt uses for real keys).
inline constexpr int kKeyRightShift = 0x0110'0020;

struct Binding {
    enum Type { None = 0, Key, PadButton, PadAxis };

    Type type = None;
    int code = 0;      // Qt::Key (or kKeyRightShift), SDL_GameControllerButton or SDL_GameControllerAxis
    int axisDir = 0;   // PadAxis only: +1 or -1

    Binding() = default;
    Binding(Type t, int c, int dir = 0) : type(t), code(c), axisDir(dir) {}

    static Binding key(int qtKey) { return {Key, qtKey}; }
    static Binding padButton(int sdlButton) { return {PadButton, sdlButton}; }
    static Binding padAxis(int sdlAxis, int dir) { return {PadAxis, sdlAxis, dir < 0 ? -1 : 1}; }

    bool isNone() const { return type == None; }
    bool isKeyboard() const { return type == Key; }
    bool isPad() const { return type == PadButton || type == PadAxis; }

    // "none", "key:<int>", "button:<int>", "axis:<int>+", "axis:<int>-"
    QString toString() const;
    static Binding fromString(const QString& s);   // unknown/malformed -> None

    // UI text: "X", "Right Shift", "Pad A", "Pad LeftX+", "[not set]" for None.
    QString displayName() const;

    // Key code for a key event, with Right Shift normalised to kKeyRightShift.
    // Returns 0 for events that can't be bound (unknown key).
    static int keyCodeFromEvent(const QKeyEvent* e);

    bool operator==(const Binding& o) const {
        return type == o.type && (type == None || (code == o.code && (type != PadAxis || axisDir == o.axisDir)));
    }
    bool operator!=(const Binding& o) const { return !(*this == o); }
};

inline constexpr int kDSKeyCount = static_cast<int>(DSKey::Count);

// UI label of a DS key ("A", "Up", "Select", ...).
QString dsKeyLabel(DSKey k);

struct Profile {
    QString name = QStringLiteral("Default");
    std::array<Binding, kDSKeyCount> keys{};   // keyboard (primary)
    std::array<Binding, kDSKeyCount> pad{};    // gamepad (secondary)
    Binding touchKey;
    Binding touchPad;
    QPoint touchPoint{128, 96};                // DS bottom-screen coordinates
    Binding turboPad;                          // gamepad binding for the Turbo hotkey
    QString device;                            // "" any, "none" keyboard only, else SDL GUID
    int deadzone = 25;                         // percent
    bool stickAsDpad = true;

    Binding& keyBinding(DSKey k) { return keys[static_cast<int>(k)]; }
    const Binding& keyBinding(DSKey k) const { return keys[static_cast<int>(k)]; }
    Binding& padBinding(DSKey k) { return pad[static_cast<int>(k)]; }
    const Binding& padBinding(DSKey k) const { return pad[static_cast<int>(k)]; }

    static Binding defaultKey(DSKey k);
    static Binding defaultPad(DSKey k);
    static Profile defaults(const QString& name = QStringLiteral("Default"));

    // Settings I/O. Missing entries fall back to the defaults.
    static Profile load(const QString& name);
    void save() const;
};

namespace Profiles {
QStringList names();                     // never empty (falls back to {"Default"})
void setNames(const QStringList& names);
QString current();                       // a member of names()
void setCurrent(const QString& name);
Profile loadCurrent();
// Profile names are used as settings groups, so '/' and '\' are not allowed.
bool isValidName(const QString& name);
} // namespace Profiles

} // namespace Sunny
