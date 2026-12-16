#pragma once
// ---------------------------------------------------------------------------
// BlockSheet - the Planned block on a phone (UI_SPEC C61 to C66).
//
// A tap on a block opens this bottom sheet: the block's name, its
// Description, its hours, three quiet buttons, a "More" row and one big
// button. It is what a tap on a block is usually for. Everything else the
// desktop's dialog holds (repeats, the bar, the tracked-time editor, the
// linked task) is one row away: "More" opens EventDialog full screen,
// showing only the rest.
//
// Like EventDialog it is a THIN shell and holds no truth of its own: every
// control forwards to AppData or TrackerService, and refresh() re-reads the
// block. So the two surfaces can be open at once and never disagree.
//
// A desktop never builds one (C67). EventDialog::makeFor() decides.
// ---------------------------------------------------------------------------

#include "Event.h" // a signal argument below: moc needs the whole type

#include <QDialog>
#include <QString>

class AppData;
class TrackerService;
class TimeRangeEdit;
class QLabel;
class QPlainTextEdit;
class QPushButton;

class BlockSheet : public QDialog
{
    Q_OBJECT

public:
    BlockSheet(AppData* data, TrackerService* tracker,
               const QString& eventId, QWidget* parent = nullptr);

    // Show the Move button. OFF by default, for the reason EventDialog
    // gives: Compare hosts this surface too and has no moving mode.
    void setOffersMove(bool on);

    // What the buttons do, public so a test can press them as a tap does.
    void rename(const QString& text); // the answer of the Rename sheet
    void askDelete();                 // Delete: the message sheet (C64)
    void deleteBlock();               // its Delete
    void openMore();                  // C65

signals:
    // The block was deleted here, and this is what it was. The sheet cannot
    // offer Undo itself (C70): the bar belongs to the window, which is still
    // there when this sheet is gone. So it reports, and the page offers.
    void blockDeleted(const Event& before);

private:
    void refresh();        // re-read the block and repaint everything
    void applyHours();     // C63: a step, or Done on the pad
    void saveDescription();
    void pressMain();      // C66: Focus, or Stop
    void pressSecond();    // C66: Break, or Focus
    void say(const QString& why); // the one red line; empty hides it

    AppData*        m_data;
    TrackerService* m_tracker;
    QString m_eventId;

    QLabel* m_dot  = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_reservedLine = nullptr;      // C28
    QPlainTextEdit* m_description = nullptr; // C62
    TimeRangeEdit*  m_time = nullptr;      // C63
    QLabel* m_why = nullptr;               // why the planner said no
    QWidget* m_actions = nullptr;          // Rename, Move, Delete
    QPushButton* m_moveBtn = nullptr;
    QLabel* m_stateLine = nullptr;         // C66
    QPushButton* m_secondBtn = nullptr;
    QPushButton* m_mainBtn   = nullptr;
    bool m_updatingUi = false; // guards the note's own save (see EventDialog)
};
