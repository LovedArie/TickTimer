#pragma once

// ChipFlow.h - which chips fit in two lines, and where (UI_SPEC C41).
//
// The plan sheet shows its suggestions as chips of different widths, on a
// fixed number of lines, and one last chip ("All") must always be there.
// So some suggestions may have to be left out, and WHICH ones is a
// judgement. It is made here, in a function with no Qt in it: widths in,
// places out. A table of tests pins it without a widget, a font or a
// screen; the widget only measures its buttons and moves them where this
// says.
//
// The rule, in order:
//   1. Chips are placed left to right and wrap to the next line.
//   2. A chip wider than the row is cut to the row.
//   3. A chip is placed only if the last chip still has a place after it.
//      Otherwise that chip is left out, and the next one is tried: a
//      shorter name further down the list may still fit.
//   4. The last chip is placed after everything else. Rule 3 is what
//      guarantees it a place.

#include <vector>

namespace chipflow
{
struct Place
{
    int line    = -1; // -1: left out
    int xPx     = 0;
    int widthPx = 0;  // what the chip gets, which may be less than it asked
    bool placed() const { return line >= 0; }
};

struct Flow
{
    std::vector<Place> chips; // one per width given, in the same order
    Place last;               // the chip that is always there
    int lines = 0;            // how many lines are used
};

// widthsPx     what each suggestion asks for, in order of preference
// lastWidthPx  what the last chip asks for
// rowWidthPx   the width of one line
// gapPx        the space between two chips on a line
// maxLines     how many lines there are (at least one)
inline Flow place(const std::vector<int>& widthsPx, int lastWidthPx,
                  int rowWidthPx, int gapPx, int maxLines)
{
    const int row = rowWidthPx > 1 ? rowWidthPx : 1;
    const int lineLimit = maxLines > 1 ? maxLines : 1;
    const auto cut = [row](int width) { return width < row ? width : row; };

    // Where the next chip would start: after `endPx` on `line`. A line with
    // nothing on it has endPx == 0 and needs no gap.
    int line  = 0;
    int endPx = 0;

    // Where a chip of this width goes from here; line == -1 when nowhere.
    const auto spot = [&](int fromLine, int fromEnd, int width) {
        Place p;
        p.widthPx = width;
        if (fromEnd == 0) {
            p.line = fromLine;
            p.xPx  = 0;
        } else if (fromEnd + gapPx + width <= row) {
            p.line = fromLine;
            p.xPx  = fromEnd + gapPx;
        } else if (fromLine + 1 < lineLimit) {
            p.line = fromLine + 1;
            p.xPx  = 0;
        }
        return p;
    };

    const int lastWidth = cut(lastWidthPx);
    Flow flow;
    flow.chips.reserve(widthsPx.size());
    for (int asked : widthsPx) {
        Place p = spot(line, endPx, cut(asked));
        // Rule 3: only if the last chip still fits after this one.
        if (p.placed()
            && !spot(p.line, p.xPx + p.widthPx, lastWidth).placed())
            p = Place{};
        if (p.placed()) {
            line  = p.line;
            endPx = p.xPx + p.widthPx;
        }
        flow.chips.push_back(p);
    }
    flow.last  = spot(line, endPx, lastWidth);
    flow.lines = flow.last.line + 1;
    return flow;
}
} // namespace chipflow
