#include "input/Hotkeys.h"

#include "app/Settings.h"

#include <QCoreApplication>

namespace Sunny {

QString hotkeyName(Hotkey h)
{
    switch (h) {
    case Hotkey::ToggleSpeedLimit: return QStringLiteral("ToggleSpeedLimit");
    case Hotkey::Turbo:            return QStringLiteral("Turbo");
    case Hotkey::Pause:            return QStringLiteral("Pause");
    case Hotkey::Stop:             return QStringLiteral("Stop");
    case Hotkey::Restart:          return QStringLiteral("Restart");
    case Hotkey::SwapScreens:      return QStringLiteral("SwapScreens");
    case Hotkey::ToggleLayout:     return QStringLiteral("ToggleLayout");
    case Hotkey::Fullscreen:       return QStringLiteral("Fullscreen");
    case Hotkey::ExitFullscreen:   return QStringLiteral("ExitFullscreen");
    case Hotkey::QuickSave:        return QStringLiteral("QuickSave");
    case Hotkey::QuickLoad:        return QStringLiteral("QuickLoad");
    case Hotkey::SaveStateSlot:    return QStringLiteral("SaveStateSlot");
    case Hotkey::LoadStateSlot:    return QStringLiteral("LoadStateSlot");
    case Hotkey::NextSlot:         return QStringLiteral("NextSlot");
    case Hotkey::PrevSlot:         return QStringLiteral("PrevSlot");
    default:                       return QStringLiteral("Unknown%1").arg(static_cast<int>(h));
    }
}

QString hotkeyLabel(Hotkey h)
{
    const char* s = nullptr;
    switch (h) {
    case Hotkey::ToggleSpeedLimit: s = QT_TRANSLATE_NOOP("Hotkeys", "Toggle Speed Limit"); break;
    case Hotkey::Turbo:            s = QT_TRANSLATE_NOOP("Hotkeys", "Turbo Mode"); break;
    case Hotkey::Pause:            s = QT_TRANSLATE_NOOP("Hotkeys", "Continue/Pause Emulation"); break;
    case Hotkey::Stop:             s = QT_TRANSLATE_NOOP("Hotkeys", "Stop Emulation"); break;
    case Hotkey::Restart:          s = QT_TRANSLATE_NOOP("Hotkeys", "Restart Emulation"); break;
    case Hotkey::SwapScreens:      s = QT_TRANSLATE_NOOP("Hotkeys", "Swap Screens"); break;
    case Hotkey::ToggleLayout:     s = QT_TRANSLATE_NOOP("Hotkeys", "Toggle Screen Layout"); break;
    case Hotkey::Fullscreen:       s = QT_TRANSLATE_NOOP("Hotkeys", "Fullscreen"); break;
    case Hotkey::ExitFullscreen:   s = QT_TRANSLATE_NOOP("Hotkeys", "Exit Fullscreen"); break;
    case Hotkey::QuickSave:        s = QT_TRANSLATE_NOOP("Hotkeys", "Quick Save"); break;
    case Hotkey::QuickLoad:        s = QT_TRANSLATE_NOOP("Hotkeys", "Quick Load"); break;
    case Hotkey::SaveStateSlot:    s = QT_TRANSLATE_NOOP("Hotkeys", "Save to Selected Slot"); break;
    case Hotkey::LoadStateSlot:    s = QT_TRANSLATE_NOOP("Hotkeys", "Load from Selected Slot"); break;
    case Hotkey::NextSlot:         s = QT_TRANSLATE_NOOP("Hotkeys", "Select Next Slot"); break;
    case Hotkey::PrevSlot:         s = QT_TRANSLATE_NOOP("Hotkeys", "Select Previous Slot"); break;
    default:                       return hotkeyName(h);
    }
    return QCoreApplication::translate("Hotkeys", s);
}

QKeySequence defaultHotkey(Hotkey h)
{
    switch (h) {
    case Hotkey::ToggleSpeedLimit: return QKeySequence(Qt::CTRL | Qt::Key_Z);
    case Hotkey::Turbo:            return QKeySequence(Qt::Key_Tab);
    case Hotkey::Pause:            return QKeySequence(Qt::Key_F4);
    case Hotkey::Stop:             return QKeySequence(Qt::Key_F5);
    case Hotkey::Restart:          return QKeySequence(Qt::Key_F6);
    case Hotkey::SwapScreens:      return QKeySequence(Qt::Key_F9);
    case Hotkey::ToggleLayout:     return QKeySequence(Qt::Key_F10);
    case Hotkey::Fullscreen:       return QKeySequence(Qt::Key_F11);
    case Hotkey::ExitFullscreen:   return QKeySequence(Qt::Key_Escape);
    case Hotkey::QuickSave:        return QKeySequence(Qt::CTRL | Qt::Key_C);
    case Hotkey::QuickLoad:        return QKeySequence(Qt::CTRL | Qt::Key_V);
    case Hotkey::SaveStateSlot:    return QKeySequence(Qt::Key_F1);
    case Hotkey::LoadStateSlot:    return QKeySequence(Qt::Key_F2);
    case Hotkey::NextSlot:         return QKeySequence(Qt::Key_F3);
    case Hotkey::PrevSlot:         return QKeySequence(Qt::SHIFT | Qt::Key_F3);
    default:                       return {};
    }
}

static QString settingsKey(Hotkey h)
{
    return QStringLiteral("hotkeys/") + hotkeyName(h);
}

QKeySequence hotkeySequence(Hotkey h)
{
    const QVariant v = Settings::get().value(settingsKey(h));
    if (!v.isValid())
        return defaultHotkey(h);
    return QKeySequence::fromString(v.toString(), QKeySequence::PortableText);
}

void setHotkeySequence(Hotkey h, const QKeySequence& seq)
{
    Settings::get().setValue(settingsKey(h), seq.toString(QKeySequence::PortableText));
}

} // namespace Sunny
