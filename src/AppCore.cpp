#include "AppCore.h"

#include "AffordabilityService.h"
#include "AlarmService.h"
#include "Alarms.h"
#include "CheckIn.h"
#include "CheckInService.h"
#include "CoreAdapter.h"
#include "FeatureRegistry.h" // UX-1 - the Features registry
#include "PomodoroEngine.h"
#include "PomodoroLink.h"
#include "Prefs.h"
#include "ShareClient.h"
#include "SyncClient.h"
#include "SyncService.h"

#include <QDate>
#include <QDateTime>
#include <QTimer>

AppCore::AppCore(const QString& username, QObject* parent)
    : QObject(parent)
    // Per-account file when logged in; the global data.json when not. This
    // one line is what makes two accounts on one machine keep separate local
    // planners.
    , m_username(username)
    , m_store(JsonStore::filePathForUser(username))
    , m_tracker(&m_data)
{
    // Every changed() — one keystroke in a note, one committed segment,
    // one heartbeat — flows through here to the disk. QSaveFile makes each
    // write atomic, so there is never a moment when the file is half-written.
    // Order matters: connect BEFORE loading/seeding, so even the first-run
    // seed categories are saved the instant they're created. (Loading
    // itself doesn't re-trigger a save — resetFrom deliberately stays
    // silent, exactly for this wiring.)
    connect(&m_data, &AppData::changed, this, [this]() {
        if (m_store.save(m_data))
            return;
        // The core has no window and so no voice: it says WHAT failed and
        // the shell decides where to show it. A failure before any shell is
        // listening (the first-run seed, below) is kept for it to ask about.
        if (m_earlySaveError.isEmpty())
            m_earlySaveError = m_store.errorMessage();
        emit saveFailed(m_store.errorMessage());
    });

    // ---- STARTUP SEQUENCE (order is the design) ---------------------------
    // 1. Load everything from disk (design-doc §4: load-all on startup).
    // 2. If a RunningState survived — the app died while tracking — turn
    //    it into a real Segment and tell the user what was rescued.
    // 3. First run (no file): seed the starter categories instead.
    // 0a. The old app-rename bridge (TimeFocusTracker → TickTimer).
    m_migrated = JsonStore::migrateLegacyData();
    // 0b. The accounts adoption: if THIS user has no file yet but the global
    //     data.json exists, it becomes this account's data (your old planner
    //     transfers to your account, once). Runs before load so the very
    //     next line reads the adopted file.
    m_adopted =
        JsonStore::adoptGlobalDataForUser(m_username);

    // m_recoveryMessage is shown by the shell, once there is a window.
    // FOUR outcomes, not two (design-addendum-format-floor.md §F.2). The old
    // `if (load) ... else seedDefaults()` answered "no file yet" and "could
    // not read it" with the same starter categories — which the next
    // autosave would have written over a planner this binary merely failed to
    // understand. Each case now says what it means.
    switch (m_store.load(m_data)) {
    case JsonStore::LoadResult::Loaded:
        m_recoveryMessage = m_data.recoverInterruptedTracking();
        break;
    case JsonStore::LoadResult::Empty:
        m_data.seedDefaults(); // genuinely a first run: seeding is correct
        break;
    case JsonStore::LoadResult::TooNew:
    case JsonStore::LoadResult::Unreadable:
        // Seed NOTHING. An empty planner here is indistinguishable, to the
        // autosave, from a planner the user just emptied. The store has
        // latched read-only, so this window cannot write; main() refuses to
        // show it at all.
        m_plannerRefused = true;
        break;
    }

    // The Pomodoro machine is app-lifetime state, exactly like m_tracker
    // (the page is just its biggest face). Built here so the link adapter
    // can hold both services, and so its alarms outlive any page.
    m_pomodoro     = new PomodoroEngine(this);
    m_pomodoroLink = new PomodoroLink(m_pomodoro, &m_tracker, this);

    m_alarms = new AlarmService(&m_data, this);
    // The two facts the schedule needs that the planner does not hold.
    // Injected here because WHICH collaborators exist is composition
    // knowledge — the same reason DebugPanel takes its clock seam as a
    // callback rather than reaching for the services itself.
    m_alarms->setTrackedEventProvider(
        [this] { return m_tracker.trackedEventId(); });
    m_alarms->setExtrasProvider([this] {
        QVector<alarms::Alarm> extras;
        // The Pomodoro's phase end: a known instant the moment a phase
        // starts, so it schedules like anything else. remaining() is
        // seconds, and a paused engine yields nothing (forPhase's guard).
        if (prefs::pomodoroNotify()) {
            const bool toBreak =
                (m_pomodoro->phase() == PomodoroEngine::Phase::Focus);
            extras += alarms::forPhase(
                m_pomodoro->running(), toBreak, m_pomodoro->round(),
                QDateTime::currentDateTime().addSecs(m_pomodoro->remaining()));
        }
        // The morning knock, gated by the same once-a-day ledger the live
        // CheckInService keeps. Today AND tomorrow are offered: today's is
        // dropped by derive()'s window when 08:00 has already gone by, so
        // an app opened at noon still arms tomorrow's without arming a
        // knock in the past.
        if (features::enabled(features::Feature::CheckIn)) { // UX-1
            const QDate today = QDate::currentDate();
            const QDate seen  = CheckInService::lastOffered();
            extras += alarms::forCheckIn(m_data, today, seen, m_alarms->rule);
            extras += alarms::forCheckIn(m_data, today.addDays(1), seen,
                                         m_alarms->rule);
        }
        return extras;
    });
    // Neither the tracker nor the Pomodoro is a planner edit, so neither
    // reaches AlarmService through AppData::changed. Both move the
    // schedule, so both must republish it.
    connect(&m_tracker, &TrackerService::stateChanged, m_alarms,
            &AlarmService::republish);
    connect(m_pomodoro, &PomodoroEngine::modeChanged, m_alarms,
            &AlarmService::republish);
    // WHERE the schedule goes (a desktop timer, or Android's own alarm
    // clock) is a shell decision: the shell connects scheduleChanged to its
    // notifier, then asks for one republish().

    // v28.0 — the proactive heads-up. The shell injects the persona and
    // gives it a voice; the service itself decides when to speak.
    m_afford = new AffordabilityService(&m_data, this);
    // v28.2p2 — the morning knock.
    m_checkIn = new CheckInService(&m_data, this);

    // Schedules materialise HERE (v31; was rollRepeats, v19.10) — at
    // startup, and again at each midnight for sessions that outlive the
    // day. The work is a domain door (AppData::syncSchedules); Shell
    // only owns the CALENDAR of when to knock, the same division as the
    // alarm service. What changed underneath is the reach: the old call
    // advanced ONE occurrence per repeating block, this one fills the next
    // 120 days, so a term's timetable is visible end to end.
    m_data.syncSchedules(QDate::currentDate());
    // Lapsed dismissals get tidied on the same knocks (needs-a-block §C).
    // Housekeeping, not correctness: the flag rule compares dismissedUntil
    // against `now` itself, so nothing depends on this having run — it
    // just keeps the stored data from carrying dead timestamps around.
    m_data.expireDismissals(QDateTime::currentDateTime());
    m_data.trimMoods(QDate::currentDate(),
                     checkin::Rule().retentionDays); // §G.2: forgetting is
                                                     // a domain promise
    armMidnightRoll();

    // LAST: the adapter connects to every service above, so they must exist.
    m_port = new CoreAdapter(*this);
}

AppCore::~AppCore() = default;

void AppCore::armMidnightRoll()
{
    const QDateTime nextMidnight(QDate::currentDate().addDays(1),
                                 QTime(0, 0, 5)); // +5 s: land safely PAST
                                                  // the boundary
    QTimer::singleShot(QDateTime::currentDateTime().msecsTo(nextMidnight),
                       this, [this]() {
        m_data.syncSchedules(QDate::currentDate());
        m_data.expireDismissals(QDateTime::currentDateTime());
        m_data.trimMoods(QDate::currentDate(),
                         checkin::Rule().retentionDays); // §G.2
        armMidnightRoll(); // re-arm for the following midnight
    });
}

void AppCore::enableSync(const QString& serverUrl, const QString& token)
{
    // The retry after an offline start can reach this mid-session, and there
    // may only be one sync stack: a second would mean two services racing to
    // push the same planner.
    if (m_sync)
        return;
    m_syncClient = new SyncClient(serverUrl, token, this);
    m_sync       = new SyncService(&m_data, m_syncClient, m_username, this);
    // Share & compare rides the same capability gate: both exist only once
    // a session token exists. Created ONCE here (it holds the token).
    m_shareClient = new ShareClient(serverUrl, token, this);
}
