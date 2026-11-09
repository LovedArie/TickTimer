#include "NowCard.h"

#include "AppData.h"
#include "Event.h"
#include "TrackerService.h"
#include "Widgets.h" // timeLabel

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace {

QString clockText(qint64 seconds)
{
    const qint64 m = seconds / 60;
    const qint64 s = seconds % 60;
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

} // namespace

NowCard::NowCard(AppData* data, TrackerService* tracker, QWidget* parent)
    : QFrame(parent), m_data(data), m_tracker(tracker)
{
    setObjectName(QStringLiteral("nowCard"));
    setCursor(Qt::PointingHandCursor);

    m_kicker = new QLabel(this);
    m_kicker->setObjectName(QStringLiteral("nowKicker"));
    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("nowTitle"));
    m_detail = new QLabel(this);
    m_detail->setObjectName(QStringLiteral("sub")); // the theme's quiet line
    m_action = new QPushButton(this);
    m_action->setObjectName(QStringLiteral("nowAction"));
    m_action->setCursor(Qt::PointingHandCursor);

    auto* text = new QVBoxLayout;
    text->setContentsMargins(0, 0, 0, 0);
    text->setSpacing(1);
    auto* top = new QHBoxLayout;
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(8);
    top->addWidget(m_kicker);
    top->addWidget(m_title, 1);
    text->addLayout(top);
    text->addWidget(m_detail);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(14, 10, 12, 10);
    row->setSpacing(12);
    row->addLayout(text, 1);
    row->addWidget(m_action, 0, Qt::AlignVCenter);

    // The ONE button: Start while a block is live and nothing is tracked,
    // Stop while something is. Both go straight to the tracker's doors.
    connect(m_action, &QPushButton::clicked, this, [this]() {
        if (m_tracking)
            m_tracker->stop();
        else if (!m_eventId.isEmpty())
            m_tracker->startFocus(m_eventId); // canTrackNow() guards inside
    });

    connect(m_tracker, &TrackerService::stateChanged, this, &NowCard::refresh);
    connect(m_tracker, &TrackerService::tick, this, &NowCard::refresh);
    connect(m_data, &AppData::changed, this, &NowCard::refresh);
    m_clock.setInterval(30 * 1000);
    connect(&m_clock, &QTimer::timeout, this, &NowCard::refresh);
    m_clock.start();

    refresh();
}

void NowCard::refresh()
{
    const QDateTime now = m_tracker->nowProvider();
    m_tracking = m_tracker->state() != TrackerService::State::Idle;

    const Event* e = nullptr;
    QString kicker;
    if (m_tracking) {
        e = m_data->eventById(m_tracker->trackedEventId());
        switch (m_tracker->state()) {
        case TrackerService::State::Focusing:   kicker = tr("● Focusing"); break;
        case TrackerService::State::OnBreak:    kicker = tr("● On a break"); break;
        case TrackerService::State::Distracted: kicker = tr("● Distracted"); break;
        case TrackerService::State::Idle:       break;
        }
    } else {
        const QString live = m_tracker->liveEventNow();
        if (!live.isEmpty()) {
            e = m_data->eventById(live);
            kicker = tr("Now");
        } else {
            // The next block today, if any. eventsOn() is sorted by start.
            const int nowMin = now.time().hour() * 60 + now.time().minute();
            for (const Event* candidate : m_data->eventsOn(now.date())) {
                if (candidate->plannedStartMinutes > nowMin) {
                    e = candidate;
                    kicker = tr("Next");
                    break;
                }
            }
        }
    }

    if (!e) {
        m_eventId.clear();
        hide();
        return;
    }

    m_eventId = e->id;
    m_kicker->setText(kicker);
    m_title->setText(m_data->eventLabel(*e));
    if (m_tracking) {
        m_detail->setText(tr("%1 · until %2")
                              .arg(clockText(m_tracker->liveSeconds()),
                                   timeLabel(e->plannedEndMinutes)));
        m_action->setText(tr("Stop"));
        m_action->setObjectName(QStringLiteral("nowAction"));
        m_action->show();
    } else if (kicker == tr("Now")) {
        m_detail->setText(QStringLiteral("%1 – %2")
                              .arg(timeLabel(e->plannedStartMinutes),
                                   timeLabel(e->plannedEndMinutes)));
        m_action->setText(tr("Start"));
        m_action->setObjectName(QStringLiteral("primary"));
        m_action->show();
    } else {
        m_detail->setText(tr("at %1").arg(timeLabel(e->plannedStartMinutes)));
        m_action->hide();
    }
    // Re-polish: the button's objectName chooses its stylesheet rule, and
    // QSS only re-evaluates a selector after unpolish/polish.
    m_action->style()->unpolish(m_action);
    m_action->style()->polish(m_action);
    setProperty("tracking", m_tracking);
    style()->unpolish(this);
    style()->polish(this);
    show();
}

void NowCard::mousePressEvent(QMouseEvent* event)
{
    // A press on the BODY (the button takes its own) opens the block.
    if (!m_eventId.isEmpty())
        emit openRequested(m_eventId);
    event->accept();
}
