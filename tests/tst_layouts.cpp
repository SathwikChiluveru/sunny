#include <QtTest>

#include "ui/Layouts.h"

using namespace Sunny;

class TestLayouts : public QObject {
    Q_OBJECT

private:
    static QList<QSize> sizes()
    {
        return {QSize(256, 384), QSize(800, 600), QSize(1280, 720), QSize(640, 1000),
                QSize(1920, 1080), QSize(333, 777)};
    }

    static QList<LayoutParams> allParams()
    {
        QList<LayoutParams> out;
        for (int m = 0; m < int(LayoutMode::Count); ++m)
            for (int s = 0; s < 2; ++s)
                for (int r = 0; r < 4; ++r)
                    for (int i = 0; i < 2; ++i) {
                        LayoutParams p;
                        p.mode = LayoutMode(m);
                        p.swap = s != 0;
                        p.rotation = r;
                        p.integerScale = i != 0;
                        p.largeRatio = 3;
                        out << p;
                    }
        return out;
    }

    static QString describe(const LayoutParams& p, QSize a)
    {
        return QStringLiteral("mode=%1 swap=%2 rot=%3 int=%4 area=%5x%6")
            .arg(int(p.mode)).arg(p.swap).arg(p.rotation).arg(p.integerScale)
            .arg(a.width()).arg(a.height());
    }

    static void checkAspect(const QRect& r, int rotation, const QString& what)
    {
        if (r.isEmpty())
            return;
        // Unrotated DS screens are 4:3; quarter turns make them 3:4.
        const double expected = (rotation & 1) ? 3.0 / 4.0 : 4.0 / 3.0;
        const double actual = double(r.width()) / double(r.height());
        // Allow one pixel of rounding on each dimension.
        const double tol = 2.0 / std::min(r.width(), r.height()) + 0.01;
        QVERIFY2(std::abs(actual - expected) <= tol * expected,
                 qPrintable(what + QStringLiteral(" aspect=%1").arg(actual)));
    }

private slots:
    void rectsInsideAreaAndAspect()
    {
        for (const LayoutParams& p : allParams()) {
            for (QSize a : sizes()) {
                const ScreenRects r = computeLayout(p, a);
                const QRect area(QPoint(0, 0), a);
                const QString d = describe(p, a);
                QVERIFY2(!r.bottom.isEmpty() || p.mode == LayoutMode::Single, qPrintable(d));
                if (!r.top.isEmpty())
                    QVERIFY2(area.contains(r.top), qPrintable(d + " top outside"));
                if (!r.bottom.isEmpty())
                    QVERIFY2(area.contains(r.bottom), qPrintable(d + " bottom outside"));
                checkAspect(r.top, p.rotation, d + " top");
                checkAspect(r.bottom, p.rotation, d + " bottom");
                if (!r.top.isEmpty() && !r.bottom.isEmpty())
                    QVERIFY2(!r.top.intersects(r.bottom), qPrintable(d + " overlap"));
            }
        }
    }

    void singleHidesOneScreen()
    {
        for (int s = 0; s < 2; ++s) {
            for (int rot = 0; rot < 4; ++rot) {
                LayoutParams p;
                p.mode = LayoutMode::Single;
                p.swap = s != 0;
                p.rotation = rot;
                const ScreenRects r = computeLayout(p, QSize(800, 600));
                if (p.swap) {
                    QVERIFY(r.top.isEmpty());
                    QVERIFY(!r.bottom.isEmpty());
                } else {
                    QVERIFY(!r.top.isEmpty());
                    QVERIFY(r.bottom.isEmpty());
                    QVERIFY(!widgetToTouch(p, QSize(800, 600), r.top.center()).has_value());
                }
            }
        }
    }

    void defaultLayoutOrder()
    {
        LayoutParams p;
        ScreenRects r = computeLayout(p, QSize(256, 384));
        QCOMPARE(r.top, QRect(0, 0, 256, 192));
        QCOMPARE(r.bottom, QRect(0, 192, 256, 192));
        p.swap = true;
        r = computeLayout(p, QSize(256, 384));
        QCOMPARE(r.bottom, QRect(0, 0, 256, 192));
        QCOMPARE(r.top, QRect(0, 192, 256, 192));
    }

    void largeScreenPlacement()
    {
        LayoutParams p;
        p.mode = LayoutMode::Large;
        p.largeRatio = 3;
        const ScreenRects r = computeLayout(p, QSize(1024, 576));
        QCOMPARE(r.top, QRect(0, 0, 768, 576));
        QCOMPARE(r.bottom, QRect(768, 384, 256, 192));
    }

    void integerScaling()
    {
        LayoutParams p;
        p.integerScale = true;
        const ScreenRects r = computeLayout(p, QSize(700, 1000)); // fits 2.5x -> 2x
        QCOMPARE(r.top.size(), QSize(512, 384));
        QCOMPARE(r.bottom.size(), QSize(512, 384));
    }

    void touchCenterAndCorners()
    {
        for (const LayoutParams& p : allParams()) {
            for (QSize a : sizes()) {
                const ScreenRects r = computeLayout(p, a);
                if (r.bottom.isEmpty())
                    continue;
                const QString d = describe(p, a);
                const QRect b = r.bottom;
                // DS pixels per displayed pixel, plus slack for rounding.
                const int tol = 2 + int(std::ceil(2.0 * 256.0 / std::min(b.width(), b.height())));

                auto c = widgetToTouch(p, a, b.center());
                QVERIFY2(c.has_value(), qPrintable(d));
                QVERIFY2(std::abs(c->x() - 128) <= tol && std::abs(c->y() - 96) <= tol,
                         qPrintable(d + QStringLiteral(" center->%1,%2").arg(c->x()).arg(c->y())));

                // Expected DS coords of each displayed corner, per rotation (clockwise).
                // Displayed corners: TL, TR, BR, BL.
                const QPoint ds[4] = {QPoint(0, 0), QPoint(255, 0), QPoint(255, 191), QPoint(0, 191)};
                const QPoint shown[4] = {b.topLeft(), b.topRight(), b.bottomRight(), b.bottomLeft()};
                const int k = p.rotation & 3;
                for (int i = 0; i < 4; ++i) {
                    // After k clockwise turns, DS corner j is displayed at corner (j + k) % 4.
                    const QPoint expected = ds[(i - k + 4) % 4];
                    auto t = widgetToTouch(p, a, shown[i]);
                    QVERIFY2(t.has_value(), qPrintable(d));
                    QVERIFY2(std::abs(t->x() - expected.x()) <= tol && std::abs(t->y() - expected.y()) <= tol,
                             qPrintable(d + QStringLiteral(" corner %1 -> %2,%3 expected %4,%5")
                                                .arg(i).arg(t->x()).arg(t->y())
                                                .arg(expected.x()).arg(expected.y())));
                }

                // Outside points.
                QVERIFY2(!widgetToTouch(p, a, QPoint(-1, -1)).has_value(), qPrintable(d));
                QVERIFY2(!widgetToTouch(p, a, QPoint(a.width() + 5, a.height() + 5)).has_value(),
                         qPrintable(d));
                QVERIFY2(!widgetToTouch(p, a, b.topLeft() - QPoint(1, 1)).has_value(), qPrintable(d));
                QVERIFY2(!widgetToTouch(p, a, b.bottomRight() + QPoint(1, 1)).has_value(), qPrintable(d));
                if (!r.top.isEmpty())
                    QVERIFY2(!widgetToTouch(p, a, r.top.center()).has_value(), qPrintable(d));
            }
        }
    }

    void emptyArea()
    {
        LayoutParams p;
        const ScreenRects r = computeLayout(p, QSize(0, 0));
        QVERIFY(r.top.isEmpty());
        QVERIFY(r.bottom.isEmpty());
        QVERIFY(!widgetToTouch(p, QSize(0, 0), QPoint(0, 0)).has_value());
    }

    void minimumSizes()
    {
        LayoutParams p;
        QCOMPARE(minimumSizeFor(p), QSize(256, 384));
        p.rotation = 1;
        QCOMPARE(minimumSizeFor(p), QSize(384, 256));
        p.rotation = 0;
        p.mode = LayoutMode::SideBySide;
        QCOMPARE(minimumSizeFor(p), QSize(512, 192));
        p.mode = LayoutMode::Single;
        QCOMPARE(minimumSizeFor(p), QSize(256, 192));
    }
};

QTEST_APPLESS_MAIN(TestLayouts)
#include "tst_layouts.moc"
