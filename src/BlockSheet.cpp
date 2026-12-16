#include "BlockSheet.h"

#include "AppData.h"
#include "EventDialog.h"
#include "Sheets.h"
#include "Theme.h"
#include "TimeRangeEdit.h"
#include "TrackerService.h"
#include "Widgets.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScroller>
#include <QTimer>
#include <QVBoxLayout>

namespace
{
constexpr int kTarget = 48;          // C54, C64: a button a thumb can hit
constexpr int kDescriptionLines = 2; // C62
constexpr int kFieldPadding = 6;     // inside the Description's border

QPushButton* quietButton(const QString& text, const char* name,
                         QWidget* parent)
{
    auto* b = new QPushButton(text, parent);
    b->setObjectName(QStringLiteral("quiet"));
    b->setProperty("blockAction", QLatin1String(name));
    b->setCursor(Qt::PointingHandCursor);
    b->setMinimumHeight(kTarget);
    shareRowWidth(b); // three in a row share 328, whatever their words
    return b;
}
} // namespace

BlockSheet::BlockSheet(AppData* data, TrackerService* tracker,
                       const QString& eventId, QWidget* parent)
    : QDialog(parent)
    , m_data(data)
    , m_tracker(tracker)
    , m_eventId(eventId)
{
    setWindowTitle(tr("Planned block"));
    makeBottomSheet(this); // C61

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 18, 16, 14); // C53; 18 clears the handle
    layout->setSpacing(12);

    // ---- C52: one line. The dot, the name, the close mark ------------------
    // The close mark is made FIRST. A dialog gives the focus to its first
    // focusable child when it opens, and if that were the Description the
    // phone would raise its keyboard before anything was asked (C47).
    auto* closeBtn = new QPushButton(QString(QChar(0x00D7)), this);
    closeBtn->setObjectName(QStringLiteral("pickClose"));
    closeBtn->setFixedSize(32, 32);
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    m_dot = new QLabel(this);
    m_dot->setFixedSize(14, 14);
    m_name = new QLabel(this);
    m_name->setObjectName(QStringLiteral("blockSheetName"));
    // Wrapped: an unwrapped label's minimum width is its whole text, and a
    // long block name would push the sheet past the screen.
    m_name->setWordWrap(true);
    m_name->setStyleSheet(QStringLiteral("font-size:16px; font-weight:700;"));
    auto* header = new QHBoxLayout;
    header->setSpacing(8);
    header->addWidget(m_dot, 0, Qt::AlignVCenter);
    header->addWidget(m_name, 1);
    header->addWidget(closeBtn, 0, Qt::AlignTop);
    layout->addLayout(header);

    // ---- the middle, which scrolls only when the keyboard halves the room --
    auto* body = new QWidget(this);
    auto* column = new QVBoxLayout(body);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(12);

    m_reservedLine = new QLabel(body);
    m_reservedLine->setObjectName(QStringLiteral("blockReservedLine"));
    m_reservedLine->setWordWrap(true);
    m_reservedLine->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::inkSoft().name()));
    m_reservedLine->hide();
    column->addWidget(m_reservedLine);

    // ---- C62: Description ---------------------------------------------------
    auto* descriptionGroup = new QVBoxLayout;
    descriptionGroup->setSpacing(4);
    auto* caption = new QLabel(tr("Description"), body);
    caption->setObjectName("sub");
    m_description = new QPlainTextEdit(body);
    m_description->setObjectName(QStringLiteral("blockDescription"));
    m_description->setPlaceholderText(tr("Add a note for this block"));
    m_description->setTabChangesFocus(true);
    // Its own style sheet, so the height below is arithmetic and not a
    // guess about what the app's sheet gives a text box.
    m_description->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { background:#FFFFFF; border:1px solid %1;"
        "  border-radius:10px; padding:%2px; }")
        .arg(theme::line().name()).arg(kFieldPadding));
    // Two lines tall, always (C62). A longer note scrolls inside the field.
    m_description->ensurePolished(); // the font the sheet above just set
    const int textHeight =
        kDescriptionLines * QFontMetrics(m_description->font()).lineSpacing();
    m_description->setFixedHeight(
        textHeight
        + 2 * int(m_description->document()->documentMargin())
        + 2 * kFieldPadding + 2 /* the border */);
    m_description->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_description->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // A scroller of its own (A34): the sheet's middle is flick-scrollable,
    // and without this a finger on the note could only ever move the sheet.
    QScroller::grabGesture(m_description->viewport(),
                           QScroller::TouchGesture);
    descriptionGroup->addWidget(caption);
    descriptionGroup->addWidget(m_description);
    column->addLayout(descriptionGroup);

    // ---- C63: the hours -----------------------------------------------------
    auto* hoursGroup = new QVBoxLayout;
    hoursGroup->setSpacing(4);
    m_time = new TimeRangeEdit(TimeRangeEdit::Look::Tiles, body);
    m_time->setFieldNames(QStringLiteral("blockStartTime"),
                          QStringLiteral("blockEndTime"));
    // editingFinished, not rangeChanged: the pad reports every digit, and
    // resizing the block at "0", "06", "06:1" would refuse or move it three
    // times on the way to 06:15. A step, and Done on the pad, are finished.
    connect(m_time, &TimeRangeEdit::editingFinished,
            this, &BlockSheet::applyHours);
    m_why = new QLabel(body);
    m_why->setObjectName(QStringLiteral("blockWhy"));
    m_why->setWordWrap(true);
    m_why->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::danger().name()));
    m_why->hide();
    hoursGroup->addWidget(m_time);
    hoursGroup->addWidget(m_why);
    column->addLayout(hoursGroup);

    // ---- C64: Rename, Move, Delete ------------------------------------------
    m_actions = new QWidget(body);
    {
        auto* row = new QHBoxLayout(m_actions);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        QPushButton* renameBtn = quietButton(tr("Rename"), "rename", m_actions);
        m_moveBtn = quietButton(tr("Move"), "move", m_actions);
        QPushButton* deleteBtn = quietButton(tr("Delete"), "delete", m_actions);
        deleteBtn->setStyleSheet(
            QStringLiteral("color:%1;").arg(theme::danger().name()));
        m_moveBtn->hide(); // until a page says it can honour it
        row->addWidget(renameBtn, 1);
        row->addWidget(m_moveBtn, 1);
        row->addWidget(deleteBtn, 1);

        connect(renameBtn, &QPushButton::clicked, this, [this]() {
            const Event* e = m_data->eventById(m_eventId);
            if (!e)
                return;
            // The sheet is a child of this one, so the lambda cannot run
            // after `this` is gone (Sheets.h).
            sheets::askText(this, tr("Rename"),
                            tr("Text shown on this block"), e->title,
                            tr("Save"),
                            [this](const QString& text) { rename(text); });
        });
        // The page starts its moving mode after this sheet has closed; the
        // sheet only reports, as EventDialog does.
        connect(m_moveBtn, &QPushButton::clicked, this,
                [this]() { done(EventDialog::MoveOrSwap); });
        connect(deleteBtn, &QPushButton::clicked,
                this, &BlockSheet::askDelete);
    }
    m_confirm = new QWidget(body);
    {
        auto* row = new QHBoxLayout(m_confirm);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        auto* question = new QLabel(tr("Delete this block?"), m_confirm);
        question->setWordWrap(true);
        QPushButton* keepBtn = quietButton(tr("Keep"), "keep", m_confirm);
        QPushButton* reallyBtn =
            quietButton(tr("Delete"), "reallyDelete", m_confirm);
        reallyBtn->setStyleSheet(
            QStringLiteral("color:%1;").arg(theme::danger().name()));
        row->addWidget(question, 1);
        row->addWidget(keepBtn, 1);
        row->addWidget(reallyBtn, 1);
        connect(keepBtn, &QPushButton::clicked, this, &BlockSheet::keep);
        connect(reallyBtn, &QPushButton::clicked,
                this, &BlockSheet::deleteBlock);
    }
    m_confirm->hide();
    column->addWidget(m_actions);
    column->addWidget(m_confirm);

    // ---- C65: More ----------------------------------------------------------
    auto* moreBtn = new QPushButton(tr("More"), body);
    moreBtn->setObjectName(QStringLiteral("blockMore"));
    moreBtn->setCursor(Qt::PointingHandCursor);
    // The height is in the style sheet, not in setMinimumHeight(): once a
    // widget has a sheet of its own, the sheet's box decides its minimum,
    // and a minimum set by hand is overwritten when the style is applied.
    moreBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:#FFFFFF; border:1px solid %1;"
        "  border-radius:10px; color:%2; text-align:left; padding:0px 12px;"
        "  min-height:%3px; }")
        .arg(theme::line().name(), theme::ink().name()).arg(kTarget - 2));
    connect(moreBtn, &QPushButton::clicked, this, &BlockSheet::openMore);
    column->addWidget(moreBtn);

    auto* scroll = new FitScrollArea(this);
    scroll->setObjectName(QStringLiteral("blockScroll"));
    scroll->setWidget(body);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // setWidget() turns on the child's autoFillBackground behind your back,
    // the mechanism that once painted the agenda black (Theme.h).
    body->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    makeTouchScrollable(scroll);
    layout->addWidget(scroll, 1);

    // ---- C66: the big button, and what it says when it cannot be pressed ----
    m_stateLine = new QLabel(this);
    m_stateLine->setObjectName(QStringLiteral("blockStateLine"));
    m_stateLine->setWordWrap(true);
    m_stateLine->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::inkSoft().name()));
    m_stateLine->hide();
    layout->addWidget(m_stateLine);

    auto* bottom = new QHBoxLayout;
    bottom->setSpacing(8);
    m_secondBtn = new QPushButton(this);
    m_secondBtn->setObjectName(QStringLiteral("quiet"));
    m_secondBtn->setProperty("blockAction", QStringLiteral("second"));
    m_secondBtn->setCursor(Qt::PointingHandCursor);
    m_secondBtn->setMinimumHeight(kTarget);
    m_secondBtn->hide();
    m_mainBtn = new QPushButton(this);
    m_mainBtn->setObjectName(QStringLiteral("blockMain"));
    m_mainBtn->setCursor(Qt::PointingHandCursor);
    m_mainBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:%1; border:none; border-radius:9px;"
        "  color:white; font-weight:700; min-height:%2px; }"
        "QPushButton:disabled { background:#C9D6D1; color:white; }")
        .arg(theme::focus().name()).arg(kTarget));
    bottom->addWidget(m_secondBtn, 1);
    bottom->addWidget(m_mainBtn, 2);
    layout->addLayout(bottom);
    connect(m_mainBtn, &QPushButton::clicked, this, &BlockSheet::pressMain);
    connect(m_secondBtn, &QPushButton::clicked,
            this, &BlockSheet::pressSecond);

    // ---- wiring: UI event -> service call, then re-read ---------------------
    connect(m_description, &QPlainTextEdit::textChanged,
            this, &BlockSheet::saveDescription);
    connect(m_tracker, &TrackerService::stateChanged,
            this, &BlockSheet::refresh);
    connect(m_data, &AppData::changed, this, &BlockSheet::refresh);
    // An idle sheet left open must still notice its block's time arriving
    // or passing; block boundaries are minute-granular, so 30 s is plenty.
    auto* liveGate = new QTimer(this);
    liveGate->setInterval(30 * 1000);
    connect(liveGate, &QTimer::timeout, this, &BlockSheet::refresh);
    liveGate->start();

    refresh();
}

void BlockSheet::setOffersMove(bool on)
{
    m_moveBtn->setVisible(on);
}

void BlockSheet::refresh()
{
    const Event* e = m_data->eventById(m_eventId);
    if (!e) { // deleted, here or anywhere else
        reject();
        return;
    }

    // The same two resolvers the calendar paints with, so the sheet opens
    // looking like the block that was tapped.
    const Category* c = m_data->categoryById(m_data->eventCategoryId(*e));
    m_dot->setPixmap(colorDot(c ? c->color : theme::inkSoft(), 14));
    m_name->setText(m_data->eventLabel(*e));

    // The note follows the block, but never while it is being typed in
    // (the caret would jump) and never from inside its own save.
    if (!m_updatingUi && !m_description->hasFocus()
        && m_description->toPlainText() != e->note) {
        m_updatingUi = true;
        m_description->setPlainText(e->note);
        m_updatingUi = false;
    }

    // The tiles follow the block too, unless the pad is open on one: the
    // digits typed so far are not a time yet.
    if (!m_time->padOpen())
        m_time->setRange(e->plannedStartMinutes, e->plannedEndMinutes);

    // C28: said, never enforced.
    const QString inside = m_data->reservedNotice(
        e->date, e->plannedStartMinutes, e->plannedEndMinutes);
    m_reservedLine->setText(inside);
    m_reservedLine->setVisible(!inside.isEmpty());

    // C66. Asked of the tracker each time; nothing is remembered here.
    const bool trackingThis = m_tracker->isTrackingEvent(m_eventId);
    const bool live = m_tracker->canTrackNow(m_eventId);
    if (trackingThis) {
        const TrackerService::State state = m_tracker->state();
        m_mainBtn->setText(tr("Stop"));
        m_mainBtn->setEnabled(true);
        m_secondBtn->setText(state == TrackerService::State::Focusing
                                 ? tr("Break") : tr("Focus"));
        m_secondBtn->setEnabled(live);
        m_secondBtn->show();
        m_stateLine->setText(
            state == TrackerService::State::Focusing     ? tr("Focusing")
            : state == TrackerService::State::Distracted ? tr("Distracted")
                                                         : tr("On a break"));
        m_stateLine->show();
    } else {
        m_mainBtn->setText(tr("Focus"));
        m_mainBtn->setEnabled(live);
        m_secondBtn->hide();
        // A greyed button with no reason reads as a bug: say when tracking
        // opens, or that it has closed.
        m_stateLine->setText(
            live ? QString()
                 : EventDialog::trackingClosedReason(*e, *m_tracker));
        m_stateLine->setVisible(!live);
    }
}

void BlockSheet::say(const QString& why)
{
    m_why->setText(why);
    m_why->setVisible(!why.isEmpty());
}

void BlockSheet::applyHours()
{
    const Event* e = m_data->eventById(m_eventId);
    if (!e)
        return;
    const int start = m_time->startMinutes();
    const int end   = m_time->endMinutes();
    if (start == e->plannedStartMinutes && end == e->plannedEndMinutes) {
        say(QString());
        return;
    }
    // The planner's own sentence, asked before the door so it can be shown.
    // resizeEvent would refuse the same hours; it only answers "false".
    const QString why = m_data->whyNoRoomFor(e->date, start, end, m_eventId);
    if (!why.isEmpty() || !m_data->resizeEvent(m_eventId, start, end)) {
        say(why.isEmpty() ? tr("That time cannot be used.") : why);
        // The tiles go back to what the block is (C63). `e` may be stale
        // by now, so the block is asked for again.
        if (const Event* still = m_data->eventById(m_eventId))
            m_time->setRange(still->plannedStartMinutes,
                             still->plannedEndMinutes);
        return;
    }
    say(QString()); // resizeEvent emitted changed(); refresh() did the rest
}

void BlockSheet::saveDescription()
{
    if (m_updatingUi)
        return;
    // setEventNote emits changed(), which calls refresh(), which would set
    // the text again and move the caret. The flag breaks that circle.
    m_updatingUi = true;
    m_data->setEventNote(m_eventId, m_description->toPlainText());
    m_updatingUi = false;
}

void BlockSheet::rename(const QString& text)
{
    // The planner may refuse: a block that is neither an activity nor a
    // task has only this text for a name, and cannot lose it.
    if (m_data->setEventTitle(m_eventId, text)) {
        say(QString());
        return;
    }
    const Event* e = m_data->eventById(m_eventId);
    if (e && e->title != text)
        say(tr("This block needs a name."));
}

void BlockSheet::askDelete()
{
    m_actions->hide();
    m_confirm->show();
}

void BlockSheet::keep()
{
    m_confirm->hide();
    m_actions->show();
}

void BlockSheet::deleteBlock()
{
    // Order matters: stop (and so record) the running interval BEFORE the
    // block disappears, or it would have nowhere to land.
    if (m_tracker->isTrackingEvent(m_eventId))
        m_tracker->stop();
    m_data->removeEvent(m_eventId);
    // refresh() sees the block is gone and closes the sheet.
}

void BlockSheet::openMore()
{
    // C65: the rest, full screen, over this sheet. open(), never exec()
    // (UX-3). Its parent is this sheet, so it cannot outlive it.
    auto* rest = new EventDialog(m_data, m_tracker, m_eventId, this);
    rest->setObjectName(QStringLiteral("blockMoreScreen"));
    rest->setAttribute(Qt::WA_DeleteOnClose);
    rest->showOnlyTheRest();
    rest->open();
}

void BlockSheet::pressMain()
{
    // Asked again at the tap: the button's words may be half a minute old.
    if (m_tracker->isTrackingEvent(m_eventId))
        m_tracker->stop();
    else
        m_tracker->startFocus(m_eventId); // refuses by itself when not live
}

void BlockSheet::pressSecond()
{
    if (!m_tracker->isTrackingEvent(m_eventId))
        return;
    if (m_tracker->state() == TrackerService::State::Focusing)
        m_tracker->startBreak(m_eventId);
    else
        m_tracker->startFocus(m_eventId);
}
