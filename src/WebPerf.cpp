#include "WebPerf.h"

#include <QtGlobal>

#ifdef Q_OS_WASM

#include <QCoreApplication>
#include <QEvent>
#include <QObject>
#include <QPaintEvent>
#include <QTimer>
#include <QWidget>

#include <emscripten.h>

namespace {

// Counts paints and sums the dirty area of TOP-LEVEL windows only. A paint
// reaches every child widget too, each with its own region, and adding
// those up would count the same pixels several times over; the window's
// region is the one the backing store actually rasterises and copies.
class PaintCounter : public QObject
{
public:
    explicit PaintCounter(QObject* parent) : QObject(parent)
    {
        auto* tick = new QTimer(this);
        tick->setInterval(1000);
        QObject::connect(tick, &QTimer::timeout, this, [this]() {
            EM_ASM({ if (window.ttPaint) window.ttPaint($0, $1); },
                   m_paints, m_devicePixels);
            m_paints       = 0;
            m_devicePixels = 0.0;
        });
        tick->start();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Paint) {
            if (auto* w = qobject_cast<QWidget*>(watched); w && w->isWindow()) {
                ++m_paints;
                const qreal dpr = w->devicePixelRatio();
                for (const QRect& r : static_cast<QPaintEvent*>(event)->region())
                    m_devicePixels += double(r.width()) * r.height() * dpr * dpr;
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    int    m_paints       = 0;
    double m_devicePixels = 0.0;
};

} // namespace

void webperf::mark(const char* name)
{
    // Synchronous, so the timestamp the page takes is the moment this line
    // ran, not the next turn of the browser's loop.
    EM_ASM({ if (window.ttMark) window.ttMark(UTF8ToString($0)); }, name);
}

void webperf::installPaintCounter()
{
    QCoreApplication* app = QCoreApplication::instance();
    if (!app)
        return;
    app->installEventFilter(new PaintCounter(app));
}

#else

void webperf::mark(const char*) {}
void webperf::installPaintCounter() {}

#endif
