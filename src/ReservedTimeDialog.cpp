#include "ReservedTimeDialog.h"

#include "AppData.h"
#include "Theme.h"
#include "TimeRangeEdit.h"
#include "Widgets.h" // shell::onPhone, minutesLabel

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDateEdit>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSet>
#include <QStandardItemModel>
#include <QTimer>
#include <QVBoxLayout>

namespace
{
// The small caption TaskDetailForm and the schedule form draw over a field.
// A third copy of three lines of styling with no behaviour; the day it
// grows a rule it moves to Widgets.h.
QLabel* caption(const QString& text, QWidget* parent)
{
    auto* l = new QLabel(text, parent);
    l->setStyleSheet(
        "color:#616974; font-size:10px; font-weight:700; letter-spacing:1px;");
    return l;
}
} // namespace

// ===========================================================================
// The form
// ===========================================================================

ReservedTimeDialog::ReservedTimeDialog(const ReservedTime& seed,
                                       const QVector<ReservedTime>& known,
                                       QWidget* parent)
    : QDialog(parent)
    , m_seed(seed)
{
    setWindowTitle(seed.id.isEmpty() ? tr("Reserve time")
                                     : tr("Edit reserved time"));
    setMinimumWidth(shell::onPhone() ? 0 : 380);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(8);

    // ---- C22: reuse chips -------------------------------------------------
    // Derived from what is already reserved, never a stored list of
    // "templates": one chip per distinct name-and-hours. Only on a NEW
    // reserved time - an edit already has its name and hours.
    if (seed.id.isEmpty()) {
        auto* chips = new QHBoxLayout;
        chips->setSpacing(6);
        QSet<QString> seen;
        int shown = 0;
        for (const ReservedTime& k : known) {
            const QString key = QStringLiteral("%1|%2|%3")
                .arg(k.title).arg(k.startMinutes).arg(k.endMinutes);
            if (seen.contains(key) || shown >= 3)
                continue;
            seen.insert(key);
            ++shown;
            auto* chip = new QPushButton(
                QStringLiteral("%1 %2-%3").arg(
                    k.title, reserved::clock(k.startMinutes),
                    reserved::clock(k.endMinutes)),
                this);
            chip->setObjectName(QStringLiteral("quiet"));
            chip->setProperty("reuseChip", true);
            const QString title = k.title;
            const int from = k.startMinutes, to = k.endMinutes;
            connect(chip, &QPushButton::clicked, this, [this, title, from, to]() {
                m_name->setText(title);
                m_time->setRange(from, to);
            });
            chips->addWidget(chip);
        }
        chips->addStretch(1);
        if (shown > 0)
            layout->addLayout(chips);
        else
            delete chips; // never given a parent, so it is ours to free
    }

    // ---- C21: name, from-to, repeats and days, until ----------------------
    layout->addWidget(caption(tr("NAME"), this));
    m_name = new QLineEdit(seed.title, this);
    m_name->setObjectName(QStringLiteral("reservedName"));
    m_name->setPlaceholderText(tr("Work"));
    layout->addWidget(m_name);

    layout->addSpacing(4);
    layout->addWidget(caption(tr("FROM - TO"), this));
    m_time = new TimeRangeEdit(this);
    m_time->setFieldNames(QStringLiteral("reservedStartTime"),
                          QStringLiteral("reservedEndTime"));
    m_time->setRange(seed.endMinutes > seed.startMinutes ? seed.startMinutes
                                                         : 9 * 60,
                     seed.endMinutes > seed.startMinutes ? seed.endMinutes
                                                         : 17 * 60);
    layout->addWidget(m_time);

    layout->addSpacing(4);
    layout->addWidget(caption(tr("REPEATS"), this));
    m_repeat = new QComboBox(this);
    m_repeat->setObjectName(QStringLiteral("reservedRepeatCombo"));
    m_repeat->addItem(tr("Does not repeat")); // index == int(Task::Repeat)
    m_repeat->addItem(tr("Daily"));
    m_repeat->addItem(tr("Weekly"));
    m_repeat->addItem(tr("Monthly"));
    m_repeat->addItem(tr("Yearly"));
    m_repeat->setCurrentIndex(int(seed.repeat));
    layout->addWidget(m_repeat);

    m_daysRow = new QWidget(this);
    auto* daysLayout = new QGridLayout(m_daysRow);
    daysLayout->setContentsMargins(0, 0, 0, 0);
    daysLayout->setHorizontalSpacing(2);
    daysLayout->setVerticalSpacing(2);
    const QLocale loc;
    const QList<int> seeded = recur::effectiveWeekdays(seed.rule());
    for (int day = 1; day <= 7; ++day) {
        auto* box = new QCheckBox(loc.dayName(day, QLocale::ShortFormat),
                                  m_daysRow);
        box->setObjectName(QStringLiteral("reservedDay%1").arg(day));
        box->setChecked(seeded.contains(day));
        m_days.append(box);
        daysLayout->addWidget(box, (day - 1) / 4, (day - 1) % 4);
    }
    layout->addWidget(m_daysRow);

    layout->addSpacing(4);
    auto* firstCaption = caption(tr("FIRST DATE"), this);
    layout->addWidget(firstCaption);
    m_startDate = new QDateEdit(this);
    m_startDate->setObjectName(QStringLiteral("reservedStartDate"));
    m_startDate->setCalendarPopup(true);
    m_startDate->setDisplayFormat(QStringLiteral("MMM d, yyyy"));
    m_startDate->setDate(seed.startDate.isValid() ? seed.startDate
                                                  : QDate::currentDate());
    layout->addWidget(m_startDate);

    layout->addSpacing(4);
    auto* untilCaption = caption(tr("UNTIL"), this);
    layout->addWidget(untilCaption);
    m_noEnd = new QCheckBox(tr("No end date"), this);
    m_noEnd->setObjectName(QStringLiteral("reservedNoEnd"));
    m_noEnd->setChecked(!seed.endDate.isValid());
    m_endDate = new QDateEdit(this);
    m_endDate->setObjectName(QStringLiteral("reservedEndDate"));
    m_endDate->setCalendarPopup(true);
    m_endDate->setDisplayFormat(QStringLiteral("MMM d, yyyy"));
    m_endDate->setDate(seed.endDate.isValid()
                           ? seed.endDate
                           : m_startDate->date().addMonths(4));
    m_endDate->setEnabled(!m_noEnd->isChecked());
    connect(m_noEnd, &QCheckBox::toggled, m_endDate, &QWidget::setDisabled);
    layout->addWidget(m_noEnd);
    layout->addWidget(m_endDate);

    // The day boxes belong to Weekly, and "until" to a rule that repeats:
    // a single dated day has neither.
    const auto syncRepeat = [this, untilCaption]() {
        const int repeat = m_repeat->currentIndex();
        m_daysRow->setVisible(repeat == int(Task::Repeat::Weekly));
        const bool repeats = repeat != int(Task::Repeat::None);
        untilCaption->setVisible(repeats);
        m_noEnd->setVisible(repeats);
        m_endDate->setVisible(repeats);
    };
    connect(m_repeat, &QComboBox::currentIndexChanged, this, syncRepeat);
    syncRepeat();

    // The refusal is said HERE, in the domain's own words, and not in a
    // message box stacked on a dialog.
    m_why = new QLabel(this);
    m_why->setObjectName(QStringLiteral("reservedWhy"));
    m_why->setWordWrap(true);
    m_why->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::danger().name()));
    m_why->hide();
    layout->addWidget(m_why);

    layout->addSpacing(8);
    auto* buttons = new QHBoxLayout;
    auto* cancel = new QPushButton(tr("Cancel"), this);
    auto* save = new QPushButton(tr("Save"), this);
    save->setObjectName("primary");
    save->setDefault(true);
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    layout->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, [this]() {
        const QString why = problem();
        if (why.isEmpty()) {
            accept();
            return;
        }
        m_why->setText(why);
        m_why->show();
    });

    if (seed.title.isEmpty())
        m_name->setFocus();
}

ReservedTime ReservedTimeDialog::chosen() const
{
    ReservedTime out = m_seed; // carries id, skipDates and taskLinks
    out.title        = m_name->text().trimmed();
    out.startMinutes = m_time->startMinutes();
    out.endMinutes   = m_time->endMinutes();
    out.repeat       = Task::Repeat(m_repeat->currentIndex());
    out.startDate    = m_startDate->date();
    out.endDate      = (out.repeat == Task::Repeat::None
                        || m_noEnd->isChecked())
                           ? QDate()
                           : m_endDate->date();
    out.weekdays.clear();
    if (out.repeat == Task::Repeat::Weekly)
        for (int i = 0; i < m_days.size(); ++i)
            if (m_days[i]->isChecked())
                out.weekdays.append(i + 1); // index + 1 is the Qt day number
    return out;
}

QString ReservedTimeDialog::problem() const
{
    // No rule of its own: reserved::problemWith is the judgement, and
    // AppData's doors ask the same function.
    return reserved::problemWith(chosen());
}

// ===========================================================================
// The sheet
// ===========================================================================

ReservedSheet::ReservedSheet(AppData* data, const QString& reservedId,
                             QDate date, int minuteTapped, QWidget* parent)
    : QDialog(parent)
    , m_data(data)
    , m_reservedId(reservedId)
    , m_date(date)
    , m_minute(minuteTapped)
{
    setWindowTitle(tr("Reserved"));
    setMinimumWidth(shell::onPhone() ? 0 : 360);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(8);

    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("reservedSheetTitle"));
    m_title->setWordWrap(true);
    m_title->setStyleSheet(QStringLiteral("font-size:16px; font-weight:700;"));
    layout->addWidget(m_title);

    m_when = new QLabel(this);
    m_when->setObjectName(QStringLiteral("reservedSheetWhen"));
    m_when->setWordWrap(true);
    m_when->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::inkSoft().name()));
    layout->addWidget(m_when);

    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("reservedSheetCount"));
    m_count->setWordWrap(true);
    layout->addWidget(m_count);

    m_rows = new QVBoxLayout;
    m_rows->setSpacing(4);
    layout->addLayout(m_rows);

    // ---- Link a task (RT-8) -----------------------------------------------
    // The block dialog's idea, on a line edit: a completer over open tasks,
    // each row carrying its id, so what is linked is a reference and never
    // the typed text.
    m_linkBox = new QLineEdit(this);
    m_linkBox->setObjectName(QStringLiteral("reservedLinkBox"));
    m_linkBox->setPlaceholderText(tr("Link a task: type to search"));
    m_openTasks = new QStandardItemModel(this);
    auto* completer = new QCompleter(m_openTasks, this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    m_linkBox->setCompleter(completer);
    connect(completer, qOverload<const QModelIndex&>(&QCompleter::activated),
            this, [this](const QModelIndex& index) {
        const QString taskId = index.data(Qt::UserRole).toString();
        m_data->linkTaskToReserved(m_reservedId, m_date, taskId);
        // Cleared on the next turn of the event loop: the completer writes
        // the picked title into the box AFTER this slot returns.
        QTimer::singleShot(0, m_linkBox, &QLineEdit::clear);
    });
    layout->addWidget(m_linkBox);

    // ---- the actions ------------------------------------------------------
    layout->addSpacing(6);
    const auto action = [this, layout](const QString& text, const char* name,
                                       const char* style,
                                       void (ReservedSheet::*signal)()) {
        auto* b = new QPushButton(text, this);
        b->setObjectName(QLatin1String(style));
        b->setProperty("sheetAction", QLatin1String(name));
        // accept() FIRST, then the signal: the page's answer may open the
        // next dialog, and it should not open under this one.
        connect(b, &QPushButton::clicked, this, [this, signal]() {
            accept();
            emit (this->*signal)();
        });
        layout->addWidget(b);
        return b;
    };
    action(tr("Plan a block here"), "plan", "primary",
           &ReservedSheet::planHereRequested);
    action(tr("Edit"), "edit", "quiet", &ReservedSheet::editRequested);
    action(tr("Free this day"), "free", "quiet",
           &ReservedSheet::freeDayRequested);
    action(tr("Delete"), "delete", "danger", &ReservedSheet::deleteRequested);

    connect(m_data, &AppData::changed, this, &ReservedSheet::refresh);
    refresh();
}

void ReservedSheet::refresh()
{
    const ReservedTime* r = m_data->reservedTimeById(m_reservedId);
    if (!r || !reserved::occursOn(*r, m_date)) {
        // Deleted, freed or edited away underneath us (a sync pull, say).
        // Asked for on the next turn of the loop: this can run inside the
        // constructor's caller or inside changed().
        QTimer::singleShot(0, this, &QDialog::reject);
        return;
    }

    m_title->setText(r->title);
    m_when->setText(tr("%1  ·  %2 to %3")
                        .arg(QLocale().toString(m_date,
                                                QStringLiteral("ddd MMM d")),
                             reserved::clock(r->startMinutes),
                             reserved::clock(r->endMinutes)));

    // Rows are rebuilt, not patched. hide() before deleteLater(): a widget
    // taken out of a layout keeps its parent and keeps painting until the
    // deferred delete runs.
    while (QLayoutItem* item = m_rows->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }

    const QVector<const Task*> linked =
        m_data->tasksLinkedTo(m_reservedId, m_date);
    int done = 0;
    int estimated = 0;
    QSet<QString> linkedIds;
    for (const Task* t : linked) {
        linkedIds.insert(t->id);
        done += t->done ? 1 : 0;
        if (!t->done)
            estimated += t->estimateMinutes;

        auto* row = new QWidget(this);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        auto* box = new QCheckBox(t->title, row);
        box->setProperty("linkedTaskId", t->id);
        box->setChecked(t->done);
        const QString taskId = t->id; // an id, never the pointer: the
                                      // container may reallocate
        // The PERSON ticks it. A link never ticks a task by itself (RT-8).
        connect(box, &QCheckBox::clicked, this, [this, taskId](bool on) {
            m_data->setTaskDone(taskId, on);
        });
        auto* unlink = new QPushButton(tr("Unlink"), row);
        unlink->setObjectName(QStringLiteral("quiet"));
        unlink->setProperty("unlinkTaskId", t->id);
        connect(unlink, &QPushButton::clicked, this, [this, taskId]() {
            m_data->unlinkTaskFromReserved(m_reservedId, m_date, taskId);
        });
        h->addWidget(box, 1);
        h->addWidget(unlink);
        m_rows->addWidget(row);
    }

    // C26 / C27: the count, and an honest line when the open tasks' sizes
    // add up to more than the hours hold.
    QStringList lines;
    if (!linked.isEmpty())
        lines << tr("%1 of %2 done").arg(done).arg(linked.size());
    const int span = r->endMinutes - r->startMinutes;
    if (estimated > span)
        lines << tr("%1 of tasks in %2")
                     .arg(minutesLabel(estimated), minutesLabel(span));
    m_count->setText(lines.join(QStringLiteral("  ·  ")));
    m_count->setVisible(!lines.isEmpty());

    // What may still be linked: open tasks not already on this day.
    m_openTasks->clear();
    for (const Task& t : m_data->tasks()) {
        if (t.done || t.archived || linkedIds.contains(t.id))
            continue;
        auto* item = new QStandardItem(t.title);
        item->setData(t.id, Qt::UserRole);
        m_openTasks->appendRow(item);
    }
}
