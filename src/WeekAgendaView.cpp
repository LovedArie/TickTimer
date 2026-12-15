#include "WeekAgendaView.h"

#include "AgendaWidget.h"
#include "AppData.h"
#include "Event.h" // plan:: slot constants
#include "Stats.h" // stats::weekStart — the one week-snap formula
#include "Theme.h"
#include "Widgets.h" // timeLabel, scaledFont

#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QScrollArea> // previewDrop keeps the pointer's hour in view
#include <QToolTip>    // the drop's sentence, under the pointer

namespace
{
constexpr int kDays = 7;

// The shared hour-label axis on the left. A plain paint widget (no Q_OBJECT,
// no signals) with a SINGLE consumer — this view — so it lives here,
// file-local, not a public class. It reuses AgendaWidget's public grid
// constants so its labels sit exactly on the columns' hour lines.
class AgendaAxis : public QWidget
{
public:
    explicit AgendaAxis(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedWidth(AgendaWidget::gutterWidth(shell::onPhone()));
        setMinimumHeight(sizeHint().height());
    }

    // The axis is TOLD its window by the view — it must show exactly the
    // range the columns show, and only the view knows the seven-day union.
    void setWindow(int startMinutes, int endMinutes)
    {
        if (m_start == startMinutes && m_end == endMinutes)
            return;
        m_start = startMinutes;
        m_end   = endMinutes;
        setMinimumHeight(sizeHint().height());
        updateGeometry();
        update();
    }

    // The row height changed (pinch to zoom, PZ-1): the axis must be as
    // tall as the columns, and its labels must land on their hour lines.
    void rezoom()
    {
        setMinimumHeight(sizeHint().height());
        updateGeometry();
        update();
    }

    QSize sizeHint() const override
    {
        const int slotCount = (m_end - m_start) / plan::kSlotMinutes; // NB: "slots" is a Qt macro — never a variable name
        return {AgendaWidget::gutterWidth(shell::onPhone()),
                AgendaWidget::kTopPad
                    + slotCount * AgendaWidget::slotHeight() + 12};
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), theme::surface()); // own every pixel we show
        p.setFont(scaledFont(font(), -1.5));
        p.setPen(theme::inkSoft());
        const int slotCount = (m_end - m_start) / plan::kSlotMinutes; // NB: "slots" is a Qt macro — never a variable name
        for (int i = 0; i < slotCount; ++i) {
            const int minutes = m_start + i * plan::kSlotMinutes;
            if (minutes % 60 != 0)
                continue; // labels on the hour only, wherever the window starts
            const int y = AgendaWidget::kTopPad + i * AgendaWidget::slotHeight();
            p.drawText(QRect(0, y - 8, width() - 10, 16),
                       Qt::AlignRight | Qt::AlignVCenter,
                       timeLabel(minutes).remove(":00")); // "6 AM"
        }
    }

private:
    int m_start = plan::kDayStartMinutes; // full day by default, like the
    int m_end   = plan::kDayEndMinutes;   // columns it serves
};
} // namespace

WeekAgendaView::WeekAgendaView(const AppData* data,
                               const TrackerService* tracker, QWidget* parent)
    : QWidget(parent)
    , m_data(data)
    , m_tracker(tracker)
{
    auto* grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(1);
    grid->setVerticalSpacing(6);

    m_axis = new AgendaAxis(this);
    grid->addWidget(m_axis, 1, 0);
    AgendaAxis* axis = static_cast<AgendaAxis*>(m_axis);
    grid->setColumnStretch(0, 0); // axis: fixed width, no stretch

    for (int d = 0; d < kDays; ++d) {
        auto* header = new QLabel(this);
        header->setAlignment(Qt::AlignCenter);
        m_headers.append(header);
        grid->addWidget(header, 0, d + 1);

        auto* col = new AgendaWidget(m_data, m_tracker, this);
        col->setGutter(0); // labels come from the shared axis, not each column
        m_columns.append(col);
        grid->addWidget(col, 1, d + 1);
        grid->setColumnStretch(d + 1, 1); // seven equal day columns
        // Every column reports a zoom; one report is enough for the axis.
        if (d == 0)
            connect(col, &AgendaWidget::zoomChanged, axis,
                    [axis]() { axis->rezoom(); });

        // The reuse payoff: the column reports "slot N clicked" knowing
        // nothing about which day it is. We tag it with THIS column's date
        // and re-emit. Column stays date-agnostic; view stays dialog-agnostic.
        connect(col, &AgendaWidget::emptySlotClicked, this, [this, d](int slot) {
            emit emptySlotClicked(m_weekStart.addDays(d), slot);
        });
        connect(col, &AgendaWidget::eventClicked,
                this, &WeekAgendaView::eventClicked); // id is enough, pass it on
        connect(col, &AgendaWidget::reservedClicked, this,
                [this, d](const QString& reservedId, int minute) {
            emit reservedClicked(m_weekStart.addDays(d), reservedId, minute);
        });
        connect(col, &AgendaWidget::eventResized,
                this, &WeekAgendaView::eventResized); // resize a block in any day

        // A drag begun in this column may end in any of the seven, so the
        // column reports the pointer and this view - the only one that can
        // see every column - resolves the drop (31.2.0).
        col->setResolvesOwnDrops(false);
        connect(col, &AgendaWidget::blockDragMoved,
                this, &WeekAgendaView::previewDrop);
        connect(col, &AgendaWidget::blockDragFinished,
                this, &WeekAgendaView::finishDrop);
        connect(col, &AgendaWidget::blockDragCancelled,
                this, [this]() { clearDropPreviews(); });

        // The block's menu (double-tap, two-finger tap, right-click) is the
        // page's business, so a column's report travels straight through,
        // exactly like a click - and so does a finger's refused drop.
        connect(col, &AgendaWidget::eventMenuRequested,
                this, &WeekAgendaView::eventMenuRequested);
        connect(col, &AgendaWidget::touchDropRefused,
                this, &WeekAgendaView::touchDropRefused);
        connect(col, &AgendaWidget::eventContextMenuRequested,
                this, &WeekAgendaView::eventContextMenuRequested);
    }

    // When the data changes, the seven-day UNION window may change (a block
    // landed outside it) — recompute so the axis and all columns move
    // together. Each column also repaints itself on changed(); this hook is
    // about the shared frame, not the pixels inside it.
    connect(m_data, &AppData::changed, this,
            &WeekAgendaView::applyWindow);

    setDate(QDate::currentDate());
}

void WeekAgendaView::setVisibleWindow(int startMinutes, int endMinutes)
{
    if (m_prefStart == startMinutes && m_prefEnd == endMinutes)
        return;
    m_prefStart = startMinutes;
    m_prefEnd   = endMinutes;
    applyWindow();
}

void WeekAgendaView::setFirstDayOfWeek(Qt::DayOfWeek day)
{
    if (m_firstDay == day)
        return;
    m_firstDay = day;
    // Re-snap around a day we're certainly showing, under the new rule.
    // Force the re-snap even if the resulting start is unchanged elsewhere:
    const QDate anchor = m_weekStart.addDays(3); // mid-week, safely inside
    m_weekStart = QDate();                        // defeat setDate's no-op
    setDate(anchor);
}

void WeekAgendaView::applyWindow()
{
    // The alignment rule of every multi-column screen: sibling columns must
    // share ONE window or 9 AM stops being one horizontal line. Each day
    // could stretch differently (its own out-of-window blocks), so the view
    // takes the UNION across the seven days — computed by the SAME
    // windowCovering every single agenda uses, just folded seven times.
    int start = plan::kDayEndMinutes, end = plan::kDayStartMinutes;
    for (int d = 0; d < m_columns.size(); ++d) {
        const auto w = AgendaWidget::windowCovering(
            m_data, m_weekStart.addDays(d), m_prefStart, m_prefEnd);
        start = qMin(start, w.first);
        end   = qMax(end, w.second);
    }
    // m_axis is stored as QWidget* because AgendaAxis is deliberately
    // file-local (single consumer). The cast is safe by construction: this
    // .cpp is the only code that ever assigns m_axis, three screens up.
    static_cast<AgendaAxis*>(m_axis)->setWindow(start, end);
    for (auto* col : m_columns)
        col->setVisibleWindow(start, end); // union ⊇ each day's own needs,
                                           // so per-column stretching adds 0
}

void WeekAgendaView::setDate(QDate anyDayInWeek)
{
    // Snap to the week's first day — Monday by default, the user's
    // preference when a page has said otherwise. One shared formula
    // (stats::weekStart) so this view, the review's totals, and the "Week
    // of …" label can never disagree about what "this week" means.
    m_weekStart = stats::weekStart(anyDayInWeek, m_firstDay);
    for (int d = 0; d < m_columns.size(); ++d)
        m_columns[d]->setDate(m_weekStart.addDays(d));
    relabelHeaders();
    applyWindow(); // a new set of dates can mean a new union window
}

void WeekAgendaView::relabelHeaders()
{
    const QDate today = QDate::currentDate();
    for (int d = 0; d < m_headers.size(); ++d) {
        const QDate date = m_weekStart.addDays(d);
        const bool isToday = (date == today);
        // "Wed 9" on one line is about 45px in the phone's font; seven of
        // them and the hour axis are 370px, wider than a 360px phone, and
        // a header's text is its column's minimum width. On a phone the
        // day sits OVER the number, as a phone calendar draws it (PS-1f).
        m_headers[d]->setText(
            (shell::onPhone() ? QStringLiteral("%1\n%2")
                               : QStringLiteral("%1 %2"))
                .arg(date.toString("ddd"))
                .arg(date.day()));
        // Today stands out in the focus colour; the rest stay quiet.
        m_headers[d]->setStyleSheet(
            QStringLiteral("font-size:12px; font-weight:%1; color:%2;")
                .arg(isToday ? 800 : 600)
                .arg((isToday ? theme::focus() : theme::inkSoft()).name()));
    }
}

void WeekAgendaView::setShowTaskDescriptions(bool show)
{
    for (auto* col : m_columns)
        col->setShowTaskDescriptions(show);
}

// ---- moving a block across the week (31.2.0) --------------------------------

void WeekAgendaView::setBlockDragEnabled(bool on)
{
    for (auto* col : m_columns)
        col->setBlockDragEnabled(on);
}

void WeekAgendaView::setTargetPicking(const QString& movingEventId)
{
    // Every column, so a tap on any of the seven days puts the block down -
    // the same fan-out as the display preferences above.
    for (auto* col : m_columns)
        col->setTargetPicking(movingEventId);
}

AgendaWidget* WeekAgendaView::columnAt(const QPoint& globalPos) const
{
    for (auto* col : m_columns) {
        const QPoint local = col->mapFromGlobal(globalPos);
        // `<= width()`, not `<`: the grid's 1px spacing sits just right of a
        // column, and a pointer exactly on that seam still means a day.
        if (local.x() >= 0 && local.x() <= col->width())
            return col;
    }
    return nullptr;
}

void WeekAgendaView::previewDrop(const QString& eventId,
                                 const QPoint& globalPos, int grabOffsetPx)
{
    AgendaWidget* target = columnAt(globalPos);
    for (auto* col : m_columns)
        if (col != target)
            col->clearDropPreview(); // one preview on the week, never two
    if (!target) {
        QToolTip::hideText();
        return;
    }

    // Every column shares one window and one row height (applyWindow), so
    // the grab offset measured in the source column means the same thing in
    // the target column - that shared grid is what makes this hand-off legal.
    const AgendaWidget::DropTarget t = target->dropTargetAt(
        target->mapFromGlobal(globalPos), eventId, grabOffsetPx);
    target->setDropPreview(t);
    const QString sentence = target->describeDrop(t);
    if (sentence.isEmpty())
        QToolTip::hideText();
    else
        QToolTip::showText(globalPos, sentence, target);

    // The week sits in a scroll area; keep the pointer's hour on screen.
    for (QWidget* w = parentWidget(); w; w = w->parentWidget()) {
        auto* area = qobject_cast<QScrollArea*>(w);
        if (!area)
            continue;
        if (QWidget* content = area->widget()) {
            const QPoint p = content->mapFromGlobal(globalPos);
            area->ensureVisible(p.x(), p.y(), 0, AgendaWidget::slotHeight());
        }
        break;
    }
}

void WeekAgendaView::finishDrop(const QString& eventId,
                                const QPoint& globalPos, int grabOffsetPx)
{
    clearDropPreviews();
    QToolTip::hideText();
    AgendaWidget* target = columnAt(globalPos);
    if (!target)
        return; // released outside the week: nothing moves

    const AgendaWidget::DropTarget t = target->dropTargetAt(
        target->mapFromGlobal(globalPos), eventId, grabOffsetPx);
    if (t.unchanged)
        return; // put back where it was
    if (!t.why.isEmpty()) {
        // A MOUSE drag's preview already showed the sentence as a tooltip. A
        // FINGER covers any tooltip, so a touch-carried block's refusal is
        // said aloud instead (§M.8a). The column that finished is the sender,
        // and it is still lifted at this moment - it reports before letting go.
        const auto* source = qobject_cast<AgendaWidget*>(sender());
        if (source && source->isTouchLifted())
            emit touchDropRefused(t.why);
        return;
    }
    if (!t.swapWithId.isEmpty())
        emit eventSwapRequested(eventId, t.swapWithId);
    else if (t.startMin >= 0)
        emit eventMoveRequested(eventId, t.date, t.startMin);
}

void WeekAgendaView::clearDropPreviews()
{
    for (auto* col : m_columns)
        col->clearDropPreview();
}
