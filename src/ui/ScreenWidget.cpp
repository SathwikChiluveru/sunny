#include "ui/ScreenWidget.h"

#include <QMouseEvent>
#include <QPainter>
#include <algorithm>

#include "app/Settings.h"
#include "core/EmuThread.h"

namespace Sunny {

ScreenWidget::ScreenWidget(EmuThread* emu, QWidget* parent)
    : QWidget(parent), m_emu(emu)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAutoFillBackground(false);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(false);
    reloadSettings();
    connect(m_emu, &EmuThread::frameReady, this, &ScreenWidget::onFrameReady);
}

LayoutParams ScreenWidget::layoutFromSettings()
{
    auto& s = Settings::get();
    LayoutParams p;
    const int mode = s.value(QString::fromLatin1(Keys::LayoutMode), 0).toInt();
    p.mode = (mode >= 0 && mode < int(LayoutMode::Count)) ? LayoutMode(mode) : LayoutMode::Default;
    p.swap = s.value(QString::fromLatin1(Keys::LayoutSwap), false).toBool();
    p.rotation = s.value(QString::fromLatin1(Keys::LayoutRotate), 0).toInt() & 3;
    p.largeRatio = std::clamp(s.value(QString::fromLatin1(Keys::LargeScreenRatio), 3).toInt(), 2, 4);
    p.integerScale = s.value(QString::fromLatin1(Keys::IntegerScaling), false).toBool();
    return p;
}

void ScreenWidget::setLayoutParams(const LayoutParams& p)
{
    m_params = p;
    updateGeometry();
    update();
}

void ScreenWidget::reloadSettings()
{
    m_linear = Settings::get().value(QString::fromLatin1(Keys::LinearFilter), false).toBool();
    setLayoutParams(layoutFromSettings());
}

void ScreenWidget::clearFrames()
{
    m_haveFrame = false;
    m_top = QImage();
    m_bottom = QImage();
    update();
}

QSize ScreenWidget::sizeHint() const
{
    return minimumSizeFor(m_params) * 2;
}

QSize ScreenWidget::minimumSizeHint() const
{
    return minimumSizeFor(m_params) / 2;
}

void ScreenWidget::onFrameReady()
{
    if (m_emu->latestFrames(m_top, m_bottom)) {
        m_haveFrame = true;
        update();
    }
}

void ScreenWidget::drawScreen(QPainter& p, const QImage& img, const QRect& r)
{
    if (r.isEmpty())
        return;
    if (img.isNull()) {
        p.fillRect(r, Qt::black);
        return;
    }
    const int k = m_params.rotation & 3;
    if (k == 0) {
        p.drawImage(QRectF(r), img);
        return;
    }
    // Rotate around the centre of the target rect; the unrotated target has
    // swapped dimensions for quarter turns.
    const QRectF rf(r);
    const double w = (k & 1) ? rf.height() : rf.width();
    const double h = (k & 1) ? rf.width() : rf.height();
    p.save();
    p.translate(rf.center());
    p.rotate(90.0 * k);
    p.drawImage(QRectF(-w / 2.0, -h / 2.0, w, h), img);
    p.restore();
}

void ScreenWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    p.setRenderHint(QPainter::SmoothPixmapTransform, m_linear);

    const ScreenRects rects = computeLayout(m_params, size());
    if (!m_haveFrame)
        return;
    drawScreen(p, m_top, rects.top);
    drawScreen(p, m_bottom, rects.bottom);
}

void ScreenWidget::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(e);
        return;
    }
    if (auto t = widgetToTouch(m_params, size(), e->position().toPoint())) {
        m_mouseTouching = true;
        m_emu->setTouch(true, t->x(), t->y());
    }
    e->accept();
}

void ScreenWidget::mouseMoveEvent(QMouseEvent* e)
{
    if (!m_mouseTouching) {
        QWidget::mouseMoveEvent(e);
        return;
    }
    // Keep the last position when the stylus is dragged off the screen.
    if (auto t = widgetToTouch(m_params, size(), e->position().toPoint()))
        m_emu->setTouch(true, t->x(), t->y());
    e->accept();
}

void ScreenWidget::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton || !m_mouseTouching) {
        QWidget::mouseReleaseEvent(e);
        return;
    }
    m_mouseTouching = false;
    if (!m_overrideTouching)
        m_emu->setTouch(false);
    e->accept();
}

void ScreenWidget::setTouchOverride(bool down, int x, int y)
{
    m_overrideTouching = down;
    if (down)
        m_emu->setTouch(true, std::clamp(x, 0, 255), std::clamp(y, 0, 191));
    else if (!m_mouseTouching)
        m_emu->setTouch(false);
}

bool ScreenWidget::focusNextPrevChild(bool)
{
    return false;
}

} // namespace Sunny
