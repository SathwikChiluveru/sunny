#pragma once
#include <QDateTime>
#include <QString>

namespace Sunny {
inline constexpr int kNumSlots = 10;     // slots 1..10
inline constexpr int kQuickSlot = 0;     // slot 0 = quick save
// statesDir()/<gameCode or file basename>/slot<N>.mln  (quick: quick.mln)
QString stateFilePath(const QString& gameKey, int slot);
// Last-modified of slot file, or invalid QDateTime if empty.
QDateTime stateTimestamp(const QString& gameKey, int slot);
}
