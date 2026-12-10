#pragma once
// ---------------------------------------------------------------------------
// Shell — the window every shell shares, and (for now) the composition
// root: the ONE place where the app's parts are created and wired together.
//
// This class was MainWindow until slice S1 of design-addendum-shells.md. It
// is now the BASE of three shells:
//
//   Shell
//    ├── DesktopShell
//    └── PhoneShell
//          ├── IosShell       (the web build on a small screen)
//          └── AndroidShell
//
// You cannot build a bare Shell - its constructor is protected. main() asks
// shell::kindFor() which one this run is and builds that leaf.
//
// Since slice S2 this class holds NO phone-or-desktop branch. What every
// shell shares is here; what one shell alone has (the rail, the tab bar, the
// tray, the big +) lives in that shell, and reaches this class through the
// protected virtual HOOKS declared below. Slice S3 moves the core out to
// AppCore.
//
// Ownership picture (worth drawing once and remembering forever):
//
//   Shell
//    ├── AppData        (the data, and its rules)
//    ├── JsonStore      (how the data reaches the disk)
//    ├── TrackerService (the live timer)
//    └── pages: PlannerPage / ActivitiesPage / PomodoroPage
//                └── every page gets POINTERS to the above, never copies
//
// Everything lives exactly as long as the window. Pages borrow, never own.
// When a novice asks "who deletes what?", THIS diagram is the answer —
// and most of it is Qt's parent-child tree doing the deleting.
//
// The save wiring is one line with big consequences:
//     connect(data.changed -> store.save)
// After that, no code anywhere ever calls "save" explicitly. Every legal
// mutation, wherever it came from, reaches the disk. Forgetting to save
// is now structurally impossible — the design-doc §4 strategy realized.
// ---------------------------------------------------------------------------

#include "AppData.h"
#include "JsonStore.h"
#include "LoginDialog.h" // ServerField: a nested enum cannot be forward-declared
#include "TrackerService.h"

#include <QMetaObject>

#include <memory>

#include "Responsive.h"
#include "ShellKind.h"

#include <QMainWindow>

class AlarmService;
class Notifier;
class AffordabilityService;
class CheckInService;
class ActivitiesPage;
class ChatPage;
class DebugPanel;
class PlannerPage;
class PomodoroEngine;
class PomodoroLink;
class QHBoxLayout;
class QStackedWidget;
class ResponsiveWatcher;
class QTimer;
class QToolButton;
class QuickCaptureOverlay;
class QVBoxLayout;
class ShareClient;
class SyncClient;
class SyncService;

class Shell;

namespace shell {

// What this binary was built for - the half of SH-1 only the preprocessor
// can answer.
Platform currentPlatform();

// The impure half of the shell decision: read the test hooks, the platform
// and the screen, and hand them to the pure shell::kindFor. In order:
//   1. TICKTIMER_SHELL=desktop|ios|android  - names the shell outright;
//   2. TICKTIMER_COMPACT                    - the older hook, kept as an
//      alias: set means android, "0" means desktop;
//   3. kindFor(currentPlatform(), screenIsCompact()).
Kind pick();

// Build the leaf class for `kind`. The ONE place that maps a Kind to a
// class, so main() and the screenshot tool cannot drift apart.
std::unique_ptr<Shell> make(Kind kind, const QString& username = QString());

} // namespace shell

class Shell : public QMainWindow
{
    Q_OBJECT

public:
    // Called by main() once login has produced a session token. Sync is a
    // capability the window GAINS, not a constructor concern — the window
    // builds identically with or without it, which also keeps every existing
    // test that constructs a Shell working untouched.
    void enableSync(const QString& serverUrl, const QString& token);

    // v30.2 — start with NO session, on this machine's local planner.
    //
    // The window is fully usable: everything except sync is local anyway.
    // What this adds is a quiet retry — a remembered device is offered to the
    // server on a timer, and the first time it is accepted, enableSync() runs
    // and the Sync button appears mid-session. Nobody is asked to do anything;
    // the phone that spent the morning on mobile data simply catches up when
    // it gets home.
    //
    // Safe to have never been called: a window that was never offline has no
    // timer and no retry, and enableSync() guards against running twice.
    //
    // `serverField` is the first login's answer, carried so the sign-in the
    // offline banner offers later asks the same question the same way: on
    // the web build, with no address field.
    void beginOffline(const QString& serverUrl,
                      LoginDialog::ServerField serverField);

    // v31 — the format floor (design-addendum-format-floor.md). True when the
    // planner on disk was written by a NEWER TickTimer and was therefore not
    // opened at all. main() checks this BEFORE show(): a window built over a
    // refused planner must never reach the screen, because everything in it
    // would be a lie the user could then edit and autosave. plannerError()
    // carries the sentence naming both versions.
    bool    plannerRefused() const { return m_plannerRefused; }
    QString plannerError() const;

private:
    // v30.4.3 — the two halves of coming back online, shared by the silent
    // retry and the button, so they cannot drift into doing it differently.
    void goOnline(const QString& serverUrl, const QString& token);
    void addSignInButton();

public:

    // Which of the three shells this window is. Set once by the leaf's
    // constructor and never changed (SH-1).
    shell::Kind kind() const { return m_kind; }

protected:
    // PROTECTED: only a leaf (DesktopShell, IosShell, AndroidShell) may
    // construct this, and each passes its own Kind. That is what makes
    // "which shell am I?" a fact of the object's type rather than something
    // re-asked from the screen.
    //
    // The logged-in username scopes local storage to this account
    // (data-<username>.json) and the sync-state keys. An empty one - what
    // every test that builds a bare shell passes - keeps using the legacy
    // global file unchanged.
    Shell(shell::Kind kind, const QString& username);

public:

    // Exists for ONE reason, and it is not resource cleanup — Qt's parent
    // tree handles that. During ~QWidget the children are destroyed one by
    // one, and the page stack emits currentChanged as it goes. That reaches
    // reflectCurrentPage(), which then touches header widgets that have
    // already been deleted: a segfault at the very end of every session, in a
    // handler that is perfectly correct while the window is alive.
    ~Shell() override;

    // Show a page by index (0 Calendar, 1 Upcoming, 2 Activities,
    // 3 Special days, 4 Pomodoro, 5 Archive, 6 Assistant),
    // keeping the nav highlight in sync. Exists mainly for the
    // screenshot tool — the UI itself navigates via the nav buttons.
    //
    // v25 note: 6 is the Assistant even though its rail button sits ABOVE
    // Archive's. Page index is identity (old callers keep working); rail
    // position is layout. m_navButtons is built in page-index order so this
    // function's highlight stays correct.
    void showPage(int index);

    // UX-3: show a page the user will want to come BACK from - Special days
    // reached from Upcoming, Archive from the menu. Pushes a closer onto
    // NavStack that returns to the page we left; the phone header grows a
    // chevron while it is there. A tab or rail button moving on drops it:
    // tabs are not history (HIG and Material agree).
    void pushPage(int index);

    // UX-1: re-read the Features registry and TELL the navigation, the
    // planner and the header. Called once after construction and after
    // Settings is accepted - pull, not push, like applyDisplayPrefs().
    // Public for the same reason showPage() is: a seam the tests press.
    void applyFeatures();

protected:
    // The window's close is our shutdown hook: commit any live interval,
    // final save, then let the close proceed. DesktopShell overrides it to
    // save the window's own memory first, then calls this.
    void closeEvent(QCloseEvent* event) override;

    // ---- two-phase construction (slice S2) --------------------------------
    // The constructor loads the data; build() makes the window. Every LEAF
    // constructor ends with build() - see the note above Shell::build() in
    // the .cpp for why the constructor itself cannot do it.
    void build();

    // ---- where a shell may add its own chrome -----------------------------
    // The header is one flat row and the body is a stack of layers, so ORDER
    // is the design. build() calls buildChrome() once per slot, at the exact
    // moment that place is being built.
    enum class ChromeSlot {
        HeaderLeading,  // before the brand: rail toggle / chevron + avatar
        HeaderTitle,    // after the brand: the desktop's tagline
        HeaderTrailing, // after the per-page action: the desktop's "+ Capture"
        HeaderEnd,      // last in the row: the desktop's welcome
        BesideThePages, // left of the page stack: the rail's frame
        OverThePages,   // floating over the body: the phone's big +
        BelowThePages,  // under the tracking pill: the phone's tab bar
        Finished,       // everything exists: tray, the window's memory
    };

    // ---- THE HOOKS --------------------------------------------------------
    // Each has a body here, so a shell overrides only what it has. That is
    // the SHELL side of the design; the core contract (CorePort, slice S4)
    // is the opposite on purpose - every function pure.
    virtual void prepareWindow() {}
    virtual void buildChrome(ChromeSlot) {}
    virtual void pageChanged(int /*index*/) {}
    virtual void featuresChanged() {}
    virtual void chromeModeChanged(responsive::Mode) {}
    // A Sync / Share / Sign-in button was made: where does it go? The base
    // hides it - a phone reaches all three through the profile menu.
    virtual void placeAccountButton(QToolButton* button);
    // On Special days, does the header name the way back ("Upcoming")? The
    // desktop: yes. A phone: no, its chevron is the way back (UX-3).
    virtual bool headerNamesTheWayBack() const { return false; }
    // Room the Undo bar must leave in the bottom-right corner.
    virtual int bottomRightClearance() const { return 0; }
    // A line for someone at a keyboard, shown once at startup.
    virtual QString startupDiagnostic() const { return QString(); }

    // ---- one door for transient status text (v30.7) ------------------------
    // The callers say WHAT happened; the shell decides where a message of
    // that kind belongs. Base: a toast. DesktopShell: its status bar.
    virtual void say(const QString& text, int msecs = 5000);

    // ---- what a leaf may reach --------------------------------------------
    // Borrowed, never owned. Valid from the first buildChrome() call on.
    QWidget*     headerWidget() const { return m_header; }
    QHBoxLayout* headerLayout() const { return m_headerLayout; }
    QWidget*     bodyWidget() const { return m_body; }
    QHBoxLayout* bodyLayout() const { return m_bodyLayout; }
    QVBoxLayout* rootLayout() const { return m_rootLayout; }
    QWidget*     centralArea() const { return m_central; }
    PlannerPage*    planner() const { return m_planner; }
    ActivitiesPage* activities() const { return m_activities; }
    const QString&  username() const { return m_username; }
    QString dataFilePath() const { return m_store.filePath(); }
    bool    pageIsPushed() const { return m_pageNavToken != 0; }
    void    openCapture(); // the quick-add overlay (Ctrl+N)

    // The actions the rail and the profile menu share - ONE function each.
    void buildProfileMenu(class QMenu* menu);
    void openSettings();

private:
    void setupNotifications(); // three clients: the Pomodoro's phaseEnded,
                               // and the agenda's own voice (AlarmService::
                               // due, carrying both starts and ends). The
                               // tray is guarded separately and carries
                               // none of them.

    // ---- one truth for "which page am I on" -------------------------------
    // The highlight is DERIVED from the stack, never pushed by whoever
    // happened to fire. Two navigations (the desktop rail and the phone's
    // bottom bar) would otherwise mean four push sites that must agree; this
    // is the same "Derive, don't store" rule the Sync glyph already follows.
    void reflectCurrentPage(int index);

    // UX-2: forget this device and quit; the next launch asks who you are.
    void signOut();
    void openSyncDialog();
    void openSharingDialog();
    void promptSignIn();

    void applyChromeMode(responsive::Mode mode);

    // Declaration ORDER matters here, and it's a genuine C++ lesson:
    // members are constructed top-to-bottom and destroyed bottom-to-top.
    // TrackerService holds a pointer to AppData, so AppData is declared
    // FIRST (born first, dies last) — the tracker can never outlive the
    // data it points into.
    AppData        m_data;
    JsonStore      m_store;
    TrackerService m_tracker;

    QStackedWidget* m_pages = nullptr;

    // Watches the PAGE STACK's width, not the window's — toggling the rail
    // changes the former by 190px without touching the latter. Parented to
    // the stack, so it needs no cleanup here.
    ResponsiveWatcher* m_responsive = nullptr;
    // ---- which SHELL this window is ---------------------------------------
    // Decided ONCE, at construction, from the device — not from the container
    // width. A desktop user who narrows a window is rearranging a desktop app;
    // they must not lose Archive, Ctrl+B or the rail because of it. See
    // docs/design-addendum-shells.md, SH-1.
    bool m_plannerRefused = false; // set in the constructor by a TooNew load
    const shell::Kind m_kind;

    // Phase one's findings, said by build() once there is a window.
    bool    m_built    = false;
    bool    m_migrated = false;
    bool    m_adopted  = false;
    QString m_recoveryMessage;
    QString m_pendingSay; // a say() from before the notifier existed

    // The skeleton the leaves add their chrome to.
    QWidget*     m_central    = nullptr;
    QVBoxLayout* m_rootLayout = nullptr;
    QWidget*     m_header     = nullptr;
    QWidget*     m_body       = nullptr;
    class QHBoxLayout* m_bodyLayout = nullptr;

    ActivitiesPage* m_activities = nullptr; // typed: PhoneShell listens
                                            // for its life-area sheet
    int m_pageNavToken = 0;  // our NavStack entry for the pushed page, or 0
    int m_pushedFrom   = -1; // the page Back returns to
    int m_pushedTo     = -1; // the page that was pushed

    // The header's top-right slot, on every shell. ONE button, re-labelled and re-aimed
    // per page — Glance on the calendar, the area switcher on Activities,
    // nothing elsewhere. A per-page control belongs at the top right of the
    // SCREEN, which is where a thumb reaches for it; putting it inside the
    // page's own panel buried it in the content it acts on.
    class QPushButton*  m_headerAction = nullptr;
    // Only OUR wiring, so re-aiming the button can undo exactly what it did.
    // QObject::disconnect() with no arguments severs every connection the
    // object has — including ones Qt made internally — which is a sledgehammer
    // that shows up later as a crash somewhere else entirely.
    QMetaObject::Connection m_headerActionConn;
    // The corner "... · Undo" bar after a drag on the calendar (31.2.0). It
    // places itself; the window only creates it and passes offers along.
    class UndoBar* m_undoBar = nullptr;
    // UX-4: the running tracker, below the pages, on every page but the
    // calendar (whose Now card says the same thing).
    class TrackingPill* m_pill = nullptr;
    // Set the moment destruction begins. ~QWidget destroys children one by
    // one and the page stack emits currentChanged as it goes, so a handler
    // that is perfectly correct while the window lives will happily touch
    // widgets that no longer exist.
    bool m_tearingDown   = false;
    class QHBoxLayout* m_headerLayout = nullptr; // margins tighten when narrow
    PlannerPage*  m_planner = nullptr; // typed: Settings re-applies prefs here
    PomodoroEngine* m_pomodoro     = nullptr; // app-lifetime, like m_tracker
    PomodoroLink*   m_pomodoroLink = nullptr; // engine→tracker adapter
    AlarmService*   m_alarms  = nullptr;       // owns the whole schedule
    // HOW THE APP SPEAKS, chosen once at construction (v30.6). A
    // unique_ptr and not a QObject child: Notifier has no signals and no
    // place in a widget tree, so plain exclusive ownership is the honest
    // tool. Destroyed with the window, deterministically.
    std::unique_ptr<Notifier> m_notifier;
    AffordabilityService* m_afford = nullptr;  // "Lab 4 is looking tight" (v28)
    CheckInService* m_checkIn = nullptr;       // the morning knock (v28.2p2)
    ChatPage*       m_chat    = nullptr;       // typed: the check-in opens it
    DebugPanel*     m_debug   = nullptr;       // lazy; Ctrl+Shift+D (v28.10)
    QString       m_username; // scopes local storage + sync state
    SyncClient*   m_syncClient  = nullptr;
    // v30.2 — the offline retry. Non-null only between beginOffline() and
    // the first successful resume, after which it stops and is never armed
    // again: once sync exists, keeping a login timer alive would be a second
    // thing racing to create it.
    class QToolButton* m_signInBtn       = nullptr; // offline: the way back
    class QTimer*      m_reconnect       = nullptr;
    class AuthClient*  m_reconnectClient = nullptr;
    QString            m_offlineServerUrl;
    LoginDialog::ServerField m_offlineServerField =
        LoginDialog::ServerField::Editable;
    SyncService*  m_sync        = nullptr;
    ShareClient*  m_shareClient = nullptr; // share & compare (needs the token)
    QuickCaptureOverlay* m_capture = nullptr; // Ctrl+N global quick-add (v21.1)
};
