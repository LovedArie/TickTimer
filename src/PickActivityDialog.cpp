#include "PickActivityDialog.h"

#include "Theme.h"
#include "Widgets.h"
#include "AppData.h"
#include "ChipFlow.h"
#include "ChoiceList.h"
#include "ReservedTimeDialog.h" // ReservedForm: the Reserved side
#include "TimeRangeEdit.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSet>
#include <QVBoxLayout>

#include <vector>

namespace
{
constexpr int kChipHeight = 44; // C42
constexpr int kChipGap    = 8;  // C34: inside a group
constexpr int kChipLines  = 2;  // C41
constexpr int kMaxRecent  = 6;  // C41: how many suggestions are asked for
constexpr int kMaxMatches = 12; // a search builds no more buttons than this

// The chips under the field (C41). This widget owns the buttons and puts
// each one where chipflow::place() says; it decides nothing itself.
//
// It has no layout object. A layout would give every child a place; here
// some children get none (they are left out), and which ones is the pure
// function's answer. So the widget asks that function each time its width
// changes and moves its own children.
//
// No Q_OBJECT: nothing for moc to describe (no signal, slot or property).
class ChipStrip final : public QWidget
{
public:
    using QWidget::QWidget;

    // The suggestions in order, then the chip that is always there. The
    // buttons must be children of this widget; the ones it held before are
    // discarded.
    void setChips(const QVector<QPushButton*>& chips, QPushButton* last)
    {
        const auto mine = findChildren<QPushButton*>(
            QString(), Qt::FindDirectChildrenOnly);
        for (QPushButton* old : mine) {
            if (old == last || chips.contains(old))
                continue;
            // hide() first: deleteLater() runs only when the event loop
            // turns, and until then the button would still be painted.
            old->hide();
            old->deleteLater();
        }
        m_chips = chips;
        m_last  = last;
        arrange();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        arrange();
    }

private:
    // What the button asks for with its whole name on it.
    static int askedWidth(QPushButton* chip)
    {
        const QString whole = chip->property("chipText").toString();
        if (chip->text() != whole)
            chip->setText(whole);
        chip->ensurePolished(); // the style sheet's padding counts
        return chip->sizeHint().width();
    }

    void put(QPushButton* chip, int asked, const chipflow::Place& place)
    {
        if (!place.placed()) {
            chip->hide();
            return;
        }
        if (place.widthPx < asked) {
            // Cut to the row (C42): the name loses what the chip lost.
            const QString whole = chip->property("chipText").toString();
            const QFontMetrics metrics(chip->font());
            chip->setText(metrics.elidedText(
                whole, Qt::ElideRight,
                metrics.horizontalAdvance(whole) - (asked - place.widthPx)));
        }
        chip->setGeometry(place.xPx, place.line * (kChipHeight + kChipGap),
                          place.widthPx, kChipHeight);
        chip->show();
    }

    void arrange()
    {
        if (!m_last)
            return;
        std::vector<int> asked;
        asked.reserve(size_t(m_chips.size()));
        for (QPushButton* chip : m_chips)
            asked.push_back(askedWidth(chip));
        const int lastAsked = askedWidth(m_last);

        const chipflow::Flow flow = chipflow::place(
            asked, lastAsked, width(), kChipGap, kChipLines);
        for (int i = 0; i < m_chips.size(); ++i)
            put(m_chips[i], asked[size_t(i)], flow.chips[size_t(i)]);
        put(m_last, lastAsked, flow.last);

        // As tall as the lines in use. Setting the same height again is a
        // no-op, which is what ends the resize this may itself cause.
        const int tall =
            flow.lines * kChipHeight + (flow.lines - 1) * kChipGap;
        if (minimumHeight() != tall || maximumHeight() != tall)
            setFixedHeight(tall);
    }

    QVector<QPushButton*> m_chips;
    QPushButton* m_last = nullptr;
};

// U+00D7, not the prettier U+2715: that one renders as an empty box on
// Android, which is how SlidePanel's mark was found.
QPushButton* closeMark(QDialog* dialog)
{
    auto* mark = new QPushButton(QString(QChar(0x00D7)), dialog);
    mark->setFixedSize(32, 32);
    mark->setCursor(Qt::PointingHandCursor);
    mark->setToolTip(QObject::tr("Close"));
    QObject::connect(mark, &QPushButton::clicked, dialog, &QDialog::reject);
    return mark;
}
} // namespace

PickActivityDialog::PickActivityDialog(const AppData* data, QDate date,
                                       int slotIndex, QWidget* parent)
    : QDialog(parent)
    , m_data(data)
    , m_date(date)
    , m_slotIndex(slotIndex)
{
    const bool phone = shell::onPhone();
    setWindowTitle(tr("Plan a block"));
    // C33: a bottom sheet on a phone. The day being planned stays in view
    // above it, which the full screen hid and the floating card only half
    // showed. On a desktop this call changes nothing.
    makeBottomSheet(this);
    // 400 is a good desktop shape and an impossible one on a 360px phone.
    setMinimumWidth(phone ? 0 : 400);

    auto* layout = new QVBoxLayout(this);
    if (phone)
        layout->setContentsMargins(16, 14, 16, 14); // C34
    else
        layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);

    // ---- C35: one line, the day and the close mark --------------------------
    // The close mark has to exist: Android gives a frameless dialog no title
    // bar, and Esc does not exist on a phone.
    auto* titleRow = new QHBoxLayout;
    auto* title = new QLabel(
        QLocale().toString(m_date, QStringLiteral("ddd d MMM")), this);
    title->setObjectName("h2");
    QPushButton* closeBtn = closeMark(this);
    closeBtn->setObjectName(QStringLiteral("pickClose"));
    titleRow->addWidget(title, 1);
    titleRow->addWidget(closeBtn, 0, Qt::AlignTop);
    layout->addLayout(titleRow);

    // ---- C36: Block / Reserved, one joined control --------------------------
    m_kindSwitch = new QWidget(this);
    {
        auto* row = new QHBoxLayout(m_kindSwitch);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(0); // joined: the two halves share an edge
        m_blockSeg = new QPushButton(tr("Block"), m_kindSwitch);
        m_blockSeg->setObjectName(QStringLiteral("kindLeft"));
        m_reservedSeg = new QPushButton(tr("Reserved"), m_kindSwitch);
        m_reservedSeg->setObjectName(QStringLiteral("kindRight"));
        m_reservedSeg->setProperty("pickKind", QStringLiteral("reserved"));
        m_reservedSeg->setToolTip(
            tr("Hours that are spoken for, like a work shift"));
        for (QPushButton* seg : {m_blockSeg, m_reservedSeg}) {
            seg->setCheckable(true);
            seg->setCursor(Qt::PointingHandCursor);
            seg->setMinimumHeight(phone ? 44 : 32);
            shareRowWidth(seg);
            row->addWidget(seg, 1);
        }
        m_blockSeg->setChecked(true);
        connect(m_blockSeg, &QPushButton::clicked, this,
                [this]() { showSide(false); });
        connect(m_reservedSeg, &QPushButton::clicked, this,
                [this]() { showSide(true); });
        m_kindSwitch->setStyleSheet(QStringLiteral(
            "QPushButton { background:#FFFFFF; border:1px solid %1;"
            "  color:%2; font-weight:700; padding:4px 8px; }"
            "QPushButton#kindLeft { border-top-left-radius:10px;"
            "  border-bottom-left-radius:10px; border-top-right-radius:0;"
            "  border-bottom-right-radius:0; border-right:none; }"
            "QPushButton#kindRight { border-top-right-radius:10px;"
            "  border-bottom-right-radius:10px; border-top-left-radius:0;"
            "  border-bottom-left-radius:0; }"
            "QPushButton:checked { background:%3; border-color:%3;"
            "  color:white; }")
            .arg(theme::line().name(), theme::inkSoft().name(),
                 theme::focus().name()));
    }
    m_kindSwitch->hide(); // setOffersReserved(true) shows it

    // =========================================================================
    // The Block side (C40)
    // =========================================================================
    m_blockSide = new QWidget(this);
    auto* block = new QVBoxLayout(m_blockSide);
    block->setContentsMargins(0, 0, 0, 0);
    block->setSpacing(12);

    // ---- from when to when (EM-5, C37) ----
    const int slotStart = plan::kDayStartMinutes + m_slotIndex * plan::kSlotMinutes;
    m_time = new TimeRangeEdit(TimeRangeEdit::Look::Tiles, m_blockSide);
    m_time->setFieldNames(QStringLiteral("pickStartTime"),
                          QStringLiteral("pickEndTime"));
    m_time->setRange(slotStart, slotStart + plan::kSlotMinutes);
    connect(m_time, &TimeRangeEdit::rangeChanged,
            this, &PickActivityDialog::refreshNotices);

    // C28: said, never enforced. The person's hand is let through (RT-3).
    m_reservedLine = new QLabel(m_blockSide);
    m_reservedLine->setObjectName(QStringLiteral("pickReservedLine"));
    m_reservedLine->setWordWrap(true);
    m_reservedLine->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::inkSoft().name()));
    m_reservedLine->hide();

    // At most four pills, so the row needs no scroll area of its own.
    auto* pillRow = new QWidget(m_blockSide);
    buildDurationPills(pillRow);

    // ONE text field, two jobs — deliberately (block-labels addendum):
    //   type + click an activity      ->  activity block WITH that label
    //   type + "Plan it" (or Enter)   ->  spontaneous ad-hoc block
    // On a phone it has a third: what is typed also searches, and the chips
    // become the matches (C41).
    m_titleEdit = new QLineEdit(m_blockSide);
    m_titleEdit->setPlaceholderText(tr("What are you doing?"));
    m_titleEdit->setClearButtonEnabled(true);
    connect(m_titleEdit, &QLineEdit::returnPressed,
            this, &PickActivityDialog::confirm);

    // The explicit button (v30.7): Enter was the ad-hoc path's only door,
    // and a phone has no Enter key. On a phone it also plans the selected
    // chip (C41). Disabled until there is something to plan, so the button
    // teaches the rule rather than failing silently.
    m_planBtn = new QPushButton(tr("Plan it"), this);
    m_planBtn->setObjectName(QStringLiteral("pickPlanAdHoc"));
    m_planBtn->setCursor(Qt::PointingHandCursor);
    m_planBtn->setEnabled(false);
    connect(m_planBtn, &QPushButton::clicked,
            this, &PickActivityDialog::confirm);
    connect(m_titleEdit, &QLineEdit::textChanged, this, [this]() {
        refreshPlanButton();
        // C41: on a phone, typing searches. The chips are rebuilt from
        // data only, so nothing here can loop back.
        if (m_chips)
            buildChips();
    });

    if (phone) {
        // C41, C42: chips, on two lines at most. One style sheet on the
        // strip reaches every chip in it.
        m_chips = new ChipStrip(m_blockSide);
        m_chips->setObjectName(QStringLiteral("pickChips"));
        m_chips->setStyleSheet(QStringLiteral(
            "QPushButton { background:#FFFFFF; border:1px solid %1;"
            "  border-radius:10px; color:%2; padding:0px 12px;"
            "  min-width:0px; }"
            "QPushButton:checked { background:%3; border-color:%3;"
            "  color:white; }"
            "QPushButton[pickChipAll=\"true\"] { color:%3; font-weight:700; }")
            .arg(theme::line().name(), theme::ink().name(),
                 theme::focus().name()));
        buildChips();
    } else {
        // D24: the desktop keeps the full list in the dialog, and one
        // click on a row plans it.
        m_list = new ChoiceList(m_data, m_blockSide);
        m_list->setObjectName(QStringLiteral("pickList"));
        // Tall enough to show a dozen-ish rows before scrolling.
        m_list->setMinimumHeight(300);
        connect(m_list, &ChoiceList::chosen,
                this, &PickActivityDialog::planChosen);
    }

    block->addWidget(m_time);
    block->addWidget(pillRow);
    block->addWidget(m_reservedLine);
    if (phone) {
        block->addWidget(m_titleEdit);
        block->addWidget(m_chips);
    } else {
        auto* titleFieldRow = new QHBoxLayout;
        titleFieldRow->setSpacing(8);
        titleFieldRow->addWidget(m_titleEdit, 1);
        titleFieldRow->addWidget(m_planBtn, 0);
        block->addLayout(titleFieldRow);
        block->addWidget(m_list, /*stretch=*/1);
    }

    // =========================================================================
    // The Reserved side (C43): the same form an edit shows
    // =========================================================================
    ReservedTime seed; // new: its id is empty
    seed.startDate    = m_date;
    seed.startMinutes = slotStart;
    seed.endMinutes   = slotStart + plan::kSlotMinutes;
    m_reservedSide = new ReservedForm(seed, m_data->reservedTimes(), this);
    m_reservedSide->hide();

    // ---- the two sides, in one column ---------------------------------------
    auto* body = new QWidget(this);
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(12);
    bodyLayout->addWidget(m_kindSwitch);
    bodyLayout->addWidget(m_blockSide, 1);
    bodyLayout->addWidget(m_reservedSide);
    if (phone) {
        // When the keyboard halves the room, the sheet's middle scrolls;
        // the header above and the button below stay where they are.
        auto* scroll = new FitScrollArea(this);
        scroll->setObjectName(QStringLiteral("pickScroll"));
        scroll->setWidget(body);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        // setWidget() turns on the child's autoFillBackground behind your
        // back — the mechanism that once painted the agenda black (Theme.h).
        body->setAutoFillBackground(false);
        scroll->viewport()->setAutoFillBackground(false);
        makeTouchScrollable(scroll);
        layout->addWidget(scroll, 1);
    } else {
        layout->addWidget(body, 1);
    }

    // ---- the bottom (C46) ---------------------------------------------------
    if (phone) {
        m_planBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background:%1; border:none; border-radius:9px;"
            "  color:white; font-weight:700; min-height:48px; }"
            "QPushButton:disabled { background:#C9D6D1; color:white; }")
            .arg(theme::focus().name()));
        layout->addWidget(m_planBtn);
    }
    m_reservedButtons = new QWidget(this);
    {
        auto* row = new QHBoxLayout(m_reservedButtons);
        row->setContentsMargins(0, 0, 0, 0);
        auto* save = new QPushButton(tr("Save"), m_reservedButtons);
        save->setObjectName(QStringLiteral("primary"));
        save->setProperty("pickSave", true);
        connect(save, &QPushButton::clicked, this, [this]() {
            // The form says why not, in the domain's words, and stays open.
            if (!m_reservedSide->check())
                return;
            m_kind = Kind::Reserved;
            accept();
        });
        if (phone) {
            save->setMinimumHeight(48);
            row->addWidget(save, 1);
        } else {
            auto* cancel = new QPushButton(tr("Cancel"), m_reservedButtons);
            cancel->setProperty("pickCancel", true);
            connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
            row->addStretch(1);
            row->addWidget(cancel);
            row->addWidget(save);
        }
    }
    m_reservedButtons->hide();
    layout->addWidget(m_reservedButtons);

    // Seed the END from the default pill (one hour, or less when the run
    // below the slot is shorter), then light the pill that matches.
    m_time->setRange(slotStart,
                     qMin(slotStart + m_durationSlots * plan::kSlotMinutes,
                          plan::kDayEndMinutes));
    refreshNotices();
}

QString PickActivityDialog::enteredTitle() const
{
    return m_titleEdit->text().trimmed();
}

void PickActivityDialog::confirm()
{
    // Phone (C41): a selected chip is what Plan it plans. A desktop never
    // has one, so there this is confirmAdHoc() and nothing else.
    if (!m_pickedId.isEmpty()) {
        planChosen(m_pickedId, m_pickedIsTask);
        return;
    }
    confirmAdHoc();
}

void PickActivityDialog::planChosen(const QString& id, bool isTask)
{
    if (isTask) {
        m_kind   = Kind::Task;
        m_taskId = id;
    } else {
        m_kind       = Kind::Activity;
        m_activityId = id;
    }
    accept();
}

void PickActivityDialog::refreshPlanButton()
{
    m_planBtn->setEnabled(!m_pickedId.isEmpty() || !enteredTitle().isEmpty());
}

void PickActivityDialog::confirmAdHoc()
{
    // An empty field is a no-op, not an error dialog: nothing was lost, and
    // the button is disabled in that state anyway. The guard stays because
    // Enter can still reach here, and because a slot that trusts its only
    // caller to have checked is a slot waiting for a second caller.
    if (enteredTitle().isEmpty())
        return;
    m_kind = Kind::AdHoc;
    accept();
}

void PickActivityDialog::setOffersReserved(bool on)
{
    m_kindSwitch->setVisible(on);
    if (!on)
        showSide(false);
}

void PickActivityDialog::showSide(bool reserved)
{
    // The chosen half cannot be un-chosen by clicking it again: a checkable
    // button toggles itself on a click, so both are set from here.
    m_blockSeg->setChecked(!reserved);
    m_reservedSeg->setChecked(reserved);
    if (reserved == m_reserved)
        return;

    // The hours cross the switch with the person (C39). Each side has its
    // own control, because they sit at different places in the column.
    if (reserved)
        m_reservedSide->setHours(m_time->startMinutes(), m_time->endMinutes());
    else
        m_time->setRange(m_reservedSide->startMinutes(),
                         m_reservedSide->endMinutes());
    m_reserved = reserved;

    m_blockSide->setVisible(!reserved);
    m_reservedSide->setVisible(reserved);
    m_reservedButtons->setVisible(reserved);
    if (shell::onPhone())
        m_planBtn->setVisible(!reserved);
    refreshNotices();
    // On a phone the fitter sees the new height and moves the sheet (the
    // "bottom" fit). On a desktop the dialog takes its new natural size.
    if (!shell::onPhone())
        adjustSize();
}

int PickActivityDialog::chosenStartMinutes() const
{
    return m_time->startMinutes();
}

int PickActivityDialog::chosenEndMinutes() const
{
    return m_time->endMinutes();
}

ReservedTime PickActivityDialog::chosenReserved() const
{
    return m_reservedSide->chosen();
}

int PickActivityDialog::maxFreeSlots() const
{
    // How many shortcut pills to offer: the unclaimed rows below the clicked
    // one, at most four (30m to 2h). A SHORTCUT cap, not a limit on the
    // block - the hours above take any length (EM-2).
    //
    // isUnclaimed, not isFree (RT-3): the app's own suggestions keep out of
    // reserved time, and a pill is a suggestion.
    constexpr int kMaxPills = 4;
    int run = 0;
    for (int i = m_slotIndex; i < plan::kSlotsPerDay && run < kMaxPills; ++i) {
        const int start = plan::kDayStartMinutes + i * plan::kSlotMinutes;
        if (!m_data->isUnclaimed(m_date, start, start + plan::kSlotMinutes))
            break;
        ++run;
    }
    return qMax(1, run);
}

void PickActivityDialog::refreshNotices()
{
    // A pill is lit only while the hours say exactly what it would set.
    const int start  = m_time->startMinutes();
    const int length = m_time->endMinutes() - start;
    for (int i = 0; i < m_pills.size(); ++i)
        m_pills[i]->setChecked(length == (i + 1) * plan::kSlotMinutes);

    // C28. One line, no colour, no question.
    const QString inside =
        m_data->reservedNotice(m_date, start, m_time->endMinutes());
    m_reservedLine->setText(inside);
    m_reservedLine->setVisible(!inside.isEmpty());
}

void PickActivityDialog::buildDurationPills(QWidget* host)
{
    auto* row = new QHBoxLayout(host);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);

    const int cap = maxFreeSlots();
    m_durationSlots = qMin(m_durationSlots, cap);

    for (int slotCount = 1; slotCount <= cap; ++slotCount) {
        // MINUTES, not the count. durationLabel() has taken minutes since a
        // block could be 7h15 long (EM-3); this call went on passing the
        // count and 31.3.0 shipped pills that read "1m 2m 3m 4m".
        auto* pill = new QPushButton(
            durationLabel(slotCount * plan::kSlotMinutes), host);
        pill->setObjectName("segment");
        pill->setProperty("pickPill", slotCount);
        pill->setCheckable(true);
        pill->setChecked(slotCount == m_durationSlots);
        pill->setCursor(Qt::PointingHandCursor);
        // Four pills share 328 on a phone, and "1h 30m" lost its last
        // letter to the side padding. The row divides the width; the pill
        // needs none of its own.
        pill->setStyleSheet(
            QStringLiteral("padding-left:0px; padding-right:0px;"));

        // Lambda capturing `slotCount` BY VALUE: each button remembers its own
        // number. Capture by reference here would be a classic bug — all
        // pills would share the loop variable's final value.
        connect(pill, &QPushButton::clicked, this, [this, slotCount]() {
            // A pill sets To; From stays what it was.
            m_durationSlots = slotCount;
            const int start = m_time->startMinutes();
            m_time->setRange(start,
                             qMin(start + slotCount * plan::kSlotMinutes,
                                  plan::kDayEndMinutes));
            refreshNotices();
        });
        m_pills.append(pill);
        shareRowWidth(pill);
        row->addWidget(pill, 1);
    }
}

void PickActivityDialog::buildChips()
{
    QVector<QPushButton*> chips;
    QSet<QString> seen;

    const auto addChip = [&](const QString& id, bool isTask,
                             const QString& name, const QColor& color) {
        if (seen.contains(id))
            return;
        seen.insert(id);
        // C42: a task says so in words. No glyph.
        const QString text = isTask ? tr("%1 (task)").arg(name) : name;
        auto* chip = new QPushButton(QIcon(colorDot(color)), text, m_chips);
        chip->setProperty("chipText", text); // the strip may cut the text
        chip->setProperty("pickChip", id);
        chip->setCheckable(true);
        chip->setChecked(id == m_pickedId);
        chip->setCursor(Qt::PointingHandCursor);
        // id and isTask are COPIED into the lambda: it runs at a tap, long
        // after this function and its locals are gone.
        connect(chip, &QPushButton::clicked, this,
                [this, id, isTask]() { togglePicked(id, isTask); });
        chips.append(chip);
    };
    // The two id spaces, looked up each in its own. A thing that no longer
    // exists, or whose life area is gone, gets no chip.
    const auto addById = [&](const QString& id, bool isTask) {
        if (isTask) {
            const Task* t = m_data->taskById(id);
            const Category* c = t ? m_data->categoryById(t->categoryId)
                                  : nullptr;
            if (t && c)
                addChip(id, true, t->title, c->color);
        } else {
            const Activity* a = m_data->activityById(id);
            const Category* c = a ? m_data->categoryById(a->categoryId)
                                  : nullptr;
            if (a && c)
                addChip(id, false, a->name, c->color);
        }
    };

    // The selected one first, whatever is typed: what Plan it will plan
    // must stay in sight (C41).
    if (!m_pickedId.isEmpty()) {
        addById(m_pickedId, m_pickedIsTask);
        if (chips.isEmpty())
            m_pickedId.clear(); // it was deleted while the sheet was open
    }

    const QString needle = enteredTitle();
    if (needle.isEmpty()) {
        // C41: the most recently planned, newest first.
        for (const AppData::PlannedRef& ref :
             m_data->recentlyPlanned(QDate::currentDate(), kMaxRecent))
            addById(ref.id, ref.isTask);
    } else {
        // C41: typing searches everything, in the full list's order.
        choices::forEach(
            *m_data, needle,
            [&](const Activity& a, const Category& c) {
                if (chips.size() < kMaxMatches)
                    addChip(a.id, false, a.name, c.color);
            },
            [&](const Task& t, const Category& c) {
                if (chips.size() < kMaxMatches)
                    addChip(t.id, true, t.title, c.color);
            });
    }

    // The way to the full list (C41, C42). Alone, it says what it is.
    const QString allText =
        chips.isEmpty() ? tr("All activities and tasks") : tr("All");
    auto* all = new QPushButton(allText, m_chips);
    all->setProperty("chipText", allText);
    all->setProperty("pickChipAll", true);
    all->setCursor(Qt::PointingHandCursor);
    connect(all, &QPushButton::clicked,
            this, &PickActivityDialog::openFullList);

    // m_chips is a QWidget* in the header because ChipStrip is private to
    // this file. It was built as a ChipStrip in the constructor and never
    // re-pointed, which is what makes the cast safe.
    static_cast<ChipStrip*>(m_chips)->setChips(chips, all);
    refreshPlanButton();
}

void PickActivityDialog::togglePicked(const QString& id, bool isTask)
{
    if (m_pickedId == id) {
        m_pickedId.clear(); // a second tap takes the selection back
    } else {
        m_pickedId     = id;
        m_pickedIsTask = isTask;
    }
    // The chips are re-marked, not rebuilt: this runs inside one chip's
    // own click, and a rebuild would delete the button that is speaking.
    const auto chips = m_chips->findChildren<QPushButton*>();
    for (QPushButton* chip : chips) {
        const QVariant chipId = chip->property("pickChip");
        if (chipId.isValid())
            chip->setChecked(chipId.toString() == m_pickedId);
    }
    refreshPlanButton();
}

void PickActivityDialog::openFullList()
{
    // C42: its own screen. No compactFit is declared, so the phone's fitter
    // gives it the whole screen, and it registers with the way back like
    // every other dialog. open(), never exec() (UX-3); it deletes itself.
    //
    // Its parent is this sheet, so it can never outlive the sheet: closing
    // the sheet destroys it, and the lambdas below with it.
    auto* screen = new QDialog(this);
    screen->setObjectName(QStringLiteral("pickAllScreen"));
    screen->setAttribute(Qt::WA_DeleteOnClose);
    screen->setWindowTitle(tr("All activities and tasks"));

    auto* layout = new QVBoxLayout(screen);
    layout->setContentsMargins(16, 14, 16, 14); // C34
    layout->setSpacing(12);

    // The close mark is made first, so it is the widget that holds the
    // focus when the screen opens: a text field there would raise the
    // keyboard before anything was asked (C47).
    QPushButton* closeBtn = closeMark(screen);
    auto* title = new QLabel(tr("All activities and tasks"), screen);
    title->setObjectName("h2");
    auto* titleRow = new QHBoxLayout;
    titleRow->addWidget(title, 1);
    titleRow->addWidget(closeBtn, 0, Qt::AlignTop);
    layout->addLayout(titleRow);

    auto* search = new QLineEdit(screen);
    search->setObjectName(QStringLiteral("pickAllSearch"));
    search->setPlaceholderText(tr("Search"));
    search->setClearButtonEnabled(true);
    layout->addWidget(search);

    auto* list = new ChoiceList(m_data, screen);
    list->setObjectName(QStringLiteral("pickAllList"));
    layout->addWidget(list, 1);
    connect(search, &QLineEdit::textChanged, list, &ChoiceList::setFilter);

    // A row selects and returns (C42). Nothing is planned here.
    connect(list, &ChoiceList::chosen, this,
            [this, screen](const QString& id, bool isTask) {
                m_pickedId     = id;
                m_pickedIsTask = isTask;
                buildChips(); // it becomes the first chip, selected
                screen->close();
            });
    screen->open();
}
