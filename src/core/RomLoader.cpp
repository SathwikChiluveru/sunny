#include "core/RomLoader.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>

#include "app/Settings.h"

namespace Sunny {

namespace {

constexpr qint64 kMaxRomSize = 512LL * 1024 * 1024; // largest DS cart

void setError(QString* error, const QString& msg)
{
    if (error) *error = msg;
}

bool isArchive(const QString& path)
{
    const QString suf = QFileInfo(path).suffix().toLower();
    return suf == QLatin1String("zip") || suf == QLatin1String("7z");
}

QByteArray readPlainFile(const QString& path, qint64 maxBytes, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("Could not open %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
        return {};
    }
    const qint64 size = f.size();
    if (maxBytes < 0 && size > kMaxRomSize) {
        setError(error, QStringLiteral("%1 is too large to be a DS ROM.").arg(QFileInfo(path).fileName()));
        return {};
    }
    QByteArray data = (maxBytes >= 0) ? f.read(maxBytes) : f.readAll();
    if (data.isEmpty()) {
        setError(error, QStringLiteral("%1 is empty or unreadable.").arg(QFileInfo(path).fileName()));
        return {};
    }
    return data;
}

struct ArchiveGuard {
    archive* a;
    ~ArchiveGuard() { if (a) archive_read_free(a); }
};

QString entryName(archive_entry* e)
{
    if (const char* u = archive_entry_pathname_utf8(e))
        return QString::fromUtf8(u);
    if (const wchar_t* w = archive_entry_pathname_w(e))
        return QString::fromWCharArray(w);
    if (const char* p = archive_entry_pathname(e))
        return QString::fromLocal8Bit(p);
    return {};
}

// maxBytes < 0: whole entry.
QByteArray readFromArchive(const QString& path, qint64 maxBytes, QString* error)
{
    ArchiveGuard g{archive_read_new()};
    if (!g.a) {
        setError(error, QStringLiteral("Out of memory opening archive."));
        return {};
    }
    archive_read_support_filter_all(g.a);
    archive_read_support_format_zip(g.a);
    archive_read_support_format_7zip(g.a);

#ifdef _WIN32
    const std::wstring wpath = QDir::toNativeSeparators(path).toStdWString();
    int r = archive_read_open_filename_w(g.a, wpath.c_str(), 64 * 1024);
#else
    int r = archive_read_open_filename(g.a, QFile::encodeName(path).constData(), 64 * 1024);
#endif
    if (r != ARCHIVE_OK) {
        setError(error, QStringLiteral("Could not open archive %1: %2")
                            .arg(QFileInfo(path).fileName(), QString::fromLocal8Bit(archive_error_string(g.a))));
        return {};
    }

    archive_entry* entry = nullptr;
    while ((r = archive_read_next_header(g.a, &entry)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        if (archive_entry_filetype(entry) != AE_IFREG)
            continue;
        const QString name = entryName(entry);
        if (!name.endsWith(QLatin1String(".nds"), Qt::CaseInsensitive))
            continue;

        qint64 declared = archive_entry_size_is_set(entry) ? archive_entry_size(entry) : -1;
        if (maxBytes < 0 && declared > kMaxRomSize) {
            setError(error, QStringLiteral("%1 is too large to be a DS ROM.").arg(name));
            return {};
        }
        qint64 limit = (maxBytes >= 0) ? maxBytes : kMaxRomSize;
        QByteArray data;
        if (declared > 0)
            data.reserve(static_cast<qsizetype>(std::min(declared, limit)));

        char buf[64 * 1024];
        while (data.size() < limit) {
            const qint64 want = std::min<qint64>(sizeof(buf), limit - data.size());
            const la_ssize_t n = archive_read_data(g.a, buf, static_cast<size_t>(want));
            if (n < 0) {
                setError(error, QStringLiteral("Error extracting %1: %2")
                                    .arg(name, QString::fromLocal8Bit(archive_error_string(g.a))));
                return {};
            }
            if (n == 0)
                break;
            data.append(buf, static_cast<qsizetype>(n));
        }
        if (data.isEmpty()) {
            setError(error, QStringLiteral("%1 inside the archive is empty.").arg(name));
            return {};
        }
        return data;
    }

    if (r != ARCHIVE_EOF && r != ARCHIVE_OK) {
        setError(error, QStringLiteral("Error reading archive %1: %2")
                            .arg(QFileInfo(path).fileName(), QString::fromLocal8Bit(archive_error_string(g.a))));
        return {};
    }
    setError(error, QStringLiteral("No .nds file found inside %1.").arg(QFileInfo(path).fileName()));
    return {};
}

} // namespace

QByteArray loadRom(const QString& path, QString* error)
{
    if (!QFileInfo(path).isFile()) {
        setError(error, QStringLiteral("File not found: %1").arg(QDir::toNativeSeparators(path)));
        return {};
    }
    return isArchive(path) ? readFromArchive(path, -1, error) : readPlainFile(path, -1, error);
}

QByteArray loadRomPrefix(const QString& path, qint64 maxBytes, QString* error)
{
    if (maxBytes < 0) maxBytes = 0;
    if (!QFileInfo(path).isFile()) {
        setError(error, QStringLiteral("File not found: %1").arg(QDir::toNativeSeparators(path)));
        return {};
    }
    if (maxBytes == 0)
        return {};
    return isArchive(path) ? readFromArchive(path, maxBytes, error) : readPlainFile(path, maxBytes, error);
}

QString batterySavePath(const QString& romPath)
{
    const QFileInfo fi(romPath);
    const QString base = fi.completeBaseName() + QStringLiteral(".sav");
    const bool nextToRom = Settings::get().value(QString::fromLatin1(Keys::SaveNextToRom), true).toBool();
    if (nextToRom)
        return fi.absolutePath() + QLatin1Char('/') + base;
    return Settings::savesDir() + QLatin1Char('/') + base;
}

bool isSupportedRomFile(const QString& path)
{
    const QString suf = QFileInfo(path).suffix().toLower();
    return suf == QLatin1String("nds") || suf == QLatin1String("zip") || suf == QLatin1String("7z");
}

} // namespace Sunny

namespace Sunny {

quint16 ndsHeaderCrc16(const char* data, int len)
{
    quint16 crc = 0xFFFF;
    for (int i = 0; i < len; ++i) {
        crc ^= static_cast<quint8>(data[i]);
        for (int b = 0; b < 8; ++b)
            crc = (crc & 1) ? static_cast<quint16>((crc >> 1) ^ 0xA001) : static_cast<quint16>(crc >> 1);
    }
    return crc;
}

bool hasValidNdsHeader(const QByteArray& rom)
{
    if (rom.size() < 0x200)
        return false;
    const auto* p = reinterpret_cast<const quint8*>(rom.constData());
    const quint16 stored = static_cast<quint16>(p[0x15E] | (p[0x15F] << 8));
    return ndsHeaderCrc16(rom.constData(), 0x15E) == stored;
}

} // namespace Sunny
