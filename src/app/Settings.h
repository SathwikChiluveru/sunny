#pragma once
// Shared settings contract. All persistent config goes through here.
// Stored as INI via QSettings at Settings::userDir()/config.ini.
#include <QString>
#include <QStringList>
#include <QVariant>

namespace Sunny {

class Settings {
public:
    static Settings& get();

    // %APPDATA%/Sunny, or <exe dir>/user if that folder exists (portable).
    static QString userDir();
    static QString statesDir();   // userDir()/states
    static QString savesDir();    // userDir()/saves  (battery saves)

    QVariant value(const QString& key, const QVariant& def = {}) const;
    void setValue(const QString& key, const QVariant& v);
    void sync();

private:
    Settings();
    struct Impl; Impl* d;
};

// Well-known keys (value type, default)
namespace Keys {
inline constexpr const char* SpeedLimitEnabled = "speed/limitEnabled";  // bool, true
inline constexpr const char* SpeedLimitPercent = "speed/limitPercent";  // int, 100
inline constexpr const char* TurboPercent      = "speed/turboPercent";  // int, 400
inline constexpr const char* TurboIsToggle     = "speed/turboToggle";   // bool, false (hold)
inline constexpr const char* JitEnabled        = "core/jit";            // bool, true
inline constexpr const char* ThreadedRenderer  = "core/threadedRender"; // bool, true
inline constexpr const char* SaveNextToRom     = "core/saveNextToRom";  // bool, true
inline constexpr const char* AudioVolume       = "audio/volume";        // int 0..100, 100
inline constexpr const char* AudioMuted        = "audio/muted";         // bool, false
inline constexpr const char* AudioInterp       = "audio/interpolation"; // int (melonDS::AudioInterpolation), 0
inline constexpr const char* LayoutMode        = "view/layout";         // int (Sunny::LayoutMode), 0
inline constexpr const char* LayoutSwap        = "view/swap";           // bool, false
inline constexpr const char* LayoutRotate      = "view/rotate";         // int 0..3 (x90 deg), 0
inline constexpr const char* LargeScreenRatio  = "view/largeRatio";     // int 2..4, 3
inline constexpr const char* IntegerScaling    = "view/integerScale";   // bool, false
inline constexpr const char* LinearFilter      = "view/linearFilter";   // bool, false
inline constexpr const char* ShowFilterBar     = "view/filterBar";      // bool, true
inline constexpr const char* ShowStatusBar     = "view/statusBar";      // bool, true
inline constexpr const char* GameDirs          = "gamelist/dirs";       // QStringList of "path|recursive(0/1)"
inline constexpr const char* RecentFiles       = "gamelist/recent";     // QStringList, max 10
inline constexpr const char* PlayTimePrefix    = "playtime/";           // + gamecode -> qint64 seconds
inline constexpr const char* InputProfile      = "input/currentProfile";// QString, "Default"
inline constexpr const char* InputProfiles     = "input/profiles";      // QStringList of names
// input/profile/<name>/<binding> -> string from Sunny::Binding::toString()
// hotkeys/<Sunny::Hotkey name> -> QKeySequence string
inline constexpr const char* WindowGeometry    = "ui/geometry";         // QByteArray
inline constexpr const char* WindowState       = "ui/state";            // QByteArray
inline constexpr const char* GameListHeader    = "ui/gamelistHeader";   // QByteArray
}

} // namespace Sunny
