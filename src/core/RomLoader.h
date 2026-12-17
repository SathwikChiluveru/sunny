#pragma once
#include <QByteArray>
#include <QString>

namespace Sunny {
// Loads whole ROM bytes from .nds or first .nds inside .zip/.7z (libarchive).
// Returns empty array + sets *error on failure.
QByteArray loadRom(const QString& path, QString* error = nullptr);
// Reads at most `maxBytes` from the start of the ROM (for game list scanning).
QByteArray loadRomPrefix(const QString& path, qint64 maxBytes, QString* error = nullptr);
// Battery save path: next to ROM as <basename>.sav if Settings SaveNextToRom, else savesDir()/<basename>.sav
QString batterySavePath(const QString& romPath);
bool isSupportedRomFile(const QString& path); // .nds .zip .7z (case-insensitive)
// DS header CRC16 (CRC-16/MODBUS over bytes 0x000-0x15D, stored LE at 0x15E).
quint16 ndsHeaderCrc16(const char* data, int len);
// True if `rom` is at least 0x200 bytes and its header checksum matches.
// Rejects junk files before melonDS runs them.
bool hasValidNdsHeader(const QByteArray& rom);
}
