#pragma once
// ---------------------------------------------------------------------------
// The two surfaces of reserved time (design-addendum-reserved-time.md RT-5
// and RT-8; UI_SPEC.md section 8, C20 to C31).
//
//   ReservedForm       - the FORM's content: name, hours, repeat, dates.
//   ReservedTimeDialog - that form in a dialog of its own, for an edit.
//   ReservedSheet      - what a tap on the shading opens: that day's linked
//                        tasks, and the five actions.
//
// Both are glass. The form hands back a ReservedTime VALUE and the caller
// walks it through AppData's doors; the sheet reports each action as a
// signal and decides nothing. Neither is ever exec()'d (UX-3): the caller
// does `new` + WA_DeleteOnClose + open().
// ---------------------------------------------------------------------------

#include "ReservedTime.h"

#include <QDate>
#include <QDialog>
#include <QList>

class AppData;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QVBoxLayout;
class TimeRangeEdit;

// The form's CONTENT, as a widget (UI_SPEC.md section 9, C32 and C43 to
// C45). The plan pop-up shows it as its Reserved side; ReservedTimeDialog
// below wraps it for an edit. It is a widget and not a dialog because a
// dialog cannot be put inside another one: the switch has to change what
// the pop-up shows, without anything closing or opening.
class ReservedForm : public QWidget
{
    Q_OBJECT

public:
    // `seed.id` empty = a new reserved time. `known` feeds the reuse chips
    // (C22): one per distinct name-and-hours already in the planner, so the
    // second "Work" is one tap and not six fields.
    explicit ReservedForm(const ReservedTime& seed,
                          const QVector<ReservedTime>& known,
                          QWidget* parent = nullptr);

    // The form's answer. Carries the seed's id, skipDates and taskLinks.
    ReservedTime chosen() const;
    // The domain's own sentence about chosen(), or empty.
    QString problem() const;
    // Ask problem() and SAY it in the form. True when it may be saved.
    bool check();

    // The hours, so the pop-up can carry them across its switch.
    void setHours(int startMinutes, int endMinutes);
    int  startMinutes() const;
    int  endMinutes() const;

private:
    void syncRepeat();   // which rows the chosen repeat shows
    void syncDates();    // the date rows' text
    void pickDate(bool until);

    ReservedTime m_seed;
    QDate m_startDate;
    QDate m_endDate;     // invalid = no end
    QLineEdit*      m_name    = nullptr;
    TimeRangeEdit*  m_time    = nullptr;
    QList<QPushButton*> m_repeat; // index == int(Task::Repeat)
    QList<QPushButton*> m_days;   // index + 1 is the Qt day number
    QWidget*        m_daysRow = nullptr;
    QPushButton*    m_fromRow = nullptr;
    QPushButton*    m_untilRow  = nullptr;
    QPushButton*    m_untilClear = nullptr;
    QWidget*        m_untilHost = nullptr;
    QLabel*         m_why     = nullptr; // the refusal, in the form
};

class ReservedTimeDialog : public QDialog
{
    Q_OBJECT

public:
    // The form in a dialog of its own: what Edit opens. A bottom sheet on a
    // phone, with one Save button (C46); a dialog with Cancel and Save on a
    // desktop (D24).
    explicit ReservedTimeDialog(const ReservedTime& seed,
                                const QVector<ReservedTime>& known,
                                QWidget* parent = nullptr);

    ReservedTime chosen() const { return m_form->chosen(); }
    QString problem() const { return m_form->problem(); }

private:
    ReservedForm* m_form = nullptr;
};

class ReservedSheet : public QDialog
{
    Q_OBJECT

public:
    // One DAY of one reserved time. `minuteTapped` is where the shading was
    // tapped: "Plan a block here" seeds the picker with it.
    ReservedSheet(AppData* data, const QString& reservedId, QDate date,
                  int minuteTapped, QWidget* parent = nullptr);

    QString reservedId() const { return m_reservedId; }
    QDate   date() const { return m_date; }
    int     minuteTapped() const { return m_minute; }

signals:
    // Each closes the sheet first; the page does the work.
    void planHereRequested();
    void editRequested();
    void freeDayRequested();
    void deleteRequested();

private:
    void refresh(); // rebuilt from the data on every changed()

    AppData* m_data = nullptr;
    QString  m_reservedId;
    QDate    m_date;
    int      m_minute = 0;

    QLabel*      m_title   = nullptr;
    QLabel*      m_when    = nullptr;
    QLabel*      m_count   = nullptr; // "2 of 3", and the over-fill line
    QVBoxLayout* m_rows    = nullptr; // one row per linked task
    QLineEdit*   m_linkBox = nullptr; // "Link a task": search open tasks
    class QStandardItemModel* m_openTasks = nullptr;
};
