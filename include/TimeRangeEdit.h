#pragma once
// ---------------------------------------------------------------------------
// TimeRangeEdit — "from when to when", as one control
// (design-addendum-reserved-time.md, EM-5).
//
// WHY IT EXISTS. Four dialogs ask the same question: the schedule editor, the
// block picker, the block's own dialog and the reserved-time form. The
// schedule editor answered it first, with two bare QTimeEdits and a private
// conversion, and got one case wrong: 00:00 in the END field read as minute
// 0, so a rule could never end at midnight - the domain refused it as "end
// before start". The second copy of that conversion was about to be written
// three more times.
//
// WHAT IT OWNS, so no caller has to:
//   - the unit. It speaks minutes after midnight, the domain's unit (Event.h
//     explains why: QTime cannot say 24:00). No caller converts.
//   - midnight. 00:00 in the END field means 1440, the end of the day.
//   - its own feedback loop. setRange() does not announce rangeChanged().
//
// It decides nothing. Whether 13:30 to 06:15 is a legal block is the domain's
// answer (daylay::problemWith, recur::problemWith); this reports what was
// typed, exactly.
// ---------------------------------------------------------------------------

#include <QWidget>

class QTimeEdit;

class TimeRangeEdit : public QWidget
{
    Q_OBJECT

public:
    explicit TimeRangeEdit(QWidget* parent = nullptr);

    // Minutes after midnight. An `endMinutes` of 1440 shows as 00:00.
    // Silent: a caller that seeds the control is not the user editing it.
    void setRange(int startMinutes, int endMinutes);
    int  startMinutes() const;
    int  endMinutes() const; // 00:00 reads as 1440

    // The two fields' object names, for tests and style sheets. The schedule
    // editor's were "scheduleStartTime" / "scheduleEndTime" before this
    // widget existed, and they still are.
    void setFieldNames(const QString& start, const QString& end);

signals:
    // The user changed either field. Never emitted by setRange().
    void rangeChanged();
    // The user is DONE with a field: Enter, or the focus left it. A dialog
    // that writes on every change would resize a block once per keystroke
    // ("0", "06", "06:1"...), so the block's own dialog listens to this.
    void editingFinished();

private:
    QTimeEdit* m_start = nullptr;
    QTimeEdit* m_end   = nullptr;
    bool m_updatingUi = false; // setRange() in progress: stay quiet
};
