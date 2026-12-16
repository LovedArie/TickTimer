#pragma once
// ---------------------------------------------------------------------------
// PickActivityDialog — "What are you doing at 9:00 AM?"
//
// UC1, steps 1–2: the user has chosen a time (the clicked slot); here they
// indicate the activity and how long, then a click on an activity confirms —
// one tap fewer than a select-then-OK dance, exactly like the validated
// prototype.
//
// HOW LONG, since design-addendum-reserved-time.md (EM-5): two time fields,
// seeded with the tapped slot and one hour, so 06:15 to 13:30 can be typed.
// The duration pills (30m to 2h) stay as shortcuts that set the END field.
// They were the only way to say how long until then, and capped a new block
// at two hours - a limit no door in the domain ever had (EM-2).
//
// v30.7 AMENDS THAT, for the one path it did not cover. "A click confirms"
// is true of the LIST and was never true of the text field: typing your own
// block was bound to Enter, and the only place that was written down was the
// field's placeholder, which disappears as soon as you type. On a phone,
// with no Enter key, the path was not merely hidden but closed. So the
// no-OK-button rule keeps its scope — picking still confirms in one tap —
// and the typed path gets the explicit button it always needed.
//
// REDRAWN, UI_SPEC.md section 9 (C32 to C49). One surface with two sides.
// The Block / Reserved switch changes the content in place: the reserve
// form is a widget shown here (ReservedForm), not a second dialog opened
// after this one closes. On a phone the whole thing is a bottom sheet and
// one full-width button sits at the bottom. On a desktop it stays a dialog
// with the full list.
//
// THE PHONE SELECTS, THEN PLANS (UI_SPEC C41, C42, amended 2026-12-15). The
// suggestions are chips: the most recently planned, on two lines at most,
// and a last chip, "All", that opens the full list as a screen of its own.
// A tap on a chip, or on a row of that screen, only SELECTS. Plan it is the
// one act that plans. "A click confirms" is still true of the desktop's
// list and of nothing on a phone.
//
// Note the dialog only COLLECTS the answer (chosenActivityId/Minutes); the
// caller performs the actual AppData::addEvent. Dialogs that mutate data
// behind their caller's back are a debugging nightmare — keep them as pure
// questions.
// ---------------------------------------------------------------------------

#include "ReservedTime.h"

#include <QDate>
#include <QDialog>
#include <QVector>

class AppData;
class ChoiceList;
class QLineEdit;
class QPushButton;

class PickActivityDialog : public QDialog
{
    Q_OBJECT

public:
    PickActivityDialog(const AppData* data, QDate date, int slotIndex,
                       QWidget* parent = nullptr);

    // A block can now BE three things (block-labels addendum), so the dialog
    // answers with a KIND plus the matching id/text — a tiny tagged result.
    // The caller switches on the kind; it never has to guess from which
    // fields happen to be empty.
    // Reserved (RT-5, UI_SPEC C20, C32): the person flipped the switch to
    // "Reserved", filled the form and pressed Save. chosenReserved() is the
    // answer; the caller walks it through AppData::addReservedTime.
    enum class Kind { None, Activity, Task, AdHoc, Reserved };

    // Show the Block / Reserved switch. OFF by default: the Compare dialog
    // hosts this picker too, and it plans on a borrowed view of the day.
    void setOffersReserved(bool on);

    // Valid only after exec() returned QDialog::Accepted.
    Kind    chosenKind() const { return m_kind; }
    QString chosenActivityId() const { return m_activityId; }
    QString chosenTaskId() const { return m_taskId; }
    // The text field's content, trimmed. For AdHoc it IS the block; for
    // Activity it rides along as the optional label painted on the block.
    QString enteredTitle() const;
    int     chosenStartMinutes() const;
    int     chosenEndMinutes() const;
    // Kind::Reserved only: a new reserved time (its id is empty).
    ReservedTime chosenReserved() const;

    // Which side is showing. Public so a test can flip it as a tap does.
    bool onReservedSide() const { return m_reserved; }
    void showSide(bool reserved);

    // Phone (C41): what is selected and not yet planned. Empty: nothing.
    QString selectedId() const { return m_pickedId; }

private:
    int  maxFreeSlots() const; // unclaimed rows from the clicked one, max 4
    void refreshNotices();     // the pills' checks and the reserved line
    void buildDurationPills(QWidget* host);
    // Phone (C41): the chips under the field. The selected one first, then
    // the most recently planned, or the matches while something is typed.
    void buildChips();
    // Phone: select this one (a second call with the same id unselects).
    void togglePicked(const QString& id, bool isTask);
    void refreshPlanButton();
    // Phone (C42): the full list, as a screen of its own.
    void openFullList();
    // The Plan it button, and Enter in the field: the selected chip if
    // there is one, what is typed otherwise.
    void confirm();
    // The desktop's list: one click chooses AND plans.
    void planChosen(const QString& id, bool isTask);
    // "Plan what I typed, as its own block." It was Enter alone until
    // v30.7, which a phone has no key for.
    void confirmAdHoc();

    const AppData* m_data;
    QDate m_date;
    int   m_slotIndex;
    int   m_durationSlots = 2; // default 1h, like the prototype
    Kind    m_kind = Kind::None;
    QString m_activityId;
    QString m_taskId;

    QLineEdit*   m_titleEdit = nullptr;
    // Enabled only while the field has something in it, so the affordance
    // teaches the rule instead of failing silently the way Enter did.
    QPushButton* m_planBtn = nullptr;
    ChoiceList*  m_list  = nullptr;            // desktop only (D24)
    QWidget*     m_chips = nullptr;            // phone only (C41)
    QString m_pickedId;                        // phone: the selected chip
    bool    m_pickedIsTask = false;
    QVector<QPushButton*> m_pills;
    class TimeRangeEdit* m_time = nullptr;     // EM-5
    class QLabel*  m_reservedLine = nullptr;   // C28
    class QWidget* m_kindSwitch   = nullptr;   // C20, C36: Block / Reserved
    class QPushButton* m_blockSeg    = nullptr;
    class QPushButton* m_reservedSeg = nullptr;
    QWidget* m_blockSide = nullptr;            // C40
    class ReservedForm* m_reservedSide = nullptr; // C43
    QWidget* m_reservedButtons = nullptr;      // Save (and Cancel on a desktop)
    bool m_reserved = false;                   // which side is showing
};
