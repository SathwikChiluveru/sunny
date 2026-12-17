#include <QtTest/QtTest>

#include "core/FramePacer.h"

using namespace Sunny;

class TstFramePacer : public QObject {
    Q_OBJECT
private slots:
    void normalSpeed()
    {
        SpeedState s;
        QCOMPARE(effectiveSpeed(s), 1.0);
        const auto t = targetFrameTimeUs(s);
        QVERIFY2(qAbs(t - 16715) <= 1, qPrintable(QString::number(t)));
    }

    void fourHundredPercent()
    {
        SpeedState s;
        s.limitPercent = 400;
        const auto t = targetFrameTimeUs(s);
        QVERIFY2(qAbs(t - 4179) <= 1, qPrintable(QString::number(t)));
    }

    void fiftyPercent()
    {
        SpeedState s;
        s.limitPercent = 50;
        const auto t = targetFrameTimeUs(s);
        QVERIFY2(qAbs(t - 33430) <= 1, qPrintable(QString::number(t)));
    }

    void limitDisabled()
    {
        SpeedState s;
        s.limitEnabled = false;
        QCOMPARE(effectiveSpeed(s), 0.0);
        QCOMPARE(targetFrameTimeUs(s), std::int64_t(0));
    }

    void turboOverridesLimit()
    {
        SpeedState s;
        s.limitPercent = 100;
        s.turboActive = true;
        s.turboPercent = 400;
        QCOMPARE(effectiveSpeed(s), 4.0);
        QVERIFY(qAbs(targetFrameTimeUs(s) - 4179) <= 1);

        s.limitPercent = 50; // turbo still wins
        QVERIFY(qAbs(targetFrameTimeUs(s) - 4179) <= 1);

        s.limitEnabled = false; // turbo still paces at its own speed
        QVERIFY(qAbs(targetFrameTimeUs(s) - 4179) <= 1);

        s.turboActive = false;
        QCOMPARE(targetFrameTimeUs(s), std::int64_t(0));
    }

    void statsAtFullSpeed()
    {
        FrameStats st;
        QCOMPARE(st.fps(), 0.0);
        std::int64_t t = 0;
        for (int i = 0; i < 120; ++i) {
            st.addFrame(t);
            t += 16715;
        }
        QVERIFY2(qAbs(st.fps() - kDSFrameRate) < 0.05, qPrintable(QString::number(st.fps())));
        QVERIFY(qAbs(st.speedPercent() - 100.0) < 0.1);
        QVERIFY(qAbs(st.frameTimeMs() - 16.715) < 0.01);
    }

    void statsAtTurbo()
    {
        FrameStats st;
        std::int64_t t = 1000000;
        for (int i = 0; i < 300; ++i) {
            st.addFrame(t);
            t += 4179;
        }
        QVERIFY2(qAbs(st.speedPercent() - 400.0) < 1.0, qPrintable(QString::number(st.speedPercent())));
    }
};

QTEST_APPLESS_MAIN(TstFramePacer)
#include "tst_framepacer.moc"
