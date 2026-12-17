#pragma once
// Draws the two DS screens using the pure Layouts geometry and turns mouse
// input on the bottom screen into touch events.
#include <QImage>
#include <QWidget>

#include "ui/Layouts.h"

class QPainter;

namespace Sunny {

class EmuThread;

class ScreenWidget : public QWidget {
    Q_OBJECT
public:
    explicit ScreenWidget(EmuThread* emu, QWidget* parent = nullptr);

    // Reads layout + filtering from Settings.
    static LayoutParams layoutFromSettings();

    void setLayoutParams(const LayoutParams& p);
    const LayoutParams& layoutParams() const { return m_params; }
    void reloadSettings();   // layout params + linear filter
    void clearFrames();      // show black until the next frame arrives

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

public slots:
    // From InputManager::touchPointChanged (a "touch at point" binding).
    void setTouchOverride(bool down, int x, int y);

protected:
    void paintEvent(QPaintEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    bool focusNextPrevChild(bool next) override; // keep Tab for the emulator (turbo)

private slots:
    void onFrameReady();

private:
    void drawScreen(QPainter& p, const QImage& img, const QRect& r);

    EmuThread* m_emu;
    LayoutParams m_params;
    bool m_linear = false;
    QImage m_top, m_bottom;
    bool m_haveFrame = false;
    bool m_mouseTouching = false;
    bool m_overrideTouching = false;
};

} // namespace Sunny
