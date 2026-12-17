#include "input/Bindings.h"
#include "input/Hotkeys.h"

#include <QSet>
#include <QtTest>
#include <SDL.h>

using namespace Sunny;

class TstBindings : public QObject {
    Q_OBJECT
private slots:
    void roundTrip_data();
    void roundTrip();
    void malformedIsNone();
    void defaultProfile();
    void hotkeyDefaults();
    void hotkeyNamesUnique();
};

void TstBindings::roundTrip_data()
{
    QTest::addColumn<int>("type");
    QTest::addColumn<int>("code");
    QTest::addColumn<int>("dir");

    QTest::newRow("none") << int(Binding::None) << 0 << 0;
    QTest::newRow("key X") << int(Binding::Key) << int(Qt::Key_X) << 0;
    QTest::newRow("key Return") << int(Binding::Key) << int(Qt::Key_Return) << 0;
    QTest::newRow("key RightShift") << int(Binding::Key) << kKeyRightShift << 0;
    QTest::newRow("button A") << int(Binding::PadButton) << int(SDL_CONTROLLER_BUTTON_A) << 0;
    QTest::newRow("button dpad right") << int(Binding::PadButton) << int(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) << 0;
    QTest::newRow("axis leftx+") << int(Binding::PadAxis) << int(SDL_CONTROLLER_AXIS_LEFTX) << 1;
    QTest::newRow("axis lefty-") << int(Binding::PadAxis) << int(SDL_CONTROLLER_AXIS_LEFTY) << -1;
    QTest::newRow("axis RT") << int(Binding::PadAxis) << int(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) << 1;
}

void TstBindings::roundTrip()
{
    QFETCH(int, type);
    QFETCH(int, code);
    QFETCH(int, dir);
    const Binding b(static_cast<Binding::Type>(type), code, dir);
    const QString s = b.toString();
    const Binding r = Binding::fromString(s);
    QCOMPARE(int(r.type), type);
    QVERIFY(r == b);
    QCOMPARE(r.toString(), s);
    if (type != Binding::None) {
        QCOMPARE(r.code, code);
        QVERIFY(!r.displayName().isEmpty());
    }
    if (type == Binding::PadAxis)
        QCOMPARE(r.axisDir, dir);
}

void TstBindings::malformedIsNone()
{
    QVERIFY(Binding::fromString(QString()).isNone());
    QVERIFY(Binding::fromString(QStringLiteral("garbage")).isNone());
    QVERIFY(Binding::fromString(QStringLiteral("key:abc")).isNone());
    QVERIFY(Binding::fromString(QStringLiteral("axis:1")).isNone());
    QVERIFY(Binding::fromString(QStringLiteral("button:9999")).isNone());
    QCOMPARE(Binding::fromString(QStringLiteral("none")).toString(), QStringLiteral("none"));
}

void TstBindings::defaultProfile()
{
    const Profile p = Profile::defaults();
    int keyCount = 0, padCount = 0;
    QSet<int> keyCodes;
    for (int i = 0; i < kDSKeyCount; ++i) {
        if (p.keys[i].isKeyboard()) {
            ++keyCount;
            keyCodes.insert(p.keys[i].code);
        }
        if (p.pad[i].isPad())
            ++padCount;
    }
    QCOMPARE(keyCount, 12);
    QCOMPARE(padCount, 12);
    QCOMPARE(keyCodes.size(), 12); // no duplicates

    QCOMPARE(p.keyBinding(DSKey::A), Binding::key(Qt::Key_X));
    QCOMPARE(p.keyBinding(DSKey::B), Binding::key(Qt::Key_Z));
    QCOMPARE(p.keyBinding(DSKey::Select), Binding::key(kKeyRightShift));
    QCOMPARE(p.keyBinding(DSKey::Start), Binding::key(Qt::Key_Return));
    QCOMPARE(p.padBinding(DSKey::A), Binding::padButton(SDL_CONTROLLER_BUTTON_B));
    QCOMPARE(p.padBinding(DSKey::B), Binding::padButton(SDL_CONTROLLER_BUTTON_A));
}

void TstBindings::hotkeyDefaults()
{
    QCOMPARE(defaultHotkey(Hotkey::ToggleSpeedLimit), QKeySequence(Qt::CTRL | Qt::Key_Z));
    QCOMPARE(defaultHotkey(Hotkey::SwapScreens), QKeySequence(Qt::Key_F9));
    QCOMPARE(defaultHotkey(Hotkey::Fullscreen), QKeySequence(Qt::Key_F11));
    QCOMPARE(defaultHotkey(Hotkey::Turbo), QKeySequence(Qt::Key_Tab));
    QCOMPARE(defaultHotkey(Hotkey::PrevSlot), QKeySequence(Qt::SHIFT | Qt::Key_F3));
}

void TstBindings::hotkeyNamesUnique()
{
    QSet<QString> names, labels;
    for (int i = 0; i < kHotkeyCount; ++i) {
        const QString n = hotkeyName(static_cast<Hotkey>(i));
        QVERIFY(!n.isEmpty());
        QVERIFY(!n.contains(QLatin1Char('/')));
        names.insert(n);
        labels.insert(hotkeyLabel(static_cast<Hotkey>(i)));
    }
    QCOMPARE(names.size(), kHotkeyCount);
    QCOMPARE(labels.size(), kHotkeyCount);
}

QTEST_GUILESS_MAIN(TstBindings)
#include "tst_bindings.moc"
