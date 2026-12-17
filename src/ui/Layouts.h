#pragma once
// Pure geometry for screen layouts. No widgets. Unit-tested.
#include <QRect>
#include <QPoint>
#include <QSize>
#include <optional>

namespace Sunny {

enum class LayoutMode : int { Default = 0, Single, Large, SideBySide, Count };

struct LayoutParams {
    LayoutMode mode = LayoutMode::Default;
    bool swap = false;          // swap which screen is "primary"/top
    int rotation = 0;           // 0..3, quarter turns clockwise
    int largeRatio = 3;         // Large mode: big screen is ratio x small
    bool integerScale = false;
};

// Where each DS screen (256x192) is drawn inside a widget of size `area`.
// For Single mode the hidden screen gets an empty QRect.
// Rects are in widget coords and already account for rotation (bounding box).
struct ScreenRects {
    QRect top;     // DS top screen
    QRect bottom;  // DS bottom (touch) screen
};

ScreenRects computeLayout(const LayoutParams& p, QSize area);

// Map a widget point to DS bottom-screen coords (0..255, 0..191),
// or nullopt if the point is outside the bottom screen. Inverts rotation.
std::optional<QPoint> widgetToTouch(const LayoutParams& p, QSize area, QPoint pt);

// Minimum window size hint for a layout (1x scale).
QSize minimumSizeFor(const LayoutParams& p);

} // namespace Sunny
