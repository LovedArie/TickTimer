#include "TrackingPill.h"

#include "AppData.h"
#include "Event.h"
#include "TrackerService.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>

TrackingPill::TrackingPill(AppData* data, TrackerService* tracker,
                           QWidget* parent)
    : QFrame(parent), m_data(data), m_tracker(tracker)
{
    setObjectName(QStringLiteral("trackingPill"));
    setCursor(Qt::PointingHandCursor);

    m_text = new QLabel(this);
    m_text->setObjectName(QStringLiteral("trackingPillText"));
    m_stop = new QPushButton(tr("Stop"), this);
    m_stop->setObjectName(QStringLiteral("trackingPillStop"));
    m_stop->setCursor(Qt::PointingHandCursor);
    connect(m_stop, &QPushButton::clicked, m_tracker, &TrackerService::stop);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(14, 6, 10, 6);
    row->setSpacing(10);
    row->addWidget(m_text, 1);
    row->addWidget(m_stop);

    connect(m_tracker, &TrackerService::stateChanged, this, &TrackingPill::refresh);
    connect(m_tracker, &TrackerService::tick, this, &TrackingPill::refresh);
    connect(m_data, &AppData::changed, this, &TrackingPill::refresh);
    refresh();
}

void TrackingPill::setPageSuppressed(bool suppressed)
{
    if (m_suppressed == suppressed)
        return;
    m_suppressed = suppressed;
    refresh();
}

void TrackingPill::refresh()
{
    const bool tracking = m_tracker->state() != TrackerService::State::Idle;
    if (!tracking || m_suppressed) {
        hide();
        return;
    }
    QString state;
    switch (m_tracker->state()) {
    case TrackerService::State::Focusing:   state = tr("Focusing"); break;
    case TrackerService::State::OnBreak:    state = tr("On a break"); break;
    case TrackerService::State::Distracted: state = tr("Distracted"); break;
    case TrackerService::State::Idle:       break;
    }
    const Event* e = m_data->eventById(m_tracker->trackedEventId());
    const qint64 secs = m_tracker->liveSeconds();
    const QString clock = QStringLiteral("%1:%2")
                              .arg(secs / 60)
                              .arg(secs % 60, 2, 10, QLatin1Char('0'));
    m_text->setText(QStringLiteral("● %1 · %2 · %3")
                        .arg(state, e ? m_data->eventLabel(*e) : QString(), clock));
    show();
}

void TrackingPill::mousePressEvent(QMouseEvent* event)
{
    const QString id = m_tracker->trackedEventId();
    if (!id.isEmpty())
        emit openRequested(id);
    event->accept();
}
