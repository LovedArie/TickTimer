#pragma once
// ---------------------------------------------------------------------------
// BlockMoreScreen - the rest of a Planned block, on a phone (UI_SPEC C71 to
// C74). BlockSheet's "More" row opens it, full screen, over the sheet.
//
// Three white cards: what the block belongs to (its repeat, its task), the
// plan against the actual, and the tracked time. What the sheet shows (the
// hours, the note, Focus, Delete) is not here.
//
// A THIN shell, like the sheet and the desktop's EventDialog: every control
// calls AppData or TrackerService, and refresh() reads the block again. It
// keeps no copy of a fact, so the surfaces can be open at once and agree.
// The two things that are more than a call to the planner are shared with
// EventDialog and live there: applyRepeat() and showProgress().
// ---------------------------------------------------------------------------

#include "Task.h" // Task::Repeat

#include <QDialog>
#include <QString>

class AppData;
class PvaBar;
class QLabel;
class QPushButton;
class QVBoxLayout;
class TrackerService;
class ValueRow;

class BlockMoreScreen : public QDialog
{
    Q_OBJECT

public:
    BlockMoreScreen(AppData* data, TrackerService* tracker,
                    const QString& eventId, QWidget* parent = nullptr);

    // What the rows do, public so a test can press them as a tap does.
    void chooseRepeat();                   // C72: the five choices
    void applyRepeat(Task::Repeat repeat); // one of them; stopping asks
    void chooseTask();                     // C72: the list, or the menu
    void openAddTime();                    // C74: the sheet

private:
    void refresh();
    void rebuildTrackedRows();
    void openTaskList();

    AppData*        m_data;
    TrackerService* m_tracker;
    QString         m_eventId;

    QLabel*      m_dot         = nullptr;
    QLabel*      m_name        = nullptr;
    ValueRow*    m_repeat      = nullptr;
    ValueRow*    m_task        = nullptr;
    PvaBar*      m_bar         = nullptr;
    QLabel*      m_numbers     = nullptr;
    QLabel*      m_stateLine   = nullptr;
    QPushButton* m_break       = nullptr;
    QPushButton* m_distracted  = nullptr;
    QVBoxLayout* m_trackedRows = nullptr;
    int          m_renderedSegments = -1; // -1: never drawn
};
