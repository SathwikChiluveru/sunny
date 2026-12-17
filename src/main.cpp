#include <QApplication>
#include <QFileInfo>
#include <QIcon>
#include <QStyleFactory>
#include <QTimer>

#include <SDL.h>

#include "core/RomLoader.h"
#include "ui/MainWindow.h"

#ifndef SUNNY_VERSION_STRING
#define SUNNY_VERSION_STRING "0.1.0"
#endif

int main(int argc, char* argv[])
{
    SDL_SetMainReady();
    // resources.qrc lives in the sunny_lib static library.
    Q_INIT_RESOURCE(resources);

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Sunny"));
    QApplication::setOrganizationName(QStringLiteral("Sunny"));
    QApplication::setApplicationVersion(QStringLiteral(SUNNY_VERSION_STRING));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.svg")));

    // Light/dark theme follows Windows. The native "windows11" style (Qt 6.7+)
    // supports both; otherwise Fusion picks up the system color scheme.
    const QStringList styles = QStyleFactory::keys();
    if (styles.contains(QStringLiteral("windows11"), Qt::CaseInsensitive))
        QApplication::setStyle(QStringLiteral("windows11"));
    else
        QApplication::setStyle(QStringLiteral("Fusion"));

    Sunny::MainWindow window;
    window.show();

    // Optional: Sunny.exe <rom> boots directly.
    const QStringList args = QApplication::arguments();
    if (args.size() > 1) {
        const QString rom = args.at(1);
        if (QFileInfo::exists(rom) && Sunny::isSupportedRomFile(rom))
            QTimer::singleShot(0, &window, [&window, rom] { window.bootGame(rom); });
    }

    return app.exec();
}
