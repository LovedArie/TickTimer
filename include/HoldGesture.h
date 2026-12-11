#pragma once
// ---------------------------------------------------------------------------
// HoldGesture — "press and hold" for a button
// (design-addendum-week-touch.md, HT).
//
// WHY BY HAND. A QPushButton has a click and nothing else. Its context-menu
// signal is the desktop's right-click; on the phones a long press never
// arrives there (backlog B14), so "hold the date to go to today" had no
// door on a touchscreen.
//
// HOW. An event filter on the button: a press starts a timer; a release, or
// a slide away, stops it. If the timer fires, held() is emitted and the
// button is put back "up" - which is what makes the release that follows
// NOT a click (QAbstractButton only clicks a button that is down). Moves
// after the hold are swallowed, because a move over a pressed button would
// push it down again.
// ---------------------------------------------------------------------------

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QTimer>

class QAbstractButton;

class HoldGesture : public QObject
{
    Q_OBJECT

public:
    static constexpr int kHoldMs = 500; // the block-lift hold, same feel

    explicit HoldGesture(QAbstractButton* button, int holdMs = kHoldMs);

signals:
    void held();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QPointer<QAbstractButton> m_button;
    QTimer m_timer;
    QPoint m_pressAt;
    bool   m_fired = false;
};
