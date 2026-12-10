#pragma once
// ---------------------------------------------------------------------------
// RoundTile — a rounded rectangle without a curve per frame
// (design-addendum-agenda-paint.md, AP-1).
//
// THE PROBLEM IT ANSWERS. A calendar block is a rounded rectangle with a
// border and a coloured stripe. Drawn with QPainter::drawRoundedRect, each
// one is a curved path that Qt's smooth-edge rasteriser walks on every
// frame; measured on the WebAssembly build, those curves were a third of a
// week-view scroll frame. But a curve only EXISTS in the four corners.
//
// THE IDEA. Draw one small block ONCE per colour into a picture (the
// "tile"), with exactly the calls the direct drawing uses. Then every later
// block of that colour is:
//
//     4 corners    copied from the tile
//     4 edges      thin plain fills in the tile's edge colours (border only)
//     the rest     plain fillRect, Qt's fastest path
//
// WHEN IT STEPS ASIDE. draw() calls drawDirect() - the original calls -
// whenever tiling could differ from it:
//   * the device pixel ratio is not a whole number (pieces cut at a
//     fraction of a pixel leave seams): Android's 2.81, a desktop at 125 %;
//   * the painter is scaled, rotated, faded or not antialiased;
//   * the rectangle is too small to hold four corners.
// So a caller never has to ask; canTile() is public for the tests.
//
// THE C++ UNDER IT. Look is a plain value (an "aggregate"): no constructor,
// filled with designated initialisers at the call site. An INVALID QColor
// (the default) means "none" for border and stripe.
// ---------------------------------------------------------------------------

#include <QColor>
#include <QRect>

class QPainter;

namespace roundtile {

struct Look
{
    QColor fill;
    int    radius = 0;
    QColor border;          // invalid: no border. Otherwise a 1 px pen.
    QColor stripe;          // invalid: no stripe
    int    stripeWidth = 0; // the stripe is the left band, same corners
};

// The reference: what the calendar drew before AP-1, call for call.
void drawDirect(QPainter& p, const QRect& rect, const Look& look);

// The same picture, from a tile when canTile() says so.
void draw(QPainter& p, const QRect& rect, const Look& look);

bool canTile(const QPainter& p, const QRect& rect, const Look& look);

// For tests: how many tiles are cached right now.
int cachedTiles();

} // namespace roundtile
