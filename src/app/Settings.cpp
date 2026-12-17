#include "app/Settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QSettings>
#include <QStandardPaths>

#include <memory>

namespace Sunny {

struct Settings::Impl {
    mutable QMutex mutex;
    std::unique_ptr<QSettings> qs;
};

namespace {

QString computeUserDir()
{
    // Portable mode: <exe dir>/user exists.
    if (QCoreApplication::instance()) {
        const QString portable = QCoreApplication::applicationDirPath() + QStringLiteral("/user");
        if (QFileInfo(portable).isDir())
            return QDir::cleanPath(portable);
    }

    QString base = qEnvironmentVariable("APPDATA");
    if (!base.isEmpty())
        return QDir::cleanPath(QDir::fromNativeSeparators(base) + QStringLiteral("/Sunny"));

    // Non-Windows / unusual environment fallback.
    base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (base.isEmpty())
        base = QDir::homePath();
    return QDir::cleanPath(base + QStringLiteral("/Sunny"));
}

QString ensureDir(const QString& path)
{
    QDir().mkpath(path);
    return path;
}

} // namespace

Settings& Settings::get()
{
    static Settings instance;
    return instance;
}

Settings::Settings() : d(new Impl)
{
    const QString dir = userDir();
    d->qs = std::make_unique<QSettings>(dir + QStringLiteral("/config.ini"), QSettings::IniFormat);
}

QString Settings::userDir()
{
    static QMutex m;
    static QString cached;
    QMutexLocker lock(&m);
    if (!QCoreApplication::instance()) {
        // Can't detect portable mode yet; don't cache the answer.
        const QString dir = computeUserDir();
        QDir().mkpath(dir);
        return dir;
    }
    if (cached.isEmpty()) {
        cached = computeUserDir();
        QDir().mkpath(cached);
    }
    return cached;
}

QString Settings::statesDir()
{
    return ensureDir(userDir() + QStringLiteral("/states"));
}

QString Settings::savesDir()
{
    return ensureDir(userDir() + QStringLiteral("/saves"));
}

QVariant Settings::value(const QString& key, const QVariant& def) const
{
    QMutexLocker lock(&d->mutex);
    return d->qs->value(key, def);
}

void Settings::setValue(const QString& key, const QVariant& v)
{
    QMutexLocker lock(&d->mutex);
    d->qs->setValue(key, v);
}

void Settings::sync()
{
    QMutexLocker lock(&d->mutex);
    d->qs->sync();
}

} // namespace Sunny
