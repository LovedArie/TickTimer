#include "BlockMoreScreen.h"

#include "AppData.h"
#include "ChoiceList.h"
#include "EventDialog.h"
#include "Sheets.h"
#include "Stats.h"
#include "Theme.h"
#include "TimeRangeEdit.h"
#include "TrackerService.h"
#include "Widgets.h"
#include "ResponsiveWatcher.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include <memory>

namespace
{
constexpr int kRow    = 56; // C60: a row of a card
constexpr int kTarget = 48; // C54: a button a thumb can hit
constexpr int kInset  = 14; // inside a card

// A white card with rounded corners (C60). The rows go in its layout.
QVBoxLayout* addCard(QVBoxLayout* column, QWidget* parent, int inset)
{
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("moreCard"));
    card->setStyleSheet(QStringLiteral(
        "#moreCard { background:#FFFFFF; border:1px solid %1;"
        "  border-radius:12px; }").arg(theme::line().name()));
    auto* inside = new QVBoxLayout(card);
    inside->setContentsMargins(inset, inset, inset, inset);
    inside->setSpacing(inset ? 8 : 0);
    column->addWidget(card);
    return inside;
}

QString kindName(SegmentKind kind)
{
    switch (kind) {
    case SegmentKind::Focus:      return QObject::tr("Focus");
    case SegmentKind::Break:      return QObject::tr("Break");
    case SegmentKind::Distracted: break;
    }
    return QObject::tr("Distracted");
}

QString repeatWords(Task::Repeat repeat)
{
    return repeat == Task::Repeat::None ? QObject::tr("Does not repeat")
                                        : repeatLabel(repeat);
}

// A minute of the block's own day, as a moment. 1440 is midnight at the END
// of that day, which a clock can only say as 00:00 of the next one.
QDateTime momentOn(QDate day, int minutes)
{
    if (minutes >= 24 * 60)
        return QDateTime(day.addDays(1), QTime(0, 0));
    return QDateTime(day, QTime(minutes / 60, minutes % 60));
}
} // namespace

// One row of a card: its name on the left, its value in grey on the right.
//
// It paints both itself. Two labels in a layout would do it too, but an
// unwrapped label's minimum width is its whole text, and a long task name
// would then push the screen wider than the phone. Here the value is cut to
// the room that is left, each time it is painted.
//
// No Q_OBJECT: the signal it uses, clicked(), is declared by QPushButton.
class ValueRow : public QPushButton
{
public:
    ValueRow(const QString& name, bool lineAbove, QWidget* parent)
        : QPushButton(name, parent), m_lineAbove(lineAbove)
    {
        setCursor(Qt::PointingHandCursor);
        // In a style sheet of its own: the app's sheet gives every button a
        // minimum height, and a height set by hand loses to it.
        setStyleSheet(QStringLiteral(
            "QPushButton { border:none; padding:0px; min-height:%1px;"
            "  max-height:%1px; }").arg(kRow));
        shareRowWidth(this);
    }
    void setValue(const QString& value)
    {
        m_value = value;
        setAccessibleName(text() + QStringLiteral(", ") + value);
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (isDown()) {
            QColor wash = theme::line();
            wash.setAlphaF(0.5f);
            p.fillRect(rect().adjusted(2, 2, -2, -2), wash);
        }
        if (m_lineAbove) {
            p.setPen(theme::line());
            p.drawLine(kInset, 0, width() - kInset, 0);
        }
        const QRect inside = rect().adjusted(kInset, 0, -kInset, 0);
        p.setPen(theme::ink());
        p.drawText(inside, Qt::AlignVCenter | Qt::AlignLeft, text());
        const int taken = p.fontMetrics().horizontalAdvance(text()) + 16;
        const QRect room = inside.adjusted(taken, 0, 0, 0);
        p.setPen(theme::inkSoft());
        p.drawText(room, Qt::AlignVCenter | Qt::AlignRight,
                   p.fontMetrics().elidedText(m_value, Qt::ElideRight,
                                              room.width()));
    }

private:
    QString    m_value;
    const bool m_lineAbove;
};

BlockMoreScreen::BlockMoreScreen(AppData* data, TrackerService* tracker,
                                 const QString& eventId, QWidget* parent)
    : QDialog(parent)
    , m_data(data)
    , m_tracker(tracker)
    , m_eventId(eventId)
{
    setWindowTitle(tr("More"));
    // No compactFit: the phone's fitter then gives it the whole screen (C60).

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 0); // C53
    layout->setSpacing(12);

    // ---- C71: the header, outside the part that scrolls ---------------------
    QPushButton* close = closeMark(this);
    m_dot = new QLabel(this);
    m_dot->setFixedSize(14, 14);
    m_name = new QLabel(this);
    m_name->setObjectName(QStringLiteral("blockMoreName"));
    m_name->setWordWrap(true);
    m_name->setStyleSheet(QStringLiteral("font-size:16px; font-weight:700;"));
    auto* header = new QHBoxLayout;
    header->setSpacing(8);
    header->addWidget(m_dot, 0, Qt::AlignVCenter);
    header->addWidget(m_name, 1);
    header->addWidget(close, 0, Qt::AlignTop);
    layout->addLayout(header);

    auto* body = new QWidget(this);
    auto* column = new QVBoxLayout(body);
    column->setContentsMargins(0, 0, 0, 14);
    column->setSpacing(12);

    // ---- C72: what the block belongs to -------------------------------------
    QVBoxLayout* belongs = addCard(column, body, 0);
    m_repeat = new ValueRow(tr("Repeats"), false, body);
    m_repeat->setObjectName(QStringLiteral("moreRepeats"));
    m_task = new ValueRow(tr("Linked task"), true, body);
    m_task->setObjectName(QStringLiteral("moreTask"));
    belongs->addWidget(m_repeat);
    belongs->addWidget(m_task);
    connect(m_repeat, &QPushButton::clicked,
            this, &BlockMoreScreen::chooseRepeat);
    connect(m_task, &QPushButton::clicked, this, &BlockMoreScreen::chooseTask);

    // ---- C73: the plan against the actual -----------------------------------
    QVBoxLayout* actual = addCard(column, body, kInset);
    m_bar = new PvaBar(body);
    m_numbers = new QLabel(body);
    m_numbers->setObjectName("sub");
    m_numbers->setWordWrap(true);
    m_stateLine = new QLabel(body);
    m_stateLine->setObjectName(QStringLiteral("moreStateLine"));
    m_stateLine->setWordWrap(true);
    m_stateLine->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::inkSoft().name()));
    actual->addWidget(m_bar);
    actual->addWidget(m_numbers);
    actual->addWidget(m_stateLine);
    auto* states = new QHBoxLayout;
    states->setSpacing(8);
    m_break = new QPushButton(tr("Break"), body);
    m_distracted = new QPushButton(tr("Distracted"), body);
    for (QPushButton* b : {m_break, m_distracted}) {
        b->setObjectName(QStringLiteral("quiet"));
        b->setCursor(Qt::PointingHandCursor);
        b->setMinimumHeight(kTarget);
        shareRowWidth(b);
        states->addWidget(b, 1);
    }
    // Red when it can be pressed, the theme's grey when it cannot.
    m_distracted->setStyleSheet(
        QStringLiteral("QPushButton:enabled { color:%1; }")
            .arg(theme::danger().name()));
    actual->addLayout(states);
    connect(m_break, &QPushButton::clicked, this,
            [this]() { m_tracker->startBreak(m_eventId); });
    connect(m_distracted, &QPushButton::clicked, this,
            [this]() { m_tracker->startDistracted(m_eventId); });

    // ---- C74: the tracked time ----------------------------------------------
    auto* caption = new QLabel(tr("Tracked time"), body);
    caption->setObjectName("sub");
    column->addWidget(caption);
    QVBoxLayout* tracked = addCard(column, body, 0);
    m_trackedRows = new QVBoxLayout;
    m_trackedRows->setSpacing(0);
    tracked->addLayout(m_trackedRows);
    auto* add = new ValueRow(tr("Add tracked time"), true, body);
    add->setObjectName(QStringLiteral("moreAddTime"));
    tracked->addWidget(add);
    connect(add, &QPushButton::clicked, this, &BlockMoreScreen::openAddTime);
    column->addStretch(1);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("moreScroll"));
    scroll->setWidget(body);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // setWidget() turns on the child's autoFillBackground (Theme.h).
    body->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    makeTouchScrollable(scroll);
    layout->addWidget(scroll, 1);

    connect(m_data, &AppData::changed, this, &BlockMoreScreen::refresh);
    connect(m_tracker, &TrackerService::stateChanged,
            this, &BlockMoreScreen::refresh);
    connect(m_tracker, &TrackerService::tick, this, &BlockMoreScreen::refresh);
    // tick() is silent while nothing is tracked, and the block's time can
    // arrive or pass while this is open (the reason BlockSheet gives).
    auto* liveGate = new QTimer(this);
    liveGate->setInterval(30 * 1000);
    connect(liveGate, &QTimer::timeout, this, &BlockMoreScreen::refresh);
    liveGate->start();

    refresh();
}

void BlockMoreScreen::refresh()
{
    const Event* e = m_data->eventById(m_eventId);
    if (!e) {
        reject();
        return;
    }
    const Category* c = m_data->categoryById(m_data->eventCategoryId(*e));
    m_dot->setPixmap(colorDot(c ? c->color : theme::inkSoft(), 14));
    m_name->setText(m_data->eventLabel(*e));

    const Schedule* rule = m_data->scheduleById(e->scheduleId);
    m_repeat->setValue(repeatWords(rule ? rule->repeat : Task::Repeat::None));
    const Task* task = m_data->taskById(e->taskId);
    m_task->setValue(task ? task->title : tr("None"));

    EventDialog::showProgress(*e, *m_tracker, m_bar, m_numbers);

    const bool live     = m_tracker->canTrackNow(m_eventId);
    const bool tracking = m_tracker->isTrackingEvent(m_eventId);
    const TrackerService::State state = m_tracker->state();
    if (!tracking)
        m_stateLine->setText(
            live ? tr("Not tracking")
                 : EventDialog::trackingClosedReason(*e, *m_tracker));
    else
        m_stateLine->setText(
            state == TrackerService::State::Focusing     ? tr("Focusing")
            : state == TrackerService::State::Distracted ? tr("Distracted")
                                                         : tr("On a break"));
    m_break->setEnabled(
        live && !(tracking && state == TrackerService::State::OnBreak));
    m_distracted->setEnabled(
        live && !(tracking && state == TrackerService::State::Distracted));

    // Only when the list changed: refresh() also runs at every tick, and a
    // rebuild would replace a button under the finger (EventDialog's rule).
    if (e->segments.size() != m_renderedSegments) {
        m_renderedSegments = int(e->segments.size());
        rebuildTrackedRows();
    }
}

void BlockMoreScreen::rebuildTrackedRows()
{
    while (QLayoutItem* item = m_trackedRows->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();        // it keeps its parent and would go on painting
            w->deleteLater(); // it may hold the button that was just pressed
        }
        delete item;
    }
    const Event* e = m_data->eventById(m_eventId);
    if (!e)
        return;

    if (e->segments.isEmpty()) {
        auto* none = new QLabel(tr("Nothing tracked yet"), this);
        none->setFixedHeight(kRow);
        none->setIndent(kInset);
        none->setStyleSheet(
            QStringLiteral("color:%1;").arg(theme::inkSoft().name()));
        m_trackedRows->addWidget(none);
        return;
    }
    for (int i = 0; i < e->segments.size(); ++i) {
        const Segment& seg = e->segments[i];
        auto* row = new QWidget(this);
        row->setFixedHeight(kRow);
        auto* line = new QHBoxLayout(row);
        line->setContentsMargins(kInset, 0, 4, 0);
        line->setSpacing(8);
        const QString clock = QStringLiteral("HH:mm");
        auto* words = new QLabel(
            tr("%1, %2 to %3 (%4)")
                .arg(kindName(seg.kind), seg.start.time().toString(clock),
                     seg.end.time().toString(clock),
                     stats::formatSeconds(seg.seconds())),
            row);
        words->setWordWrap(true);
        auto* remove = new QPushButton(QString(QChar(0x00D7)), row);
        remove->setObjectName("danger");
        remove->setProperty("removeSegment", i);
        remove->setAccessibleName(tr("Remove this tracked time"));
        remove->setFixedSize(kTarget, kTarget);
        remove->setCursor(Qt::PointingHandCursor);
        connect(remove, &QPushButton::clicked, this,
                [this, i]() { m_data->removeSegment(m_eventId, i); });
        line->addWidget(words, 1);
        line->addWidget(remove);
        m_trackedRows->addWidget(row);
    }
}

void BlockMoreScreen::chooseRepeat()
{
    QVector<sheets::Action> rows;
    for (Task::Repeat each :
         {Task::Repeat::None, Task::Repeat::Daily, Task::Repeat::Weekly,
          Task::Repeat::Monthly, Task::Repeat::Yearly})
        rows.append({repeatWords(each), [this, each]() { applyRepeat(each); }});
    sheets::showActions(this, tr("Repeats"), rows);
}

void BlockMoreScreen::applyRepeat(Task::Repeat repeat)
{
    const Event* e = m_data->eventById(m_eventId);
    if (!e)
        return;
    const bool repeats = m_data->scheduleById(e->scheduleId) != nullptr;
    if (repeat != Task::Repeat::None || !repeats) {
        EventDialog::applyRepeat(m_data, m_eventId, repeat);
        return;
    }
    sheets::ask(this,
                tr("Stop repeating? This block stays. The others from today "
                   "on are removed, except those with tracked time."),
                tr("Keep repeating"),
                {{tr("Stop repeating"),
                  [this]() {
                      EventDialog::applyRepeat(m_data, m_eventId,
                                               Task::Repeat::None);
                  },
                  true}});
}

void BlockMoreScreen::chooseTask()
{
    const Event* e = m_data->eventById(m_eventId);
    if (!e)
        return;
    const Task* task = m_data->taskById(e->taskId);
    if (!task) {
        openTaskList();
        return;
    }
    QVector<sheets::Action> rows{
        {tr("Choose another task"), [this]() { openTaskList(); }}};
    // The task may be the block's only name; the planner would refuse.
    if (!e->activityId.isEmpty() || !e->title.isEmpty())
        rows.append({tr("Unlink"), [this]() {
                         m_data->setEventTask(m_eventId, QString());
                     }});
    sheets::showActions(this, task->title, rows);
}

void BlockMoreScreen::openTaskList()
{
    choices::openScreen(this, m_data, tr("Choose a task"),
                        choices::Kinds::TasksOnly,
                        [this](const QString& id, bool) {
                            m_data->setEventTask(m_eventId, id);
                        });
}

void BlockMoreScreen::openAddTime()
{
    const Event* e = m_data->eventById(m_eventId);
    if (!e)
        return;
    auto* sheet = new QDialog(this); // a child, so `this` outlives it
    sheet->setObjectName(QStringLiteral("addTimeSheet"));
    sheet->setAttribute(Qt::WA_DeleteOnClose);
    sheet->setWindowTitle(tr("Add tracked time"));
    makeBottomSheet(sheet);

    auto* layout = new QVBoxLayout(sheet);
    layout->setContentsMargins(16, 18, 16, 14); // C53
    layout->setSpacing(12);
    auto* header = new QHBoxLayout;
    QPushButton* close = closeMark(sheet);
    auto* title = new QLabel(tr("Add tracked time"), sheet);
    title->setObjectName("h2");
    header->addWidget(title, 1);
    header->addWidget(close, 0, Qt::AlignTop);
    layout->addLayout(header);

    // C55: three chips. Which one is chosen is one value that the chips'
    // lambdas and the Add button's must share after this function has
    // returned. A shared_ptr is that: each lambda holds a copy of the
    // pointer, and the value is freed with the last of them, when the sheet
    // is destroyed.
    const auto kind = std::make_shared<SegmentKind>(SegmentKind::Focus);
    auto* chips = new QHBoxLayout;
    chips->setSpacing(8);
    for (SegmentKind each : {SegmentKind::Focus, SegmentKind::Break,
                             SegmentKind::Distracted}) {
        auto* chip = new QPushButton(kindName(each), sheet);
        chip->setProperty("choice", true); // what choiceChips() matches
        // The theme's own min-height beats setMinimumHeight(), so the size a
        // finger needs is said here: 38 + 8 of padding + 2 of border = 48.
        chip->setStyleSheet(theme::choiceChips()
            + QStringLiteral("QPushButton[choice=\"true\"]"
                             " { min-height:38px; }"));
        chip->setProperty("segmentKind", int(each));
        chip->setCheckable(true);
        chip->setAutoExclusive(true); // among the checkable ones beside it
        chip->setChecked(each == *kind);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setMinimumHeight(kTarget);
        shareRowWidth(chip);
        connect(chip, &QPushButton::clicked, sheet,
                [kind, each]() { *kind = each; });
        chips->addWidget(chip, 1);
    }
    layout->addLayout(chips);

    // The plan is the likeliest answer: "I did it, the timer was not on."
    auto* hours = new TimeRangeEdit(TimeRangeEdit::Look::Tiles, sheet);
    hours->setRange(e->plannedStartMinutes, e->plannedEndMinutes);
    layout->addWidget(hours);
    auto* why = new QLabel(tr("The end must be after the start."), sheet);
    why->setObjectName(QStringLiteral("addTimeWhy"));
    why->setWordWrap(true);
    why->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::danger().name()));
    why->hide();
    layout->addWidget(why);

    auto* add = new QPushButton(tr("Add"), sheet);
    add->setObjectName(QStringLiteral("primary"));
    add->setProperty("addTimeSave", true);
    add->setCursor(Qt::PointingHandCursor);
    add->setMinimumHeight(kTarget);
    layout->addWidget(add);
    connect(add, &QPushButton::clicked, sheet,
            [this, sheet, hours, why, kind]() {
        const Event* block = m_data->eventById(m_eventId);
        if (!block) {
            sheet->reject();
            return;
        }
        Segment seg;
        seg.kind  = *kind;
        seg.start = momentOn(block->date, hours->startMinutes());
        seg.end   = momentOn(block->date, hours->endMinutes());
        if (m_data->appendSegment(m_eventId, seg)) // refuses end <= start
            sheet->accept();
        else
            why->show();
    });
    responsive::openAfterKeyboard(sheet);
}
