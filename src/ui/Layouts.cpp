#include "ui/Layouts.h"

#include <QRectF>
#include <QSizeF>
#include <algorithm>
#include <cmath>

namespace Sunny {

namespace {

constexpr double kW = 256.0;
constexpr double kH = 192.0;

// The composition before rotation, in "units" where a 1x DS screen is 256x192.
struct Composition {
    QSizeF size;
    QRectF top;     // empty if hidden
    QRectF bottom;  // empty if hidden
};

int clampRatio(int r) { return std::clamp(r, 1, 8); }

Composition compose(const LayoutParams& p)
{
    Composition c;
    QRectF primary, secondary;
    switch (p.mode) {
    case LayoutMode::Single:
        c.size = QSizeF(kW, kH);
        primary = QRectF(0, 0, kW, kH);
        break;
    case LayoutMode::Large: {
        const double r = clampRatio(p.largeRatio);
        c.size = QSizeF(kW * r + kW, kH * r);
        primary = QRectF(0, 0, kW * r, kH * r);
        // Small screen sits to the right of the big one, aligned to its bottom edge.
        secondary = QRectF(kW * r, kH * r - kH, kW, kH);
        break;
    }
    case LayoutMode::SideBySide:
        c.size = QSizeF(kW * 2, kH);
        primary = QRectF(0, 0, kW, kH);
        secondary = QRectF(kW, 0, kW, kH);
        break;
    case LayoutMode::Default:
    default:
        c.size = QSizeF(kW, kH * 2);
        primary = QRectF(0, 0, kW, kH);
        secondary = QRectF(0, kH, kW, kH);
        break;
    }
    if (p.swap) {
        c.bottom = primary;
        c.top = secondary;
    } else {
        c.top = primary;
        c.bottom = secondary;
    }
    return c;
}

// Rotate a point of the composition (size cw x ch) by k clockwise quarter turns.
QPointF rotatePoint(QPointF pt, QSizeF comp, int k)
{
    const double cw = comp.width(), ch = comp.height();
    switch (k & 3) {
    case 1: return {ch - pt.y(), pt.x()};
    case 2: return {cw - pt.x(), ch - pt.y()};
    case 3: return {pt.y(), cw - pt.x()};
    default: return pt;
    }
}

QRectF rotateRect(const QRectF& r, QSizeF comp, int k)
{
    if (r.isEmpty())
        return {};
    const QPointF a = rotatePoint(r.topLeft(), comp, k);
    const QPointF b = rotatePoint(r.bottomRight(), comp, k);
    return QRectF(QPointF(std::min(a.x(), b.x()), std::min(a.y(), b.y())),
                  QPointF(std::max(a.x(), b.x()), std::max(a.y(), b.y())));
}

QSizeF rotatedSize(QSizeF s, int k)
{
    return (k & 1) ? QSizeF(s.height(), s.width()) : s;
}

// Round edges (not x/y/w/h independently) so that adjacent screens never overlap.
QRect toPixels(const QRectF& r)
{
    if (r.isEmpty())
        return {};
    const int l = int(std::lround(r.left()));
    const int t = int(std::lround(r.top()));
    const int rr = int(std::lround(r.right()));
    const int b = int(std::lround(r.bottom()));
    if (rr <= l || b <= t)
        return {};
    return QRect(l, t, rr - l, b - t);
}

} // namespace

ScreenRects computeLayout(const LayoutParams& p, QSize area)
{
    ScreenRects out;
    if (area.width() <= 0 || area.height() <= 0)
        return out;

    const int k = p.rotation & 3;
    const Composition c = compose(p);
    const QSizeF bound = rotatedSize(c.size, k);

    double scale = std::min(area.width() / bound.width(), area.height() / bound.height());
    if (p.integerScale && scale >= 1.0)
        scale = std::floor(scale);
    if (scale <= 0.0)
        return out;

    const double offX = (area.width() - bound.width() * scale) / 2.0;
    const double offY = (area.height() - bound.height() * scale) / 2.0;

    auto place = [&](const QRectF& unit) -> QRect {
        if (unit.isEmpty())
            return {};
        const QRectF rot = rotateRect(unit, c.size, k);
        const QRectF px(offX + rot.x() * scale, offY + rot.y() * scale,
                        rot.width() * scale, rot.height() * scale);
        return toPixels(px);
    };

    out.top = place(c.top);
    out.bottom = place(c.bottom);
    return out;
}

std::optional<QPoint> widgetToTouch(const LayoutParams& p, QSize area, QPoint pt)
{
    const QRect r = computeLayout(p, area).bottom;
    if (r.isEmpty() || !r.contains(pt))
        return std::nullopt;

    // Normalised position of the pixel centre inside the displayed (rotated) rect.
    const double u = (pt.x() - r.left() + 0.5) / r.width();
    const double v = (pt.y() - r.top() + 0.5) / r.height();

    // Undo the clockwise rotation of the image.
    double sx = u, sy = v;
    switch (p.rotation & 3) {
    case 1: sx = v;       sy = 1.0 - u; break;
    case 2: sx = 1.0 - u; sy = 1.0 - v; break;
    case 3: sx = 1.0 - v; sy = u;       break;
    default: break;
    }

    const int x = std::clamp(int(std::floor(sx * kW)), 0, int(kW) - 1);
    const int y = std::clamp(int(std::floor(sy * kH)), 0, int(kH) - 1);
    return QPoint(x, y);
}

QSize minimumSizeFor(const LayoutParams& p)
{
    const Composition c = compose(p);
    QSizeF s = rotatedSize(c.size, p.rotation & 3);
    if (p.mode == LayoutMode::Large) {
        // Size so that the big screen is 1x (small one is then 1/ratio).
        s /= double(clampRatio(p.largeRatio));
    }
    return QSize(int(std::ceil(s.width())), int(std::ceil(s.height())));
}

} // namespace Sunny
