#pragma once
// Keyboard + SDL2 GameController input -> DS key mask (active-low), touch-at-point
// and the Turbo hotkey. Other keyboard hotkeys are QAction shortcuts in
// MainWindow and are never consumed here.
#include "input/Bindings.h"

#include <QObject>
#include <QSet>
#include <QStringList>
#include <QtGlobal>

class QKeyEvent;
class QTimer;

namespace Sunny {

class InputManager : public QObject {
    Q_OBJECT
public:
    explicit InputManager(QObject* parent = nullptr);
    ~InputManager() override;

    // Re-read the current profile, the Turbo hotkey and the turbo mode.
    void reloadBindings();

    // Returns true if the key is bound to a DS key, touch-at-point or Turbo
    // (the caller should then accept the event). Autorepeat is consumed but ignored.
    bool handleKeyEvent(QKeyEvent* e, bool pressed);

    // Release every keyboard-held input (call on focus loss).
    void releaseAll();

    quint32 keyMask() const;           // active-low, 12 bits; 0xFFF = nothing pressed
    QStringList connectedPads() const; // display names, same order as connectedPadGuids()
    QStringList connectedPadGuids() const;
    const Profile& profile() const { return m_profile; }

    // Gamepad capture for the Controls tab. While active, the next newly
    // pressed button or axis pushed past half travel on any connected pad is
    // reported through padInputCaptured() (once per begin call).
    void beginPadCapture();
    void endPadCapture();
    bool isCapturingPad() const { return m_capturing; }

signals:
    void keyMaskChanged(quint32 activeLowMask);
    void touchPointChanged(bool down, int x, int y);
    void turboChanged(bool on);
    void padsChanged();
    void padInputCaptured(const Sunny::Binding& binding);

private:
    void poll();
    void openPad(int deviceIndex);
    void closePad(int instanceId);
    void closeAllPads();
    void updatePadState();
    void updateCapture();
    void recompute();
    void setTurboSource(bool keyHeld, bool padHeld);

    struct Impl;
    Impl* d = nullptr;

    Profile m_profile;
    QTimer* m_timer = nullptr;
    bool m_sdlOk = false;

    // keyboard
    QSet<int> m_heldKeys;
    int m_turboKey = 0;
    Qt::KeyboardModifiers m_turboMods;
    bool m_turboIsToggle = false;
    bool m_turboKeyHeld = false;

    // gamepad
    quint32 m_padPressedBits = 0; // active-HIGH bits from pads
    bool m_touchPadHeld = false;
    bool m_turboPadHeld = false;

    // outputs
    quint32 m_mask = 0xFFF;
    bool m_touchDown = false;
    bool m_turboSourceHeld = false;
    bool m_turboOn = false;

    bool m_capturing = false;
};

} // namespace Sunny
