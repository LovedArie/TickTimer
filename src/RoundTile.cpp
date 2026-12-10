#include "RoundTile.h"

#include <QHash>
#include <QImage>
#include <QList>
#include <QPaintDevice>
#include <QPainter>
#include <QPixmap>

#include <cmath>

namespace roundtile {
namespace {

// What makes two tiles the same picture.
struct Key
{
    QRgb fill = 0, border = 0, stripe = 0;
    bool hasBorder = false, hasStripe = false;
    int  radius = 0, stripeWidth = 0, ratio = 1;

    bool operator==(const Key& o) const
    {
        return fill == o.fill && border == o.border && stripe == o.stripe
               && hasBorder == o.hasBorder && hasStripe == o.hasStripe
               && radius == o.radius && stripeWidth == o.stripeWidth
               && ratio == o.ratio;
    }
};

size_t qHash(const Key& k, size_t seed = 0)
{
    return qHashMulti(seed, k.fill, k.border, k.stripe, k.hasBorder,
                      k.hasStripe, k.radius, k.stripeWidth, k.ratio);
}

// One cached tile: the picture (for the corners) and the colours of its
// straight edges, read from the picture once. An edge is 2 logical pixels
// thick (the pen's outer and inner half), so it has 2 * ratio device rows;
// each list runs from the left or top of that strip.
struct Tile
{
    QPixmap pixmap;
    QVector<QColor> top, bottom, left, right;
};

QHash<Key, Tile>& cache()
{
    static QHash<Key, Tile> tiles;
    return tiles;
}

bool hasStripe(const Look& l) { return l.stripe.isValid() && l.stripeWidth > 0; }

// The margin: a 1 px pen is centred on the rectangle's edge, so half of it
// lies OUTSIDE the rectangle. The tile keeps that pixel.
int marginOf(const Look& l) { return l.border.isValid() ? 1 : 0; }

// The corner box, measured inside the rectangle: the curve (radius), one
// more pixel for the pen's inner half, and wide enough to hold the stripe.
int cornerOf(const Look& l)
{
    return qMax(l.radius + 1, hasStripe(l) ? l.stripeWidth : 0);
}

// A whole-number device pixel ratio, or 0 when tiling is not safe.
int wholeRatio(const QPainter& p)
{
    if (!p.testRenderHint(QPainter::Antialiasing) || p.opacity() < 1.0)
        return 0;
    const QTransform t = p.deviceTransform();
    if (t.type() > QTransform::TxScale || t.m11() != t.m22())
        return 0;
    const double r = t.m11();
    const int whole = int(std::lround(r));
    if (whole < 1 || whole > 4 || std::abs(r - whole) > 1e-6)
        return 0;
    // The widget's offset inside its window, in device pixels.
    if (std::abs(t.dx() - std::round(t.dx())) > 1e-6
        || std::abs(t.dy() - std::round(t.dy())) > 1e-6)
        return 0;
    return whole;
}

const Tile& tileFor(const Look& l, int ratio)
{
    Key k;
    k.fill = l.fill.rgba();
    k.hasBorder = l.border.isValid();
    k.border = k.hasBorder ? l.border.rgba() : 0;
    k.hasStripe = hasStripe(l);
    k.stripe = k.hasStripe ? l.stripe.rgba() : 0;
    k.stripeWidth = k.hasStripe ? l.stripeWidth : 0;
    k.radius = l.radius;
    k.ratio = ratio;

    auto& tiles = cache();
    auto it = tiles.constFind(k);
    if (it != tiles.constEnd())
        return *it;

    // A calendar has a few dozen colours. A cache that grows past that is
    // being fed something unexpected; start again instead of growing.
    if (tiles.size() >= 256)
        tiles.clear();

    const int m = marginOf(l);
    const int c = cornerOf(l);
    const int body = 2 * c + 1; // two corners and a 1 px middle slice
    const int side = body + 2 * m;

    QPixmap pm(side * ratio, side * ratio);
    pm.setDevicePixelRatio(ratio);
    pm.fill(Qt::transparent);
    {
        QPainter tp(&pm);
        tp.setRenderHint(QPainter::Antialiasing);
        drawDirect(tp, QRect(m, m, body, body), l);
    }
    Tile tile;
    tile.pixmap = pm;
    if (m > 0) {
        // Read the straight edges out of the picture. pixelColor() hands
        // back the colour with its alpha, un-premultiplied: exactly what a
        // fillRect of that colour blends.
        const QImage img = pm.toImage();
        const int mid = (m + c) * ratio;      // the 1 px middle slice
        const int end = (2 * c + m) * ratio;  // 1 px inside the far edge
        for (int k = 0; k < 2 * ratio; ++k) {
            tile.top.append(img.pixelColor(mid, k));
            tile.bottom.append(img.pixelColor(mid, end + k));
            tile.left.append(img.pixelColor(k, mid));
            tile.right.append(img.pixelColor(end + k, mid));
        }
    }
    return *tiles.insert(k, tile);
}

} // namespace

void drawDirect(QPainter& p, const QRect& rect, const Look& l)
{
    if (l.border.isValid())
        p.setPen(QPen(l.border, 1));
    else
        p.setPen(Qt::NoPen);
    p.setBrush(l.fill);
    p.drawRoundedRect(rect, l.radius, l.radius);

    if (hasStripe(l)) {
        // Clip to the band and draw the SAME rounded rect in the stripe's
        // colour: the clip hands over matching rounded corners for free.
        p.save();
        p.setClipRect(QRect(rect.left(), rect.top(), l.stripeWidth,
                            rect.height()));
        p.setPen(Qt::NoPen);
        p.setBrush(l.stripe);
        p.drawRoundedRect(rect, l.radius, l.radius);
        p.restore();
    }
}

bool canTile(const QPainter& p, const QRect& rect, const Look& l)
{
    const int c = cornerOf(l);
    return rect.width() >= 2 * c && rect.height() >= 2 * c
           && wholeRatio(p) > 0;
}

void draw(QPainter& p, const QRect& rect, const Look& l)
{
    const int c = cornerOf(l);
    if (rect.width() < 2 * c || rect.height() < 2 * c) {
        drawDirect(p, rect, l);
        return;
    }
    const int ratio = wholeRatio(p);
    if (ratio == 0) {
        drawDirect(p, rect, l);
        return;
    }

    const Tile& entry = tileFor(l, ratio);
    const QPixmap& tile = entry.pixmap;

    // SMOOTHING OFF for the pieces. Every piece below sits on whole device
    // pixels, so smoothing cannot change a pixel of it - but with the hint
    // on, Qt's raster engine sends even a plain fillRect and an unscaled
    // copy through its line rasteriser (measured: QRasterizer::
    // rasterizeLine under every fill), which is the slow road this whole
    // file exists to avoid. The curve's smoothness is already IN the tile.
    p.setRenderHint(QPainter::Antialiasing, false);
    const int m = marginOf(l);
    const int x = rect.x(), y = rect.y(), w = rect.width(), h = rect.height();
    const int midW = w - 2 * c; // between the corners
    const int midH = h - 2 * c;
    const int box = m + c;      // a corner piece, margin included
    const int far = box + 1;    // where the tile's right/bottom pieces start

    // A source rectangle is in the PICTURE's own pixels, not in the
    // painter's units: QPainter::drawPixmap divides only the target by the
    // picture's pixel ratio. (Found by the pixel test: at ratio 1 the two
    // are the same number, at ratio 2 every piece came from the wrong
    // place.)
    const auto from = [ratio](int sx, int sy, int sw, int sh) {
        return QRect(sx * ratio, sy * ratio, sw * ratio, sh * ratio);
    };

    // 1) Four corners, copied.
    p.drawPixmap(QRect(x - m, y - m, box, box), tile, from(0, 0, box, box));
    p.drawPixmap(QRect(x + w - c, y - m, box, box), tile,
                 from(far, 0, box, box));
    p.drawPixmap(QRect(x - m, y + h - c, box, box), tile,
                 from(0, far, box, box));
    p.drawPixmap(QRect(x + w - c, y + h - c, box, box), tile,
                 from(far, far, box, box));

    // 2) Four edges: only a border has any. Each is 2 px thick (the pen's
    //    outer and inner pixel): one thin plain fill per DEVICE row, in the
    //    colour the tile has there. A stretched copy of the tile's slice
    //    drew the same pixels, but a scaled picture is Qt's slow road and a
    //    fill is its fastest. Empty rows (the far half of the outer pixel
    //    at ratio 2) are skipped.
    if (m > 0) {
        const qreal step = 1.0 / ratio;
        for (int k = 0; k < 2 * ratio; ++k) {
            const qreal off = -1.0 + k * step;
            if (midW > 0) {
                if (entry.top.at(k).alpha() > 0)
                    p.fillRect(QRectF(x + c, y + off, midW, step),
                               entry.top.at(k));
                if (entry.bottom.at(k).alpha() > 0)
                    p.fillRect(QRectF(x + c, y + h + off, midW, step),
                               entry.bottom.at(k));
            }
            if (midH > 0) {
                if (entry.left.at(k).alpha() > 0)
                    p.fillRect(QRectF(x + off, y + c, step, midH),
                               entry.left.at(k));
                if (entry.right.at(k).alpha() > 0)
                    p.fillRect(QRectF(x + w + off, y + c, step, midH),
                               entry.right.at(k));
            }
        }
    }

    // 3) Everything else is one colour: plain fills.
    const int sw = hasStripe(l) ? l.stripeWidth : 0;
    if (midW > 0)
        p.fillRect(QRect(x + c, y + m, midW, h - 2 * m), l.fill);
    if (midH > 0) {
        const int leftFrom = qMax(m, sw);
        if (sw > m)
            p.fillRect(QRect(x + m, y + c, sw - m, midH), l.stripe);
        if (c > leftFrom)
            p.fillRect(QRect(x + leftFrom, y + c, c - leftFrom, midH), l.fill);
        p.fillRect(QRect(x + w - c, y + c, c - m, midH), l.fill);
    }

    p.setRenderHint(QPainter::Antialiasing, true); // canTile required it

    // Leave the pen and brush as drawDirect leaves them, so code after a
    // block behaves the same on either road.
    if (l.border.isValid())
        p.setPen(QPen(l.border, 1));
    else
        p.setPen(Qt::NoPen);
    p.setBrush(l.fill);
}

int cachedTiles() { return int(cache().size()); }

} // namespace roundtile
