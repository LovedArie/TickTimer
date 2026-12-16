#include "ReservedTimeDialog.h"

#include "AppData.h"
#include "ChoiceList.h"
#include "Theme.h"
#include "TimeRangeEdit.h"
#include "Widgets.h" // shell::onPhone, minutesLabel
#include "ResponsiveWatcher.h"

#include <QCalendarWidget>
#include <QCheckBox>
#include <QCompleter>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QScroller>
#include <QSet>
#include <QStandardItemModel>
#include <QTimer>
#include <QVBoxLayout>

// ===========================================================================
// The form
// ===========================================================================

ReservedForm::ReservedForm(const ReservedTime& seed,
                           const QVector<ReservedTime>& known,
                           QWidget* parent)
    : QWidget(parent)
    , m_seed(seed)
    , m_startDate(seed.startDate.isValid() ? seed.startDate
                                           : QDate::currentDate())
    , m_endDate(seed.endDate)
{
    const bool phone = shell::onPhone();

    // C34: 12 between groups. Rows inside a group sit in their own layout
    // with 8. No stretch anywhere: a shorter form makes a shorter sheet.
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    // ---- C22: reuse chips, one line that scrolls sideways (C43) -----------
    // Derived from what is already reserved, never a stored list of
    // "templates": one chip per distinct name-and-hours. Only on a NEW
    // reserved time - an edit already has its name and hours.
    if (seed.id.isEmpty()) {
        auto* strip = new QWidget(this);
        auto* chips = new QHBoxLayout(strip);
        chips->setContentsMargins(0, 0, 0, 0);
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
                strip);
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
        if (shown > 0) {
            auto* host = new QScrollArea(this);
            host->setWidget(strip);
            host->setWidgetResizable(true);
            host->setFrameShape(QFrame::NoFrame);
            host->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            host->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            // setWidget() turns on the child's autoFillBackground.
            strip->setAutoFillBackground(false);
            host->viewport()->setAutoFillBackground(false);
            // A scroll area's height hint is a guess; pin it to its row.
            host->setFixedHeight(strip->sizeHint().height());
            QScroller::grabGesture(host->viewport(), QScroller::TouchGesture);
            layout->addWidget(host);
        } else {
            // hide() before deleteLater(): it has a parent, so until the
            // deferred delete runs it would paint at (0,0).
            strip->hide();
            strip->deleteLater();
        }
    }

    // ---- name ---------------------------------------------------------------
    m_name = new QLineEdit(seed.title, this);
    m_name->setObjectName(QStringLiteral("reservedName"));
    m_name->setPlaceholderText(tr("Name, like Work"));
    layout->addWidget(m_name);

    // ---- hours (C37 to C39) -------------------------------------------------
    m_time = new TimeRangeEdit(TimeRangeEdit::Look::Tiles, this);
    m_time->setFieldNames(QStringLiteral("reservedStartTime"),
                          QStringLiteral("reservedEndTime"));
    m_time->setRange(seed.endMinutes > seed.startMinutes ? seed.startMinutes
                                                         : 9 * 60,
                     seed.endMinutes > seed.startMinutes ? seed.endMinutes
                                                         : 17 * 60);
    layout->addWidget(m_time);

    // ---- repeat: five chips (C44) -------------------------------------------
    auto* repeatGroup = new QVBoxLayout;
    repeatGroup->setSpacing(8);
    auto* repeatRow = new QHBoxLayout;
    repeatRow->setSpacing(4);
    const QString repeatNames[] = {tr("Once"), tr("Daily"), tr("Weekly"),
                                   tr("Monthly"), tr("Yearly")};
    for (int i = 0; i < 5; ++i) { // index == int(Task::Repeat)
        auto* chip = new QPushButton(repeatNames[i], this);
        chip->setObjectName(QStringLiteral("reservedRepeat%1").arg(i));
        chip->setProperty("choice", true);
        chip->setCheckable(true);
        chip->setChecked(i == int(seed.repeat));
        chip->setCursor(Qt::PointingHandCursor);
        chip->setMinimumHeight(phone ? 44 : 30);
        // Exactly one is chosen, and clicking the chosen one keeps it.
        connect(chip, &QPushButton::clicked, this, [this, i]() {
            for (int k = 0; k < m_repeat.size(); ++k)
                m_repeat[k]->setChecked(k == i);
            syncRepeat();
        });
        m_repeat.append(chip);
        shareRowWidth(chip);
        repeatRow->addWidget(chip, 1);
    }
    repeatGroup->addLayout(repeatRow);

    m_daysRow = new QWidget(this);
    auto* daysLayout = new QHBoxLayout(m_daysRow);
    daysLayout->setContentsMargins(0, 0, 0, 0);
    daysLayout->setSpacing(4);
    const QLocale loc;
    const QList<int> seeded = recur::effectiveWeekdays(seed.rule());
    for (int day = 1; day <= 7; ++day) {
        // Two letters: seven of them share a 360 screen, and "Mon" does not.
        auto* box = new QPushButton(
            loc.dayName(day, QLocale::ShortFormat).left(2), m_daysRow);
        box->setObjectName(QStringLiteral("reservedDay%1").arg(day));
        box->setProperty("choice", true);
        box->setCheckable(true);
        box->setChecked(seeded.contains(day));
        box->setCursor(Qt::PointingHandCursor);
        box->setMinimumHeight(phone ? 48 : 30);
        m_days.append(box);
        shareRowWidth(box);
        daysLayout->addWidget(box, 1);
    }
    repeatGroup->addWidget(m_daysRow);
    layout->addLayout(repeatGroup);

    // ---- the date line (C45) ------------------------------------------------
    auto* dates = new QVBoxLayout;
    dates->setSpacing(8);
    m_fromRow = new QPushButton(this);
    m_fromRow->setObjectName(QStringLiteral("reservedFromRow"));
    m_fromRow->setProperty("dateRow", true);
    m_fromRow->setCursor(Qt::PointingHandCursor);
    m_fromRow->setMinimumHeight(phone ? 48 : 32);
    connect(m_fromRow, &QPushButton::clicked, this,
            [this]() { pickDate(false); });
    dates->addWidget(m_fromRow);

    m_untilHost = new QWidget(this);
    auto* untilLayout = new QHBoxLayout(m_untilHost);
    untilLayout->setContentsMargins(0, 0, 0, 0);
    untilLayout->setSpacing(6);
    m_untilRow = new QPushButton(m_untilHost);
    m_untilRow->setObjectName(QStringLiteral("reservedUntilRow"));
    m_untilRow->setProperty("dateRow", true);
    m_untilRow->setCursor(Qt::PointingHandCursor);
    m_untilRow->setMinimumHeight(phone ? 48 : 32);
    connect(m_untilRow, &QPushButton::clicked, this,
            [this]() { pickDate(true); });
    // U+00D7: a mark the phone is known to draw.
    m_untilClear = new QPushButton(QString(QChar(0x00D7)), m_untilHost);
    m_untilClear->setObjectName(QStringLiteral("reservedUntilClear"));
    m_untilClear->setProperty("dateRow", true);
    m_untilClear->setToolTip(tr("No end date"));
    m_untilClear->setCursor(Qt::PointingHandCursor);
    m_untilClear->setFixedWidth(phone ? 48 : 32);
    m_untilClear->setMinimumHeight(phone ? 48 : 32);
    connect(m_untilClear, &QPushButton::clicked, this, [this]() {
        m_endDate = QDate();
        syncDates();
    });
    shareRowWidth(m_fromRow);
    shareRowWidth(m_untilRow);
    untilLayout->addWidget(m_untilRow, 1);
    untilLayout->addWidget(m_untilClear);
    dates->addWidget(m_untilHost);
    layout->addLayout(dates);

    // The refusal is said HERE, in the domain's own words, and not in a
    // message box stacked on a dialog.
    m_why = new QLabel(this);
    m_why->setObjectName(QStringLiteral("reservedWhy"));
    m_why->setWordWrap(true);
    m_why->hide();
    layout->addWidget(m_why);

    // This widget's own sheet. The property selectors keep it to the chips
    // and rows made here; the hours control brings its own.
    setStyleSheet(theme::choiceChips() + QStringLiteral(
        "QPushButton[dateRow=\"true\"] { background:#FFFFFF;"
        "  border:1px solid %1; border-radius:9px; padding:4px 12px;"
        "  text-align:left; font-weight:600; }"
        "QPushButton#reservedUntilClear { padding:4px 0; text-align:center;"
        "  color:%2; }"
        "QLabel#reservedWhy { color:%3; }")
        .arg(theme::line().name(), theme::inkSoft().name(),
             theme::danger().name()));

    syncRepeat();
}

void ReservedForm::syncRepeat()
{
    // The day buttons belong to Weekly, and "until" to a rule that repeats:
    // a single dated day has neither.
    const Task::Repeat repeat = chosen().repeat;
    m_daysRow->setVisible(repeat == Task::Repeat::Weekly);
    m_untilHost->setVisible(repeat != Task::Repeat::None);
    syncDates();
}

void ReservedForm::syncDates()
{
    const QLocale loc;
    const QString day =
        loc.toString(m_startDate, QStringLiteral("ddd d MMM yyyy"));
    const bool repeats = chosen().repeat != Task::Repeat::None;
    m_fromRow->setText(repeats ? tr("From  %1").arg(day)
                               : tr("On  %1").arg(day));
    m_untilRow->setText(
        m_endDate.isValid()
            ? tr("Until  %1").arg(
                  loc.toString(m_endDate, QStringLiteral("ddd d MMM yyyy")))
            : tr("Until  no end"));
    m_untilClear->setVisible(m_endDate.isValid());
}

void ReservedForm::pickDate(bool until)
{
    // A calendar in a small dialog of its own. open(), never exec() (UX-3):
    // this function returns at once and the answer arrives in the lambda,
    // which is why the lambda copies `until` and reaches the dialog through
    // the pointer Qt keeps valid for as long as the connection lives.
    auto* dialog = new QDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(until ? tr("Until") : tr("Date"));
    dialog->setProperty("compactFit", "card");
    auto* column = new QVBoxLayout(dialog);
    auto* calendar = new QCalendarWidget(dialog);
    calendar->setObjectName(QStringLiteral("reservedCalendar"));
    calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    calendar->setSelectedDate(
        until ? (m_endDate.isValid() ? m_endDate : m_startDate.addMonths(4))
              : m_startDate);
    if (until)
        calendar->setMinimumDate(m_startDate);
    column->addWidget(calendar);
    auto* buttons = new QHBoxLayout;
    auto* cancel = new QPushButton(tr("Cancel"), dialog);
    auto* ok = new QPushButton(tr("OK"), dialog);
    ok->setObjectName(QStringLiteral("primary"));
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    column->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
    connect(ok, &QPushButton::clicked, dialog, &QDialog::accept);
    connect(dialog, &QDialog::accepted, this, [this, calendar, until]() {
        if (until) {
            m_endDate = calendar->selectedDate();
        } else {
            m_startDate = calendar->selectedDate();
            if (m_endDate.isValid() && m_endDate < m_startDate)
                m_endDate = QDate(); // an end before the start is no end
        }
        syncDates();
    });
    responsive::openAfterKeyboard(dialog);
}

ReservedTime ReservedForm::chosen() const
{
    ReservedTime out = m_seed; // carries id, skipDates and taskLinks
    out.title        = m_name->text().trimmed();
    out.startMinutes = m_time->startMinutes();
    out.endMinutes   = m_time->endMinutes();
    out.repeat       = Task::Repeat::None;
    for (int i = 0; i < m_repeat.size(); ++i)
        if (m_repeat[i]->isChecked())
            out.repeat = Task::Repeat(i);
    out.startDate    = m_startDate;
    out.endDate      = out.repeat == Task::Repeat::None ? QDate() : m_endDate;
    out.weekdays.clear();
    if (out.repeat == Task::Repeat::Weekly)
        for (int i = 0; i < m_days.size(); ++i)
            if (m_days[i]->isChecked())
                out.weekdays.append(i + 1); // index + 1 is the Qt day number
    return out;
}

QString ReservedForm::problem() const
{
    // No rule of its own: reserved::problemWith is the judgement, and
    // AppData's doors ask the same function.
    return reserved::problemWith(chosen());
}

bool ReservedForm::check()
{
    const QString why = problem();
    m_why->setText(why);
    m_why->setVisible(!why.isEmpty());
    return why.isEmpty();
}

void ReservedForm::setHours(int startMinutes, int endMinutes)
{
    m_time->setRange(startMinutes, endMinutes);
}

int ReservedForm::startMinutes() const { return m_time->startMinutes(); }
int ReservedForm::endMinutes() const { return m_time->endMinutes(); }

// ---------------------------------------------------------------------------

ReservedTimeDialog::ReservedTimeDialog(const ReservedTime& seed,
                                       const QVector<ReservedTime>& known,
                                       QWidget* parent)
    : QDialog(parent)
{
    const bool phone = shell::onPhone();
    setWindowTitle(seed.id.isEmpty() ? tr("Reserve time")
                                     : tr("Edit reserved time"));
    setMinimumWidth(phone ? 0 : 380);
    makeBottomSheet(this); // C33; nothing on a desktop

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(12);

    // C35: one line, the title and the close mark.
    auto* header = new QHBoxLayout;
    auto* title = new QLabel(windowTitle(), this);
    title->setObjectName(QStringLiteral("h2"));
    header->addWidget(title, 1);
    if (phone) {
        auto* close = new QPushButton(QString(QChar(0x00D7)), this);
        close->setObjectName(QStringLiteral("pickClose"));
        close->setFixedSize(32, 32);
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        header->addWidget(close);
    }
    layout->addLayout(header);

    m_form = new ReservedForm(seed, known, this);
    if (phone) {
        // The keyboard takes half the room; the form scrolls above it.
        auto* scroll = new FitScrollArea(this);
        scroll->setWidget(m_form);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_form->setAutoFillBackground(false);
        scroll->viewport()->setAutoFillBackground(false);
        makeTouchScrollable(scroll);
        layout->addWidget(scroll, 1);
    } else {
        layout->addWidget(m_form);
    }

    auto* buttons = new QHBoxLayout;
    auto* save = new QPushButton(tr("Save"), this);
    save->setObjectName("primary");
    save->setDefault(true);
    if (phone) {
        // C46: one button. The close mark, Back and the chevron cancel.
        save->setMinimumHeight(48);
        buttons->addWidget(save, 1);
    } else {
        auto* cancel = new QPushButton(tr("Cancel"), this);
        cancel->setObjectName(QStringLiteral("reservedCancel"));
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        buttons->addStretch(1);
        buttons->addWidget(cancel);
        buttons->addWidget(save);
    }
    layout->addLayout(buttons);

    connect(save, &QPushButton::clicked, this, [this]() {
        if (m_form->check())
            accept();
    });

    // C47: no keyboard on opening a sheet. A desktop has none to raise.
    if (!phone && seed.title.isEmpty())
        m_form->findChild<QLineEdit*>(QStringLiteral("reservedName"))
            ->setFocus();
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
    const bool phone = shell::onPhone();
    setWindowTitle(tr("Reserved"));
    setMinimumWidth(phone ? 0 : 360);
    makeBottomSheet(this); // C48: the same sheet as the plan pop-up

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout;
    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("reservedSheetTitle"));
    m_title->setWordWrap(true);
    m_title->setStyleSheet(QStringLiteral("font-size:16px; font-weight:700;"));
    header->addWidget(m_title, 1);
    if (phone) {
        auto* close = new QPushButton(QString(QChar(0x00D7)), this);
        close->setObjectName(QStringLiteral("pickClose"));
        close->setFixedSize(32, 32);
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        header->addWidget(close, 0, Qt::AlignTop);
    }
    layout->addLayout(header);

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
    if (phone) {
        // A41: suggestions are a window that opens while text is typed, and
        // on Android that ends the app. The full list is the same question.
        auto* link = new QPushButton(tr("Link a task"), this);
        link->setObjectName(QStringLiteral("reservedLinkBtn"));
        link->setMinimumHeight(48);
        connect(link, &QPushButton::clicked, this, [this]() {
            choices::openScreen(this, m_data, tr("Choose a task"),
                                choices::Kinds::TasksOnly,
                                [this](const QString& id, bool) {
                m_data->linkTaskToReserved(m_reservedId, m_date, id);
            });
        });
        layout->addWidget(link);
    } else {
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
    }

    // ---- the actions ------------------------------------------------------
    // C48: the one thing most taps are for is the full-width button; the
    // three quieter actions share one row under it.
    layout->addSpacing(4);
    auto* quietRow = new QHBoxLayout;
    quietRow->setSpacing(8);
    const auto action = [this, phone](const QString& text, const char* name,
                                      const char* style,
                                      void (ReservedSheet::*signal)()) {
        auto* b = new QPushButton(text, this);
        b->setObjectName(QLatin1String(style));
        b->setProperty("sheetAction", QLatin1String(name));
        if (phone)
            b->setMinimumHeight(48);
        // accept() FIRST, then the signal: the page's answer may open the
        // next dialog, and it should not open under this one.
        connect(b, &QPushButton::clicked, this, [this, signal]() {
            accept();
            emit (this->*signal)();
        });
        return b;
    };
    layout->addWidget(action(tr("Plan a block here"), "plan", "primary",
                             &ReservedSheet::planHereRequested));
    quietRow->addWidget(
        action(tr("Edit"), "edit", "quiet", &ReservedSheet::editRequested), 1);
    quietRow->addWidget(action(tr("Free this day"), "free", "quiet",
                               &ReservedSheet::freeDayRequested), 1);
    quietRow->addWidget(action(tr("Delete"), "delete", "quiet",
                               &ReservedSheet::deleteRequested), 1);
    layout->addLayout(quietRow);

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
    if (!m_openTasks)
        return; // the phone's list screen reads the planner itself
    m_openTasks->clear();
    for (const Task& t : m_data->tasks()) {
        if (t.done || t.archived || linkedIds.contains(t.id))
            continue;
        auto* item = new QStandardItem(t.title);
        item->setData(t.id, Qt::UserRole);
        m_openTasks->appendRow(item);
    }
}
