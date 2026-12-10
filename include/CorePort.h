#pragma once
// ---------------------------------------------------------------------------
// CorePort — THE CONTRACT between a shell and the core
// (design-addendum-shells.md, SH-4, slice S4).
//
//     Shell ──calls──▶ CorePort  ◀──implements── CoreAdapter ──▶ AppCore
//
// A shell asks for things BY INTENT ("stop tracking and save", "is a sync
// conflict waiting?"), never by reaching into an object. So when the core
// changes - a service is renamed, split, replaced - CoreAdapter.cpp changes
// and no shell file does.
//
// THE THREE RULES (the owner's, 2026-12-10). Read them before adding a line.
//
//   1. ADD ONLY. A function here is never renamed, re-typed or removed. A
//      shell written last year must still compile.
//
//   2. THE FIRST LIST IS PURE (= 0). Everything declared in this file at
//      slice S4 has no body, so CoreAdapter cannot forget one: the compiler
//      stops the build.
//
//   3. EVERY FUNCTION ADDED AFTER S4 HAS A DO-NOTHING BODY, written here:
//
//          virtual void pauseTracking() {}        // added in <slice>
//
//      so that adding it breaks no existing adapter, fake or shell. The
//      price: an adapter that forgets a later function does nothing,
//      silently. So each later function gets one test that calls it through
//      CoreAdapter. Put later functions under the "ADDED AFTER S4" banner at
//      the end of the class, so the two kinds can never be confused.
//
// A shell file may include THIS header and value headers (Task.h, Alarms.h).
// It may not include the header of a class the core owns; the ctest
// `shell_includes` enforces that.
// ---------------------------------------------------------------------------

#include "Alarms.h"
#include "Task.h"

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QVector>

#include <functional>

class AffordabilityService;
class AlarmService;
class AppData;
class CheckInService;
class PomodoroEngine;
class PomodoroLink;
class ShareClient;
class SyncService;
class TrackerService;

class CorePort : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~CorePort() override = default;

    // ---- the one door THROUGH the contract --------------------------------
    // Pages and dialogs still take these pointers in their constructors. A
    // shell passes them on WITHOUT KNOWING WHAT THEY ARE: it only sees the
    // forward declarations above. Named so it can be found, and closed page
    // by page later. Any pointer may be null (sync before login; a fake).
    struct PageContext {
        AppData*              data         = nullptr;
        TrackerService*       tracker      = nullptr;
        PomodoroEngine*       pomodoro     = nullptr;
        PomodoroLink*         pomodoroLink = nullptr;
        AlarmService*         alarms       = nullptr;
        AffordabilityService* afford       = nullptr;
        CheckInService*       checkIn      = nullptr;
        SyncService*          sync         = nullptr; // null until enableSync
        ShareClient*          share        = nullptr; // null until enableSync
    };
    virtual PageContext pageContext() const = 0;

    // ---- session -----------------------------------------------------------
    virtual QString username() const = 0;     // empty: no account
    virtual QString dataFilePath() const = 0; // where the planner is saved

    // ---- what happened at startup -------------------------------------------
    virtual bool    migrated() const = 0;        // the app-rename bridge ran
    virtual bool    adopted() const = 0;         // global data.json adopted
    virtual QString recoveryMessage() const = 0; // a rescued tracking run
    virtual QString earlySaveError() const = 0;  // failed before any shell

    // ---- lifetime ----------------------------------------------------------
    // The window is closing: commit any live interval, then a final save.
    virtual void shutdown() = 0;
    // A rolling single copy of the planner file, taken before the assistant
    // applies a proposal (v29.0, section B).
    virtual void backupBeforeApply() = 0;

    // ---- the Pomodoro, as words for a toast ---------------------------------
    virtual QString pomodoroTimeText() const = 0;
    virtual int     pomodoroRound() const = 0;

    // ---- alarms ------------------------------------------------------------
    virtual QVector<alarms::Alarm> schedule() const = 0;
    virtual int  alarmHorizonHours() const = 0;
    // Emit scheduleChanged() again. A shell calls it once after connecting:
    // the core derived its first schedule before any shell existed.
    virtual void republishSchedule() = 0;

    // ---- nudges and the check-in --------------------------------------------
    // One assistant, one voice: the nudge speaks in the chat's persona.
    virtual void setPersonaProvider(std::function<QString()> provider) = 0;
    // The debug panel's fake clock, for every service that reads one.
    virtual void setNowProvider(std::function<QDateTime()> provider) = 0;

    // ---- sync: a capability the core GAINS ----------------------------------
    virtual void enableSync(const QString& serverUrl, const QString& token) = 0;
    virtual bool syncEnabled() const = 0;
    virtual bool shareEnabled() const = 0;
    virtual bool hasPendingConflict() const = 0;
    virtual void markDirty() = 0;
    virtual void syncNow() = 0;
    virtual void setAutoSync(bool on) = 0;

    // ---- reading -------------------------------------------------------------
    virtual QVector<Task> tasks() const = 0;

    // ======================================================================
    // ADDED AFTER S4 - rule 3: each of these HAS A DO-NOTHING BODY.
    // (none yet)
    // ======================================================================

signals:
    void saveFailed(const QString& error);
    void dataChanged(); // any planner mutation
    void pomodoroPhaseEnded(bool toBreak);
    void alarmsDue(const QVector<alarms::Alarm>& ready);
    void scheduleChanged(const QVector<alarms::Alarm>& schedule);
    void nudge(const QString& title, const QString& body,
               const QString& taskId);
    void checkInOffered(const QString& title, const QString& body);
    void syncStateChanged();     // a conflict appeared or cleared
    void syncFinished(bool ok);
};
