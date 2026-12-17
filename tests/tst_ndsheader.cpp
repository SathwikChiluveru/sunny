// Unit tests for the NDS header/banner parser on synthetic data.
#include <QtTest>

#include "core/NdsHeader.h"

using namespace Sunny;

namespace {

constexpr int kBannerOff = 0x1000;

void putU16(QByteArray& d, int off, quint16 v) {
    d[off] = char(v & 0xFF);
    d[off + 1] = char(v >> 8);
}

void putU32(QByteArray& d, int off, quint32 v) {
    for (int i = 0; i < 4; ++i)
        d[off + i] = char((v >> (8 * i)) & 0xFF);
}

void putAscii(QByteArray& d, int off, const char* s) {
    for (int i = 0; s[i]; ++i)
        d[off + i] = s[i];
}

void putUtf16(QByteArray& d, int off, const QString& s) {
    for (int i = 0; i < s.size(); ++i)
        putU16(d, off + i * 2, s.at(i).unicode());
}

// 0x4000-byte image: header + v1 banner at kBannerOff.
QByteArray makeRom(bool withBanner) {
    QByteArray d(0x4000, '\0');
    putAscii(d, 0x000, "POKEMON PL");
    putAscii(d, 0x00C, "CPUE");
    putAscii(d, 0x010, "01");
    if (!withBanner)
        return d;

    putU32(d, 0x68, kBannerOff);
    putU16(d, kBannerOff, 0x0001);  // version 1

    // Palette: index 1 = pure red (BGR555 0x001F), index 2 = pure blue (0x7C00).
    putU16(d, kBannerOff + 0x220 + 1 * 2, 0x001F);
    putU16(d, kBannerOff + 0x220 + 2 * 2, 0x7C00);

    // Tile 0, row 0, first byte: left pixel (low nibble) = 1, right pixel = 0.
    d[kBannerOff + 0x20 + 0] = char(0x01);
    // Tile 1 (x = 8..15, y = 0..7), row 2, byte 1 -> pixels (10,2) low and (11,2) high.
    d[kBannerOff + 0x20 + 32 + 2 * 4 + 1] = char(0x20);

    putUtf16(d, kBannerOff + 0x240 + 0 * 0x100, QStringLiteral("JP Title\nJP Maker"));
    putUtf16(d, kBannerOff + 0x240 + 1 * 0x100,
             QStringLiteral("Pokemon Platinum\nVersion\nNintendo"));
    return d;
}

} // namespace

class TestNdsHeader : public QObject {
    Q_OBJECT
private slots:
    void headerFields() {
        const auto info = parseNdsInfo(makeRom(true));
        QVERIFY(info.has_value());
        QCOMPARE(info->internalTitle, QStringLiteral("POKEMON PL"));
        QCOMPARE(info->gameCode, QStringLiteral("CPUE"));
        QCOMPARE(info->makerCode, QStringLiteral("01"));
        QCOMPARE(info->region, QStringLiteral("USA"));
    }

    void regionVariants() {
        QByteArray d = makeRom(false);
        d[0x00F] = 'P';
        QCOMPARE(parseNdsInfo(d)->region, QStringLiteral("Europe"));
        d[0x00F] = 'J';
        QCOMPARE(parseNdsInfo(d)->region, QStringLiteral("Japan"));
        d[0x00F] = 'O';
        QCOMPARE(parseNdsInfo(d)->region, QStringLiteral("World"));
    }

    void bannerEnglishTitle() {
        const auto info = parseNdsInfo(makeRom(true));
        QVERIFY(info.has_value());
        QCOMPARE(info->title, QStringLiteral("Pokemon Platinum"));
        QCOMPARE(info->subtitle, QStringLiteral("Version - Nintendo"));
    }

    void englishFallsBackToJapanese() {
        QByteArray d = makeRom(true);
        for (int i = 0; i < 0x100; ++i)
            d[kBannerOff + 0x340 + i] = 0;
        const auto info = parseNdsInfo(d);
        QCOMPARE(info->title, QStringLiteral("JP Title"));
        QCOMPARE(info->subtitle, QStringLiteral("JP Maker"));
    }

    void iconPixels() {
        const auto info = parseNdsInfo(makeRom(true));
        QVERIFY(info.has_value());
        QVERIFY(!info->icon.isNull());
        QCOMPARE(info->icon.size(), QSize(32, 32));

        const QRgb left = info->icon.pixel(0, 0);
        QCOMPARE(qAlpha(left), 255);
        QCOMPARE(qRed(left), 255);
        QCOMPARE(qGreen(left), 0);
        QCOMPARE(qBlue(left), 0);

        QCOMPARE(qAlpha(info->icon.pixel(1, 0)), 0);  // index 0 transparent
        QCOMPARE(qAlpha(info->icon.pixel(10, 2)), 0);

        const QRgb blue = info->icon.pixel(11, 2);
        QCOMPARE(qAlpha(blue), 255);
        QCOMPARE(qBlue(blue), 255);
        QCOMPARE(qRed(blue), 0);
    }

    void shortBufferIsNullopt() {
        QVERIFY(!parseNdsInfo(QByteArray(0x1FF, '\0')).has_value());
        QVERIFY(!parseNdsInfo(QByteArray()).has_value());
    }

    void noBannerGivesInfoWithoutIcon() {
        const auto info = parseNdsInfo(makeRom(false));
        QVERIFY(info.has_value());
        QVERIFY(info->icon.isNull());
        QCOMPARE(info->gameCode, QStringLiteral("CPUE"));
        QCOMPARE(info->title, QStringLiteral("POKEMON PL"));  // falls back to internal title
        QVERIFY(info->subtitle.isEmpty());
    }

    void truncatedBannerIgnored() {
        QByteArray d = makeRom(true);
        d.truncate(kBannerOff + 0x100);
        const auto info = parseNdsInfo(d);
        QVERIFY(info.has_value());
        QVERIFY(info->icon.isNull());
        QCOMPARE(info->title, QStringLiteral("POKEMON PL"));
    }
};

QTEST_GUILESS_MAIN(TestNdsHeader)
#include "tst_ndsheader.moc"
