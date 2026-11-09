#pragma once
// ---------------------------------------------------------------------------
// TrackingPill — the running tracker, visible from every page (UX-4).
//
// A timer that vanishes when you leave its page reads as STOPPED - Toggl's
// open thread about its Live Activity, Flow's force-quit bug, Sunsama's
// focus bar: the category's users expect the running thing to stay in view.
// This is a slim bar the window keeps below its pages: the state, the
// block's label, the live clock, and Stop. A tap on it goes to the block.
//
// It shows while the tracker is not Idle, except where the Now card already
// says the same thing (the calendar page) - MainWindow tells it so through
// setPageSuppressed(). A layout child, not a floater: it must RESERVE its
// strip so no page paints under it (the MobileNavBar rule), and it sits
// above the phone's tab bar.
//
// Qt cannot do a Live Activity or an ongoing notification from here; on the
// web there is nothing of the kind at all. The in-app strip is the honest
// surface on every platform, and the Android notification can join it later.
// ---------------------------------------------------------------------------

#include <QFrame>
#include <QString>

class AppData;
class QLabel;
class QPushButton;
class TrackerService;

class TrackingPill : public QFrame
{
    Q_OBJECT

public:
    explicit TrackingPill(AppData* data, TrackerService* tracker,
                          QWidget* parent = nullptr);

    // The page under it already shows the Now card: step aside.
    void setPageSuppressed(bool suppressed);

signals:
    void openRequested(const QString& eventId);

protected:
    void mousePressEvent(QMouseEvent* event) override;

private:
    void refresh();

    AppData*        m_data    = nullptr;
    TrackerService* m_tracker = nullptr;
    QLabel*         m_text    = nullptr;
    QPushButton*    m_stop    = nullptr;
    bool            m_suppressed = false;
};
