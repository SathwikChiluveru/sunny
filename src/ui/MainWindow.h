#pragma once
// Azahar-style main window: menu bar, game list <-> emulator screen stack,
// status bar with speed / FPS / frame-time labels.
#include <QElapsedTimer>
#include <QMainWindow>
#include <QString>
#include <array>

#include "core/SaveStates.h"
#include "input/InputTypes.h"

class QAction;
class QActionGroup;
class QLabel;
class QMenu;
class QStackedWidget;

namespace Sunny {

class EmuThread;
class InputManager;
class GameList;
class ScreenWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Boot a ROM (stops any running game first).
    void bootGame(const QString& path);

protected:
    void closeEvent(QCloseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void keyReleaseEvent(QKeyEvent* e) override;
    void changeEvent(QEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    bool eventFilter(QObject* obj, QEvent* e) override;

private:
    // setup
    void createWidgets();
    void createMenus();
    void createStatusBar();
    void connectEmu();
    QAction* hotkeyAction(Hotkey h, QAction* action);
    void applyShortcuts();

    // menus
    void rebuildRecentFiles();
    void rebuildStateMenu(QMenu* menu, bool save);
    void addRecentFile(const QString& path);
    void selectSlot(int slot);
    void updateSlotLabels();

    // actions
    void onLoadFile();
    void onTogglePause();
    void onStop();
    void onRestart();
    void onConfigure();
    void onSettingsApplied();
    void onToggleSpeedLimit(bool on);
    void setLayoutMode(int mode);
    void cycleLayout();
    void onSwapScreens();
    void onRotate();
    void setFullscreen(bool on);
    void onCaptureScreenshot();
    void onAbout();
    void openFolder(const QString& path);

    // emu events
    void onGameStarted(const QString& romPath, const QString& gameKey, const QString& title);
    void onGameStopped();
    void onBootFailed(const QString& error);
    void onPausedChanged(bool paused);
    void onStatsUpdated(double speed, double fps, double frameMs);

    // state helpers
    void updateActionStates();
    void updateLayoutChecks();
    void updateWindowTitle();
    void showGameList();
    void showScreen();
    void startPlayTimer();
    void flushPlayTime();
    void shutdownEmulation();

    EmuThread* m_emu = nullptr;
    InputManager* m_input = nullptr;
    GameList* m_gameList = nullptr;
    ScreenWidget* m_screen = nullptr;
    QStackedWidget* m_stack = nullptr;

    QLabel* m_speedLabel = nullptr;
    QLabel* m_fpsLabel = nullptr;
    QLabel* m_frameLabel = nullptr;

    // File
    QAction* m_actLoadFile = nullptr;
    QMenu* m_recentMenu = nullptr;
    QAction* m_actOpenFolder = nullptr;
    QAction* m_actExit = nullptr;
    // Emulation
    QAction* m_actPause = nullptr;
    QAction* m_actStop = nullptr;
    QAction* m_actRestart = nullptr;
    QMenu* m_loadStateMenu = nullptr;
    QMenu* m_saveStateMenu = nullptr;
    QAction* m_actQuickSave = nullptr;
    QAction* m_actQuickLoad = nullptr;
    QAction* m_actSaveSlot = nullptr;
    QAction* m_actLoadSlot = nullptr;
    QAction* m_actNextSlot = nullptr;
    QAction* m_actPrevSlot = nullptr;
    std::array<QAction*, kNumSlots> m_actSelectSlot{};
    QAction* m_actLimitSpeed = nullptr;
    QAction* m_actConfigure = nullptr;
    // View
    QAction* m_actFullscreen = nullptr;
    QAction* m_actExitFullscreen = nullptr;
    QActionGroup* m_layoutGroup = nullptr;
    std::array<QAction*, 4> m_actLayout{};
    QAction* m_actToggleLayout = nullptr;
    QAction* m_actSwap = nullptr;
    QAction* m_actRotate = nullptr;
    QAction* m_actFilterBar = nullptr;
    QAction* m_actStatusBar = nullptr;
    // Tools
    QAction* m_actScreenshot = nullptr;

    std::array<QAction*, static_cast<int>(Hotkey::Count)> m_hotkeyActions{};

    int m_slot = 1;  // currently selected save-state slot, 1..kNumSlots
    QString m_romPath;
    QString m_gameKey;
    QString m_gameTitle;
    bool m_paused = false;
    bool m_running = false; // a game is loaded (running or paused)

    QElapsedTimer m_playTimer;
    qint64 m_playCarryMs = 0;

    bool m_wasMaximized = false;
    bool m_shutDown = false;
};

} // namespace Sunny
