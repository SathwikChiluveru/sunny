#include "core/EmuThread.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QSaveFile>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <optional>
#include <vector>

#include "Args.h"
#include "GPU3D_Soft.h"
#include "NDS.h"
#include "NDSCart.h"
#include "Platform.h"
#include "Savestate.h"
#include "SPU.h"

#include "app/Settings.h"
#include "audio/AudioOut.h"
#include "core/EmuCallbacks.h"
#include "core/NdsHeader.h"
#include "core/RomLoader.h"
#include "core/SaveStates.h"
#include "core/Timing.h"

namespace Sunny {

namespace {
constexpr int kScreenW = 256;
constexpr int kScreenH = 192;
constexpr int kSampleRate = 48000;
constexpr std::int64_t kSaveFlushDelayUs = 2'000'000;
constexpr std::int64_t kStatsIntervalUs = 500'000;

bool looksLikeGameCode(const QString& code)
{
    if (code.size() != 4 || code == QLatin1String("####"))
        return false;
    for (const QChar c : code)
        if (!(c.isLetterOrNumber() && c.unicode() < 0x80))
            return false;
    return true;
}
} // namespace

struct EmuThread::Impl : public EmuCallbacks {
    EmuThread* q = nullptr;

    // ---- command queue ----
    std::mutex cmdMutex;
    std::condition_variable cmdCv;
    std::deque<std::function<void()>> cmds;
    bool quit = false; // guarded by cmdMutex

    // ---- realtime input / speed (lock-free) ----
    std::atomic<quint32> keyMask{0xFFF};
    std::atomic<bool> touchDown{false};
    std::atomic<int> touchX{0}, touchY{0};
    std::atomic<bool> turbo{false};
    std::atomic<bool> limitEnabled{true};
    std::atomic<int> limitPercent{100};
    std::atomic<int> turboPercent{400};

    // ---- frames (shared with UI) ----
    QMutex frameMutex;
    QImage frameTop, frameBottom;
    bool haveFrame = false;
    std::atomic<bool> framePending{false};

    // ---- game info (shared with UI) ----
    mutable QMutex infoMutex;
    QString romPath, gameKey;

    // ---- emu-thread-only state ----
    std::unique_ptr<melonDS::NDS> nds;
    std::string romFileName;
    QString savePath;
    std::vector<std::uint8_t> saveData;
    bool saveDirty = false;
    std::int64_t lastSaveWriteUs = 0;
    bool coreStopRequested = false;
    EmuStopReason coreStopReason = EmuStopReason::Unknown;
    bool selfStopping = false;

    AudioOut audio;
    bool audioOpen = false;
    bool audioWasActive = false;
    std::vector<std::int16_t> audioScratch;

    // Settings snapshot (emu thread)
    bool jitEnabled = true;
    bool threadedRender = true;
    int audioInterp = 0;
    int volume = 100;
    bool muted = false;

    FrameStats stats;
    std::int64_t lastStatsUs = 0;
    std::int64_t nextDeadlineUs = 0;

    // ======================================================== callbacks

    void onNDSSaveWrite(const std::uint8_t* data, std::uint32_t len,
                        std::uint32_t off, std::uint32_t wlen) override
    {
        if (!data || len == 0) return;
        if (saveData.size() != len || off >= len) {
            saveData.assign(data, data + len);
        } else {
            const std::uint32_t n = std::min<std::uint32_t>(wlen, len - off);
            std::memcpy(saveData.data() + off, data + off, n);
        }
        saveDirty = true;
        lastSaveWriteUs = nowUs();
    }

    void onStop(EmuStopReason reason) override
    {
        if (selfStopping) return;
        coreStopRequested = true;
        coreStopReason = reason;
    }

    // ======================================================== settings

    void readSettings()
    {
        Settings& s = Settings::get();
        limitEnabled = s.value(QString::fromLatin1(Keys::SpeedLimitEnabled), true).toBool();
        limitPercent = std::max(1, s.value(QString::fromLatin1(Keys::SpeedLimitPercent), 100).toInt());
        turboPercent = std::max(1, s.value(QString::fromLatin1(Keys::TurboPercent), 400).toInt());
        jitEnabled = s.value(QString::fromLatin1(Keys::JitEnabled), true).toBool();
        threadedRender = s.value(QString::fromLatin1(Keys::ThreadedRenderer), true).toBool();
        audioInterp = std::clamp(s.value(QString::fromLatin1(Keys::AudioInterp), 0).toInt(), 0, 4);
        volume = std::clamp(s.value(QString::fromLatin1(Keys::AudioVolume), 100).toInt(), 0, 100);
        muted = s.value(QString::fromLatin1(Keys::AudioMuted), false).toBool();
    }

    void applySettingsToCore()
    {
        audio.setVolume(volume);
        audio.setMuted(muted);
        if (!nds) return;
        nds->SPU.SetInterpolation(static_cast<melonDS::AudioInterpolation>(audioInterp));
        auto& r = static_cast<melonDS::SoftRenderer&>(nds->GPU.GetRenderer3D());
        if (r.IsThreaded() != threadedRender)
            r.SetThreaded(threadedRender, nds->GPU);
        // JIT changes take effect on the next boot/restart (see restartImpl).
    }

    SpeedState speedState() const
    {
        SpeedState s;
        s.limitEnabled = limitEnabled.load();
        s.limitPercent = limitPercent.load();
        s.turboActive = turbo.load();
        s.turboPercent = turboPercent.load();
        return s;
    }

    std::optional<melonDS::JITArgs> jitArgs() const
    {
        if (!jitEnabled) return std::nullopt;
        return melonDS::JITArgs{};
    }

    // ======================================================== helpers

    void setState(State st) { q->m_state.store(st); }
    State state() const { return q->m_state.load(); }

    void resetTiming()
    {
        nextDeadlineUs = nowUs();
        stats = FrameStats{};
        lastStatsUs = nextDeadlineUs;
    }

    void setRtcToHostTime()
    {
        if (!nds) return;
        const QDateTime now = QDateTime::currentDateTime();
        nds->RTC.SetDateTime(now.date().year(), now.date().month(), now.date().day(),
                             now.time().hour(), now.time().minute(), now.time().second());
    }

    void flushSave(bool force)
    {
        if (!saveDirty || savePath.isEmpty()) return;
        const std::int64_t now = nowUs();
        if (!force && now - lastSaveWriteUs < kSaveFlushDelayUs) return;

        QDir().mkpath(QFileInfo(savePath).absolutePath());
        QSaveFile f(savePath); // writes a temp file, renames on commit()
        bool ok = f.open(QIODevice::WriteOnly);
        if (ok)
            ok = f.write(reinterpret_cast<const char*>(saveData.data()),
                         static_cast<qint64>(saveData.size())) == static_cast<qint64>(saveData.size());
        if (ok)
            ok = f.commit();
        else
            f.cancelWriting();

        if (ok) {
            saveDirty = false;
        } else {
            qWarning() << "Failed to write battery save" << savePath << f.errorString();
            lastSaveWriteUs = now; // retry after another delay
        }
    }

    void ensureAudio()
    {
        if (!audioOpen) {
            audioOpen = audio.open(kSampleRate);
            audio.setVolume(volume);
            audio.setMuted(muted);
        }
    }

    // Tears the current game down. Emits gameStopped if one was running.
    void shutdownGame(bool emitSignal)
    {
        if (!nds) {
            if (state() != State::Idle) setState(State::Idle);
            return;
        }
        selfStopping = true;
        if (nds->IsRunning())
            nds->Stop(melonDS::Platform::StopReason::External);
        flushSave(true);
        nds.reset();
        selfStopping = false;

        coreStopRequested = false;
        saveData.clear();
        saveDirty = false;
        savePath.clear();
        romFileName.clear();
        {
            QMutexLocker lock(&infoMutex);
            romPath.clear();
            gameKey.clear();
        }
        {
            QMutexLocker lock(&frameMutex);
            haveFrame = false;
        }
        audio.clear();
        setState(State::Idle);
        if (emitSignal)
            emit q->gameStopped();
    }

    // ======================================================== commands

    void bootImpl(const QString& path)
    {
        if (nds)
            shutdownGame(true);

        QString err;
        const QByteArray rom = loadRom(path, &err);
        if (rom.isEmpty()) {
            emit q->bootFailed(err.isEmpty() ? QStringLiteral("Could not read the ROM.") : err);
            return;
        }
        if (!hasValidNdsHeader(rom)) {
            emit q->bootFailed(QStringLiteral("%1 is not a valid DS ROM.").arg(QFileInfo(path).fileName()));
            return;
        }

        const QFileInfo fi(path);
        const std::optional<NdsInfo> info = parseNdsInfo(rom);
        const QString key = (info && looksLikeGameCode(info->gameCode)) ? info->gameCode : fi.completeBaseName();
        const QString title = (info && !info->title.trimmed().isEmpty()) ? info->title : fi.completeBaseName();

        // Existing battery save.
        const QString sav = batterySavePath(path);
        std::unique_ptr<std::uint8_t[]> sram;
        std::uint32_t sramLen = 0;
        {
            QFile sf(sav);
            if (sf.exists() && sf.open(QIODevice::ReadOnly)) {
                const QByteArray bytes = sf.readAll();
                if (!bytes.isEmpty()) {
                    sramLen = static_cast<std::uint32_t>(bytes.size());
                    sram = std::make_unique<std::uint8_t[]>(sramLen);
                    std::memcpy(sram.get(), bytes.constData(), sramLen);
                }
            }
        }

        // Console: FreeBIOS + generated firmware (NDSArgs defaults), software renderer.
        melonDS::NDSArgs args;
        args.JIT = jitArgs();
        args.Interpolation = static_cast<melonDS::AudioInterpolation>(audioInterp);
        args.OutputSampleRate = kSampleRate;
        nds = std::make_unique<melonDS::NDS>(std::move(args), static_cast<EmuCallbacks*>(this));

        {
            auto& r = static_cast<melonDS::SoftRenderer&>(nds->GPU.GetRenderer3D());
            r.SetThreaded(threadedRender, nds->GPU);
        }

        const auto romLen = static_cast<std::uint32_t>(rom.size());
        auto romBuf = std::make_unique<std::uint8_t[]>(romLen);
        std::memcpy(romBuf.get(), rom.constData(), romLen);

        melonDS::NDSCart::NDSCartArgs cartArgs{
            .SDCard = std::nullopt,
            .SRAM = std::move(sram),
            .SRAMLength = sramLen,
        };
        auto cart = melonDS::NDSCart::ParseROM(std::move(romBuf), romLen,
                                               static_cast<EmuCallbacks*>(this), std::move(cartArgs));
        if (!cart) {
            nds.reset();
            emit q->bootFailed(QStringLiteral("Failed to load the DS ROM %1.").arg(fi.fileName()));
            return;
        }

        savePath = sav;
        saveData.clear();
        saveDirty = false;
        romFileName = fi.fileName().toStdString();

        nds->SetNDSCart(std::move(cart));
        nds->Reset();
        setRtcToHostTime();
        nds->SPI.GetPowerMan()->SetBatteryLevelOkay(true);
        nds->SetupDirectBoot(romFileName); // FreeBIOS can't boot the firmware menu
        nds->Start();

        saveDirty = false; // anything reported during setup is the file we just loaded
        coreStopRequested = false;

        {
            QMutexLocker lock(&infoMutex);
            romPath = path;
            gameKey = key;
        }
        ensureAudio();
        audio.clear();
        resetTiming();
        setState(State::Running);
        emit q->gameStarted(path, key, title);
        emit q->pausedChanged(false);
    }

    void stopImpl()
    {
        if (!nds) return;
        shutdownGame(true);
    }

    void restartImpl()
    {
        if (!nds) return;
        flushSave(true);
        nds->SetJITArgs(jitArgs());
        nds->Reset();
        setRtcToHostTime();
        nds->SetupDirectBoot(romFileName);
        nds->Start();
        coreStopRequested = false;
        audio.clear();
        resetTiming();
        const bool wasPaused = state() == State::Paused;
        setState(State::Running);
        if (wasPaused)
            emit q->pausedChanged(false);
    }

    void setPausedImpl(bool paused)
    {
        if (!nds) return;
        const State cur = state();
        if (paused && cur == State::Running) {
            setState(State::Paused);
            audio.clear();
            flushSave(true);
            emit q->pausedChanged(true);
        } else if (!paused && cur == State::Paused) {
            resetTiming();
            setState(State::Running);
            emit q->pausedChanged(false);
        }
    }

    void saveStateImpl(int slot)
    {
        if (!nds) {
            emit q->stateError(QStringLiteral("No game is running."));
            return;
        }
        QString key;
        {
            QMutexLocker lock(&infoMutex);
            key = gameKey;
        }
        const QString path = stateFilePath(key, slot);
        if (path.isEmpty()) {
            emit q->stateError(QStringLiteral("Invalid save state slot %1.").arg(slot));
            return;
        }

        auto st = std::make_unique<melonDS::Savestate>(); // DEFAULT_SIZE (32 MB), saving
        if (st->Error) {
            emit q->stateError(QStringLiteral("Out of memory creating save state."));
            return;
        }
        if (!nds->DoSavestate(st.get()) || st->Error) {
            emit q->stateError(QStringLiteral("melonDS failed to create the save state."));
            return;
        }

        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile f(path);
        bool ok = f.open(QIODevice::WriteOnly);
        if (ok)
            ok = f.write(static_cast<const char*>(st->Buffer()), st->Length()) == static_cast<qint64>(st->Length());
        if (ok)
            ok = f.commit();
        else
            f.cancelWriting();
        if (!ok) {
            emit q->stateError(QStringLiteral("Could not write %1: %2")
                                   .arg(QDir::toNativeSeparators(path), f.errorString()));
            return;
        }
        emit q->stateSaved(slot);
    }

    void loadStateImpl(int slot)
    {
        if (!nds) {
            emit q->stateError(QStringLiteral("No game is running."));
            return;
        }
        QString key;
        {
            QMutexLocker lock(&infoMutex);
            key = gameKey;
        }
        const QString path = stateFilePath(key, slot);
        if (path.isEmpty()) {
            emit q->stateError(QStringLiteral("Invalid save state slot %1.").arg(slot));
            return;
        }
        QFile f(path);
        if (!f.exists()) {
            emit q->stateError(slot == kQuickSlot ? QStringLiteral("The quick save slot is empty.")
                                                  : QStringLiteral("Save state slot %1 is empty.").arg(slot));
            return;
        }
        if (!f.open(QIODevice::ReadOnly)) {
            emit q->stateError(QStringLiteral("Could not open %1: %2")
                                   .arg(QDir::toNativeSeparators(path), f.errorString()));
            return;
        }
        QByteArray bytes = f.readAll();
        f.close();
        if (bytes.isEmpty()) {
            emit q->stateError(QStringLiteral("Save state file is empty."));
            return;
        }

        // Back up the current state so a bad file can't leave the console broken.
        auto backup = std::make_unique<melonDS::Savestate>();
        if (backup->Error || !nds->DoSavestate(backup.get()) || backup->Error) {
            emit q->stateError(QStringLiteral("Could not back up the current state; load aborted."));
            return;
        }

        auto st = std::make_unique<melonDS::Savestate>(bytes.data(), static_cast<melonDS::u32>(bytes.size()), false);
        if (st->Error || !nds->DoSavestate(st.get()) || st->Error) {
            backup->Rewind(false);
            nds->DoSavestate(backup.get());
            emit q->stateError(QStringLiteral("The save state is invalid or from an incompatible version."));
            return;
        }

        audio.clear();
        resetTiming();
        emit q->stateLoaded(slot);
    }

    void reloadSettingsImpl()
    {
        readSettings();
        applySettingsToCore();
    }

    // ======================================================== frame

    void runFrame()
    {
        nds->SetKeyMask(keyMask.load() & 0xFFF);
        if (touchDown.load())
            nds->TouchScreen(static_cast<melonDS::u16>(touchX.load()), static_cast<melonDS::u16>(touchY.load()));
        else
            nds->ReleaseScreen();

        nds->RunFrame();

        if (coreStopRequested) {
            const EmuStopReason r = coreStopReason;
            coreStopRequested = false;
            if (r == EmuStopReason::GBAModeNotSupported || r == EmuStopReason::BadExceptionRegion)
                qWarning() << "Emulation stopped by the core, reason" << static_cast<int>(r);
            shutdownGame(true);
            return;
        }

        // ---- video ----
        const int fb = nds->GPU.FrontBuffer;
        const melonDS::u32* top = nds->GPU.Framebuffer[fb][0].get();
        const melonDS::u32* bottom = nds->GPU.Framebuffer[fb][1].get();
        if (top && bottom) {
            QMutexLocker lock(&frameMutex);
            if (frameTop.isNull()) {
                frameTop = QImage(kScreenW, kScreenH, QImage::Format_RGB32);
                frameBottom = QImage(kScreenW, kScreenH, QImage::Format_RGB32);
            }
            // bits() detaches if the UI still holds the previous frame.
            std::memcpy(frameTop.bits(), top, kScreenW * kScreenH * 4);
            std::memcpy(frameBottom.bits(), bottom, kScreenW * kScreenH * 4);
            haveFrame = true;
        }
        if (!framePending.exchange(true))
            emit q->frameReady();

        // ---- audio ----
        const SpeedState sp = speedState();
        const double speed = effectiveSpeed(sp);
        const bool audioActive = audioOpen && std::abs(speed - 1.0) < 1e-6;
        const int avail = nds->SPU.GetOutputSize();
        if (avail > 0) {
            if (audioScratch.size() < static_cast<size_t>(avail) * 2)
                audioScratch.resize(static_cast<size_t>(avail) * 2);
            const int got = nds->SPU.ReadOutput(audioScratch.data(), avail);
            if (audioActive && got > 0)
                audio.push(audioScratch.data(), got);
        }
        if (!audioActive && audioWasActive)
            audio.clear();
        audioWasActive = audioActive;

        // ---- battery save ----
        flushSave(false);

        // ---- pacing ----
        const std::int64_t target = targetFrameTimeUs(sp);
        std::int64_t now = nowUs();
        if (target <= 0) {
            nextDeadlineUs = now;
        } else {
            nextDeadlineUs += target;
            if (nextDeadlineUs < now - 3 * target) {
                nextDeadlineUs = now; // fell far behind: don't burst to catch up
            } else if (nextDeadlineUs > now + 4 * target) {
                nextDeadlineUs = now + target; // speed changed upward / clock jump
                sleepUntilUs(nextDeadlineUs);
            } else if (nextDeadlineUs > now) {
                sleepUntilUs(nextDeadlineUs);
            }
            now = nowUs();
        }

        // ---- stats ----
        stats.addFrame(now);
        if (now - lastStatsUs >= kStatsIntervalUs) {
            lastStatsUs = now;
            emit q->statsUpdated(stats.speedPercent(), stats.fps(), stats.frameTimeMs());
        }
    }
};

// ============================================================ EmuThread

EmuThread::EmuThread(QObject* parent) : QThread(parent), d(std::make_unique<Impl>())
{
    d->q = this;
    d->readSettings();
    setObjectName(QStringLiteral("EmuThread"));
}

EmuThread::~EmuThread()
{
    requestInterruption();
    {
        std::lock_guard<std::mutex> lock(d->cmdMutex);
        d->quit = true;
    }
    d->cmdCv.notify_all();
    wait();
}

void EmuThread::post(std::function<void()> fn)
{
    {
        std::lock_guard<std::mutex> lock(d->cmdMutex);
        d->cmds.push_back(std::move(fn));
    }
    d->cmdCv.notify_all();
}

void EmuThread::run()
{
    Impl* p = d.get();
    while (true) {
        std::deque<std::function<void()>> local;
        {
            std::unique_lock<std::mutex> lock(p->cmdMutex);
            if (p->quit || isInterruptionRequested())
                break;
            if (p->cmds.empty() && m_state.load() != State::Running) {
                // Idle or paused: block until a command arrives (wake periodically
                // only if a battery save still needs flushing).
                if (p->saveDirty)
                    p->cmdCv.wait_for(lock, std::chrono::milliseconds(250),
                                      [p] { return p->quit || !p->cmds.empty(); });
                else
                    p->cmdCv.wait(lock, [p] { return p->quit || !p->cmds.empty(); });
                if (p->quit)
                    break;
            }
            local.swap(p->cmds);
        }

        for (auto& fn : local)
            fn();

        if (m_state.load() == State::Running && p->nds)
            p->runFrame();
        else
            p->flushSave(false);
    }

    // Shutdown on the emu thread (NDS/JIT were created here).
    p->shutdownGame(false);
    if (p->audioOpen) {
        p->audio.close();
        p->audioOpen = false;
    }
}

void EmuThread::bootRom(const QString& path)
{
    post([p = d.get(), path] { p->bootImpl(path); });
}

void EmuThread::stopGame()
{
    post([p = d.get()] { p->stopImpl(); });
}

void EmuThread::restartGame()
{
    post([p = d.get()] { p->restartImpl(); });
}

void EmuThread::setPaused(bool paused)
{
    post([p = d.get(), paused] { p->setPausedImpl(paused); });
}

void EmuThread::saveState(int slot)
{
    post([p = d.get(), slot] { p->saveStateImpl(slot); });
}

void EmuThread::loadState(int slot)
{
    post([p = d.get(), slot] { p->loadStateImpl(slot); });
}

void EmuThread::reloadSettings()
{
    // Speed values are atomics: update them immediately so the UI sees them.
    Settings& s = Settings::get();
    d->limitEnabled = s.value(QString::fromLatin1(Keys::SpeedLimitEnabled), true).toBool();
    d->limitPercent = std::max(1, s.value(QString::fromLatin1(Keys::SpeedLimitPercent), 100).toInt());
    d->turboPercent = std::max(1, s.value(QString::fromLatin1(Keys::TurboPercent), 400).toInt());
    post([p = d.get()] { p->reloadSettingsImpl(); });
}

void EmuThread::setKeyMask(quint32 activeLowMask)
{
    d->keyMask.store(activeLowMask & 0xFFF);
}

void EmuThread::setTouch(bool down, int x, int y)
{
    d->touchX.store(std::clamp(x, 0, kScreenW - 1));
    d->touchY.store(std::clamp(y, 0, kScreenH - 1));
    d->touchDown.store(down);
}

void EmuThread::setTurbo(bool on)
{
    d->turbo.store(on);
}

void EmuThread::setSpeedLimitEnabled(bool on)
{
    d->limitEnabled.store(on);
}

bool EmuThread::speedLimitEnabled() const
{
    return d->limitEnabled.load();
}

bool EmuThread::latestFrames(QImage& top, QImage& bottom)
{
    QMutexLocker lock(&d->frameMutex);
    d->framePending.store(false);
    if (!d->haveFrame)
        return false;
    top = d->frameTop;
    bottom = d->frameBottom;
    return true;
}

QString EmuThread::currentRom() const
{
    QMutexLocker lock(&d->infoMutex);
    return d->romPath;
}

QString EmuThread::currentGameKey() const
{
    QMutexLocker lock(&d->infoMutex);
    return d->gameKey;
}

} // namespace Sunny
