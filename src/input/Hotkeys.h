#pragma once
// Hotkey names, labels, defaults and persisted key sequences.
// Stored as "hotkeys/<hotkeyName()>" -> QKeySequence::toString(PortableText).
// A stored empty string means "cleared"; a missing entry means "default".
#include "input/InputTypes.h"

#include <QKeySequence>
#include <QString>

namespace Sunny {

inline constexpr int kHotkeyCount = static_cast<int>(Hotkey::Count);

QString hotkeyName(Hotkey h);            // stable settings id, e.g. "ToggleSpeedLimit"
QString hotkeyLabel(Hotkey h);           // UI text, e.g. "Toggle Speed Limit"
QKeySequence defaultHotkey(Hotkey h);
QKeySequence hotkeySequence(Hotkey h);   // from settings (default if never set)
void setHotkeySequence(Hotkey h, const QKeySequence& seq);

} // namespace Sunny
