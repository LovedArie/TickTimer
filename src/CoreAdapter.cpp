#include "CoreAdapter.h"

#include "AffordabilityService.h"
#include "AlarmService.h"
#include "AppCore.h"
#include "CheckInService.h"
#include "PomodoroEngine.h"
#include "ShareClient.h"
#include "SyncService.h"

#include <QFile>

CoreAdapter::CoreAdapter(AppCore& core)
    : CorePort(&core) // a child of the core: it cannot outlive what it wraps
    , m_core(core)
{
    // Each core signal is re-said in the contract's own words. A shell
    // connects to CorePort and never learns which service spoke.
    connect(&m_core, &AppCore::saveFailed, this, &CorePort::saveFailed);
    connect(&m_core.data(), &AppData::changed, this, &CorePort::dataChanged);
    connect(m_core.pomodoro(), &PomodoroEngine::phaseEnded, this,
            [this](PomodoroEngine::Phase, PomodoroEngine::Phase next) {
                emit pomodoroPhaseEnded(next != PomodoroEngine::Phase::Focus);
            });
    connect(m_core.alarms(), &AlarmService::due, this, &CorePort::alarmsDue);
    connect(m_core.alarms(), &AlarmService::scheduleChanged, this,
            &CorePort::scheduleChanged);
    connect(m_core.afford(), &AffordabilityService::nudge, this,
            &CorePort::nudge);
    connect(m_core.checkIn(), &CheckInService::offer, this,
            &CorePort::checkInOffered);
}

CorePort::PageContext CoreAdapter::pageContext() const
{
    PageContext c;
    c.data         = &m_core.data();
    c.tracker      = &m_core.tracker();
    c.pomodoro     = m_core.pomodoro();
    c.pomodoroLink = m_core.pomodoroLink();
    c.alarms       = m_core.alarms();
    c.afford       = m_core.afford();
    c.checkIn      = m_core.checkIn();
    c.sync         = m_core.sync();
    c.share        = m_core.shareClient();
    return c;
}

QString CoreAdapter::username() const { return m_core.username(); }
QString CoreAdapter::dataFilePath() const { return m_core.store().filePath(); }
bool    CoreAdapter::migrated() const { return m_core.migrated(); }
bool    CoreAdapter::adopted() const { return m_core.adopted(); }
QString CoreAdapter::recoveryMessage() const { return m_core.recoveryMessage(); }
QString CoreAdapter::earlySaveError() const { return m_core.earlySaveError(); }

void CoreAdapter::shutdown()
{
    // stop() commits any live interval as a Segment and clears the crash
    // insurance - both emit changed() and so already saved. The explicit
    // save is belt-and-braces: it also covers "nothing was running".
    m_core.tracker().stop();
    m_core.store().save(m_core.data());
}

void CoreAdapter::backupBeforeApply()
{
    const QString src = m_core.store().filePath();
    const QString dst = src + QStringLiteral(".pre-apply");
    QFile::remove(dst);
    QFile::copy(src, dst);
}

QString CoreAdapter::pomodoroTimeText() const
{
    return m_core.pomodoro()->timeText();
}

int CoreAdapter::pomodoroRound() const { return m_core.pomodoro()->round(); }

QVector<alarms::Alarm> CoreAdapter::schedule() const
{
    return m_core.alarms()->schedule();
}

int CoreAdapter::alarmHorizonHours() const
{
    return m_core.alarms()->rule.horizonHours;
}

void CoreAdapter::republishSchedule() { m_core.alarms()->republish(); }

void CoreAdapter::setPersonaProvider(std::function<QString()> provider)
{
    m_core.afford()->setPersonaProvider(std::move(provider));
}

void CoreAdapter::setNowProvider(std::function<QDateTime()> provider)
{
    // One rewire, every clock: a service left on the wall clock would make
    // the debug panel's "the app judges this moment" a lie.
    m_core.afford()->setNowProvider(provider);
    m_core.checkIn()->setNowProvider(provider);
}

void CoreAdapter::enableSync(const QString& serverUrl, const QString& token)
{
    if (m_core.sync())
        return; // one sync stack, ever
    m_core.enableSync(serverUrl, token);
    // The service exists only from here on, so its signals are wired here.
    connect(m_core.sync(), &SyncService::conflictDetected, this,
            [this](int) { emit syncStateChanged(); });
    connect(m_core.sync(), &SyncService::finished, this,
            [this](bool ok, const QString&) {
                emit syncStateChanged();
                emit syncFinished(ok);
            });
}

bool CoreAdapter::syncEnabled() const { return m_core.sync() != nullptr; }
bool CoreAdapter::shareEnabled() const { return m_core.shareClient() != nullptr; }

bool CoreAdapter::hasPendingConflict() const
{
    return m_core.sync() && m_core.sync()->hasPendingConflict();
}

void CoreAdapter::markDirty()
{
    if (m_core.sync())
        m_core.sync()->markDirty();
}

void CoreAdapter::syncNow()
{
    if (m_core.sync())
        m_core.sync()->syncNow();
}

void CoreAdapter::setAutoSync(bool on)
{
    if (m_core.sync())
        m_core.sync()->setAutoSync(on);
}

QVector<Task> CoreAdapter::tasks() const { return m_core.data().tasks(); }
