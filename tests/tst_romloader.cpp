#include <QtTest>
#include "core/RomLoader.h"

class TstRomLoader : public QObject {
    Q_OBJECT
private slots:
    void crcKnownVector()
    {
        // CRC-16/MODBUS check value for "123456789" is 0x4B37.
        QCOMPARE(Sunny::ndsHeaderCrc16("123456789", 9), quint16(0x4B37));
    }
    void validHeaderAccepted()
    {
        QByteArray rom(0x4000, '\0');
        memcpy(rom.data(), "TESTGAME\0\0\0\0ABCE01", 18);
        const quint16 crc = Sunny::ndsHeaderCrc16(rom.constData(), 0x15E);
        rom[0x15E] = char(crc & 0xFF);
        rom[0x15F] = char(crc >> 8);
        QVERIFY(Sunny::hasValidNdsHeader(rom));
    }
    void junkRejected()
    {
        QByteArray rom(0x4000, '\x5A');
        QVERIFY(!Sunny::hasValidNdsHeader(rom));
        QVERIFY(!Sunny::hasValidNdsHeader(QByteArray(0x100, '\0')));
    }
    void supportedExtensions()
    {
        QVERIFY(Sunny::isSupportedRomFile("a/Pokemon.NDS"));
        QVERIFY(Sunny::isSupportedRomFile("b.zip"));
        QVERIFY(Sunny::isSupportedRomFile("c.7z"));
        QVERIFY(!Sunny::isSupportedRomFile("d.3ds"));
    }
};
QTEST_GUILESS_MAIN(TstRomLoader)
#include "tst_romloader.moc"
