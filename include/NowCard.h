#pragma once
// ---------------------------------------------------------------------------
// NowCard — the block that is happening NOW, and one button (UX-4, slice 4).
//
// THE TAP COUNT IT EXISTS TO CUT. Starting the block that is live cost two
// clicks on a desktop and three taps on a phone, through a dialog that fills
// the screen - and the best path (the Pomodoro tab, whose link adopts the
// live block) was one no screen explained. Every planner that has a timer
// starts it from the ITEM (Structured's "Focus Now", Tiimo's "Start task",
// Sunsama's Space bar, Reclaim's "Up Next"); a separate timer page that
// makes you re-pick the item is the shape of apps that have no plan.
//
// WHAT IT SHOWS, derived on every refresh and stored nowhere:
//   tracking      "● Focusing · Lab 4 · 12:34"            [Stop]
//   a live block  "Now · Lab 4 · 10:30 – 12:00"            [Start]
//   a later block "Next · Gym · at 17:00"                  (no button)
//   nothing       hidden - an empty day owes the screen nothing.
// Tapping the card opens the block (the dialog, for everything else).
//
// GLASS. It reads the tracker and the data and reports; the one decision
// (may this block be tracked now?) stays in TrackerService::canTrackNow,
// which refuses a start outside the block's window - the card never second-
// guesses it, it just does not offer Start when liveEventNow() is empty.
//
// Core, not a Features switch: the daily loop is the app.
// ---------------------------------------------------------------------------

#include <QFrame>
#include <QString>
#include <QTimer>

class AppData;
class QLabel;
class QPushButton;
class TrackerService;

class NowCard : public QFrame
{
    Q_OBJECT

public:
    explicit NowCard(AppData* data, TrackerService* tracker,
                     QWidget* parent = nullptr);

    // Re-derive from the data, the tracker and the tracker's clock. Cheap:
    // labels and a button, no widget churn.
    void refresh();

    // What the card is about right now (empty when hidden). For tests.
    QString shownEventId() const { return m_eventId; }

signals:
    void openRequested(const QString& eventId); // a tap on the body

protected:
    void mousePressEvent(QMouseEvent* event) override;

private:
    AppData*        m_data    = nullptr;
    TrackerService* m_tracker = nullptr;

    QLabel*      m_kicker = nullptr; // "Now" / "Next" / the tracking state
    QLabel*      m_title  = nullptr;
    QLabel*      m_detail = nullptr;
    QPushButton* m_action = nullptr;

    QString m_eventId;
    bool    m_tracking = false;
    QTimer  m_clock; // block boundaries move without any signal: 30 s
};
