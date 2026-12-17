#include "input/Bindings.h"

#include "app/Settings.h"

#include <QKeyEvent>
#include <QKeySequence>
#include <SDL.h>

namespace Sunny {

// ---------------------------------------------------------------- Binding

QString Binding::toString() const
{
    switch (type) {
    case Key:       return QStringLiteral("key:%1").arg(code);
    case PadButton: return QStringLiteral("button:%1").arg(code);
    case PadAxis:   return QStringLiteral("axis:%1").arg(code) + (axisDir < 0 ? QStringLiteral("-") : QStringLiteral("+"));
    case None:
    default:        return QStringLiteral("none");
    }
}

Binding Binding::fromString(const QString& str)
{
    const QString s = str.trimmed();
    const int colon = s.indexOf(QLatin1Char(':'));
    if (colon <= 0)
        return {};
    const QString kind = s.left(colon);
    QString value = s.mid(colon + 1);
    bool ok = false;

    if (kind == QLatin1String("key")) {
        const int c = value.toInt(&ok);
        return (ok && c != 0) ? Binding::key(c) : Binding{};
    }
    if (kind == QLatin1String("button")) {
        const int c = value.toInt(&ok);
        return (ok && c >= 0 && c < SDL_CONTROLLER_BUTTON_MAX) ? Binding::padButton(c) : Binding{};
    }
    if (kind == QLatin1String("axis")) {
        if (value.isEmpty())
            return {};
        const QChar sign = value.back();
        if (sign != QLatin1Char('+') && sign != QLatin1Char('-'))
            return {};
        value.chop(1);
        const int c = value.toInt(&ok);
        if (!ok || c < 0 || c >= SDL_CONTROLLER_AXIS_MAX)
            return {};
        return Binding::padAxis(c, sign == QLatin1Char('-') ? -1 : 1);
    }
    return {};
}

static QString padButtonName(int b)
{
    switch (b) {
    case SDL_CONTROLLER_BUTTON_A:             return QStringLiteral("A");
    case SDL_CONTROLLER_BUTTON_B:             return QStringLiteral("B");
    case SDL_CONTROLLER_BUTTON_X:             return QStringLiteral("X");
    case SDL_CONTROLLER_BUTTON_Y:             return QStringLiteral("Y");
    case SDL_CONTROLLER_BUTTON_BACK:          return QStringLiteral("Back");
    case SDL_CONTROLLER_BUTTON_GUIDE:         return QStringLiteral("Guide");
    case SDL_CONTROLLER_BUTTON_START:         return QStringLiteral("Start");
    case SDL_CONTROLLER_BUTTON_LEFTSTICK:     return QStringLiteral("LS");
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    return QStringLiteral("RS");
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return QStringLiteral("LB");
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return QStringLiteral("RB");
    case SDL_CONTROLLER_BUTTON_DPAD_UP:       return QStringLiteral("Up");
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return QStringLiteral("Down");
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return QStringLiteral("Left");
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return QStringLiteral("Right");
    case SDL_CONTROLLER_BUTTON_MISC1:         return QStringLiteral("Misc");
    case SDL_CONTROLLER_BUTTON_PADDLE1:       return QStringLiteral("Paddle 1");
    case SDL_CONTROLLER_BUTTON_PADDLE2:       return QStringLiteral("Paddle 2");
    case SDL_CONTROLLER_BUTTON_PADDLE3:       return QStringLiteral("Paddle 3");
    case SDL_CONTROLLER_BUTTON_PADDLE4:       return QStringLiteral("Paddle 4");
    case SDL_CONTROLLER_BUTTON_TOUCHPAD:      return QStringLiteral("Touchpad");
    default:                                  return QStringLiteral("Button %1").arg(b);
    }
}

static QString padAxisName(int a, int dir)
{
    const QString sign = dir < 0 ? QStringLiteral("-") : QStringLiteral("+");
    switch (a) {
    case SDL_CONTROLLER_AXIS_LEFTX:        return QStringLiteral("LeftX") + sign;
    case SDL_CONTROLLER_AXIS_LEFTY:        return QStringLiteral("LeftY") + sign;
    case SDL_CONTROLLER_AXIS_RIGHTX:       return QStringLiteral("RightX") + sign;
    case SDL_CONTROLLER_AXIS_RIGHTY:       return QStringLiteral("RightY") + sign;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT:  return dir < 0 ? QStringLiteral("LT-") : QStringLiteral("LT");
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: return dir < 0 ? QStringLiteral("RT-") : QStringLiteral("RT");
    default:                               return QStringLiteral("Axis %1").arg(a) + sign;
    }
}

static QString keyName(int code)
{
    switch (code) {
    case kKeyRightShift:  return QStringLiteral("Right Shift");
    case Qt::Key_Shift:   return QStringLiteral("Shift");
    case Qt::Key_Control: return QStringLiteral("Ctrl");
    case Qt::Key_Alt:     return QStringLiteral("Alt");
    case Qt::Key_Meta:    return QStringLiteral("Meta");
    case Qt::Key_AltGr:   return QStringLiteral("AltGr");
    default: break;
    }
    const QString s = QKeySequence(code).toString(QKeySequence::NativeText);
    return s.isEmpty() ? QStringLiteral("Key 0x%1").arg(code, 0, 16) : s;
}

QString Binding::displayName() const
{
    switch (type) {
    case Key:       return keyName(code);
    case PadButton: return QStringLiteral("Pad ") + padButtonName(code);
    case PadAxis:   return QStringLiteral("Pad ") + padAxisName(code, axisDir);
    case None:
    default:        return QStringLiteral("[not set]");
    }
}

int Binding::keyCodeFromEvent(const QKeyEvent* e)
{
    if (!e)
        return 0;
    const int k = e->key();
    if (k == 0 || k == Qt::Key_unknown)
        return 0;
    if (k == Qt::Key_Shift) {
        // Windows: scan code 0x36 is Right Shift; VK_RSHIFT is 0xA1.
        const quint32 scan = e->nativeScanCode() & 0xFF;
        if (scan == 0x36 || e->nativeVirtualKey() == 0xA1)
            return kKeyRightShift;
    }
    return k;
}

// ---------------------------------------------------------------- DS keys

QString dsKeyLabel(DSKey k)
{
    const int i = static_cast<int>(k);
    if (i < 0 || i >= kDSKeyCount)
        return {};
    return QString::fromLatin1(kDSKeyNames[i]);
}

// ---------------------------------------------------------------- Profile

Binding Profile::defaultKey(DSKey k)
{
    switch (k) {
    case DSKey::A:      return Binding::key(Qt::Key_X);
    case DSKey::B:      return Binding::key(Qt::Key_Z);
    case DSKey::X:      return Binding::key(Qt::Key_S);
    case DSKey::Y:      return Binding::key(Qt::Key_A);
    case DSKey::L:      return Binding::key(Qt::Key_Q);
    case DSKey::R:      return Binding::key(Qt::Key_W);
    case DSKey::Start:  return Binding::key(Qt::Key_Return);
    case DSKey::Select: return Binding::key(kKeyRightShift);
    case DSKey::Up:     return Binding::key(Qt::Key_Up);
    case DSKey::Down:   return Binding::key(Qt::Key_Down);
    case DSKey::Left:   return Binding::key(Qt::Key_Left);
    case DSKey::Right:  return Binding::key(Qt::Key_Right);
    default:            return {};
    }
}

Binding Profile::defaultPad(DSKey k)
{
    // Positional (Nintendo-style): east = A, south = B, north = X, west = Y.
    switch (k) {
    case DSKey::A:      return Binding::padButton(SDL_CONTROLLER_BUTTON_B);
    case DSKey::B:      return Binding::padButton(SDL_CONTROLLER_BUTTON_A);
    case DSKey::X:      return Binding::padButton(SDL_CONTROLLER_BUTTON_Y);
    case DSKey::Y:      return Binding::padButton(SDL_CONTROLLER_BUTTON_X);
    case DSKey::L:      return Binding::padButton(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    case DSKey::R:      return Binding::padButton(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    case DSKey::Start:  return Binding::padButton(SDL_CONTROLLER_BUTTON_START);
    case DSKey::Select: return Binding::padButton(SDL_CONTROLLER_BUTTON_BACK);
    case DSKey::Up:     return Binding::padButton(SDL_CONTROLLER_BUTTON_DPAD_UP);
    case DSKey::Down:   return Binding::padButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    case DSKey::Left:   return Binding::padButton(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    case DSKey::Right:  return Binding::padButton(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    default:            return {};
    }
}

Profile Profile::defaults(const QString& name)
{
    Profile p;
    p.name = name;
    for (int i = 0; i < kDSKeyCount; ++i) {
        p.keys[i] = defaultKey(static_cast<DSKey>(i));
        p.pad[i] = defaultPad(static_cast<DSKey>(i));
    }
    p.touchKey = {};
    p.touchPad = {};
    p.touchPoint = QPoint(128, 96);
    p.turboPad = {};
    p.device.clear();
    p.deadzone = 25;
    p.stickAsDpad = true;
    return p;
}

static QString profileKey(const QString& profile, const QString& binding)
{
    return QStringLiteral("input/profile/%1/%2").arg(profile, binding);
}

static Binding readBinding(const QString& profile, const QString& binding, const Binding& def)
{
    const QVariant v = Settings::get().value(profileKey(profile, binding));
    if (!v.isValid())
        return def;
    return Binding::fromString(v.toString());
}

Profile Profile::load(const QString& name)
{
    Profile p = defaults(name);
    auto& s = Settings::get();
    for (int i = 0; i < kDSKeyCount; ++i) {
        const QString n = QString::fromLatin1(kDSKeyNames[i]);
        p.keys[i] = readBinding(name, QStringLiteral("key_") + n, p.keys[i]);
        p.pad[i] = readBinding(name, QStringLiteral("pad_") + n, p.pad[i]);
    }
    p.touchKey = readBinding(name, QStringLiteral("touch_key"), p.touchKey);
    p.touchPad = readBinding(name, QStringLiteral("touch_pad"), p.touchPad);
    p.turboPad = readBinding(name, QStringLiteral("turbo_pad"), p.turboPad);
    p.touchPoint.setX(qBound(0, s.value(profileKey(name, QStringLiteral("touch_x")), p.touchPoint.x()).toInt(), 255));
    p.touchPoint.setY(qBound(0, s.value(profileKey(name, QStringLiteral("touch_y")), p.touchPoint.y()).toInt(), 191));
    p.device = s.value(profileKey(name, QStringLiteral("device")), p.device).toString();
    p.deadzone = qBound(0, s.value(profileKey(name, QStringLiteral("deadzone")), p.deadzone).toInt(), 90);
    p.stickAsDpad = s.value(profileKey(name, QStringLiteral("stickDpad")), p.stickAsDpad).toBool();
    return p;
}

void Profile::save() const
{
    auto& s = Settings::get();
    for (int i = 0; i < kDSKeyCount; ++i) {
        const QString n = QString::fromLatin1(kDSKeyNames[i]);
        s.setValue(profileKey(name, QStringLiteral("key_") + n), keys[i].toString());
        s.setValue(profileKey(name, QStringLiteral("pad_") + n), pad[i].toString());
    }
    s.setValue(profileKey(name, QStringLiteral("touch_key")), touchKey.toString());
    s.setValue(profileKey(name, QStringLiteral("touch_pad")), touchPad.toString());
    s.setValue(profileKey(name, QStringLiteral("turbo_pad")), turboPad.toString());
    s.setValue(profileKey(name, QStringLiteral("touch_x")), touchPoint.x());
    s.setValue(profileKey(name, QStringLiteral("touch_y")), touchPoint.y());
    s.setValue(profileKey(name, QStringLiteral("device")), device);
    s.setValue(profileKey(name, QStringLiteral("deadzone")), deadzone);
    s.setValue(profileKey(name, QStringLiteral("stickDpad")), stickAsDpad);
}

// ---------------------------------------------------------------- Profiles

namespace Profiles {

bool isValidName(const QString& name)
{
    const QString t = name.trimmed();
    return !t.isEmpty() && t == name && !t.contains(QLatin1Char('/')) && !t.contains(QLatin1Char('\\'));
}

QStringList names()
{
    QStringList list = Settings::get().value(QString::fromLatin1(Keys::InputProfiles)).toStringList();
    list.removeAll(QString());
    list.removeDuplicates();
    if (list.isEmpty())
        list << QStringLiteral("Default");
    return list;
}

void setNames(const QStringList& names)
{
    Settings::get().setValue(QString::fromLatin1(Keys::InputProfiles), names);
}

QString current()
{
    const QStringList list = names();
    const QString cur = Settings::get().value(QString::fromLatin1(Keys::InputProfile), QStringLiteral("Default")).toString();
    return list.contains(cur) ? cur : list.first();
}

void setCurrent(const QString& name)
{
    Settings::get().setValue(QString::fromLatin1(Keys::InputProfile), name);
}

Profile loadCurrent()
{
    return Profile::load(current());
}

} // namespace Profiles

} // namespace Sunny
