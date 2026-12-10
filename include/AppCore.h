#pragma once
// ---------------------------------------------------------------------------
// AppCore — the app without its window (design-addendum-shells.md, SH-3,
// slice S3).
//
// Until S3 the window OWNED the data: build a window and you got a planner;
// destroy it and the planner went too. That made "the same app, three
// shells" impossible to say in code, because each shell would have been a
// whole app. Now:
//
//     main()
//      ├── AppCore   (built FIRST, destroyed LAST)
//      │     ├── AppData        the data, and its rules
//      │     ├── JsonStore      how the data reaches the disk
//      │     ├── TrackerService the live timer
//      │     └── the services   Pomodoro, alarms, nudges, check-in, sync
//      └── a Shell   (borrows the core by reference; owns only widgets)
//
// THE RULE THIS FILE LIVES BY: no widget, ever. A core that includes a
// widget header cannot be shared by three shells. The build target
// `core_without_widgets` compiles this file WITHOUT Qt Widgets on the
// include path, so breaking the rule breaks the build, not a code review.
// Qt Network is allowed: the sync, share and nudge clients need it.
//
// The core cannot SPEAK either - a toast and a status bar are widgets. It
// emits saveFailed() and exposes the startup facts; the shell says them.
// ---------------------------------------------------------------------------

#include "AppData.h"
#include "JsonStore.h"
#include "TrackerService.h"

#include <QObject>
#include <QString>

class AffordabilityService;
class AlarmService;
class CheckInService;
class CorePort;
class PomodoroEngine;
class PomodoroLink;
class ShareClient;
class SyncClient;
class SyncService;

class AppCore : public QObject
{
    Q_OBJECT

public:
    // The logged-in username scopes local storage to this account
    // (data-<username>.json) and the sync-state keys. An empty one - what a
    // bare test core has - keeps using the legacy global file unchanged.
    //
    // The constructor LOADS the planner. Ask plannerRefused() before
    // building a shell over it.
    explicit AppCore(const QString& username = QString(),
                     QObject* parent = nullptr);
    ~AppCore() override;

    const QString& username() const { return m_username; }

    // THE CONTRACT (slice S4). A shell is built over this, never over the
    // core itself: `DesktopShell w(core.port());`. The adapter behind it is a
    // child of the core, so it lives exactly as long.
    CorePort& port() { return *m_port; }

    AppData&        data() { return m_data; }
    JsonStore&      store() { return m_store; }
    TrackerService& tracker() { return m_tracker; }

    PomodoroEngine*       pomodoro() const { return m_pomodoro; }
    PomodoroLink*         pomodoroLink() const { return m_pomodoroLink; }
    AlarmService*         alarms() const { return m_alarms; }
    AffordabilityService* afford() const { return m_afford; }
    CheckInService*       checkIn() const { return m_checkIn; }

    // ---- sync: a capability the core GAINS -------------------------------
    // Null until enableSync(). Calling it twice is safe and does nothing:
    // two services would race to push the same planner.
    void enableSync(const QString& serverUrl, const QString& token);
    SyncService* sync() const { return m_sync; }
    SyncClient*  syncClient() const { return m_syncClient; }
    ShareClient* shareClient() const { return m_shareClient; }

    // ---- what happened at startup ----------------------------------------
    // v31 — the format floor (design-addendum-format-floor.md). True when the
    // planner on disk was written by a NEWER TickTimer (or could not be
    // read) and was therefore not opened at all. main() checks this BEFORE
    // building a shell: a window over a refused planner would show a lie the
    // user could then edit and autosave. plannerError() names both versions.
    bool    plannerRefused() const { return m_plannerRefused; }
    QString plannerError() const { return m_store.errorMessage(); }
    bool    migrated() const { return m_migrated; } // the app-rename bridge ran
    bool    adopted() const { return m_adopted; }   // global data.json adopted
    const QString& recoveryMessage() const { return m_recoveryMessage; }
    // A save that failed before any shell was listening for saveFailed().
    const QString& earlySaveError() const { return m_earlySaveError; }

signals:
    // The autosave could not write. `error` is the store's own sentence.
    void saveFailed(const QString& error);

private:
    void armMidnightRoll();

    QString m_username;
    // Declaration ORDER matters here, and it's a genuine C++ lesson:
    // members are constructed top-to-bottom and destroyed bottom-to-top.
    // TrackerService holds a pointer to AppData, so AppData is declared
    // FIRST (born first, dies last) — the tracker can never outlive the
    // data it points into.
    AppData        m_data;
    JsonStore      m_store;
    TrackerService m_tracker;

    bool    m_plannerRefused = false; // set by a TooNew / Unreadable load
    bool    m_migrated = false;
    bool    m_adopted  = false;
    QString m_recoveryMessage;
    QString m_earlySaveError;

    // QObject children: Qt's parent tree deletes them with the core.
    PomodoroEngine*       m_pomodoro     = nullptr; // app-lifetime
    PomodoroLink*         m_pomodoroLink = nullptr; // engine -> tracker
    AlarmService*         m_alarms       = nullptr; // owns the schedule
    AffordabilityService* m_afford       = nullptr; // "Lab 4 is looking tight"
    CheckInService*       m_checkIn      = nullptr; // the morning knock
    SyncClient*           m_syncClient   = nullptr;
    SyncService*          m_sync         = nullptr;
    ShareClient*          m_shareClient  = nullptr; // needs the token too
    CorePort*             m_port         = nullptr; // a CoreAdapter
};
