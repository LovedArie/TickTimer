#pragma once
// ---------------------------------------------------------------------------
// CalendarZoom — the arithmetic of pinch-to-zoom on the calendar
// (design-addendum-week-touch.md, PZ-1 and PZ-2).
//
// A PURE BRAIN, like DayLayout.h and BlockMove.h: no Qt, numbers in and
// numbers out, so a table of tests pins it without a window or a finger.
// The gesture (CalendarPinch) only feeds it distances and applies answers.
//
// The zoom is ONE number for every calendar grid. A row is 30 minutes;
// its height is base x zoom, and AgendaWidget::slotHeight() is the only
// caller of rowHeight().
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cmath>

namespace calzoom {

// 0.5: a phone's 44px row becomes 22px, and 6 AM to midnight (36 rows) is
// 792px - about one screen. 2.5: a row is 110px, an hour 220px.
constexpr double kMinZoom = 0.5;
constexpr double kMaxZoom = 2.5;

inline double clampZoom(double zoom)
{
    if (!(zoom == zoom)) // NaN compares unequal to itself: never store one
        return 1.0;
    return std::clamp(zoom, kMinZoom, kMaxZoom);
}

// A row in whole pixels, never under 1.
inline int rowHeight(int baseRow, double zoom)
{
    return std::max(1, int(std::lround(baseRow * clampZoom(zoom))));
}

// Two fingers that were startDistance apart are now nowDistance apart.
// Fingers twice as far apart: rows twice as tall.
inline double zoomForPinch(double startZoom, double startDistance,
                           double nowDistance)
{
    if (startDistance <= 0.0)
        return clampZoom(startZoom);
    return clampZoom(startZoom * nowDistance / startDistance);
}

// The scroll position that keeps the TIME under the fingers under the
// fingers. startY is where the pinch began, measured down the grid;
// topPad is the fixed band above the first row, which does not scale.
// Everything is taken from the START of the pinch, never from the last
// step, so rounding cannot pile up over a long pinch.
inline int scrollForAnchor(int startScroll, int startY, int topPad,
                           int startRow, int newRow)
{
    if (startRow <= 0)
        return startScroll;
    const double rowsDown = double(startY - topPad) / startRow;
    const int newY = topPad + int(std::lround(rowsDown * newRow));
    return startScroll + (newY - startY);
}

// PZ-4. What a block of this many PIXELS has room to say. The text is drawn
// at fixed pixel offsets in a font that does not zoom, so the unit is the
// UNZOOMED row: a threshold in zoomed rows would grow with the block and
// zooming in would reveal nothing.
enum class Detail {
    Name,        // the name only
    NameAndTime, // + the time line
    Full         // + the task, its description, the block's comments
};

inline Detail detailFor(int blockHeight, int baseRow)
{
    if (blockHeight >= 3 * baseRow - 6)
        return Detail::Full;
    if (blockHeight >= 2 * baseRow - 6)
        return Detail::NameAndTime;
    return Detail::Name;
}

} // namespace calzoom
