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
// TWO LOOKS, ONE SET OF RULES (UI_SPEC.md section 9, C37 to C39). `Fields`
// is the pair of small time fields the schedule editor and the block's own
// dialog use. `Tiles` is what the plan pop-up shows: two large tiles, the
// length under them, and four step buttons that act on the tile last
// touched. The unit, midnight and the quiet setRange() are the same code in
// both, which is why this is one class with a look and not two classes.
//
// On a phone the FIRST TAP on a tile opens a number pad drawn in this
// widget, in place of the step buttons (C38, amended). The tile's field
// never takes the focus there, so the phone's own keyboard never opens: it
// took half the screen and squeezed the sheet to a strip. Which digits make
// which time is TimePad.h's answer, not this class's.
//
// It decides nothing. Whether 13:30 to 06:15 is a legal block is the domain's
// answer (daylay::problemWith, recur::problemWith); this reports what was
// typed, exactly.
// ---------------------------------------------------------------------------

#include <QWidget>

class QFrame;
class QLabel;
class QTimeEdit;

class TimeRangeEdit : public QWidget
{
    Q_OBJECT

public:
    enum class Look { Fields, Tiles };

    explicit TimeRangeEdit(QWidget* parent = nullptr); // Look::Fields
    explicit TimeRangeEdit(Look look, QWidget* parent = nullptr);

    // Tiles only. Move the selected tile by `minutes` (negative goes back),
    // exactly as a step button does: announced like the user's own edit.
    void stepSelected(int minutes);
    // Tiles only. 0 is From, 1 is To.
    void selectTile(int which);
    int  selectedTile() const { return m_selected; }

    // Tiles only: the number pad (C38). A tap on a tile opens it on a
    // phone; these are the same doors, for the keys and for tests.
    bool padOpen() const;
    void openPad();
    void closePad();          // "Done": the step buttons return
    void padDigit(int digit); // ignored when it cannot make a time
    void padErase();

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

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void buildFields();
    void buildTiles();
    void wire();
    void refreshLength();
    void paintSelection();
    void buildPad();
    int  selectedMinutes() const;
    void setSelectedMinutes(int minutes);

    Look m_look = Look::Fields;
    int  m_selected = 1;            // To: the end is what people adjust first
    QWidget* m_stepRow = nullptr;   // the four step buttons
    QWidget* m_pad = nullptr;       // the number pad that replaces them
    QString m_digits;               // typed on the pad so far
    int  m_before = 0;              // the tile's value when typing began
    QFrame* m_tiles[2] = {nullptr, nullptr};
    QLabel* m_length = nullptr;     // "7 h 15 min"
    QTimeEdit* m_start = nullptr;
    QTimeEdit* m_end   = nullptr;
    bool m_updatingUi = false; // setRange() in progress: stay quiet
};
