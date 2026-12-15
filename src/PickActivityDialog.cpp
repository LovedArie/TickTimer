#include "PickActivityDialog.h"

#include "Theme.h"
#include "Widgets.h"
#include "AppData.h"
#include "ReservedTimeDialog.h" // ReservedForm: the Reserved side
#include "TapGuard.h"
#include "TimeRangeEdit.h"

#include <QHBoxLayout>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace
{
// What a list row carries besides its text. Two ids from two id spaces must
// never be told apart by string-sniffing, so the KIND rides in its own role.
constexpr int kIdRole   = Qt::UserRole;
constexpr int kKindRole = Qt::UserRole + 1; // "activity", "task", "all"
constexpr int kTailRole = Qt::UserRole + 2; // grey text at the right (C42)

// C42: a task row says "task" and its due date in grey at the right. It
// said so with a box glyph (U+2610) before, which Android does not have.
//
// A delegate is the object a view asks to PAINT each row; the item only
// holds data. Overriding paint() is how one row gets two alignments without
// a widget per row.
constexpr int kCardInset = 12; // C42

class ChoiceDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& given,
               const QModelIndex& index) const override
    {
        // C42, phone: the text sits 12 in from the card's edge, and a thin
        // line parts two rows. The option is a COPY, so shrinking its rect
        // moves what the base class draws without touching the view.
        QStyleOptionViewItem option = given;
        if (shell::onPhone()) {
            option.rect.adjust(kCardInset, 0, -kCardInset, 0);
            if (index.row() < index.model()->rowCount() - 1) {
                painter->save();
                painter->setPen(theme::line());
                painter->drawLine(option.rect.bottomLeft(),
                                  option.rect.bottomRight());
                painter->restore();
            }
        }
        const QString tail = index.data(kTailRole).toString();
        if (tail.isEmpty()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        // The row is painted over two rectangles: the name by the base
        // class in what is left, the tail by hand in what it needs.
        const int tailWidth =
            option.fontMetrics.horizontalAdvance(tail) + 12;
        QStyleOptionViewItem left = option;
        left.rect.setRight(option.rect.right() - tailWidth);
        QStyledItemDelegate::paint(painter, left, index);

        painter->save();
        painter->setPen(theme::inkSoft());
        painter->setFont(option.font);
        painter->drawText(option.rect.adjusted(0, 0, -6, 0),
                          Qt::AlignRight | Qt::AlignVCenter, tail);
        painter->restore();
    }
};

constexpr int kPhoneRow    = 56; // C42
constexpr int kPhoneHeader = 40; // C42: a life area's name
constexpr int kCardPad     = 6;  // inside the card, above and below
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
    auto* closeBtn = new QPushButton(QString(QChar(0x00D7)), this);
    closeBtn->setObjectName(QStringLiteral("pickClose"));
    closeBtn->setFixedSize(32, 32);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setToolTip(tr("Close"));
    // U+00D7, not the prettier U+2715 — that one renders as an empty box on
    // Android, which is how SlidePanel's ✕ was found.
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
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
    // On a phone it has a third: what is typed also searches the list (C41).
    m_titleEdit = new QLineEdit(m_blockSide);
    m_titleEdit->setPlaceholderText(tr("What are you doing?"));
    m_titleEdit->setClearButtonEnabled(true);
    connect(m_titleEdit, &QLineEdit::returnPressed,
            this, &PickActivityDialog::confirmAdHoc);

    // The ad-hoc path's explicit button (v30.7): Enter was its only door,
    // and a phone has no Enter key. Disabled until there is something to
    // plan, so the button teaches the rule rather than failing silently.
    m_planBtn = new QPushButton(tr("Plan it"), this);
    m_planBtn->setObjectName(QStringLiteral("pickPlanAdHoc"));
    m_planBtn->setCursor(Qt::PointingHandCursor);
    m_planBtn->setEnabled(false);
    connect(m_planBtn, &QPushButton::clicked,
            this, &PickActivityDialog::confirmAdHoc);
    connect(m_titleEdit, &QLineEdit::textChanged, this,
            [this](const QString& text) {
                m_planBtn->setEnabled(!text.trimmed().isEmpty());
                // C41: on a phone, typing searches. The list is rebuilt
                // from data only, so nothing here can loop back.
                if (shell::onPhone() && !m_showAll)
                    buildChoiceList();
            });

    m_list = new QListWidget(m_blockSide);
    m_list->setObjectName(QStringLiteral("pickList"));
    m_list->setItemDelegate(new ChoiceDelegate(m_list));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    if (phone) {
        // The whole sheet scrolls, so the list must not: two scrollers
        // under one finger fight over the press. It is given the height of
        // its rows instead (buildChoiceList).
        m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setFrameShape(QFrame::NoFrame);
        // C42: one white card with rounded corners, like an hour tile.
        m_list->setStyleSheet(QStringLiteral(
            "QListWidget#pickList { background:#FFFFFF; border:1px solid %1;"
            "  border-radius:12px; padding:%2px 0px; }")
            .arg(theme::line().name()).arg(kCardPad));
        // C50: the list is watched, not changed. The filter only measures.
        m_list->viewport()->installEventFilter(this);
    } else {
        makeTouchScrollable(m_list);
        m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        // Tall enough to show a dozen-ish rows before scrolling.
        m_list->setMinimumHeight(300);
    }
    buildChoiceList();
    connect(m_list, &QListWidget::itemClicked,
            this, &PickActivityDialog::onItemClicked);

    block->addWidget(m_time);
    block->addWidget(pillRow);
    block->addWidget(m_reservedLine);
    if (phone) {
        block->addWidget(m_titleEdit);
        block->addSpacing(4); // C42: 16 between the field and the card
        block->addWidget(m_list);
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
        m_scroll = scroll;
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

PickActivityDialog::ListMode PickActivityDialog::listMode() const
{
    if (!shell::onPhone() || m_showAll)
        return ListMode::Everything; // D24: the desktop keeps its full list
    if (!enteredTitle().isEmpty())
        return ListMode::Search;
    return ListMode::Suggestions;
}

void PickActivityDialog::addActivityRow(const Activity& a, const Category& c)
{
    auto* item = new QListWidgetItem(QIcon(colorDot(c.color)), a.name, m_list);
    // The id rides along INSIDE the item — no parallel array to keep in
    // sync with the visible list.
    item->setData(kIdRole, a.id);
    item->setData(kKindRole, QStringLiteral("activity"));
    if (shell::onPhone())
        item->setSizeHint(QSize(0, kPhoneRow));
}

void PickActivityDialog::addTaskRow(const Task& t, const Category& c)
{
    auto* item = new QListWidgetItem(QIcon(colorDot(c.color)), t.title, m_list);
    item->setData(kIdRole, t.id);
    item->setData(kKindRole, QStringLiteral("task"));
    // C42: the word and the date, in grey at the right. No glyph.
    item->setData(kTailRole,
                  t.dueDate.isValid()
                      ? tr("task, due %1").arg(
                            t.dueDate.toString(QStringLiteral("MMM d")))
                      : tr("task"));
    if (shell::onPhone())
        item->setSizeHint(QSize(0, kPhoneRow));
}

void PickActivityDialog::buildChoiceList()
{
    m_list->clear();
    const bool phone = shell::onPhone();

    // ---- C41: at most four, the most recently planned -----------------------
    if (listMode() == ListMode::Suggestions) {
        for (const AppData::PlannedRef& ref :
             m_data->recentlyPlanned(QDate::currentDate(), 4)) {
            if (ref.isTask) {
                const Task* t = m_data->taskById(ref.id);
                const Category* c = t ? m_data->categoryById(t->categoryId)
                                      : nullptr;
                if (t && c)
                    addTaskRow(*t, *c);
            } else {
                const Activity* a = m_data->activityById(ref.id);
                const Category* c = a ? m_data->categoryById(a->categoryId)
                                      : nullptr;
                if (a && c)
                    addActivityRow(*a, *c);
            }
        }
        // Nothing planned yet: four empty suggestions would be a blank
        // sheet, so a first day gets the full list straight away.
        if (m_list->count() == 0)
            m_showAll = true;
    }

    // Everything, in the SAME order as the Activities panel's rail:
    // categories inside folders first (folder by folder), then top-level
    // ones. Raw creation order once sank a user's own categories to the
    // bottom, below the visible area, where they looked "missing".
    //
    // Search walks the same order and keeps what contains the typed text.
    if (listMode() != ListMode::Suggestions) {
        const bool search = listMode() == ListMode::Search;
        const QString needle = enteredTitle();
        const auto addCategory = [&](const Category& c) {
            bool headerAdded = false;
            const auto ensureHeader = [&]() {
                if (headerAdded || search)
                    return; // search results are one flat list
                auto* header = new QListWidgetItem(c.name.toUpper(), m_list);
                header->setFlags(Qt::NoItemFlags); // not selectable/clickable
                header->setFont(scaledFont(m_list->font(), -2, /*bold=*/true));
                header->setForeground(theme::inkSoft());
                if (shell::onPhone())
                    header->setSizeHint(QSize(0, kPhoneHeader));
                headerAdded = true;
            };

            for (const Activity& a : m_data->activities()) {
                if (a.archived)
                    continue; // retired types never appear in the picker
                if (a.categoryId != c.id)
                    continue;
                if (search && !a.name.contains(needle, Qt::CaseInsensitive))
                    continue;
                ensureHeader();
                addActivityRow(a, c);
            }

            // Open tasks of this life area, after its activities. tasksIn()
            // is already sorted by urgency; done tasks are skipped (you
            // don't PLAN finished work).
            for (const Task* t : m_data->tasksIn(c.id)) {
                if (t->done)
                    continue;
                if (search && !t->title.contains(needle, Qt::CaseInsensitive))
                    continue;
                ensureHeader();
                addTaskRow(*t, c);
            }
        };

        // Folders first, each folder's categories — exactly the rail's order.
        for (const Folder& f : m_data->folders()) {
            if (f.archived)
                continue; // v31: a retired semester is not plannable either
            for (const Category& c : m_data->categories())
                if (c.folderId == f.id && !m_data->categoryHidden(c))
                    addCategory(c); // retired life areas: not plannable
        }
        // Then the top-level (folder-less) categories.
        for (const Category& c : m_data->categories())
            if (c.folderId.isEmpty() && !m_data->categoryHidden(c))
                addCategory(c);

        if (m_list->count() == 0 && !search) {
            auto* empty = new QListWidgetItem(
                tr("No activities yet — add some in the Life areas tab first."),
                m_list);
            empty->setFlags(Qt::NoItemFlags);
            empty->setForeground(theme::inkSoft());
        }
    }

    // The way to the full list, as the last row (C41).
    if (phone && !m_showAll) {
        auto* all = new QListWidgetItem(tr("All activities and tasks"), m_list);
        all->setData(kKindRole, QStringLiteral("all"));
        all->setForeground(theme::focus());
        all->setSizeHint(QSize(0, kPhoneRow));
    }

    // Phone: as tall as its rows, because the sheet scrolls and the list
    // does not.
    if (phone) {
        int height = 2 * (kCardPad + 1); // the card's padding and border
        for (int row = 0; row < m_list->count(); ++row)
            height += qMax(m_list->sizeHintForRow(row), 0);
        m_list->setFixedHeight(height);
    }
}

// C50. An event filter is an object that is shown another object's events
// BEFORE that object handles them. Returning false means "I only looked":
// the list still gets every event and behaves as it always did. What this
// keeps is the measurement, which onItemClicked() asks about a moment later.
bool PickActivityDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (m_list && watched == m_list->viewport()) {
        const int scrollNow =
            m_scroll ? m_scroll->verticalScrollBar()->value() : 0;
        if (event->type() == QEvent::MouseButtonPress) {
            m_pressAt = static_cast<QMouseEvent*>(event)
                            ->globalPosition().toPoint();
            m_pressScroll = scrollNow;
            m_touchWasTap = false; // until the finger lifts and proves it
        } else if (event->type() == QEvent::MouseButtonRelease) {
            const QPoint liftAt = static_cast<QMouseEvent*>(event)
                                      ->globalPosition().toPoint();
            m_touchWasTap = tapguard::isTap(
                (liftAt - m_pressAt).manhattanLength(),
                qAbs(scrollNow - m_pressScroll),
                QApplication::startDragDistance());
            if (!m_touchWasTap) {
                // The press marked a row. Unmark it once this release has
                // been delivered: not now, the list is still inside it.
                QMetaObject::invokeMethod(this, [this]() {
                    m_list->clearSelection();
                    m_list->setCurrentItem(nullptr);
                }, Qt::QueuedConnection);
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

void PickActivityDialog::onItemClicked(QListWidgetItem* item)
{
    if (!m_touchWasTap)
        return; // C50: that touch scrolled or travelled; it chose nothing

    const QString kind = item->data(kKindRole).toString();
    if (kind == QLatin1String("all")) {
        // Not rebuilt from inside this slot: clear() would delete the item
        // whose click is still being delivered. One turn of the loop later
        // the click is over.
        m_showAll = true;
        QMetaObject::invokeMethod(this, [this]() { buildChoiceList(); },
                                  Qt::QueuedConnection);
        return;
    }

    const QString id = item->data(kIdRole).toString();
    if (id.isEmpty())
        return; // a header or the empty-state row

    if (kind == QLatin1String("task")) {
        m_kind   = Kind::Task;
        m_taskId = id;
    } else {
        m_kind       = Kind::Activity;
        m_activityId = id;
    }
    accept(); // one click chooses AND confirms — prototype behaviour
}
