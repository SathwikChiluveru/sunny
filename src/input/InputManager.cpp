#include "input/InputManager.h"

#include "app/Settings.h"
#include "input/Hotkeys.h"

#include <QKeyEvent>
#include <QTimer>
#include <SDL.h>

#include <array>
#include <cstdlib>
#include <vector>

namespace Sunny {

namespace {
constexpr int kAxisMax = 32767;
constexpr int kPollIntervalMs = 4;

struct Pad {
    SDL_GameController* ctrl = nullptr;
    SDL_JoystickID instanceId = -1;
    QString name;
    QString guid;
    // capture baseline
    std::array<bool, SDL_CONTROLLER_BUTTON_MAX> baseButtons{};
    std::array<int, SDL_CONTROLLER_AXIS_MAX> baseAxes{};
};

QString guidString(SDL_GameController* gc)
{
    char buf[64] = {};
    SDL_Joystick* js = SDL_GameControllerGetJoystick(gc);
    if (!js)
        return {};
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(js), buf, sizeof(buf));
    return QString::fromLatin1(buf);
}

void snapshot(Pad& p)
{
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
        p.baseButtons[b] = SDL_GameControllerGetButton(p.ctrl, static_cast<SDL_GameControllerButton>(b)) != 0;
    for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; ++a)
        p.baseAxes[a] = SDL_GameControllerGetAxis(p.ctrl, static_cast<SDL_GameControllerAxis>(a));
}
} // namespace

struct InputManager::Impl {
    std::vector<Pad> pads;
};

InputManager::InputManager(QObject* parent)
    : QObject(parent), d(new Impl)
{
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // AudioOut uses the audio subsystem; SDL subsystems are reference-counted,
    // so initialising/quitting only the game controller subsystem is safe.
    m_sdlOk = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
    if (m_sdlOk) {
        for (int i = 0; i < SDL_NumJoysticks(); ++i)
            openPad(i);
    } else {
        qWarning("InputManager: SDL game controller init failed: %s", SDL_GetError());
    }

    reloadBindings();

    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::PreciseTimer);
    m_timer->setInterval(kPollIntervalMs);
    connect(m_timer, &QTimer::timeout, this, &InputManager::poll);
    if (m_sdlOk)
        m_timer->start();
}

InputManager::~InputManager()
{
    if (m_timer)
        m_timer->stop();
    closeAllPads();
    if (m_sdlOk)
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    delete d;
}

void InputManager::reloadBindings()
{
    m_profile = Profiles::loadCurrent();

    const QKeySequence turbo = hotkeySequence(Hotkey::Turbo);
    if (turbo.isEmpty()) {
        m_turboKey = 0;
        m_turboMods = Qt::NoModifier;
    } else {
        const QKeyCombination c = turbo[0];
        m_turboKey = static_cast<int>(c.key());
        m_turboMods = c.keyboardModifiers();
    }
    m_turboIsToggle = Settings::get().value(QString::fromLatin1(Keys::TurboIsToggle), false).toBool();

    // Held keys may no longer be bound; drop them so nothing sticks.
    m_heldKeys.clear();
    m_turboKeyHeld = false;
    updatePadState();
    setTurboSource(m_turboKeyHeld, m_turboPadHeld);
    recompute();
}

// ---------------------------------------------------------------- keyboard

bool InputManager::handleKeyEvent(QKeyEvent* e, bool pressed)
{
    if (!e)
        return false;
    const int code = Binding::keyCodeFromEvent(e);
    if (code == 0)
        return false;

    bool bound = false;
    for (const Binding& b : m_profile.keys)
        if (b.type == Binding::Key && b.code == code) { bound = true; break; }
    if (m_profile.touchKey.type == Binding::Key && m_profile.touchKey.code == code)
        bound = true;

    constexpr Qt::KeyboardModifiers modMask = Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;
    bool isTurbo = false;
    if (m_turboKey != 0 && e->key() == m_turboKey) {
        if (pressed)
            isTurbo = (e->modifiers() & modMask) == (m_turboMods & modMask);
        else
            isTurbo = m_turboKeyHeld; // modifiers may have changed since the press
    }

    if (!bound && !isTurbo)
        return false;
    if (e->isAutoRepeat())
        return true;

    if (bound) {
        if (pressed)
            m_heldKeys.insert(code);
        else
            m_heldKeys.remove(code);
    }
    if (isTurbo) {
        m_turboKeyHeld = pressed;
        setTurboSource(m_turboKeyHeld, m_turboPadHeld);
    }
    recompute();
    return true;
}

void InputManager::releaseAll()
{
    m_heldKeys.clear();
    m_turboKeyHeld = false;
    setTurboSource(false, m_turboPadHeld);
    recompute();
}

// ---------------------------------------------------------------- state

quint32 InputManager::keyMask() const
{
    return m_mask;
}

void InputManager::setTurboSource(bool keyHeld, bool padHeld)
{
    const bool held = keyHeld || padHeld;
    if (held == m_turboSourceHeld)
        return;
    m_turboSourceHeld = held;

    bool on = m_turboOn;
    if (m_turboIsToggle) {
        if (held)
            on = !on;
    } else {
        on = held;
    }
    if (on != m_turboOn) {
        m_turboOn = on;
        emit turboChanged(on);
    }
}

void InputManager::recompute()
{
    quint32 pressed = m_padPressedBits;
    for (int i = 0; i < kDSKeyCount; ++i) {
        const Binding& b = m_profile.keys[i];
        if (b.type == Binding::Key && m_heldKeys.contains(b.code))
            pressed |= (1u << i);
    }
    const quint32 mask = (~pressed) & 0xFFFu;
    if (mask != m_mask) {
        m_mask = mask;
        emit keyMaskChanged(mask);
    }

    const bool touchKeyHeld = m_profile.touchKey.type == Binding::Key && m_heldKeys.contains(m_profile.touchKey.code);
    const bool touch = touchKeyHeld || m_touchPadHeld;
    if (touch != m_touchDown) {
        m_touchDown = touch;
        emit touchPointChanged(touch, m_profile.touchPoint.x(), m_profile.touchPoint.y());
    }
}

// ---------------------------------------------------------------- gamepads

QStringList InputManager::connectedPads() const
{
    QStringList out;
    for (const Pad& p : d->pads)
        out << p.name;
    return out;
}

QStringList InputManager::connectedPadGuids() const
{
    QStringList out;
    for (const Pad& p : d->pads)
        out << p.guid;
    return out;
}

void InputManager::openPad(int deviceIndex)
{
    if (!SDL_IsGameController(deviceIndex))
        return;
    const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(deviceIndex);
    for (const Pad& p : d->pads)
        if (p.instanceId == id)
            return;
    SDL_GameController* gc = SDL_GameControllerOpen(deviceIndex);
    if (!gc)
        return;
    Pad p;
    p.ctrl = gc;
    p.instanceId = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gc));
    const char* name = SDL_GameControllerName(gc);
    p.name = name ? QString::fromUtf8(name) : QStringLiteral("Controller");
    p.guid = guidString(gc);
    if (m_capturing)
        snapshot(p);
    d->pads.push_back(p);
}

void InputManager::closePad(int instanceId)
{
    for (auto it = d->pads.begin(); it != d->pads.end(); ++it) {
        if (it->instanceId == instanceId) {
            SDL_GameControllerClose(it->ctrl);
            d->pads.erase(it);
            return;
        }
    }
}

void InputManager::closeAllPads()
{
    for (Pad& p : d->pads)
        SDL_GameControllerClose(p.ctrl);
    d->pads.clear();
}

void InputManager::poll()
{
    if (!m_sdlOk)
        return;

    SDL_PumpEvents();

    // Only take controller hot-plug events; leave anything else (audio device
    // events etc.) in the queue for whoever wants it.
    bool changed = false;
    SDL_Event ev[16];
    int n;
    while ((n = SDL_PeepEvents(ev, 16, SDL_GETEVENT, SDL_CONTROLLERDEVICEADDED, SDL_CONTROLLERDEVICEREMOVED)) > 0) {
        for (int i = 0; i < n; ++i) {
            if (ev[i].type == SDL_CONTROLLERDEVICEADDED) {
                const size_t before = d->pads.size();
                openPad(ev[i].cdevice.which);
                changed |= d->pads.size() != before;
            } else if (ev[i].type == SDL_CONTROLLERDEVICEREMOVED) {
                const size_t before = d->pads.size();
                closePad(ev[i].cdevice.which);
                changed |= d->pads.size() != before;
            }
        }
    }
    // Joystick/controller state is read directly; drop their events so the
    // queue doesn't fill up (0x600..0x6FF = joystick + controller events).
    SDL_FlushEvents(SDL_JOYAXISMOTION, SDL_FINGERDOWN - 1);

    if (changed)
        emit padsChanged();

    if (m_capturing) {
        updateCapture();
        return; // don't drive the game while binding
    }

    updatePadState();
    setTurboSource(m_turboKeyHeld, m_turboPadHeld);
    recompute();
}

void InputManager::updatePadState()
{
    quint32 bits = 0;
    bool touch = false;
    bool turbo = false;

    const QString& dev = m_profile.device;
    if (dev != QLatin1String("none")) {
        const int threshold = qMax(m_profile.deadzone, 10) * kAxisMax / 100;

        for (const Pad& p : d->pads) {
            if (!dev.isEmpty() && p.guid != dev)
                continue;

            auto active = [&](const Binding& b) -> bool {
                switch (b.type) {
                case Binding::PadButton:
                    return b.code >= 0 && b.code < SDL_CONTROLLER_BUTTON_MAX &&
                           SDL_GameControllerGetButton(p.ctrl, static_cast<SDL_GameControllerButton>(b.code));
                case Binding::PadAxis: {
                    if (b.code < 0 || b.code >= SDL_CONTROLLER_AXIS_MAX)
                        return false;
                    const int v = SDL_GameControllerGetAxis(p.ctrl, static_cast<SDL_GameControllerAxis>(b.code));
                    return (b.axisDir < 0 ? -v : v) > threshold;
                }
                default:
                    return false;
                }
            };

            for (int i = 0; i < kDSKeyCount; ++i)
                if (active(m_profile.pad[i]))
                    bits |= (1u << i);
            touch |= active(m_profile.touchPad);
            turbo |= active(m_profile.turboPad);

            if (m_profile.stickAsDpad) {
                const int x = SDL_GameControllerGetAxis(p.ctrl, SDL_CONTROLLER_AXIS_LEFTX);
                const int y = SDL_GameControllerGetAxis(p.ctrl, SDL_CONTROLLER_AXIS_LEFTY);
                if (x < -threshold) bits |= 1u << static_cast<int>(DSKey::Left);
                if (x > threshold)  bits |= 1u << static_cast<int>(DSKey::Right);
                if (y < -threshold) bits |= 1u << static_cast<int>(DSKey::Up);
                if (y > threshold)  bits |= 1u << static_cast<int>(DSKey::Down);
            }
        }
    }

    m_padPressedBits = bits;
    m_touchPadHeld = touch;
    m_turboPadHeld = turbo;
}

void InputManager::beginPadCapture()
{
    m_capturing = true;
    for (Pad& p : d->pads)
        snapshot(p);
    // Release pad-driven inputs so nothing sticks while capturing.
    m_padPressedBits = 0;
    m_touchPadHeld = false;
    m_turboPadHeld = false;
    setTurboSource(m_turboKeyHeld, false);
    recompute();
}

void InputManager::endPadCapture()
{
    m_capturing = false;
}

void InputManager::updateCapture()
{
    constexpr int pressLevel = kAxisMax / 2;
    constexpr int restLevel = kAxisMax / 4;

    for (Pad& p : d->pads) {
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) {
            const bool down = SDL_GameControllerGetButton(p.ctrl, static_cast<SDL_GameControllerButton>(b)) != 0;
            if (down && !p.baseButtons[b]) {
                m_capturing = false;
                emit padInputCaptured(Binding::padButton(b));
                return;
            }
            if (!down)
                p.baseButtons[b] = false; // a button held at start can be captured after release
        }
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; ++a) {
            const int v = SDL_GameControllerGetAxis(p.ctrl, static_cast<SDL_GameControllerAxis>(a));
            const int base = p.baseAxes[a];
            if (std::abs(v) > pressLevel && std::abs(base) < restLevel) {
                m_capturing = false;
                emit padInputCaptured(Binding::padAxis(a, v < 0 ? -1 : 1));
                return;
            }
            if (std::abs(v) < restLevel)
                p.baseAxes[a] = v;
        }
    }
}

} // namespace Sunny
