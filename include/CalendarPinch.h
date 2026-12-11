#pragma once
// ---------------------------------------------------------------------------
// CalendarPinch — two fingers on the calendar change its zoom
// (design-addendum-week-touch.md, PZ-3).
//
// WHY THIS IS NOT INSIDE AgendaWidget. Qt sends each finger to the widget it
// LANDED on. A week column is about 44px wide on a phone, so the two fingers
// of a pinch usually land on two different columns, and neither column ever
// sees two fingers. Somebody has to count fingers across all of them: this
// object, as an event filter on every grid it is told to watch().
//
// WHAT IT DECIDES: nothing about pixels. It keeps a table (finger id ->
// screen position) and three states:
//
//     0 or 1 finger            idle; the page scrolls and taps as before
//     2 fingers, < kStartPx    watching; still a possible two-finger tap
//     2 fingers, >= kStartPx   PINCHING
//
// WATCHING IS NOT PASSIVE (PZ-5, found on the phone). From the moment the
// second finger lands, every grid drops its pending HOLD and the page's
// flick is released. A hand rests before it spreads; in the week view each
// finger is alone on its own column, so each column was timing its own
// half-second hold, lifted a block, and a lifted block refuses the pinch.
// And the page's QScroller was being fed two one-finger streams as if they
// were one finger jumping between two places.
//
// While pinching it asks calzoom (CalendarZoom.h) for the zoom and for the
// scroll position that keeps the time under the fingers in place, and
// applies both. It never swallows an event: the grids still see their
// touches, and abandonTouch() tells them this one is not a tap.
//
// THE SEAM. fingerDown / fingerMoved / fingerUp are what the event filter
// calls and what the tests call, so the gesture is tested without a
// touchscreen (the pattern of the services' public sweep()).
//
// THE FLICK. A pinch releases the page's QScroller so the page does not
// scroll under the fingers. That release is flag-guarded and undone in
// end() and in the destructor: an unbalanced ungrab leaves a page that can
// never scroll again (CLAUDE.md).
// ---------------------------------------------------------------------------

#include <QHash>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QPointer>

class AgendaWidget;
class QScrollArea;
class QWidget;

class CalendarPinch : public QObject
{
    Q_OBJECT

public:
    // How far the distance between the fingers must change before two
    // fingers are a pinch and no longer a two-finger tap.
    static constexpr int kStartPx = 16;

    explicit CalendarPinch(QObject* parent = nullptr);
    ~CalendarPinch() override;

    void watch(AgendaWidget* grid);

    void fingerDown(int id, const QPoint& globalPos);
    void fingerMoved(int id, const QPoint& globalPos);
    void fingerUp(int id);
    void cancel(); // the system took the touch away

    bool isPinching() const { return m_pinching; }
    // True while this object has taken the page's flick away. Qt has no
    // public question for "is this gesture grabbed" (QScroller::
    // grabbedGesture keeps its answer after an ungrab), so the flag is the
    // record, and the tests read it.
    bool holdsFlick() const { return m_flickReleased; }

signals:
    // The pinch ended: the page stores this (a preference, QSettings).
    void zoomCommitted(double zoom);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    double distance() const;
    QPoint middle() const;
    void twoFingersDown();
    void fewerThanTwoFingers();
    void begin();
    void step();
    void end();
    QScrollArea* areaOf(QWidget* grid) const;
    void releaseFlick(bool release);

    QList<QPointer<AgendaWidget>> m_grids;
    QHash<int, QPoint> m_fingers; // id -> global position

    bool   m_pinching = false;
    double m_startDistance = 0.0;
    double m_startZoom = 1.0;
    // The anchor: the grid under the fingers when the pinch began, where on
    // it, and how the page was scrolled.
    QPointer<AgendaWidget> m_anchorGrid;
    QPointer<QScrollArea>  m_area;
    int m_startY = 0;
    int m_startRow = 0;
    int m_startScroll = 0;

    QPointer<QWidget> m_flickTarget; // the viewport whose flick we hold
    bool m_flickReleased = false;
    bool m_refusalLogged = false; // one log line per touch, not per move
};
