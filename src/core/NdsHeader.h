#pragma once
// Pure ROM header/banner parser. Unit-tested with synthetic data.
#include <QByteArray>
#include <QImage>
#include <QString>
#include <optional>

namespace Sunny {

struct NdsInfo {
    QString internalTitle;   // header 0x000, 12 ASCII bytes
    QString gameCode;        // header 0x00C, 4 ASCII bytes e.g. "CPUE"
    QString makerCode;       // header 0x010, 2 bytes
    QString region;          // from gameCode[3]: E=USA, P=Europe, J=Japan, K=Korea, ... else "World"/"Unknown"
    QString title;           // banner English title, first line (lines split by '\n')
    QString subtitle;        // remaining lines joined with " - "
    QImage icon;             // 32x32 ARGB32, null if no banner
};

// `data` must contain at least the 0x200-byte header; banner is read from the
// offset at header 0x068 if `data` is long enough (banner is 0x840+ bytes).
std::optional<NdsInfo> parseNdsInfo(const QByteArray& data);

// Reads only what's needed (header + banner) from a .nds file, or the first .nds
// inside a .zip/.7z archive (via RomLoader).
std::optional<NdsInfo> readNdsInfoFromFile(const QString& path);

} // namespace Sunny
