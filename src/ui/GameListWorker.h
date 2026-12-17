#pragma once
// Background game-directory scanning for the game list. No widgets here: the
// scan runs on a pool thread and hands plain data back to the GUI thread.
#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>

#include "core/NdsHeader.h"

namespace Sunny {

struct GameDir {
    QString path;
    bool recursive = true;
};

// Settings::Keys::GameDirs <-> list ("path|0/1").
QList<GameDir> loadGameDirs();
void saveGameDirs(const QList<GameDir>& dirs);

struct GameEntry {
    int dirIndex = -1;
    QString path;       // absolute file path
    QString fileName;   // name incl. extension
    QString fileType;   // "NDS", "ZIP", "7Z"
    qint64 size = 0;
    bool hasInfo = false;
    NdsInfo info;
};

// Thread-safe NdsInfo cache keyed by path, validated by mtime + size.
// Persisted to Settings::userDir()/cache/gamelist.cache.
class GameInfoCache {
public:
    static QString defaultFile();

    // Returns true if a cached result exists for this exact file version.
    // *valid is false if the file was previously unreadable.
    bool find(const QString& path, qint64 mtime, qint64 size, NdsInfo* out, bool* valid) const;
    void insert(const QString& path, qint64 mtime, qint64 size, const std::optional<NdsInfo>& info);
    // Drops every entry whose path isn't in `keep`.
    void retainOnly(const QHash<QString, bool>& keep);

    void ensureLoaded();   // loads defaultFile() once
    void saveIfDirty();    // writes defaultFile() if changed

private:
    struct Entry {
        qint64 mtime = 0;
        qint64 size = 0;
        bool valid = false;
        NdsInfo info;
    };
    mutable QMutex m_mutex;
    QHash<QString, Entry> m_map;
    bool m_loaded = false;
    bool m_dirty = false;
};

// Cheap fingerprint of a single directory level (ROM names/sizes/mtimes and
// subfolder names). Used to ignore watcher events that don't affect the list
// (e.g. a .sav being written next to the ROM).
QString directorySignature(const QString& dir);

struct ScanResult {
    QStringList watchDirs;
    QHash<QString, QString> signatures;  // dir -> directorySignature(dir)
};

// Scans `dirs` (honouring each dir's recursive flag). Calls `emitBatch` from the
// calling thread with small batches of entries as they are found. Stops early
// if `cancel` becomes true.
ScanResult scanGameDirs(const QList<GameDir>& dirs, GameInfoCache& cache,
                        const std::atomic_bool& cancel,
                        const std::function<void(const QList<GameEntry>&)>& emitBatch);

} // namespace Sunny
