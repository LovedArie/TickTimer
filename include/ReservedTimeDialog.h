#pragma once
// ---------------------------------------------------------------------------
// The two surfaces of reserved time (design-addendum-reserved-time.md RT-5
// and RT-8; UI_SPEC.md section 8, C20 to C31).
//
//   ReservedTimeDialog - the FORM: name, from-to, repeats, days, until.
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
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QVBoxLayout;
class TimeRangeEdit;

class ReservedTimeDialog : public QDialog
{
    Q_OBJECT

public:
    // `seed.id` empty = a new reserved time. `known` feeds the reuse chips
    // (C22): one per distinct name-and-hours already in the planner, so the
    // second "Work" is one tap and not six fields.
    explicit ReservedTimeDialog(const ReservedTime& seed,
                                const QVector<ReservedTime>& known,
                                QWidget* parent = nullptr);

    // The form's answer. Carries the seed's id, skipDates and taskLinks.
    ReservedTime chosen() const;
    // The domain's own sentence about chosen(), or empty. Save accepts
    // only when this is empty, and shows it in the form when it is not.
    QString problem() const;

private:
    ReservedTime m_seed;
    QLineEdit*      m_name      = nullptr;
    TimeRangeEdit*  m_time      = nullptr;
    QComboBox*      m_repeat    = nullptr;
    QList<QCheckBox*> m_days;
    QWidget*        m_daysRow   = nullptr;
    QDateEdit*      m_startDate = nullptr;
    QCheckBox*      m_noEnd     = nullptr;
    QDateEdit*      m_endDate   = nullptr;
    QLabel*         m_why       = nullptr; // the refusal, in the form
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
