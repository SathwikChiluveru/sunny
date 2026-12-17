#include "ui/MainWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QUrl>
#include <algorithm>

#include "app/Settings.h"
#include "core/EmuThread.h"
#include "core/RomLoader.h"
#include "input/Hotkeys.h"
#include "input/InputManager.h"
#include "ui/GameList.h"
#include "ui/Layouts.h"
#include "ui/ScreenWidget.h"
#include "ui/configure/ConfigureDialog.h"

namespace Sunny {

namespace {

constexpr int kMaxRecentFiles = 10;
constexpr int kGameListPage = 0;
constexpr int kScreenPage = 1;

QVariant setting(const char* key, const QVariant& def = {})
{
    return Settings::get().value(QString::fromLatin1(key), def);
}

void setSetting(const char* key, const QVariant& v)
{
    Settings::get().setValue(QString::fromLatin1(key), v);
}

QString appTitle()
{
    return QStringLiteral("Sunny");
}

} // namespace

// ============================================================================
// Construction
// ============================================================================

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    setWindowTitle(appTitle());
    setAcceptDrops(true);

    m_emu = new EmuThread(this);
    m_input = new InputManager(this);

    createWidgets();
    createMenus();
    createStatusBar();
    connectEmu();
    applyShortcuts();
    updateLayoutChecks();
    updateActionStates();

    // Restore window geometry.
    const QByteArray geo = setting(Keys::WindowGeometry).toByteArray();
    if (geo.isEmpty() || !restoreGeometry(geo))
        resize(1024, 720);
    const QByteArray st = setting(Keys::WindowState).toByteArray();
    if (!st.isEmpty())
        restoreState(st);

    // Periodically bank play time so a crash doesn't lose a whole session.
    auto* playTimeTimer = new QTimer(this);
    playTimeTimer->setInterval(60 * 1000);
    connect(playTimeTimer, &QTimer::timeout, this, [this] {
        if (m_running && !m_paused) {
            flushPlayTime();
            startPlayTimer();
        }
    });
    playTimeTimer->start();

    m_emu->start();
    showGameList();
    m_gameList->populateAsync();
}

MainWindow::~MainWindow()
{
    shutdownEmulation();
}

void MainWindow::createWidgets()
{
    m_stack = new QStackedWidget(this);

    m_gameList = new GameList(m_stack);
    m_gameList->loadInterfaceLayout();
    m_gameList->setFilterVisible(setting(Keys::ShowFilterBar, true).toBool());

    m_screen = new ScreenWidget(m_emu, m_stack);
    m_screen->installEventFilter(this);

    m_stack->insertWidget(kGameListPage, m_gameList);
    m_stack->insertWidget(kScreenPage, m_screen);
    setCentralWidget(m_stack);

    connect(m_gameList, &GameList::gameChosen, this, &MainWindow::bootGame);
    connect(m_gameList, &GameList::openSaveFolderRequested, this, [this](const QString& path) {
        const QFileInfo fi(path);
        openFolder(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath());
    });
    connect(m_gameList, &GameList::addDirectoryRequested, m_gameList, &GameList::addDirectoryDialog);

    connect(m_input, &InputManager::keyMaskChanged, this, [this](quint32 mask) { m_emu->setKeyMask(mask); });
    connect(m_input, &InputManager::turboChanged, this, [this](bool on) {
        m_emu->setTurbo(on);
        if (m_running)
            statusBar()->showMessage(on ? tr("Turbo on") : tr("Turbo off"), 2000);
    });
    connect(m_input, &InputManager::touchPointChanged, m_screen, &ScreenWidget::setTouchOverride);
}

QAction* MainWindow::hotkeyAction(Hotkey h, QAction* action)
{
    m_hotkeyActions[static_cast<int>(h)] = action;
    action->setShortcutContext(Qt::WindowShortcut);
    // Also attach to the window itself so shortcuts keep working while the
    // menu bar is hidden in fullscreen.
    addAction(action);
    return action;
}

void MainWindow::applyShortcuts()
{
    for (int i = 0; i < static_cast<int>(Hotkey::Count); ++i) {
        if (QAction* a = m_hotkeyActions[i])
            a->setShortcut(hotkeySequence(static_cast<Hotkey>(i)));
    }
}

void MainWindow::createMenus()
{
    // ------------------------------------------------------------------ File
    QMenu* file = menuBar()->addMenu(tr("&File"));

    m_actLoadFile = file->addAction(tr("Load File..."), this, &MainWindow::onLoadFile);
    m_actLoadFile->setShortcut(QKeySequence::Open);
    addAction(m_actLoadFile);
    file->addSeparator();

    m_recentMenu = file->addMenu(tr("Recent Files"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::rebuildRecentFiles);
    rebuildRecentFiles();
    file->addSeparator();

    m_actOpenFolder = file->addAction(tr("Open Sunny Folder"), this,
                                      [this] { openFolder(Settings::userDir()); });
    file->addSeparator();

    m_actExit = file->addAction(tr("Exit"), this, &QWidget::close);
    m_actExit->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    m_actExit->setMenuRole(QAction::QuitRole);

    // ------------------------------------------------------------- Emulation
    QMenu* emu = menuBar()->addMenu(tr("&Emulation"));

    m_actPause = hotkeyAction(Hotkey::Pause, emu->addAction(tr("Start"), this, &MainWindow::onTogglePause));
    m_actStop = hotkeyAction(Hotkey::Stop, emu->addAction(tr("Stop"), this, &MainWindow::onStop));
    m_actRestart = hotkeyAction(Hotkey::Restart, emu->addAction(tr("Restart"), this, &MainWindow::onRestart));
    emu->addSeparator();

    // Persistent state actions (parented to the window so rebuilding the
    // submenus never deletes them).
    m_actQuickSave = hotkeyAction(Hotkey::QuickSave, new QAction(tr("Quick Save"), this));
    connect(m_actQuickSave, &QAction::triggered, this, [this] { m_emu->saveState(kQuickSlot); });
    m_actQuickLoad = hotkeyAction(Hotkey::QuickLoad, new QAction(tr("Quick Load"), this));
    connect(m_actQuickLoad, &QAction::triggered, this, [this] { m_emu->loadState(kQuickSlot); });
    m_actSaveSlot = hotkeyAction(Hotkey::SaveStateSlot, new QAction(tr("Save to Selected Slot"), this));
    connect(m_actSaveSlot, &QAction::triggered, this, [this] { m_emu->saveState(m_slot); });
    m_actLoadSlot = hotkeyAction(Hotkey::LoadStateSlot, new QAction(tr("Load from Selected Slot"), this));
    connect(m_actLoadSlot, &QAction::triggered, this, [this] { m_emu->loadState(m_slot); });
    m_actNextSlot = hotkeyAction(Hotkey::NextSlot, new QAction(tr("Next State Slot"), this));
    connect(m_actNextSlot, &QAction::triggered, this, [this] { selectSlot(m_slot % kNumSlots + 1); });
    m_actPrevSlot = hotkeyAction(Hotkey::PrevSlot, new QAction(tr("Previous State Slot"), this));
    connect(m_actPrevSlot, &QAction::triggered, this,
            [this] { selectSlot((m_slot + kNumSlots - 2) % kNumSlots + 1); });

    // Ctrl+Shift+1..0 select slot 1..10 (fixed, not rebindable).
    static constexpr Qt::Key kDigitKeys[kNumSlots] = {Qt::Key_1, Qt::Key_2, Qt::Key_3, Qt::Key_4,
                                                      Qt::Key_5, Qt::Key_6, Qt::Key_7, Qt::Key_8,
                                                      Qt::Key_9, Qt::Key_0};
    for (int i = 0; i < kNumSlots; ++i) {
        auto* a = new QAction(tr("Select State Slot %1").arg(i + 1), this);
        a->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | kDigitKeys[i]));
        a->setShortcutContext(Qt::WindowShortcut);
        const int slot = i + 1;
        connect(a, &QAction::triggered, this, [this, slot] { selectSlot(slot); });
        addAction(a);
        m_actSelectSlot[i] = a;
    }

    m_loadStateMenu = emu->addMenu(tr("Load State"));
    m_saveStateMenu = emu->addMenu(tr("Save State"));
    connect(m_loadStateMenu, &QMenu::aboutToShow, this, [this] { rebuildStateMenu(m_loadStateMenu, false); });
    connect(m_saveStateMenu, &QMenu::aboutToShow, this, [this] { rebuildStateMenu(m_saveStateMenu, true); });
    rebuildStateMenu(m_loadStateMenu, false);
    rebuildStateMenu(m_saveStateMenu, true);
    emu->addSeparator();

    m_actLimitSpeed = hotkeyAction(Hotkey::ToggleSpeedLimit, emu->addAction(tr("Limit Speed")));
    m_actLimitSpeed->setCheckable(true);
    m_actLimitSpeed->setChecked(setting(Keys::SpeedLimitEnabled, true).toBool());
    connect(m_actLimitSpeed, &QAction::triggered, this, &MainWindow::onToggleSpeedLimit);
    emu->addSeparator();

    m_actConfigure = emu->addAction(tr("Configure..."), this, &MainWindow::onConfigure);
    m_actConfigure->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    m_actConfigure->setMenuRole(QAction::PreferencesRole);
    addAction(m_actConfigure);

    // ------------------------------------------------------------------ View
    QMenu* view = menuBar()->addMenu(tr("&View"));

    m_actFullscreen = hotkeyAction(Hotkey::Fullscreen, view->addAction(tr("Fullscreen")));
    m_actFullscreen->setCheckable(true);
    connect(m_actFullscreen, &QAction::triggered, this, &MainWindow::setFullscreen);

    m_actExitFullscreen = hotkeyAction(Hotkey::ExitFullscreen, new QAction(tr("Exit Fullscreen"), this));
    m_actExitFullscreen->setEnabled(false);
    connect(m_actExitFullscreen, &QAction::triggered, this, [this] { setFullscreen(false); });

    QMenu* layoutMenu = view->addMenu(tr("Screen Layout"));
    m_layoutGroup = new QActionGroup(this);
    m_layoutGroup->setExclusive(true);
    const QString layoutNames[4] = {tr("Default"), tr("Single Screen"), tr("Large Screen"), tr("Side by Side")};
    for (int i = 0; i < 4; ++i) {
        QAction* a = layoutMenu->addAction(layoutNames[i]);
        a->setCheckable(true);
        a->setData(i);
        m_layoutGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] { setLayoutMode(i); });
        m_actLayout[i] = a;
    }
    layoutMenu->addSeparator();
    m_actRotate = layoutMenu->addAction(tr("Rotate Upright"), this, &MainWindow::onRotate);
    m_actSwap = hotkeyAction(Hotkey::SwapScreens, layoutMenu->addAction(tr("Swap Screens")));
    m_actSwap->setCheckable(true);
    connect(m_actSwap, &QAction::triggered, this, &MainWindow::onSwapScreens);

    m_actToggleLayout = hotkeyAction(Hotkey::ToggleLayout, new QAction(tr("Toggle Screen Layout"), this));
    connect(m_actToggleLayout, &QAction::triggered, this, &MainWindow::cycleLayout);

    view->addSeparator();
    m_actFilterBar = view->addAction(tr("Show Filter Bar"));
    m_actFilterBar->setCheckable(true);
    m_actFilterBar->setChecked(setting(Keys::ShowFilterBar, true).toBool());
    m_actFilterBar->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F));
    addAction(m_actFilterBar);
    connect(m_actFilterBar, &QAction::triggered, this, [this](bool on) {
        setSetting(Keys::ShowFilterBar, on);
        m_gameList->setFilterVisible(on);
        if (on)
            m_gameList->focusFilter();
    });

    m_actStatusBar = view->addAction(tr("Show Status Bar"));
    m_actStatusBar->setCheckable(true);
    m_actStatusBar->setChecked(setting(Keys::ShowStatusBar, true).toBool());
    connect(m_actStatusBar, &QAction::triggered, this, [this](bool on) {
        setSetting(Keys::ShowStatusBar, on);
        if (!isFullScreen())
            statusBar()->setVisible(on);
    });

    // ----------------------------------------------------------------- Tools
    QMenu* tools = menuBar()->addMenu(tr("&Tools"));
    m_actScreenshot = tools->addAction(tr("Capture Screenshot"), this, &MainWindow::onCaptureScreenshot);
    m_actScreenshot->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_P));
    addAction(m_actScreenshot);
    tools->addSeparator();
    tools->addAction(tr("Configure..."), this, &MainWindow::onConfigure);

    // ------------------------------------------------------------------ Help
    QMenu* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("Open Screenshots Folder"), this, [this] {
        openFolder(QDir(Settings::userDir()).filePath(QStringLiteral("screenshots")));
    });
    help->addSeparator();
    QAction* about = help->addAction(tr("About Sunny"), this, &MainWindow::onAbout);
    about->setMenuRole(QAction::AboutRole);
    QAction* aboutQt = help->addAction(tr("About Qt"), qApp, &QApplication::aboutQt);
    aboutQt->setMenuRole(QAction::AboutQtRole);
}

void MainWindow::createStatusBar()
{
    m_speedLabel = new QLabel(this);
    m_speedLabel->setToolTip(tr("Current emulation speed. Values higher or lower than 100% "
                                "indicate emulation is running faster or slower than a DS."));
    m_fpsLabel = new QLabel(this);
    m_fpsLabel->setToolTip(tr("How many frames per second the game is currently displaying. "
                              "This will vary from game to game and scene to scene."));
    m_frameLabel = new QLabel(this);
    m_frameLabel->setToolTip(tr("Time taken to emulate a DS frame, not counting framelimiting. "
                                "For full-speed emulation this should be at most 16.72 ms."));
    for (QLabel* l : {m_speedLabel, m_fpsLabel, m_frameLabel}) {
        l->setVisible(false);
        l->setFrameStyle(QFrame::NoFrame);
        l->setContentsMargins(4, 0, 4, 0);
        statusBar()->addPermanentWidget(l);
    }
    statusBar()->setVisible(setting(Keys::ShowStatusBar, true).toBool());
}

void MainWindow::connectEmu()
{
    connect(m_emu, &EmuThread::gameStarted, this, &MainWindow::onGameStarted);
    connect(m_emu, &EmuThread::gameStopped, this, &MainWindow::onGameStopped);
    connect(m_emu, &EmuThread::bootFailed, this, &MainWindow::onBootFailed);
    connect(m_emu, &EmuThread::pausedChanged, this, &MainWindow::onPausedChanged);
    connect(m_emu, &EmuThread::statsUpdated, this, &MainWindow::onStatsUpdated);
    connect(m_emu, &EmuThread::stateSaved, this, [this](int slot) {
        statusBar()->showMessage(slot == kQuickSlot ? tr("Quick saved")
                                                    : tr("Saved state to slot %1").arg(slot), 3000);
    });
    connect(m_emu, &EmuThread::stateLoaded, this, [this](int slot) {
        statusBar()->showMessage(slot == kQuickSlot ? tr("Quick loaded")
                                                    : tr("Loaded state from slot %1").arg(slot), 3000);
    });
    connect(m_emu, &EmuThread::stateError, this, [this](const QString& err) {
        statusBar()->showMessage(tr("Save state error: %1").arg(err), 5000);
    });
}

// ============================================================================
// Menus
// ============================================================================

void MainWindow::rebuildRecentFiles()
{
    m_recentMenu->clear();
    const QStringList recent = setting(Keys::RecentFiles).toStringList();
    int n = 0;
    for (const QString& path : recent) {
        if (n >= kMaxRecentFiles)
            break;
        const QString text = QStringLiteral("&%1. %2").arg((n + 1) % 10).arg(QFileInfo(path).fileName());
        QAction* a = m_recentMenu->addAction(text);
        a->setToolTip(path);
        a->setStatusTip(path);
        connect(a, &QAction::triggered, this, [this, path] { bootGame(path); });
        ++n;
    }
    if (n == 0) {
        QAction* none = m_recentMenu->addAction(tr("No recent files"));
        none->setEnabled(false);
    }
    m_recentMenu->addSeparator();
    QAction* clear = m_recentMenu->addAction(tr("Clear Recent Files"));
    clear->setEnabled(n > 0);
    connect(clear, &QAction::triggered, this, [this] {
        setSetting(Keys::RecentFiles, QStringList());
        rebuildRecentFiles();
    });
}

void MainWindow::addRecentFile(const QString& path)
{
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    QStringList recent = setting(Keys::RecentFiles).toStringList();
    recent.removeAll(clean);
    recent.prepend(clean);
    while (recent.size() > kMaxRecentFiles)
        recent.removeLast();
    setSetting(Keys::RecentFiles, recent);
    rebuildRecentFiles();
}

void MainWindow::rebuildStateMenu(QMenu* menu, bool save)
{
    menu->clear(); // deletes only the slot entries; persistent actions are owned by the window
    if (save) {
        menu->addAction(m_actQuickSave);
        menu->addAction(m_actSaveSlot);
    } else {
        menu->addAction(m_actQuickLoad);
        menu->addAction(m_actLoadSlot);
    }
    menu->addSeparator();

    const QLocale locale;
    for (int slot = 1; slot <= kNumSlots; ++slot) {
        QDateTime ts;
        if (m_running && !m_gameKey.isEmpty())
            ts = stateTimestamp(m_gameKey, slot);
        const QString when = ts.isValid() ? locale.toString(ts, QLocale::ShortFormat) : tr("(empty)");
        QAction* a = menu->addAction(tr("Slot %1 - %2").arg(slot).arg(when));
        if (slot == m_slot) {
            QFont f = a->font();
            f.setBold(true);
            a->setFont(f);
        }
        a->setEnabled(m_running && (save || ts.isValid()));
        connect(a, &QAction::triggered, this, [this, slot, save] {
            selectSlot(slot);
            if (save)
                m_emu->saveState(slot);
            else
                m_emu->loadState(slot);
        });
    }
}

void MainWindow::updateSlotLabels()
{
    m_actSaveSlot->setText(tr("Save to Selected Slot (%1)").arg(m_slot));
    m_actLoadSlot->setText(tr("Load from Selected Slot (%1)").arg(m_slot));
}

void MainWindow::selectSlot(int slot)
{
    m_slot = std::clamp(slot, 1, kNumSlots);
    updateSlotLabels();
    statusBar()->showMessage(tr("Selected state slot %1").arg(m_slot), 2000);
}

// ============================================================================
// Actions
// ============================================================================

void MainWindow::onLoadFile()
{
    QString dir;
    const QStringList recent = setting(Keys::RecentFiles).toStringList();
    if (!recent.isEmpty())
        dir = QFileInfo(recent.first()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load File"), dir,
        tr("DS ROMs (*.nds *.zip *.7z);;All Files (*.*)"));
    if (!path.isEmpty())
        bootGame(path);
}

void MainWindow::bootGame(const QString& path)
{
    const QFileInfo fi(path);
    if (!fi.exists()) {
        QMessageBox::warning(this, tr("File not found"), tr("File \"%1\" not found.").arg(path));
        QStringList recent = setting(Keys::RecentFiles).toStringList();
        if (recent.removeAll(QDir::cleanPath(fi.absoluteFilePath())) > 0) {
            setSetting(Keys::RecentFiles, recent);
            rebuildRecentFiles();
        }
        return;
    }
    if (!isSupportedRomFile(path)) {
        QMessageBox::warning(this, tr("Unsupported file"),
                             tr("\"%1\" is not a supported DS ROM (.nds, .zip, .7z).").arg(fi.fileName()));
        return;
    }
    if (m_emu->state() != EmuThread::State::Idle)
        m_emu->stopGame();
    m_input->releaseAll();
    statusBar()->showMessage(tr("Loading %1...").arg(fi.fileName()));
    m_emu->bootRom(fi.absoluteFilePath());
}

void MainWindow::onTogglePause()
{
    if (!m_running)
        return;
    m_emu->setPaused(!m_paused);
}

void MainWindow::onStop()
{
    if (!m_running)
        return;
    m_emu->stopGame();
}

void MainWindow::onRestart()
{
    if (!m_running)
        return;
    m_emu->restartGame();
    statusBar()->showMessage(tr("Restarted"), 2000);
}

void MainWindow::onToggleSpeedLimit(bool on)
{
    setSetting(Keys::SpeedLimitEnabled, on);
    m_emu->setSpeedLimitEnabled(on);
    statusBar()->showMessage(on ? tr("Speed limit enabled") : tr("Speed limit disabled"), 2000);
}

void MainWindow::onConfigure()
{
    m_input->releaseAll();
    ConfigureDialog dlg(m_input, this);
    connect(&dlg, &ConfigureDialog::configurationApplied, this, &MainWindow::onSettingsApplied);
    dlg.exec();
    // Re-apply even on Cancel: the Controls tab may have touched the live profile.
    m_input->reloadBindings();
    applyShortcuts();
}

void MainWindow::onSettingsApplied()
{
    m_emu->reloadSettings();
    m_emu->setSpeedLimitEnabled(setting(Keys::SpeedLimitEnabled, true).toBool());
    m_screen->reloadSettings();
    m_input->reloadBindings();
    applyShortcuts();

    m_actLimitSpeed->setChecked(setting(Keys::SpeedLimitEnabled, true).toBool());
    const bool filterBar = setting(Keys::ShowFilterBar, true).toBool();
    m_actFilterBar->setChecked(filterBar);
    m_gameList->setFilterVisible(filterBar);
    const bool status = setting(Keys::ShowStatusBar, true).toBool();
    m_actStatusBar->setChecked(status);
    if (!isFullScreen())
        statusBar()->setVisible(status);
    updateLayoutChecks();
}

void MainWindow::setLayoutMode(int mode)
{
    if (mode < 0 || mode >= int(LayoutMode::Count))
        mode = 0;
    setSetting(Keys::LayoutMode, mode);
    m_screen->reloadSettings();
    updateLayoutChecks();
}

void MainWindow::cycleLayout()
{
    const int mode = setting(Keys::LayoutMode, 0).toInt();
    setLayoutMode((mode + 1) % int(LayoutMode::Count));
    statusBar()->showMessage(tr("Screen layout: %1").arg(m_actLayout[setting(Keys::LayoutMode, 0).toInt()]->text()), 2000);
}

void MainWindow::onSwapScreens()
{
    setSetting(Keys::LayoutSwap, !setting(Keys::LayoutSwap, false).toBool());
    m_screen->reloadSettings();
    updateLayoutChecks();
}

void MainWindow::onRotate()
{
    const int r = (setting(Keys::LayoutRotate, 0).toInt() + 1) & 3;
    setSetting(Keys::LayoutRotate, r);
    m_screen->reloadSettings();
    statusBar()->showMessage(tr("Rotation: %1\u00B0").arg(r * 90), 2000);
}

void MainWindow::updateLayoutChecks()
{
    const int mode = setting(Keys::LayoutMode, 0).toInt();
    for (int i = 0; i < 4; ++i)
        m_actLayout[i]->setChecked(i == mode);
    m_actSwap->setChecked(setting(Keys::LayoutSwap, false).toBool());
}

void MainWindow::setFullscreen(bool on)
{
    if (on == isFullScreen()) {
        m_actFullscreen->setChecked(on);
        m_actExitFullscreen->setEnabled(on);
        return;
    }
    if (on) {
        m_wasMaximized = isMaximized();
        menuBar()->hide();
        statusBar()->hide();
        showFullScreen();
    } else {
        menuBar()->show();
        statusBar()->setVisible(setting(Keys::ShowStatusBar, true).toBool());
        if (m_wasMaximized)
            showMaximized();
        else
            showNormal();
    }
    m_actFullscreen->setChecked(on);
    m_actExitFullscreen->setEnabled(on);
}

void MainWindow::onCaptureScreenshot()
{
    if (!m_running)
        return;
    const QString dirPath = QDir(Settings::userDir()).filePath(QStringLiteral("screenshots"));
    QDir().mkpath(dirPath);
    const QString base = m_gameKey.isEmpty() ? QStringLiteral("screenshot") : m_gameKey;
    const QString file = QDir(dirPath).filePath(
        QStringLiteral("%1_%2.png").arg(base, QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_hhmmss"))));
    if (m_screen->grab().save(file, "PNG"))
        statusBar()->showMessage(tr("Screenshot saved to %1").arg(QDir::toNativeSeparators(file)), 4000);
    else
        statusBar()->showMessage(tr("Could not save screenshot"), 4000);
}

void MainWindow::onAbout()
{
    QMessageBox::about(
        this, tr("About Sunny"),
        tr("<h3>Sunny %1</h3>"
           "<p>A Nintendo DS emulator frontend for Windows.</p>"
           "<p>Emulation is powered by <a href=\"https://melonds.kuribo64.net/\">melonDS</a> "
           "(Copyright 2016-2025 melonDS team), used under the GNU GPL v3.</p>"
           "<p>Sunny is free software: you can redistribute it and/or modify it under the terms "
           "of the <a href=\"https://www.gnu.org/licenses/gpl-3.0.html\">GNU General Public License</a>, "
           "version 3 or later. It comes with ABSOLUTELY NO WARRANTY.</p>"
           "<p>Sunny ships no games or system files. Please dump your own cartridges.</p>"
           "<p>\"Nintendo DS\" is a trademark of Nintendo. Sunny is not affiliated with Nintendo.</p>")
            .arg(QCoreApplication::applicationVersion()));
}

void MainWindow::openFolder(const QString& path)
{
    QDir().mkpath(path);
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// ============================================================================
// Emulator events
// ============================================================================

void MainWindow::onGameStarted(const QString& romPath, const QString& gameKey, const QString& title)
{
    m_running = true;
    m_paused = false;
    m_romPath = romPath;
    m_gameKey = gameKey;
    m_gameTitle = title.isEmpty() ? QFileInfo(romPath).completeBaseName() : title;
    m_playCarryMs = 0;

    addRecentFile(romPath);
    showScreen();
    updateWindowTitle();
    updateActionStates();
    startPlayTimer();
    statusBar()->showMessage(tr("Loaded %1").arg(m_gameTitle), 5000);
}

void MainWindow::onGameStopped()
{
    flushPlayTime();
    m_running = false;
    m_paused = false;
    m_romPath.clear();
    m_gameKey.clear();
    m_gameTitle.clear();
    m_input->releaseAll();
    m_screen->clearFrames();

    for (QLabel* l : {m_speedLabel, m_fpsLabel, m_frameLabel})
        l->setVisible(false);
    if (isFullScreen())
        setFullscreen(false);

    showGameList();
    updateWindowTitle();
    updateActionStates();
    statusBar()->clearMessage();
    m_gameList->populateAsync(); // refresh play time
}

void MainWindow::onBootFailed(const QString& error)
{
    m_running = false;
    m_paused = false;
    showGameList();
    updateWindowTitle();
    updateActionStates();
    statusBar()->clearMessage();
    QMessageBox::critical(this, tr("Error while loading ROM!"), error);
}

void MainWindow::onPausedChanged(bool paused)
{
    if (!m_running)
        return;
    m_paused = paused;
    if (paused) {
        flushPlayTime();
        m_input->releaseAll();
        statusBar()->showMessage(tr("Paused"));
    } else {
        startPlayTimer();
        statusBar()->clearMessage();
    }
    updateActionStates();
}

void MainWindow::onStatsUpdated(double speed, double fps, double frameMs)
{
    if (!m_running)
        return;
    const bool limited = m_emu->speedLimitEnabled();
    if (limited) {
        m_speedLabel->setText(tr("Speed: %1% / %2%")
                                  .arg(speed, 0, 'f', 0)
                                  .arg(setting(Keys::SpeedLimitPercent, 100).toInt()));
    } else {
        m_speedLabel->setText(tr("Speed: %1%").arg(speed, 0, 'f', 0));
    }
    m_fpsLabel->setText(tr("Game: %1 FPS").arg(fps, 0, 'f', 0));
    m_frameLabel->setText(tr("Frame: %1 ms").arg(frameMs, 0, 'f', 2));
    for (QLabel* l : {m_speedLabel, m_fpsLabel, m_frameLabel})
        l->setVisible(true);
}

// ============================================================================
// Helpers
// ============================================================================

void MainWindow::updateActionStates()
{
    m_actPause->setEnabled(m_running);
    m_actPause->setText(!m_running ? tr("Start") : (m_paused ? tr("Continue") : tr("Pause")));
    m_actStop->setEnabled(m_running);
    m_actRestart->setEnabled(m_running);
    for (QAction* a : {m_actQuickSave, m_actQuickLoad, m_actSaveSlot, m_actLoadSlot})
        a->setEnabled(m_running);
    m_loadStateMenu->setEnabled(m_running);
    m_saveStateMenu->setEnabled(m_running);
    m_actScreenshot->setEnabled(m_running);
    updateSlotLabels();
}

void MainWindow::updateWindowTitle()
{
    if (m_running && !m_gameTitle.isEmpty())
        setWindowTitle(QStringLiteral("%1 | %2").arg(appTitle(), m_gameTitle));
    else
        setWindowTitle(appTitle());
}

void MainWindow::showGameList()
{
    m_stack->setCurrentIndex(kGameListPage);
    m_gameList->setFocus();
}

void MainWindow::showScreen()
{
    m_stack->setCurrentIndex(kScreenPage);
    m_screen->setFocus();
}

void MainWindow::startPlayTimer()
{
    m_playTimer.start();
}

void MainWindow::flushPlayTime()
{
    if (!m_playTimer.isValid() || m_gameKey.isEmpty())
        return;
    const qint64 ms = m_playTimer.elapsed() + m_playCarryMs;
    m_playTimer.invalidate();
    const qint64 secs = ms / 1000;
    m_playCarryMs = ms % 1000;
    if (secs <= 0)
        return;
    const QString key = QString::fromLatin1(Keys::PlayTimePrefix) + m_gameKey;
    auto& s = Settings::get();
    s.setValue(key, s.value(key, 0).toLongLong() + secs);
}

void MainWindow::shutdownEmulation()
{
    if (m_shutDown)
        return;
    m_shutDown = true;
    flushPlayTime();
    if (m_emu) {
        // stopGame flushes the battery save; it also wakes the run loop so it
        // can see the interruption request and return.
        m_emu->stopGame();
        m_emu->requestInterruption();
        m_emu->quit();
        m_emu->wait(10000);
    }
    Settings::get().sync();
}

// ============================================================================
// Events
// ============================================================================

void MainWindow::closeEvent(QCloseEvent* e)
{
    if (isFullScreen())
        setFullscreen(false);
    setSetting(Keys::WindowGeometry, saveGeometry());
    setSetting(Keys::WindowState, saveState());
    m_gameList->saveInterfaceLayout();
    shutdownEmulation();
    e->accept();
}

void MainWindow::keyPressEvent(QKeyEvent* e)
{
    if (m_running && m_input->handleKeyEvent(e, true)) {
        e->accept();
        return;
    }
    QMainWindow::keyPressEvent(e);
}

void MainWindow::keyReleaseEvent(QKeyEvent* e)
{
    if (m_running && m_input->handleKeyEvent(e, false)) {
        e->accept();
        return;
    }
    QMainWindow::keyReleaseEvent(e);
}

bool MainWindow::eventFilter(QObject* obj, QEvent* e)
{
    if (obj == m_screen) {
        switch (e->type()) {
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
            if (m_running && m_input->handleKeyEvent(static_cast<QKeyEvent*>(e), e->type() == QEvent::KeyPress))
                return true;
            break;
        case QEvent::FocusOut:
            m_input->releaseAll();
            break;
        default:
            break;
        }
    }
    return QMainWindow::eventFilter(obj, e);
}

void MainWindow::changeEvent(QEvent* e)
{
    if (e->type() == QEvent::ActivationChange && !isActiveWindow())
        m_input->releaseAll();
    QMainWindow::changeEvent(e);
}

namespace {
QString firstRomFromMime(const QMimeData* mime)
{
    if (!mime || !mime->hasUrls())
        return {};
    for (const QUrl& url : mime->urls()) {
        if (url.isLocalFile() && isSupportedRomFile(url.toLocalFile()))
            return url.toLocalFile();
    }
    return {};
}
} // namespace

void MainWindow::dragEnterEvent(QDragEnterEvent* e)
{
    if (!firstRomFromMime(e->mimeData()).isEmpty())
        e->acceptProposedAction();
    else
        e->ignore();
}

void MainWindow::dragMoveEvent(QDragMoveEvent* e)
{
    if (!firstRomFromMime(e->mimeData()).isEmpty())
        e->acceptProposedAction();
    else
        e->ignore();
}

void MainWindow::dropEvent(QDropEvent* e)
{
    const QString path = firstRomFromMime(e->mimeData());
    if (path.isEmpty()) {
        e->ignore();
        return;
    }
    e->acceptProposedAction();
    activateWindow();
    raise();
    bootGame(path);
}

} // namespace Sunny
