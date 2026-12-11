#include "CalendarPinch.h"

#include "AgendaWidget.h"
#include "CalendarZoom.h"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QScrollArea>
#include <QScrollBar>
#include <QScroller>
#include <QTouchEvent>

#include <cmath>

// A few lines per gesture, at its turning points only, so a pinch that
// fails on a phone can say why (TROUBLESHOOTING: "log what the device
// delivers before choosing a fix"). Read with:
//     adb logcat -d | findstr ticktimer.pinch
Q_LOGGING_CATEGORY(lcPinch, "ticktimer.pinch")

CalendarPinch::CalendarPinch(QObject* parent) : QObject(parent) {}

CalendarPinch::~CalendarPinch()
{
    // The one exit a pinch cannot talk its way out of: the page rebuilt or
    // the app closing with two fingers down.
    releaseFlick(false);
}

void CalendarPinch::watch(AgendaWidget* grid)
{
    if (!grid)
        return;
    m_grids.append(grid);
    grid->installEventFilter(this);
    connect(grid, &QObject::destroyed, this, &CalendarPinch::cancel);
}

bool CalendarPinch::eventFilter(QObject*, QEvent* event)
{
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd: {
        const auto* touch = static_cast<QTouchEvent*>(event);
        for (const QEventPoint& p : touch->points()) {
            const QPoint at = p.globalPosition().toPoint();
            switch (p.state()) {
            case QEventPoint::Pressed:  fingerDown(p.id(), at);  break;
            case QEventPoint::Updated:  fingerMoved(p.id(), at); break;
            case QEventPoint::Released: fingerUp(p.id());        break;
            default: break; // Stationary: its position is not always filled in
            }
        }
        break;
    }
    case QEvent::TouchCancel:
    // A grid that is hidden mid-touch (the view was switched) or destroyed
    // never reports its finger lifting. Either would leave the page's
    // flick released for good, so both end the gesture.
    case QEvent::Hide:
        cancel();
        break;
    default:
        break;
    }
    return false; // never swallowed: the grid still sees its own touches
}

void CalendarPinch::fingerDown(int id, const QPoint& globalPos)
{
    // Two fingers are already counted and a third id arrives. Far more
    // often than a real third finger, that is a finger whose release was
    // never seen (its widget went away). Start the count again.
    if (!m_pinching && m_fingers.size() >= 2 && !m_fingers.contains(id)) {
        m_fingers.clear();
        fewerThanTwoFingers(); // the flick goes back before a new count
    }
    const int before = m_fingers.size();
    m_fingers.insert(id, globalPos);
    if (m_fingers.size() == 2 && before < 2 && !m_pinching)
        twoFingersDown();
}

// The second finger has landed: WATCHING starts. See the header (PZ-5) for
// why this state already acts.
void CalendarPinch::twoFingersDown()
{
    m_startDistance = distance();
    m_refusalLogged = false;
    bool carrying = false;
    QScrollArea* area = nullptr;
    const QPoint mid = middle();
    for (const auto& grid : m_grids) {
        if (!grid)
            continue;
        carrying = carrying || grid->isCarryingBlock();
        grid->setTwoFingersOnCalendar(true);
        if (grid->isVisible()
            && (!area || grid->rect().contains(grid->mapFromGlobal(mid))))
            area = areaOf(grid);
    }
    qCInfo(lcPinch) << "two fingers down, distance" << int(m_startDistance)
                    << (carrying ? "- a block is being carried, no pinch"
                                 : "- watching");
    if (carrying)
        return; // that finger is moving a block; leave its page alone
    m_area = area;
    releaseFlick(true);
}

void CalendarPinch::fewerThanTwoFingers()
{
    for (const auto& grid : m_grids)
        if (grid)
            grid->setTwoFingersOnCalendar(false);
    if (m_pinching)
        end();
    else
        releaseFlick(false);
}

QScrollArea* CalendarPinch::areaOf(QWidget* grid) const
{
    for (QWidget* w = grid ? grid->parentWidget() : nullptr; w;
         w = w->parentWidget())
        if (auto* area = qobject_cast<QScrollArea*>(w))
            return area;
    return nullptr;
}

void CalendarPinch::fingerMoved(int id, const QPoint& globalPos)
{
    if (!m_fingers.contains(id))
        return;
    m_fingers.insert(id, globalPos);
    if (m_fingers.size() != 2)
        return;
    if (!m_pinching) {
        if (std::abs(distance() - m_startDistance) < kStartPx)
            return; // still a possible two-finger tap
        begin();
        if (!m_pinching)
            return;
    }
    step();
}

void CalendarPinch::fingerUp(int id)
{
    if (!m_fingers.remove(id))
        return;
    if (m_fingers.size() < 2)
        fewerThanTwoFingers();
}

void CalendarPinch::cancel()
{
    if (!m_fingers.isEmpty())
        qCInfo(lcPinch) << "the system cancelled the touch";
    m_fingers.clear();
    fewerThanTwoFingers();
}

double CalendarPinch::distance() const
{
    if (m_fingers.size() != 2)
        return 0.0;
    auto it = m_fingers.constBegin();
    const QPoint a = it.value();
    const QPoint b = (++it).value();
    return std::hypot(double(a.x() - b.x()), double(a.y() - b.y()));
}

QPoint CalendarPinch::middle() const
{
    auto it = m_fingers.constBegin();
    const QPoint a = it.value();
    const QPoint b = (++it).value();
    return (a + b) / 2;
}

void CalendarPinch::begin()
{
    // A block being carried keeps its drag; the second finger is noise
    // there (AgendaWidget says the same about its own two-finger tap).
    for (const auto& grid : m_grids) {
        if (grid && grid->isCarryingBlock()) {
            if (!m_refusalLogged)
                qCInfo(lcPinch) << "no pinch: a block is being carried";
            m_refusalLogged = true;
            return;
        }
    }

    // The anchor grid: the visible one under the middle of the fingers,
    // or failing that the first visible one. Any column gives the same y.
    const QPoint mid = middle();
    m_anchorGrid = nullptr;
    for (const auto& grid : m_grids) {
        if (!grid || !grid->isVisible())
            continue;
        if (!m_anchorGrid)
            m_anchorGrid = grid;
        if (grid->rect().contains(grid->mapFromGlobal(mid))) {
            m_anchorGrid = grid;
            break;
        }
    }
    if (!m_anchorGrid)
        return;

    // The page that scrolls this grid. If the watching state released
    // another page's flick (it guessed from where the fingers landed),
    // hand that one back first.
    QScrollArea* area = areaOf(m_anchorGrid);
    if (area != m_area)
        releaseFlick(false);
    m_area = area;

    m_pinching = true;
    // From HERE, not from where the second finger landed: the 16px that
    // proved it a pinch must not arrive as a jump.
    m_startDistance = distance();
    m_startZoom     = AgendaWidget::zoom();
    m_startRow      = AgendaWidget::slotHeight();
    m_startY        = m_anchorGrid->mapFromGlobal(mid).y();
    m_startScroll   = m_area ? m_area->verticalScrollBar()->value() : 0;

    // Whatever each grid thought its finger was starting (a tap that arms a
    // slot, a hold that plans or lifts a block), it is not that.
    for (const auto& grid : m_grids)
        if (grid)
            grid->abandonTouch();
    releaseFlick(true);
    qCInfo(lcPinch) << "pinch begins at zoom" << m_startZoom << "row"
                    << m_startRow << "px";
}

void CalendarPinch::step()
{
    AgendaWidget::setZoom(
        calzoom::zoomForPinch(m_startZoom, m_startDistance, distance()));
    if (!m_area)
        return;
    // The grids have a new minimum height; the scroll area learns its new
    // range when that layout request is handled. Handle it now, so the
    // position set below is not clamped to the OLD range.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    m_area->verticalScrollBar()->setValue(calzoom::scrollForAnchor(
        m_startScroll, m_startY, AgendaWidget::kTopPad, m_startRow,
        AgendaWidget::slotHeight()));
}

void CalendarPinch::end()
{
    m_pinching = false;
    releaseFlick(false);
    qCInfo(lcPinch) << "pinch ends at zoom" << AgendaWidget::zoom() << "row"
                    << AgendaWidget::slotHeight() << "px";
    emit zoomCommitted(AgendaWidget::zoom());
}

void CalendarPinch::releaseFlick(bool release)
{
    if (release == m_flickReleased)
        return;
    if (release) {
        QWidget* target = m_area ? m_area->viewport() : nullptr;
        // Only a page that HAS a scroller gives one up; handing one back
        // that was never there would make a desktop page pan under a mouse
        // (the same guard as AgendaWidget::suspendPageScrolling).
        if (!target || !QScroller::hasScroller(target))
            return;
        QScroller::scroller(target)->stop();
        QScroller::ungrabGesture(target);
        m_flickTarget = target;
        m_flickReleased = true;
    } else {
        // Exactly what makeTouchScrollable(QScrollArea*) grabs.
        if (m_flickTarget)
            QScroller::grabGesture(m_flickTarget, QScroller::TouchGesture);
        m_flickTarget = nullptr;
        m_flickReleased = false;
    }
}
