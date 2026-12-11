#include "CalendarPinch.h"

#include "AgendaWidget.h"
#include "CalendarZoom.h"

#include <QCoreApplication>
#include <QScrollArea>
#include <QScrollBar>
#include <QScroller>
#include <QTouchEvent>

#include <cmath>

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
    if (!m_pinching && m_fingers.size() >= 2 && !m_fingers.contains(id))
        m_fingers.clear();
    m_fingers.insert(id, globalPos);
    if (m_fingers.size() == 2 && !m_pinching)
        m_startDistance = distance(); // watching from here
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
    m_fingers.remove(id);
    if (m_pinching && m_fingers.size() < 2)
        end();
}

void CalendarPinch::cancel()
{
    m_fingers.clear();
    if (m_pinching)
        end();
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
    for (const auto& grid : m_grids)
        if (grid && grid->isCarryingBlock())
            return;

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

    m_area = nullptr;
    for (QWidget* w = m_anchorGrid->parentWidget(); w && !m_area;
         w = w->parentWidget())
        m_area = qobject_cast<QScrollArea*>(w);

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
