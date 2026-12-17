// NDS cartridge header + banner parser.
#include "core/NdsHeader.h"
#include "core/RomLoader.h"

#include <QStringList>
#include <array>

namespace Sunny {

namespace {

constexpr qsizetype kHeaderSize = 0x200;
constexpr qsizetype kBannerOffsetField = 0x68;
constexpr qsizetype kBannerIconOffset = 0x20;      // 0x200 bytes of 4bpp tiles
constexpr qsizetype kBannerPaletteOffset = 0x220;  // 16 x u16 BGR555
constexpr qsizetype kBannerTitleOffset = 0x240;    // 0x100 bytes per language
constexpr qsizetype kBannerTitleSize = 0x100;
constexpr qsizetype kBannerMinSize = 0x840;        // version 1 banner size

// Banner title language slots.
enum Lang { Japanese = 0, English, French, German, Italian, Spanish, Chinese, Korean };

quint16 readU16(const QByteArray& d, qsizetype off) {
    const auto* p = reinterpret_cast<const uchar*>(d.constData()) + off;
    return quint16(p[0] | (p[1] << 8));
}

quint32 readU32(const QByteArray& d, qsizetype off) {
    const auto* p = reinterpret_cast<const uchar*>(d.constData()) + off;
    return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
}

QString readAscii(const QByteArray& d, qsizetype off, qsizetype len) {
    QByteArray raw = d.mid(off, len);
    const qsizetype nul = raw.indexOf('\0');
    if (nul >= 0)
        raw.truncate(nul);
    QString s;
    s.reserve(raw.size());
    for (char c : raw) {
        const auto u = static_cast<uchar>(c);
        s.append((u >= 0x20 && u < 0x7F) ? QChar(u) : QChar(u'?'));
    }
    return s.trimmed();
}

QString readUtf16Title(const QByteArray& d, qsizetype off) {
    QString s;
    s.reserve(kBannerTitleSize / 2);
    for (qsizetype i = 0; i < kBannerTitleSize; i += 2) {
        const quint16 ch = readU16(d, off + i);
        if (ch == 0)
            break;
        s.append(QChar(ch));
    }
    return s;
}

QString regionFromCode(const QString& gameCode) {
    if (gameCode.size() < 4)
        return QStringLiteral("Unknown");
    switch (gameCode.at(3).toLatin1()) {
    case 'E': return QStringLiteral("USA");
    case 'P': return QStringLiteral("Europe");
    case 'J': return QStringLiteral("Japan");
    case 'K': return QStringLiteral("Korea");
    case 'D': return QStringLiteral("Germany");
    case 'F': return QStringLiteral("France");
    case 'I': return QStringLiteral("Italy");
    case 'S': return QStringLiteral("Spain");
    case 'H': return QStringLiteral("Netherlands");
    case 'R': return QStringLiteral("Russia");
    case 'U': return QStringLiteral("Australia");
    case 'C': return QStringLiteral("China");
    case 'V': case 'X': case 'Y': case 'Z': return QStringLiteral("Europe");
    case 'O': case 'A': return QStringLiteral("World");
    default: return QStringLiteral("Unknown");
    }
}

inline int expand5(int v) { return (v << 3) | (v >> 2); }

QImage decodeIcon(const QByteArray& d, qsizetype banner) {
    std::array<QRgb, 16> pal{};
    for (int i = 0; i < 16; ++i) {
        const quint16 c = readU16(d, banner + kBannerPaletteOffset + i * 2);
        const int r = expand5(c & 0x1F);
        const int g = expand5((c >> 5) & 0x1F);
        const int b = expand5((c >> 10) & 0x1F);
        pal[i] = (i == 0) ? qRgba(0, 0, 0, 0) : qRgba(r, g, b, 255);
    }

    QImage img(32, 32, QImage::Format_ARGB32);
    const auto* bits = reinterpret_cast<const uchar*>(d.constData()) + banner + kBannerIconOffset;
    // 4x4 tiles of 8x8 pixels, 32 bytes per tile, 2 pixels per byte (low nibble = left).
    for (int tile = 0; tile < 16; ++tile) {
        const int tx = (tile % 4) * 8;
        const int ty = (tile / 4) * 8;
        const uchar* t = bits + tile * 32;
        for (int row = 0; row < 8; ++row) {
            auto* line = reinterpret_cast<QRgb*>(img.scanLine(ty + row));
            for (int col = 0; col < 8; col += 2) {
                const uchar byte = t[row * 4 + col / 2];
                line[tx + col] = pal[byte & 0x0F];
                line[tx + col + 1] = pal[byte >> 4];
            }
        }
    }
    return img;
}

} // namespace

std::optional<NdsInfo> parseNdsInfo(const QByteArray& data) {
    if (data.size() < kHeaderSize)
        return std::nullopt;

    NdsInfo info;
    info.internalTitle = readAscii(data, 0x000, 12);
    info.gameCode = readAscii(data, 0x00C, 4);
    info.makerCode = readAscii(data, 0x010, 2);
    info.region = regionFromCode(info.gameCode);

    const quint32 bannerOff = readU32(data, kBannerOffsetField);
    if (bannerOff != 0 && bannerOff >= quint32(kHeaderSize) &&
        qint64(bannerOff) + kBannerMinSize <= qint64(data.size())) {
        const qsizetype b = qsizetype(bannerOff);
        const quint16 version = readU16(data, b);

        // Number of title slots present depends on banner version.
        int langCount = 6;
        if ((version & 0xFF) >= 2 && qint64(b) + 0x940 <= data.size())
            langCount = 7;
        if ((version & 0xFF) >= 3 && qint64(b) + 0xA40 <= data.size())
            langCount = 8;

        QString raw;
        const int order[] = {English, Japanese, French, German, Italian, Spanish, Chinese, Korean};
        for (int lang : order) {
            if (lang >= langCount)
                continue;
            raw = readUtf16Title(data, b + kBannerTitleOffset + lang * kBannerTitleSize);
            if (!raw.trimmed().isEmpty())
                break;
        }

        QStringList lines;
        for (const QString& l : raw.split(QLatin1Char('\n'))) {
            const QString t = l.trimmed();
            if (!t.isEmpty())
                lines << t;
        }
        if (!lines.isEmpty()) {
            info.title = lines.takeFirst();
            info.subtitle = lines.join(QStringLiteral(" - "));
        }

        if (version != 0)
            info.icon = decodeIcon(data, b);
    }

    if (info.title.isEmpty())
        info.title = info.internalTitle;
    return info;
}

std::optional<NdsInfo> readNdsInfoFromFile(const QString& path) {
    const QByteArray header = loadRomPrefix(path, kHeaderSize);
    if (header.size() < kHeaderSize)
        return std::nullopt;

    const quint32 bannerOff = readU32(header, kBannerOffsetField);
    // Sanity cap: banner must sit within the first 512 MiB.
    if (bannerOff == 0 || bannerOff < quint32(kHeaderSize) || bannerOff > 0x20000000u)
        return parseNdsInfo(header);

    const QByteArray full = loadRomPrefix(path, qint64(bannerOff) + 0xA40);
    if (full.size() < kHeaderSize)
        return parseNdsInfo(header);
    return parseNdsInfo(full);
}

} // namespace Sunny
