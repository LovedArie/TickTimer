#include "HoldGesture.h"

#include <QAbstractButton>
#include <QApplication>
#include <QMouseEvent>

HoldGesture::HoldGesture(QAbstractButton* button, int holdMs)
    : QObject(button) // dies with its button
    , m_button(button)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(holdMs);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        if (!m_button)
            return;
        m_fired = true;
        m_button->setDown(false); // so the coming release is not a click
        emit held();
    });
    button->installEventFilter(this);
}

bool HoldGesture::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_button)
        return false;
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        const auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            m_fired = false;
            m_pressAt = me->position().toPoint();
            m_timer.start();
        }
        break;
    }
    case QEvent::MouseMove: {
        if (m_fired)
            return true; // see the header: a move would press it down again
        const auto* me = static_cast<QMouseEvent*>(event);
        if ((me->position().toPoint() - m_pressAt).manhattanLength()
            > QApplication::startDragDistance())
            m_timer.stop(); // a slide is not a hold
        break;
    }
    case QEvent::MouseButtonRelease:
    case QEvent::Hide:
        m_timer.stop();
        m_fired = false;
        break;
    default:
        break;
    }
    return false;
}
