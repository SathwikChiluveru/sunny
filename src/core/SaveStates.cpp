#include "core/SaveStates.h"

#include <QFileInfo>

#include "app/Settings.h"

namespace Sunny {

namespace {

// Make a game key safe to use as a single Windows path component.
QString sanitizeKey(const QString& key)
{
    QString out;
    out.reserve(key.size());
    for (const QChar c : key) {
        if (c.unicode() < 0x20 || QStringLiteral("<>:\"/\\|?*").contains(c))
            out += QLatin1Char('_');
        else
            out += c;
    }
    out = out.trimmed();
    while (out.endsWith(QLatin1Char('.')))
        out.chop(1);
    if (out.isEmpty())
        out = QStringLiteral("unknown");
    return out;
}

} // namespace

QString stateFilePath(const QString& gameKey, int slot)
{
    if (slot < kQuickSlot || slot > kNumSlots)
        return {};
    const QString file = (slot == kQuickSlot)
        ? QStringLiteral("quick.mln")
        : QStringLiteral("slot%1.mln").arg(slot);
    return Settings::statesDir() + QLatin1Char('/') + sanitizeKey(gameKey) + QLatin1Char('/') + file;
}

QDateTime stateTimestamp(const QString& gameKey, int slot)
{
    const QString path = stateFilePath(gameKey, slot);
    if (path.isEmpty())
        return {};
    const QFileInfo fi(path);
    if (!fi.isFile() || fi.size() == 0)
        return {};
    return fi.lastModified();
}

} // namespace Sunny
