#include "ui/GameListWorker.h"

#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMutexLocker>
#include <QSaveFile>
#include <QFile>

#include "app/Settings.h"
#include "core/RomLoader.h"

namespace Sunny {

// ---------------------------------------------------------------------------
// Settings helpers

QList<GameDir> loadGameDirs() {
    QList<GameDir> out;
    const QStringList raw = Settings::get().value(QString::fromLatin1(Keys::GameDirs)).toStringList();
    for (const QString& s : raw) {
        GameDir d;
        const qsizetype bar = s.lastIndexOf(QLatin1Char('|'));
        if (bar >= 0) {
            d.path = s.left(bar);
            d.recursive = s.mid(bar + 1).trimmed() != QLatin1String("0");
        } else {
            d.path = s;
            d.recursive = true;
        }
        d.path = QDir::cleanPath(d.path);
        if (!d.path.isEmpty())
            out << d;
    }
    return out;
}

void saveGameDirs(const QList<GameDir>& dirs) {
    QStringList raw;
    for (const GameDir& d : dirs)
        raw << d.path + (d.recursive ? QStringLiteral("|1") : QStringLiteral("|0"));
    Settings::get().setValue(QString::fromLatin1(Keys::GameDirs), raw);
    Settings::get().sync();
}

// ---------------------------------------------------------------------------
// Cache

namespace {
constexpr quint32 kCacheMagic = 0x50444743;  // "PDGC"
constexpr quint32 kCacheVersion = 1;
}

QString GameInfoCache::defaultFile() {
    return Settings::userDir() + QStringLiteral("/cache/gamelist.cache");
}

bool GameInfoCache::find(const QString& path, qint64 mtime, qint64 size, NdsInfo* out,
                         bool* valid) const {
    QMutexLocker lock(&m_mutex);
    const auto it = m_map.constFind(path);
    if (it == m_map.constEnd() || it->mtime != mtime || it->size != size)
        return false;
    if (out)
        *out = it->info;
    if (valid)
        *valid = it->valid;
    return true;
}

void GameInfoCache::insert(const QString& path, qint64 mtime, qint64 size,
                           const std::optional<NdsInfo>& info) {
    QMutexLocker lock(&m_mutex);
    Entry e;
    e.mtime = mtime;
    e.size = size;
    e.valid = info.has_value();
    if (info)
        e.info = *info;
    m_map.insert(path, e);
    m_dirty = true;
}

void GameInfoCache::retainOnly(const QHash<QString, bool>& keep) {
    QMutexLocker lock(&m_mutex);
    for (auto it = m_map.begin(); it != m_map.end();) {
        if (!keep.contains(it.key())) {
            it = m_map.erase(it);
            m_dirty = true;
        } else {
            ++it;
        }
    }
}

void GameInfoCache::ensureLoaded() {
    QMutexLocker lock(&m_mutex);
    if (m_loaded)
        return;
    m_loaded = true;

    QFile f(defaultFile());
    if (!f.open(QIODevice::ReadOnly))
        return;
    QDataStream in(&f);
    in.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0, version = 0, count = 0;
    in >> magic >> version >> count;
    if (magic != kCacheMagic || version != kCacheVersion || in.status() != QDataStream::Ok)
        return;

    QHash<QString, Entry> loaded;
    for (quint32 i = 0; i < count; ++i) {
        QString path;
        Entry e;
        in >> path >> e.mtime >> e.size >> e.valid >> e.info.internalTitle >> e.info.gameCode >>
            e.info.makerCode >> e.info.region >> e.info.title >> e.info.subtitle >> e.info.icon;
        if (in.status() != QDataStream::Ok)
            return;  // corrupt: ignore the whole file
        loaded.insert(path, e);
    }
    // Entries inserted before loading finished win.
    for (auto it = loaded.cbegin(); it != loaded.cend(); ++it)
        if (!m_map.contains(it.key()))
            m_map.insert(it.key(), it.value());
}

void GameInfoCache::saveIfDirty() {
    QMutexLocker lock(&m_mutex);
    if (!m_dirty)
        return;

    const QString file = defaultFile();
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return;
    QDataStream out(&f);
    out.setVersion(QDataStream::Qt_6_0);
    out << kCacheMagic << kCacheVersion << quint32(m_map.size());
    for (auto it = m_map.cbegin(); it != m_map.cend(); ++it) {
        const Entry& e = it.value();
        out << it.key() << e.mtime << e.size << e.valid << e.info.internalTitle << e.info.gameCode
            << e.info.makerCode << e.info.region << e.info.title << e.info.subtitle << e.info.icon;
    }
    if (f.commit())
        m_dirty = false;
}

// ---------------------------------------------------------------------------
// Scanning

QString directorySignature(const QString& dir) {
    const QFileInfoList list =
        QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    QString sig;
    for (const QFileInfo& fi : list) {
        if (fi.isDir()) {
            sig += QStringLiteral("D:") + fi.fileName() + QLatin1Char('\n');
        } else if (isSupportedRomFile(fi.absoluteFilePath())) {
            sig += fi.fileName() + QLatin1Char('|') + QString::number(fi.size()) + QLatin1Char('|') +
                   QString::number(fi.lastModified().toMSecsSinceEpoch()) +
                   QLatin1Char('\n');
        }
    }
    return sig;
}

ScanResult scanGameDirs(const QList<GameDir>& dirs, GameInfoCache& cache,
                        const std::atomic_bool& cancel,
                        const std::function<void(const QList<GameEntry>&)>& emitBatch) {
    constexpr int kBatchSize = 16;
    ScanResult result;
    QHash<QString, bool> seen;

    cache.ensureLoaded();

    for (int i = 0; i < dirs.size(); ++i) {
        if (cancel.load())
            return result;
        const GameDir& gd = dirs.at(i);
        const QFileInfo dirInfo(gd.path);
        if (!dirInfo.isDir())
            continue;

        result.watchDirs << dirInfo.absoluteFilePath();

        QList<GameEntry> batch;
        QDirIterator it(gd.path, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                        gd.recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
        while (it.hasNext()) {
            if (cancel.load())
                return result;
            it.next();
            const QFileInfo fi = it.fileInfo();
            const QString path = fi.absoluteFilePath();
            if (fi.isDir()) {
                if (gd.recursive)
                    result.watchDirs << path;
                continue;
            }
            if (!isSupportedRomFile(path))
                continue;

            GameEntry e;
            e.dirIndex = i;
            e.path = path;
            e.fileName = fi.fileName();
            e.fileType = fi.suffix().toUpper();
            e.size = fi.size();
            const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();

            bool valid = false;
            if (cache.find(path, mtime, e.size, &e.info, &valid)) {
                e.hasInfo = valid;
            } else {
                const std::optional<NdsInfo> info = readNdsInfoFromFile(path);
                cache.insert(path, mtime, e.size, info);
                e.hasInfo = info.has_value();
                if (info)
                    e.info = *info;
            }
            seen.insert(path, true);

            batch << e;
            if (batch.size() >= kBatchSize) {
                emitBatch(batch);
                batch.clear();
            }
        }
        if (!batch.isEmpty())
            emitBatch(batch);
    }

    for (const QString& d : std::as_const(result.watchDirs)) {
        if (cancel.load())
            return result;
        result.signatures.insert(d, directorySignature(d));
    }

    cache.retainOnly(seen);
    cache.saveIfDirty();
    return result;
}

} // namespace Sunny
