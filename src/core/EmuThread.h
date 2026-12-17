#pragma once
// Owns melonDS::NDS and runs it on its own thread. UI talks to it only through
// the public slots/methods below (thread-safe) and receives signals.
#include <QThread>
#include <QImage>
#include <QMutex>
#include <QString>
#include <atomic>
#include <functional>
#include <deque>
#include <memory>
#include "core/FramePacer.h"

namespace melonDS { class NDS; }

namespace Sunny {

class AudioOut;

class EmuThread : public QThread {
    Q_OBJECT
public:
    enum class State { Idle, Running, Paused };

    explicit EmuThread(QObject* parent = nullptr);
    ~EmuThread() override;

    // ---- commands (any thread; queued and run between frames) ----
    void bootRom(const QString& path);   // emits bootFailed or gameStarted
    void stopGame();                      // flushes save, emits gameStopped
    void restartGame();
    void setPaused(bool paused);
    void saveState(int slot);             // emits stateSaved / stateError
    void loadState(int slot);             // emits stateLoaded / stateError
    void reloadSettings();                // re-read Settings (speed, audio, jit...)

    // ---- realtime input (any thread, lock-free) ----
    void setKeyMask(quint32 activeLowMask);      // 12-bit, 0xFFF = none
    void setTouch(bool down, int x = 0, int y = 0);
    void setTurbo(bool on);
    void setSpeedLimitEnabled(bool on);
    bool speedLimitEnabled() const;

    // ---- frame access (UI thread) ----
    // Copies latest frames; returns false if no frame yet. Images are 256x192 RGB32.
    bool latestFrames(QImage& top, QImage& bottom);

    State state() const { return m_state.load(); }
    QString currentRom() const;
    QString currentGameKey() const;       // game code (e.g. "CPUE") or basename

signals:
    void frameReady();                    // new frame available -> call latestFrames
    void gameStarted(const QString& romPath, const QString& gameKey, const QString& title);
    void gameStopped();
    void bootFailed(const QString& error);
    void pausedChanged(bool paused);
    void statsUpdated(double speedPercent, double fps, double frameTimeMs); // ~2x/sec
    void stateSaved(int slot);
    void stateLoaded(int slot);
    void stateError(const QString& error);

protected:
    void run() override;

private:
    void post(std::function<void()> fn);
    struct Impl;
    std::unique_ptr<Impl> d;
    std::atomic<State> m_state{State::Idle};
};

} // namespace Sunny
