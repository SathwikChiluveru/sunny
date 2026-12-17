#include <QtTest/QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "app/Settings.h"
#include "core/SaveStates.h"

using namespace Sunny;

class TstSaveStates : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
private slots:
    void initTestCase()
    {
        // Keep the test out of the real %APPDATA%/Sunny.
        QVERIFY(tmp.isValid());
        qputenv("APPDATA", QFile::encodeName(tmp.path()));
    }

    void quickSlotName()
    {
        const QString p = stateFilePath(QStringLiteral("CPUE"), kQuickSlot);
        QCOMPARE(QFileInfo(p).fileName(), QStringLiteral("quick.mln"));
        QCOMPARE(QFileInfo(p).dir().dirName(), QStringLiteral("CPUE"));
        QCOMPARE(p, Settings::statesDir() + QStringLiteral("/CPUE/quick.mln"));
    }

    void numberedSlots_data()
    {
        QTest::addColumn<int>("slot");
        for (int i = 1; i <= kNumSlots; ++i)
            QTest::newRow(qPrintable(QStringLiteral("slot%1").arg(i))) << i;
    }

    void numberedSlots()
    {
        QFETCH(int, slot);
        const QString p = stateFilePath(QStringLiteral("CPUE"), slot);
        QCOMPARE(p, Settings::statesDir() + QStringLiteral("/CPUE/slot%1.mln").arg(slot));
    }

    void invalidSlots()
    {
        QVERIFY(stateFilePath(QStringLiteral("CPUE"), -1).isEmpty());
        QVERIFY(stateFilePath(QStringLiteral("CPUE"), kNumSlots + 1).isEmpty());
        QVERIFY(!stateTimestamp(QStringLiteral("CPUE"), kNumSlots + 1).isValid());
    }

    void basenameKey()
    {
        const QString p = stateFilePath(QStringLiteral("My Homebrew"), 3);
        QCOMPARE(QFileInfo(p).dir().dirName(), QStringLiteral("My Homebrew"));
        QCOMPARE(QFileInfo(p).fileName(), QStringLiteral("slot3.mln"));
    }

    void unsafeKeyIsSanitized()
    {
        const QString p = stateFilePath(QStringLiteral("a/b:c"), 1);
        QCOMPARE(QFileInfo(p).dir().dirName(), QStringLiteral("a_b_c"));
    }

    void timestamp()
    {
        const QString key = QStringLiteral("ZZTEST_%1").arg(QCoreApplication::applicationPid());
        QVERIFY(!stateTimestamp(key, 2).isValid());

        const QString p = stateFilePath(key, 2);
        QVERIFY(QDir().mkpath(QFileInfo(p).absolutePath()));
        {
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("state");
        }
        QVERIFY(stateTimestamp(key, 2).isValid());
        QVERIFY(!stateTimestamp(key, 3).isValid());

        QDir(QFileInfo(p).absolutePath()).removeRecursively();
    }
};

QTEST_GUILESS_MAIN(TstSaveStates)
#include "tst_savestates.moc"
