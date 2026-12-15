#include "TimeRangeEdit.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QTimeEdit>

namespace
{
constexpr int kMidnight = 24 * 60;

QTime toClock(int minutes)
{
    // 1440 has no QTime; it is shown as 00:00, which endMinutes() reads back
    // as 1440. The modulo is that one case and nothing else.
    const int m = ((minutes % kMidnight) + kMidnight) % kMidnight;
    return QTime(m / 60, m % 60);
}

int fromClock(QTime t)
{
    return t.isValid() ? t.hour() * 60 + t.minute() : 0;
}
} // namespace

TimeRangeEdit::TimeRangeEdit(QWidget* parent)
    : QWidget(parent)
{
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);

    m_start = new QTimeEdit(this);
    m_start->setDisplayFormat(QStringLiteral("HH:mm"));
    m_end = new QTimeEdit(this);
    m_end->setDisplayFormat(QStringLiteral("HH:mm"));

    row->addWidget(m_start);
    row->addWidget(new QLabel(QStringLiteral("–"), this));
    row->addWidget(m_end);
    row->addStretch(1);

    const auto announce = [this]() {
        if (!m_updatingUi)
            emit rangeChanged();
    };
    connect(m_start, &QTimeEdit::timeChanged, this, announce);
    connect(m_end, &QTimeEdit::timeChanged, this, announce);
    connect(m_start, &QTimeEdit::editingFinished,
            this, &TimeRangeEdit::editingFinished);
    connect(m_end, &QTimeEdit::editingFinished,
            this, &TimeRangeEdit::editingFinished);
}

void TimeRangeEdit::setRange(int startMinutes, int endMinutes)
{
    m_updatingUi = true;
    m_start->setTime(toClock(startMinutes));
    m_end->setTime(toClock(endMinutes));
    m_updatingUi = false;
}

int TimeRangeEdit::startMinutes() const
{
    return fromClock(m_start->time());
}

int TimeRangeEdit::endMinutes() const
{
    const int m = fromClock(m_end->time());
    return m == 0 ? kMidnight : m;
}

void TimeRangeEdit::setFieldNames(const QString& start, const QString& end)
{
    m_start->setObjectName(start);
    m_end->setObjectName(end);
}
