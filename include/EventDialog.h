#pragma once
// ---------------------------------------------------------------------------
// EventDialog — the card that opens when you click a planned block:
// reschedule buttons, the plan-vs-actual bar, the Focus/Break/Stop
// controls (UC2's user-facing face), a note field, and delete.
//
// The dialog is a THIN shell: every button forwards to AppData or
// TrackerService and then the dialog re-reads reality in refresh().
// It holds no truth of its own — so it can never disagree with the data.
//
// Closing the dialog does NOT stop the timer (deliberately): TrackerService
// is owned by MainWindow and outlives any window. You close the card, go
// live your block, and the mini bar keeps growing on the agenda.
// ---------------------------------------------------------------------------

#include "Task.h" // Task::Repeat — applyRepeatChoice speaks the app-wide
                  // recurrence vocabulary, not one of its own
#include "OccurrenceScope.h" // occurrence::Removal — what a delete took

#include <QDialog>
#include <QVBoxLayout>
#include <optional>

class AppData;
class TrackerService;
class QLabel;
class QComboBox;
class QTimeEdit;
class QPlainTextEdit;
class QPushButton;
class PvaBar;

class EventDialog : public QDialog
{
    Q_OBJECT

public:
    EventDialog(AppData* data, TrackerService* tracker,
                const QString& eventId, QWidget* parent = nullptr);

    // A third way for exec() to come back (31.2.0, §M.8): "I want to put this
    // block somewhere else." The dialog does not move anything itself - moving
    // mode belongs to the page, which cannot act while a modal dialog is up,
    // so the answer travels out as a result code and the page acts after
    // exec() returns. Accepted is 1, so this is 2.
    enum Result { MoveOrSwap = QDialog::Accepted + 1 };

    // Show the "Move or swap…" button. OFF by default: CompareDialog hosts
    // this dialog too, and there is no moving mode there - a button that did
    // nothing would be worse than no button.
    void setOffersMove(bool on);

    // What "Delete this block" removed, if it was pressed and answered
    // (31.3.0, §O.6 revised): the page reads this after exec() and offers
    // the Undo bar. The dialog cannot offer it itself - the bar belongs to
    // the window and outlives this modal - and the result code cannot carry
    // it, because refresh() has already reject()ed the dialog by the time
    // the delete returns.
    const std::optional<occurrence::Removal>& removal() const { return m_removal; }

private slots:
    void refresh();       // re-read the event and repaint everything
    void moveBySlots(int deltaSlots);
    void saveNote();
    void saveTitle();     // the label painted on the block
    void linkTaskFromCompleter(const class QModelIndex& index);
    void unlinkTask();
    void deleteEvent();

private:
    void rebuildSegmentList(); // the tracked-time editor rows (item 2)
    // v31 — "repeat this block" as one domain action: create, edit or stop
    // the Schedule behind it. A named method rather than a lambda inside the
    // connect, because it branches three ways on what already exists and a
    // control panel should not hide that in a signal wiring.
    void applyRepeatChoice(Task::Repeat repeat);

    AppData*        m_data;
    TrackerService* m_tracker;
    QString m_eventId;

    QLabel* m_swatch      = nullptr;
    QLabel* m_title       = nullptr;
    QLabel* m_plannedLine = nullptr;
    QLabel* m_stateLabel  = nullptr;
    QLabel* m_legend      = nullptr;
    PvaBar* m_pva         = nullptr;
    class LabelEdit* m_titleEdit = nullptr; // multiline label shown ON the block
    QLabel*      m_taskLine  = nullptr;     // "Linked task: Lab 4 · due Aug 8"
    QPushButton* m_unlinkBtn = nullptr;
    QPlainTextEdit* m_note = nullptr;

    // Tracked-time editor (item 2): the segments list rebuilt on refresh,
    // plus the add-a-fact row. The VBox is a member so rebuilds can empty it.
    QVBoxLayout* m_segList   = nullptr;
    int          m_renderedSegments = -1; // -1 = never rendered -> first
                                          // refresh always builds the rows
    QComboBox*   m_segKind   = nullptr;
    QTimeEdit*   m_segStart  = nullptr;
    QTimeEdit*   m_segEnd    = nullptr;
    QPushButton* m_focusBtn = nullptr;
    QPushButton* m_breakBtn = nullptr;
    QPushButton* m_distractedBtn = nullptr;
    QPushButton* m_stopBtn  = nullptr;
    QPushButton* m_moveOrSwapBtn = nullptr; // hidden unless a page offers it
    QComboBox*   m_repeatCombo   = nullptr; // a member so a cancelled "does
                                            // not repeat" can be put back
    std::optional<occurrence::Removal> m_removal; // set by deleteEvent
    QVector<QPushButton*> m_moveButtons; // ▲1h ▲30m 30m▼ 1h▼
    bool m_updatingUi = false; // guards against signal feedback loops
};

// The wide plan-vs-actual bar: focused + break time filling the planned
// duration. Untracked time stays visible as empty track — an honest gap,
// not an accusation.
class PvaBar : public QWidget
{
public:
    explicit PvaBar(QWidget* parent = nullptr);
    void setValues(qint64 focusSecs, qint64 breakSecs, qint64 distractedSecs,
                   qint64 plannedSecs);

protected:
    void paintEvent(QPaintEvent* event) override;
    QSize sizeHint() const override { return {320, 20}; }

private:
    qint64 m_focus = 0, m_break = 0, m_distracted = 0, m_planned = 1;
};
