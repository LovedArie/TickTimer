#pragma once
// ---------------------------------------------------------------------------
// FakeCore — a CorePort with no AppCore behind it (shells slice S4).
//
// WHY IT EXISTS. It is the proof that a shell depends on the CONTRACT and on
// nothing else: a shell built over this class compiles, shows up and works,
// although there is no store, no alarm service, no sync service anywhere.
// It is also how a test asks "what did the shell ask the core to do?" - each
// call is counted in a public member.
//
// It owns the four objects pages cannot be built without (the planner data,
// the tracker, the Pomodoro pair). Everything else in pageContext() is null.
// ---------------------------------------------------------------------------

#include "AppData.h"
#include "CorePort.h"
#include "PomodoroEngine.h"
#include "PomodoroLink.h"
#include "TrackerService.h"

class FakeCore final : public CorePort
{
    Q_OBJECT

public:
    FakeCore()
        : m_tracker(&m_data)
        , m_pomodoro(new PomodoroEngine(this))
        , m_link(new PomodoroLink(m_pomodoro, &m_tracker, this))
    {
        m_data.seedDefaults();
    }

    // ---- what a test sets --------------------------------------------------
    QString fakeUsername;
    QString fakeRecovery;
    bool    fakeConflict = false;

    // ---- what a test reads -------------------------------------------------
    int     shutdownCalls   = 0;
    int     enableSyncCalls = 0;
    int     syncNowCalls    = 0;
    int     republishCalls  = 0;
    bool    autoSync        = false;
    QString syncUrl;

    AppData& data() { return m_data; }

    // ---- CorePort ----------------------------------------------------------
    PageContext pageContext() const override
    {
        PageContext c;
        c.data         = const_cast<AppData*>(&m_data);
        c.tracker      = const_cast<TrackerService*>(&m_tracker);
        c.pomodoro     = m_pomodoro;
        c.pomodoroLink = m_link;
        return c; // no alarms, nudges, check-in, sync or share: all null
    }
    QString username() const override { return fakeUsername; }
    QString dataFilePath() const override { return QStringLiteral("(fake)"); }
    bool    migrated() const override { return false; }
    bool    adopted() const override { return false; }
    QString recoveryMessage() const override { return fakeRecovery; }
    QString earlySaveError() const override { return QString(); }
    void    shutdown() override { ++shutdownCalls; }
    void    backupBeforeApply() override {}
    QString pomodoroTimeText() const override { return QStringLiteral("25:00"); }
    int     pomodoroRound() const override { return 1; }
    QVector<alarms::Alarm> schedule() const override { return {}; }
    int  alarmHorizonHours() const override { return 48; }
    void republishSchedule() override { ++republishCalls; }
    void setPersonaProvider(std::function<QString()>) override {}
    void setNowProvider(std::function<QDateTime()>) override {}
    void enableSync(const QString& serverUrl, const QString&) override
    {
        ++enableSyncCalls;
        syncUrl = serverUrl;
        m_syncOn = true;
    }
    bool syncEnabled() const override { return m_syncOn; }
    bool shareEnabled() const override { return m_syncOn; }
    bool hasPendingConflict() const override { return fakeConflict; }
    void markDirty() override {}
    void syncNow() override { ++syncNowCalls; }
    void setAutoSync(bool on) override { autoSync = on; }
    QVector<Task> tasks() const override { return m_data.tasks(); }

private:
    AppData         m_data;
    TrackerService  m_tracker;
    PomodoroEngine* m_pomodoro;
    PomodoroLink*   m_link;
    bool            m_syncOn = false;
};
