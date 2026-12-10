#include "Shell.h"

#include "AndroidShell.h"
#include "DesktopShell.h"
#include "IosShell.h"

#include "NavStack.h" // UX-3 - the one Back stack
#include "FeatureRegistry.h" // UX-1 - the Features registry
#include "TrackingPill.h" // UX-4 - the running tracker on every page

#include "ActivitiesPage.h"
#include "ArchivePage.h"
#include "ChatPage.h"
#include "PlannerPage.h"
#include "TaskDetailPanel.h"
#include "QuickCaptureOverlay.h"
#include "UndoBar.h" // 31.2.0 - the corner Undo after a calendar drag
#include "SpecialDaysPage.h"
#include "UpcomingPage.h"
#include "AlarmService.h"
#include "Notifier.h"
#include "DebugPanel.h"
#include "AffordabilityService.h"
#include "CheckIn.h"
#include "CheckInService.h"
#include "ChatSession.h"
#include "MemoryStore.h"
#include "PomodoroEngine.h"
#include "PomodoroLink.h"
#include "PomodoroPage.h"
#include "Prefs.h"
#include "Theme.h"
#include "Touch.h" // v30.7 — the 48dp minimum, as a value
#include "Widgets.h"

#include <QApplication>
#include <QCloseEvent>
#include <QEvent>
#include <QGuiApplication>
#include <QMoveEvent>
#include <QPainter>
#include <QRect>
#include <QResizeEvent>
#include <QMetaObject>
#include <QScreen>
#include <QTimer>

#include <optional>
#include <QSystemTrayIcon>
// The three-tier sound ifdef that used to live here went to
// DesktopNotifier.cpp with the code that used it (v30.6). This file is now
// free of platform preprocessor entirely — the one place that still asks
// what platform this is, for notification purposes, is notify::make().
#include "NotificationToast.h"
#include <QFile>
#include <functional>
#include <QHBoxLayout>
#include <QSettings>
#include <QKeySequence>
#include <QShortcut>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>

#include "SettingsDialog.h"
#include "ShareClient.h"
#include "SharingDialog.h"
#include "AuthClient.h"
#include "SessionStore.h"
#include "LoginDialog.h"
#include "SyncClient.h"
#include "UpdateBanner.h"
#include "UpdateClient.h"
#include "Version.h"
#include "MobileNavBar.h"
#include <QMenu>
#include "ResponsiveWatcher.h"
#include "SyncDialog.h"
#include "SyncService.h"

Shell::Shell(shell::Kind kind, const QString& username)
    // Per-account file when logged in; the global data.json when not. This
    // one line is what makes two accounts on one machine keep separate local
    // planners.
    : m_username(username)
    , m_store(JsonStore::filePathForUser(username))
    , m_tracker(&m_data)
    , m_kind(kind)
{
    setWindowTitle(tr("TickTimer"));

    // ---- THE autosave line (wired FIRST, before any data exists) ----------
    // Every changed() — one keystroke in a note, one committed segment,
    // one heartbeat — flows through here to the disk. QSaveFile makes each
    // write atomic, so there is never a moment when the file is half-written.
    // Order matters: connect BEFORE loading/seeding, so even the first-run
    // seed categories are saved the instant they're created. (Loading
    // itself doesn't re-trigger a save — resetFrom deliberately stays
    // silent, exactly for this wiring.)
    connect(&m_data, &AppData::changed, this, [this]() {
        if (!m_store.save(m_data))
            say(tr("Save failed: %1").arg(m_store.errorMessage()));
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

    // m_recoveryMessage is shown by build(), once there is a window to say it.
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
}

// ---------------------------------------------------------------------------
// build() - phase two (design-addendum-shells.md, slice S2).
//
// WHY THE WINDOW IS NOT BUILT IN THE CONSTRUCTOR. A constructor cannot call a
// subclass's virtual function: while Shell's constructor runs the object is
// still only a Shell, so buildChrome() would run the empty base version and
// no shell would get its chrome. So the constructor above loads the data and
// builds no widget, and each LEAF's constructor ends with build(). The leaves
// are `final`: inside the constructor body of a final class the object is
// already its full type, so every hook below reaches the right shell.
// ---------------------------------------------------------------------------
void Shell::build()
{
    if (m_built)
        return;
    m_built = true;

    prepareWindow(); // the status bar and the size the window is born at

    // ---- chrome: header, left nav, page stack ------------------------------
    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto* header = new QWidget(central);
    header->setStyleSheet(
        "background: white; border-bottom: 1px solid #E2E6E0;");
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(24, 14, 24, 14);
    m_headerLayout = headerLayout;
    m_header     = header;
    m_central    = central;
    m_rootLayout = rootLayout;

    // The header is ONE flat row and its order is the design, so each shell
    // adds its own widgets at named places (ChromeSlot) rather than at the
    // end. Here: the desktop's rail toggle; the phone's chevron and avatar.
    buildChrome(ChromeSlot::HeaderLeading);
    headerLayout->addSpacing(14);

    auto* brand = new QLabel(tr("TickTimer"), header);
    brand->setObjectName("h1");
    brand->setStyleSheet("border: none;");
    headerLayout->addWidget(brand);
    headerLayout->addSpacing(10);
    buildChrome(ChromeSlot::HeaderTitle); // the desktop's tagline
    headerLayout->addStretch(1);

    // ---- global quick-add (v21.1): one shortcut, from anywhere -------------
    // The overlay is built once and summoned on demand; the header button is
    // the discoverable twin of the shortcut (a shortcut nobody finds is a
    // feature nobody has).
    m_capture = new QuickCaptureOverlay(&m_data, this);
    {
        QSettings settings;
        m_capture->setDefaultCategoryId(
            settings.value(QStringLiteral("capture/lastCategoryId")).toString());
    }
    connect(m_capture, &QuickCaptureOverlay::taskCaptured, this,
            [this](const QString& catId) {
                // "Capture memory": the next summon defaults to wherever you
                // threw the last one — most brain-dumps go to the same bucket.
                QSettings settings;
                settings.setValue(QStringLiteral("capture/lastCategoryId"),
                                  catId);
                m_capture->setDefaultCategoryId(catId);
            });
    // The phone's per-page action, far right of the header. Built before the
    // capture button so it sits at the end of the row on the desktop too
    // (where it is never shown).
    m_headerAction = new QPushButton(header);
    m_headerAction->setObjectName(QStringLiteral("headerAction"));
    m_headerAction->setCursor(Qt::PointingHandCursor);
    m_headerAction->hide();
    headerLayout->addWidget(m_headerAction);
    headerLayout->addSpacing(10);

    buildChrome(ChromeSlot::HeaderTrailing); // the desktop's "+ Capture"
    headerLayout->addSpacing(10);
    // ApplicationShortcut: fires with focus on ANY page — that is the point.
    auto* captureShortcut =
        new QShortcut(QKeySequence(QStringLiteral("Ctrl+N")), this);
    captureShortcut->setContext(Qt::ApplicationShortcut);
    connect(captureShortcut, &QShortcut::activated, this,
            [this]() { m_capture->popup(); });

    buildChrome(ChromeSlot::HeaderEnd); // the desktop's "Welcome, x"

    auto* body = new QWidget(central);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);
    m_body       = body;
    m_bodyLayout = bodyLayout;

    // The desktop's rail goes here, left of the pages (DesktopShell).
    buildChrome(ChromeSlot::BesideThePages);

    m_pages = new QStackedWidget(body);
    m_planner = new PlannerPage(&m_data, &m_tracker, m_pages);
    m_pages->addWidget(m_planner);
    m_pages->addWidget(new UpcomingPage(&m_data, m_pages));
    m_activities = new ActivitiesPage(&m_data, m_pages);
    m_pages->addWidget(m_activities);
    m_pages->addWidget(new SpecialDaysPage(&m_data, m_pages));
    // The Pomodoro machine is app-lifetime state, exactly like m_tracker
    // (the page is just its biggest face). Built here so the link adapter
    // can hold both services, and so notifications outlive any page.
    m_pomodoro     = new PomodoroEngine(this);
    m_pomodoroLink = new PomodoroLink(m_pomodoro, &m_tracker, this);
    m_pages->addWidget(new PomodoroPage(m_pomodoro, m_pomodoroLink,
                                        &m_tracker, &m_data, m_pages));
    // HOW THIS APP SPEAKS, decided once (v30.6). Built BEFORE the services
    // that talk through it, and before setupNotifications() wires them —
    // construction order is the cheapest kind of guarantee.
    m_notifier = notify::make(this);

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
    // ...and the schedule goes wherever this platform keeps schedules: a
    // no-op on desktop (our own timer already has it), the OS on Android.
    connect(m_alarms, &AlarmService::scheduleChanged, this,
            [this](const QVector<alarms::Alarm>& schedule) {
                m_notifier->publish(schedule);
            });

    // v28.0 — the proactive heads-up, with NO model in it. The whole
    // pipeline (trigger → verdict → manners → sentence) already works;
    // 28.1 swaps only the sentence-writer. The service sends finished
    // text, unlike BlockAlarm's ids-then-resolve, because the sentence is
    // BUILT from a Report computed at sweep time — re-deriving it at toast
    // time would just run the same query twice for the same instant.
    m_afford = new AffordabilityService(&m_data, this);
    // One assistant, one voice: the nudge speaks in whatever persona the
    // chat is set to. Injected (see the service header for why).
    m_afford->setPersonaProvider(
        [] { return chat::configuredPersonaBand(); });
    connect(m_afford, &AffordabilityService::nudge, this,
            [this](const QString& title, const QString& body,
               const QString& /*taskId — the §G.1 action's seam, unused
                                until the check-in gives tapping a toast
                                somewhere to GO*/) {
                ToastSpec spec;
                spec.title = title;
                spec.body  = body;
                spec.kind  = ToastSpec::Kind::Alert; // danger-red accent
                spec.msecs = 9000; // longer than a block alarm: this one
                                   // carries numbers worth actually reading
                m_notifier->announce(spec);
            });

    // v28.2p2 — the morning knock. The toast's action row meets the
    // consumer it was built for (v28.0's seam, §G.1's shape): notification
    // → tap → the Assistant opens with the check-in waiting. Index 6 by
    // IDENTITY, per the stack's own comment above.
    m_checkIn = new CheckInService(&m_data, this);
    connect(m_checkIn, &CheckInService::offer, this,
            [this](const QString& title, const QString& body) {
                ToastSpec spec;
                spec.title      = title;
                spec.body       = body;
                spec.kind       = ToastSpec::Kind::Info; // an invitation,
                                                         // not an alarm
                spec.msecs      = 12000; // mornings are slow; so is this
                spec.actionText = tr("Check in");
                spec.onAction   = [this]() {
                    showPage(6);
                    m_chat->beginCheckIn();
                };
                m_notifier->announce(spec);
            });

    setupNotifications();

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
    const auto armMidnightRoll = [this](auto&& self) -> void {
        const QDateTime nextMidnight(QDate::currentDate().addDays(1),
                                     QTime(0, 0, 5)); // +5 s: land safely
                                                      // PAST the boundary
        QTimer::singleShot(
            QDateTime::currentDateTime().msecsTo(nextMidnight), this,
            [this, self]() {
                m_data.syncSchedules(QDate::currentDate());
                m_data.expireDismissals(QDateTime::currentDateTime());
    m_data.trimMoods(QDate::currentDate(),
                     checkin::Rule().retentionDays); // §G.2: forgetting is
                                                     // a domain promise
                self(self); // re-arm for the following midnight
            });
    };
    armMidnightRoll(armMidnightRoll);
    m_pages->addWidget(new ArchivePage(&m_data, m_pages)); // index 5 — the quiet room
    // index 6 — the assistant (v25). Appended LAST although its nav button
    // sits above Archive's, because the stack index is an identity other code
    // already relies on (showPage(5) is Archive in the screenshot tool and in
    // every note that mentions it). Inserting in visual order would have
    // renumbered a page behind an unrelated feature's back — the classic
    // "index means position" trap. Visual order is the rail's business;
    // identity is the stack's.
    m_chat = new ChatPage(&m_data, m_pages);
    m_pages->addWidget(m_chat);

    // Every page is built; from here on the stack's width is what decides how
    // they arrange themselves. Attached AFTER the pages so that the first
    // dispatch reaches all of them, and to the STACK rather than to the
    // window because hiding the rail resizes the stack alone.
    // Wired BEFORE anything can change the page — a late connect leaves the
    // very first highlight stale, which looks like "the rail forgot where I
    // am" and is invisible in code review.
    connect(m_pages, &QStackedWidget::currentChanged,
            this, &Shell::reflectCurrentPage);

    m_responsive = new ResponsiveWatcher(m_pages);

    // The header is a SIBLING of the page stack, not a descendant, so it
    // never receives the event — it listens to the signal instead. Signal for
    // the watcher's owner, events for its subtree.
    //
    // Note what this makes true: the chrome follows the CONTENT AREA's size
    // class, not the window's. Open the rail on a 700px window and the stack
    // drops to ~510px, so the tagline yields with it. That is the right
    // answer anyway — the slogan is the first thing that should go when the
    // part of the window doing actual work gets cramped.
    connect(m_responsive, &ResponsiveWatcher::modeChanged, this,
            [this](responsive::Mode mode) { applyChromeMode(mode); });
    applyChromeMode(responsive::modeOf(m_pages)); // pull at birth

    bodyLayout->addWidget(m_pages, 1);

    // Floating children of `body`, created BEFORE the Undo bar and the detail
    // panel on purpose: child order decides z-order among unlayouted
    // siblings, and the drawer must cover the phone's +. The desktop fills
    // its rail here too, so its buttons are created where they always were.
    buildChrome(ChromeSlot::OverThePages);
    // ---- the Undo bar (31.2.0, move-and-swap §M.12) -------------------------
    // The capture button's construction: a child of `body`, kept out of
    // bodyLayout, so it floats over the page's bottom-right corner and
    // reserves nothing - "I don't want it on the calendar as it takes up
    // space". It moves itself when body resizes. On a phone the capture
    // button owns that corner, so the bar sits above it. Created before the
    // detail panel for the z-order reason given above.
    m_undoBar = new UndoBar(body);
    if (const int clearance = bottomRightClearance())
        m_undoBar->setBottomClearance(clearance);
    connect(m_planner, &PlannerPage::undoBarRequested, this,
            [this](const QString& text, const UndoAction& onUndo) {
                m_undoBar->offer(text, onUndo);
            });

    // v28.6.1 — the task-detail OVERLAY. Deliberately NOT in bodyLayout:
    // the v28.6.0 docked version squeezed the pages and read as part of
    // the Activities panel (owner feedback, first session). As an overlay
    // child of `body` it floats IN FRONT — scrim dims the content, drawer
    // slides over it, click-away closes. Found by runTaskDetail via
    // findChild from window(), so this line is still the panel's entire
    // integration.
    new TaskDetailPanel(&m_data, body);

    rootLayout->addWidget(header);
    rootLayout->addWidget(body, 1);

    // ---- the running tracker, on every page (UX-4) -------------------------
    // A layout child between the pages and the phone's tab bar: it RESERVES
    // its strip, so no page paints under it. Hidden while idle, and on the
    // calendar, where the Now card is already the same sentence.
    m_pill = new TrackingPill(&m_data, &m_tracker, central);
    connect(m_pill, &TrackingPill::openRequested, this,
            [this](const QString& eventId) {
                showPage(0);
                if (m_planner)
                    m_planner->openBlock(eventId);
            });
    rootLayout->addWidget(m_pill);

    // ---- the phone's navigation: PhoneShell adds its tab bar here ----------
    buildChrome(ChromeSlot::BelowThePages);

    // The initial page never emits currentChanged — it was already current
    // when the connection was made — so the very first state has to be pushed
    // by hand. Without this the app opens on the Calendar with no Glance
    // button until you visit another page and come back, which is the kind of
    // "only wrong once, at the start" bug that survives a lot of testing.
    reflectCurrentPage(m_pages->currentIndex());
    setCentralWidget(central);

    // The data-file path is a desktop diagnostic, so only DesktopShell
    // answers this. The rarer notes below still show on every shell: those
    // say something happened to the planner, which every platform must hear.
    QString startupNote = startupDiagnostic();
    if (m_adopted)
        startupNote = tr("Welcome — your existing planner was moved into "
                         "your account. ") + startupNote;
    if (m_migrated)
        startupNote = tr("Welcome to TickTimer — your existing data "
                         "moved in with the new name.");
    if (!m_recoveryMessage.isEmpty())
        startupNote = m_recoveryMessage; // rarer and more important: it wins
    if (!m_pendingSay.isEmpty())
        startupNote = m_pendingSay; // said before there was a voice (say())
    if (!startupNote.isEmpty())
        say(startupNote, /*ms=*/8000);

    // v28.10 — the seams, reachable (see DebugPanel.h for the why). Lazy:
    // most launches never press the chord, so most launches never pay for
    // the panel. The two lambdas ARE the composition-root's contribution —
    // which text is "the briefing" and which objects own clocks is wiring
    // knowledge, and it stays here with the rest of the wiring.
    auto* debugChord = new QShortcut(
        QKeySequence(QStringLiteral("Ctrl+Shift+D")), this);
    connect(debugChord, &QShortcut::activated, this, [this]() {
        if (!m_debug) {
            m_debug = new DebugPanel(
                m_afford, m_checkIn, m_alarms,
                [this] { return m_chat->currentBriefing(); },
                [this](const std::optional<QDateTime>& fake) {
                    // One rewire, every clock: the panel promises "the app
                    // judges this moment", so a service left on the wall
                    // clock here would make the panel a liar.
                    std::function<QDateTime()> now =
                        fake ? std::function<QDateTime()>(
                                   [t = *fake] { return t; })
                             : std::function<QDateTime()>([] {
                                   return QDateTime::currentDateTime();
                               });
                    m_afford->setNowProvider(now);
                    m_checkIn->setNowProvider(now);
                    m_chat->nowProvider = now;
                },
                [this]() -> QString {
                    // The panel plays the model (v29.0). Refresh the
                    // handle world first: a proposal must speak THIS
                    // turn's names or die in validate() — which is
                    // itself worth demonstrating, but not by default.
                    m_chat->currentBriefing();
                    const verbs::HandleMap& handles = m_chat->handles();
                    for (const Task& t : m_data.tasks()) {
                        if (t.done || t.archived || t.estimateMinutes != 0)
                            continue;
                        const int at = handles.taskIds.indexOf(t.id);
                        if (at < 0)
                            continue; // beyond the briefing's cap this turn
                        verbs::Proposal p;
                        p.targetHandle =
                            QStringLiteral("T%1").arg(at + 1);
                        p.estimateMinutes = 90; // a visibly sample-ish guess
                        if (!t.dueDate.isValid())
                            p.dueDate = QDate::currentDate().addDays(2);
                        m_chat->presentProposal(p, verbs::Role::Intake);
                        return tr("Proposed for '%1' — the card is waiting "
                                  "in the Assistant chat.")
                            .arg(t.title);
                    }
                    return tr("No unsized open task in this turn's "
                              "briefing — capture one first (Ctrl+N).");
                },
                [this]() -> QString {
                    // v29.1 — the interview, from the panel. beginIntake
                    // refreshes its own handle world and triages; the
                    // status line reports which way it went.
                    return m_chat->beginIntake()
                               ? tr("Interview started — the question is "
                                    "waiting in the Assistant chat.")
                               : tr("Nothing interview-worthy right now "
                                    "(everything is sized, skipped, or "
                                    "the queue is empty).");
                },
                [this]() -> QString {
                    // v30.6 — the forward schedule, rendered. The first
                    // line is the one that actually matters when a phone
                    // stays silent: it says WHO is holding this list. If
                    // the platform holds it, everything below is what
                    // Android will ring whether or not this app is alive;
                    // if we hold it, nothing below survives closing the
                    // app, which on a desktop is fine and on a phone is
                    // the whole bug.
                    QStringList out;
                    out << (m_notifier->deliversSchedule()
                                ? tr("Held by the PLATFORM (survives the app "
                                     "closing).")
                                : tr("Held by THIS PROCESS (dies with the "
                                     "app)."));
                    out << (m_notifier->canSpeak()
                                ? tr("Allowed to post notifications: yes.")
                                : tr("Allowed to post notifications: NO — "
                                     "every alarm below will be dropped in "
                                     "silence."));
                    out << QString();

                    const QVector<alarms::Alarm>& schedule =
                        m_alarms->schedule();
                    if (schedule.isEmpty()) {
                        out << tr("(nothing scheduled in the next %1 hours)")
                                   .arg(m_alarms->rule.horizonHours);
                    }
                    for (const alarms::Alarm& a : schedule) {
                        out << QStringLiteral("%1  %2\n    %3\n    key=%4")
                                   .arg(a.at.toString(
                                            QStringLiteral("ddd yyyy-MM-dd HH:mm")),
                                        a.title, a.body, a.key);
                    }
                    return out.join(QChar('\n'));
                },
                this);
        }
        m_debug->show();
        m_debug->raise();
        m_debug->activateWindow();
    });

    // v29.0 — §B's cheap insurance, wired where the file path lives. A
    // rolling single copy: the state BEFORE the most recent Apply, not an
    // archive (archives are what version control is for). No UI, no
    // button — a file that exists if it is ever needed.
    m_chat->preApplyHook = [this]() {
        const QString src = m_store.filePath();
        const QString dst = src + QStringLiteral(".pre-apply");
        QFile::remove(dst);
        QFile::copy(src, dst);
    };

    // v30.0 — the memory band (§L), wired here for the same reason the hook
    // above is: this is where the account, and therefore the file path, is
    // known. Login scopes memory exactly as it scopes the planner, so the
    // two paths are chosen from the same username and can never drift.
    //
    // Read on every turn rather than cached at startup. The file is meant to
    // be opened and corrected by hand, so an edit must take effect on the
    // next question, not the next launch.
    m_chat->memoryBandProvider = [this]() {
        return memory::promptBand(
            MemoryStore(MemoryStore::pathForUser(m_username)).load());
    };

    // LAST, on purpose. Everything above adds widgets, and adding widgets
    // changes the window's size hint — restore the remembered rectangle
    // before the chrome is built and the layout gets a vote it shouldn't
    // have. Also before show(): restoring geometry to an already-visible
    // window is a visible jump.
    applyFeatures(); // UX-1: before the window is seen, so nothing flickers off
    // The desktop restores its remembered rectangle HERE (see DesktopShell):
    // after the chrome exists, before show().
    buildChrome(ChromeSlot::Finished);
}

void Shell::applyChromeMode(responsive::Mode mode)
{
    const bool compact = mode == responsive::Mode::Compact;

    if (m_headerLayout)
        // v30.7 — 4px top and bottom on a phone instead of 14. Around a
        // 48dp avatar that is a 56dp bar, against Material's 64dp app bar
        // and the 76dp this used to be. Owner's report: "comparing it to
        // Google Calendar and TickTick, it is indeed too big". The
        // desktop keeps 14 — it has the room, and there the header is
        // not competing with the only thing on the page.
        m_headerLayout->setContentsMargins(compact ? 10 : 24, compact ? 4 : 14,
                                           compact ? 10 : 24, compact ? 4 : 14);

    // Density, through the ONE place that owns how this app looks. Re-applying
    // the sheet re-polishes every widget, which is why it is done here — on an
    // actual mode CHANGE, which is rare by construction — and not from
    // anything that fires per resize.
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance()))
        app->setStyleSheet(theme::appStyleSheet(compact));

    // What else yields is the shell's own business: the desktop's slogan
    // and welcome; on a phone, any width held beyond the screen.
    chromeModeChanged(mode);
}

void Shell::say(const QString& text, int msecs)
{
    // The BASE voice is a toast: transient by construction, already the
    // app's voice for the block alarms, and it costs no strip of the screen.
    // DesktopShell overrides this with its status bar, which a desktop has
    // room for. A do-nothing base was rejected: a lost "Save failed" is a
    // bug, not a default.
    //
    // Before build() there is no notifier yet (the autosave can fail while
    // the constructor seeds a first run). The line is kept and shown as the
    // startup note instead of being dropped.
    if (!m_notifier) {
        m_pendingSay = text;
        return;
    }
    ToastSpec spec;
    spec.title = text;
    spec.msecs = msecs;
    m_notifier->announce(spec);
}

void Shell::placeAccountButton(QToolButton* button)
{
    // No rail here to hold it. Hidden rather than deleted: the button is
    // also STATE (m_signInBtn being non-null is how the profile menu knows
    // to offer "Sign in to sync"), so it must go on existing.
    if (button)
        button->hide();
}

void Shell::openCapture()
{
    if (m_capture)
        m_capture->popup();
}

void Shell::setupNotifications()
{
    // The notifier lives HERE, not in the engine (which must stay liftable
    // and UI-free) and not in the page (which may be hidden — being hidden
    // is the whole scenario a notification exists for). It now serves THREE
    // clients — the Pomodoro's phase ends, the agenda's block starts, and
    // the tracked block's planned end — through one house style of toast.
    //
    // WHY THERE IS NO LONGER AN EARLY RETURN HERE (v30.6). This function
    // used to open with `if (!QSystemTrayIcon::isSystemTrayAvailable())
    // return;`, and that guard outlived its reason by eleven versions.
    // It was correct in v19.8, when a notification WAS a tray balloon:
    // Qt routes them through QSystemTrayIcon::showMessage and most
    // platforms only deliver them for a visible tray icon, so no tray
    // meant no notifications and returning early was honest. v19.9 then
    // replaced the balloon with NotificationToast — a window we paint,
    // which no pipeline can decline — and the guard was never revisited.
    //
    // The bill arrived on Android, which has no system tray: the function
    // returned at its first line, and the phone lost the chime, the block
    // alarm and the block-finished toast in one silent stroke. Nothing
    // logged it, because a guard doing exactly what it says is not an
    // error.
    //
    // So the tray is now guarded where the tray is actually USED (below),
    // and the notifier clients run unconditionally. The lesson worth
    // keeping: a feature check must guard the feature it names. This one
    // said "is there a tray?" and meant "can we speak at all?", and those
    // stopped being the same question the moment we owned the window.

    // The chime moved to DesktopNotifier in v30.6, along with the toast
    // it rides with: what a notification SAYS and what it SOUNDS LIKE
    // are one decision, and they now travel together on a ToastSpec
    // instead of being assembled from two places at each connect.

    // The tray is the desktop's (DesktopShell::buildTray): presence and
    // click-to-raise only, and it carries no notification traffic.

    // ---- client 1: the Pomodoro's phase ends --------------------------------
    connect(m_pomodoro, &PomodoroEngine::phaseEnded, this,
            [this](PomodoroEngine::Phase, PomodoroEngine::Phase next) {
                // The preference is read AT FIRE TIME (derive-don't-store):
                // unticking the box mid-phase silences the very next toast,
                // no stale cached flag to chase.
                if (!prefs::pomodoroNotify())
                    return;
                // v30.6: where the platform holds the schedule, the OS is
                // already going to post this one at exactly this instant
                // (alarms::forPhase put it there). Speaking here too would
                // deliver it twice whenever the app happens to be open.
                if (m_notifier->deliversSchedule())
                    return;

                const bool toBreak = (next != PomodoroEngine::Phase::Focus);
                ToastSpec spec;
                spec.title = toBreak ? tr("Focus done") : tr("Break over");
                spec.body =
                    toBreak ? tr("Time for a break — %1 on the clock.")
                                  .arg(m_pomodoro->timeText())
                            : tr("Round %1 — %2 of focus. You've got this.")
                                  .arg(m_pomodoro->round())
                                  .arg(m_pomodoro->timeText());
                spec.sound = ToastSpec::Sound::Phase;
                m_notifier->announce(spec);
            });

    // ---- client 2: the agenda's voice, both halves (v30.6) ------------------
    // One connection where there used to be two. Before v30.6 a block
    // STARTING came from BlockAlarmService and a tracked block FINISHING
    // came from TrackerService's exit door, and each composed its own
    // sentence at fire time. Both are now instants in one schedule, and
    // the sentence was written when the schedule was derived — because on
    // a phone there is no process left to write it later (Alarms.h).
    //
    // What this handler still owns is GROUPING, which is a presentation
    // decision and belongs nowhere else: two blocks starting in the same
    // poll are one toast on a desktop, where cards stack in a corner. On
    // Android they are separate notifications, which is what a shade is
    // for — and that path never reaches here at all.
    connect(m_alarms, &AlarmService::due, this,
            [this](const QVector<alarms::Alarm>& ready) {
                if (!prefs::blockStartNotify()) // one agenda voice, one pref
                    return;
                // The OS already posted these; see client 1.
                if (m_notifier->deliversSchedule())
                    return;

                QVector<alarms::Alarm> blocks;
                for (const alarms::Alarm& a : ready)
                    if (a.chime == alarms::Chime::Block)
                        blocks.append(a);
                if (blocks.isEmpty())
                    return;

                ToastSpec spec;
                spec.sound = ToastSpec::Sound::Block;
                if (blocks.size() == 1) {
                    spec.title = blocks.first().title;
                    spec.body  = blocks.first().body;
                } else {
                    spec.title = tr("%1 blocks starting now").arg(blocks.size());
                    QStringList lines;
                    for (const alarms::Alarm& a : blocks)
                        lines << a.body;
                    spec.body = lines.join(QChar('\n'));
                }
                m_notifier->announce(spec);
            });

    // ---- ask for permission to speak, if this platform has such a notion ---
    // Deferred rather than fired from the constructor: on Android the
    // request puts a system dialog in front of the user, and one that
    // arrives before the window it belongs to reads as an ambush. Two
    // seconds is the same instinct CheckInService's thirty-second delay
    // encodes — let the app finish appearing first.
    //
    // Asked once per launch and only while blocked; the answer is read back
    // by canSpeak() whenever it next matters, so nothing here awaits a
    // callback. A desktop's canSpeak() is always true, so this costs the
    // desktop build one branch and nothing else.
    if (!m_notifier->canSpeak()) {
        QTimer::singleShot(2000, this, [this] {
            if (!m_notifier->canSpeak())
                m_notifier->requestPermission();
        });
    }
}

void Shell::closeEvent(QCloseEvent* event)
{
    // Clean shutdown: stop() commits any live interval as a Segment and
    // clears the crash insurance — both of which emit changed() and hence
    // already saved. The explicit save after is belt-and-braces (it also
    // covers the nothing-was-running case where stop() is a no-op).
    m_tracker.stop();
    m_store.save(m_data);
    // The window's own memory is the DESKTOP's: DesktopShell::closeEvent
    // saves it and then calls this.
    event->accept();
}

Shell::~Shell()
{
    m_tearingDown = true;
    // The pushed page's closer captures `this`; NavStack::app() outlives us.
    if (m_pageNavToken)
        NavStack::app().remove(m_pageNavToken);
    // Stop listening BEFORE the children start disappearing. A destructor
    // body runs before ~QWidget destroys the child tree, so this is the last
    // moment at which every pointer reflectCurrentPage() touches is still
    // valid — and the first moment at which we know they are about to not be.
    if (m_pages)
        disconnect(m_pages, nullptr, this, nullptr);

    // Same reasoning, a different lifetime mismatch (v30.6). m_notifier is a
    // MEMBER, so it dies with the members — right after this body. m_alarms
    // is a QObject CHILD, so it dies later still, inside ~QObject. That
    // leaves a window in which the service is alive, its connection intact,
    // and the notifier its handler dereferences already gone. Nothing emits
    // in that window today; the point is that nothing has to, for this to be
    // a real bug the day someone adds a signal to a destructor.
    //
    // Severing it here costs one line and closes the window while every
    // pointer involved is still valid — the same "last moment everything is
    // still true" argument as above.
    if (m_alarms)
        disconnect(m_alarms, nullptr, this, nullptr);
}

void Shell::showPage(int index)
{
    if (index < 0 || index >= m_pages->count())
        return;
    m_pages->setCurrentIndex(index);
    // No setChecked here any more: reflectCurrentPage() is wired to the
    // stack's own currentChanged, so the highlight follows the page whether
    // it was changed from here, from a rail button, or from a toast's action.
}

void Shell::pushPage(int index)
{
    const int from = m_pages ? m_pages->currentIndex() : -1;
    if (from == index || from < 0)
        return;
    // One pushed page at a time. A second push REPLACES the first rather
    // than stacking: Upcoming -> Special days -> (menu) Archive -> Back
    // should land on Special days' origin, not walk a trail nobody built.
    if (m_pageNavToken)
        NavStack::app().remove(m_pageNavToken);
    m_pushedFrom = from;
    m_pushedTo   = index;
    // Set BEFORE showPage: the stack's currentChanged reaches
    // reflectCurrentPage synchronously, which reads these to decide whether
    // the change was ours (keep the entry) or a tab's (drop it).
    m_pageNavToken = NavStack::app().push(QStringLiteral("page"), [this]() {
        const int back = m_pushedFrom;
        m_pageNavToken = 0;
        showPage(back);
    });
    showPage(index);
}

void Shell::reflectCurrentPage(int index)
{
    if (m_tearingDown)
        return; // the widgets below are being deleted out from under us

    // ---- the pushed page's entry on the Back stack (UX-3) ----------------
    // Any navigation that is not the push itself - a tab, a rail button, the
    // Back closer returning - ends the pushed page's turn. Tabs are not
    // history, so the entry goes rather than piling up behind the new page.
    if (m_pageNavToken && index != m_pushedTo) {
        NavStack::app().remove(m_pageNavToken); // no-op if Back popped it
        m_pageNavToken = 0;
    }
    if (m_pill)
        m_pill->setPageSuppressed(index == 0); // the Now card has the calendar
    // The shell's own "where am I": the rail's highlight on a desktop; the
    // tab, the chevron and the + on a phone.
    pageChanged(index);


    // ---- the header's per-page action -------------------------------------
    // Re-aimed rather than rebuilt: one button, disconnected and re-wired, so
    // there is exactly one of these in the header no matter how many pages
    // eventually want one.
    if (!m_headerAction)
        return;
    QObject::disconnect(m_headerActionConn); // just ours, nothing of Qt's
    if (index == 0 && m_planner && m_planner->hasGlanceDrawer()) {
        m_headerAction->setText(tr("Glance"));
        m_headerAction->setToolTip(tr("Today at a glance"));
        m_headerActionConn = connect(m_headerAction, &QPushButton::clicked,
                                     m_planner, &PlannerPage::openGlanceDrawer);
        m_headerAction->show();
    } else if (index == 1 && features::enabled(features::Feature::SpecialDays)) {
        // Special days has no tab — five is already saturated — and this is
        // its door. The association is the owner's and it holds up: Upcoming
        // is the page about what the calendar owes you, and a marked day is
        // the same kind of fact seen from the other side.
        m_headerAction->setText(tr("Special days"));
        m_headerAction->setToolTip(tr("Vacations, exams, days that are not ordinary"));
        m_headerActionConn = connect(m_headerAction, &QPushButton::clicked,
                                     this, [this]() { pushPage(3); });
        m_headerAction->show();
    } else if (index == 3 && headerNamesTheWayBack()) {
        // On the phone the header's ‹ is the way back now (UX-3): a chevron
        // at the leading edge, not a destination name at the trailing one.
        // The desktop keeps the pair, where the rail already shows the way.
        // The way back. Special days is reached from Upcoming's header and has
        // no tab of its own, so without this the only exit is the bottom bar —
        // which works, but makes the trip feel one-way. The pair reads as one
        // door swinging both directions.
        m_headerAction->setText(tr("Upcoming"));
        m_headerAction->setToolTip(tr("Back to dated tasks"));
        m_headerActionConn = connect(m_headerAction, &QPushButton::clicked,
                                     this, [this]() { showPage(1); });
        m_headerAction->show();
    // NOTHING FOR THE LIFE-AREAS PAGE ANY MORE (v30.7). It used to carry a ≡
    // that opened the area sheet, and that was the only door — which is
    // precisely what made switching areas hard to find: the control sat in
    // the APP header, at the opposite corner from the area name it changed,
    // wearing a glyph that means "menu" in general and nothing in particular.
    //
    // The page's own heading is the switcher now ("Work / Study ▼"), and a
    // second door in a worse place is not redundancy, it is noise: two
    // controls for one job, one of them unlabelled, competing for the corner
    // where a phone user expects the app's own menu. Owner's call once they
    // had both in front of them — "I love the activity on the top left, we
    // can remove the sandwich on the top right".
    } else {
        m_headerAction->hide();
    }
}

// ---- the four actions, one body each ---------------------------------------

void Shell::buildProfileMenu(QMenu* menu)
{
    // Rebuilt from scratch every time it opens. Nothing has to notify it when
    // a session begins: it simply asks what exists at the moment of asking.
    menu->clear();

    QAction* who = menu->addAction(
        m_username.isEmpty()
            ? tr("Not signed in")
            : (m_sync ? tr("Signed in as %1").arg(m_username)
                      : tr("%1 — working offline").arg(m_username)));
    who->setEnabled(false);
    menu->addSeparator();

    // ---- the two pages a phone could not otherwise reach (v30.7) -----------
    // ArchivePage had exactly one door in the entire app — a button on the
    // desktop nav rail — and the rail is force-hidden on a phone. So on
    // Android the archive was not hard to find, it was UNREACHABLE: restore
    // and delete-forever both sat behind a control that never rendered.
    // Special days was one step better and no more, reachable only through
    // the header action and only while standing on the Upcoming page.
    //
    // The menu is where they belong rather than the bottom bar: the bar is
    // five destinations you visit constantly, and these are two you visit
    // rarely. Adding tabs would have cost the frequent ones room. This is
    // the phone's "everything else" door and it already existed.
    //
    // Added for every shell, not just the phone: a desktop user losing
    // nothing by having a second path, and one code path beats two.
    if (features::enabled(features::Feature::SpecialDays)) // UX-1
        menu->addAction(tr("Special days"), this,
                        [this]() { pushPage(3); });
    menu->addAction(tr("Archive"), this, [this]() { pushPage(5); });
    menu->addSeparator();

    menu->addAction(tr("Settings"), this, &Shell::openSettings);

    if (m_sync) {
        // The ⚠ is derived here, the same way the rail's Sync button derives
        // it — asked at the moment of display, never stored.
        menu->addAction(m_sync->hasPendingConflict() ? tr("⚠  Sync")
                                                     : tr("Sync"),
                        this, &Shell::openSyncDialog);
    }
    if (m_shareClient)
        menu->addAction(tr("Share"), this, &Shell::openSharingDialog);
    if (m_signInBtn)
        menu->addAction(tr("Sign in to sync"), this, &Shell::promptSignIn);
}

void Shell::openSettings()
{
    // open(), not exec() (UX-3): no nested event loop, so Back can reach
    // the dialog and the web kit no longer needs asyncify. Heap-allocated
    // with WA_DeleteOnClose - the dialog owns its own lifetime now that this
    // function returns before it closes; Qt deletes it after done().
    auto* dialog = new SettingsDialog(this, MemoryStore::pathForUser(m_username),
                                      m_username);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // The dialog wrote QSettings; now the pages re-read and re-tell their
    // widgets. Pull, not push: the dialog stays ignorant of who listens, and
    // adding a future pref-consumer touches only this line's callee.
    connect(dialog, &QDialog::accepted, this, [this]() {
        m_planner->applyDisplayPrefs();
        applyFeatures(); // UX-1
    });
    connect(dialog, &SettingsDialog::signOutRequested, this,
            &Shell::signOut);
    dialog->open();
}

void Shell::applyFeatures()
{
    using features::Feature;
    const bool special   = features::enabled(Feature::SpecialDays);
    const bool pomodoro  = features::enabled(Feature::Pomodoro);
    const bool assistant = features::enabled(Feature::Assistant);
    const bool glance    = features::enabled(Feature::Glance);

    // Each shell hides its own doors: the rail's buttons, the bar's tabs.
    featuresChanged();
    if (m_planner)
        m_planner->setGlanceEnabled(glance);

    // Standing on a page that just switched off: the calendar is home.
    if (m_pages) {
        const int cur = m_pages->currentIndex();
        if ((cur == 3 && !special) || (cur == 4 && !pomodoro)
            || (cur == 6 && !assistant))
            showPage(0);
        reflectCurrentPage(m_pages->currentIndex()); // the header re-aims
    }
    // The cards and chips re-decide themselves on their next refresh, which
    // applyDisplayPrefs() triggers; the services ask the registry at the top
    // of every sweep. Nothing else to tell - which is the point of reading
    // the switch at the tap.
    if (m_planner)
        m_planner->applyDisplayPrefs();
}

void Shell::signOut()
{
    // Forget what lets this device skip the password, forget who was last
    // here, and close. Not a mid-life identity change: this window is
    // holding one account's planner and cannot become another's
    // (promptSignIn's guard says why). The next launch shows the login form.
    if (!m_username.isEmpty())
        session::clearDeviceToken(m_username);
    session::setLastUser(QString());
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}

void Shell::openSyncDialog()
{
    if (!m_sync)
        return; // no session: the caller should not have offered it
    auto* dialog = new SyncDialog(m_sync, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

void Shell::openSharingDialog()
{
    if (!m_shareClient)
        return;
    auto* dialog =
        new SharingDialog(m_shareClient, &m_data, &m_tracker, m_username, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}

void Shell::promptSignIn()
{
    auto* dialog = new LoginDialog(m_offlineServerUrl, m_offlineServerField, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog]() {
        if (dialog->offline())
            return; // chose to stay offline again

        // THE GUARD THAT MATTERS. This window is already holding
        // data-<m_username>.json in memory and saving to it. Enabling sync
        // for a DIFFERENT account would push this planner up as theirs and
        // pull theirs down over it — one tap, two planners destroyed. The
        // window cannot change identity mid-life, so a different account is
        // a refusal, not a switch.
        if (dialog->loggedInUser().compare(m_username, Qt::CaseInsensitive)
            != 0) {
            say(tr("That's a different account. Restart TickTimer to use it — "
                   "this window is holding %1's planner.").arg(m_username),
                8000);
            return;
        }

        session::setLastUser(dialog->loggedInUser());
        if (!dialog->deviceToken().isEmpty())
            session::setDeviceToken(dialog->loggedInUser(),
                                    dialog->deviceToken());
        goOnline(dialog->serverUrl(), dialog->authToken());
    });
    dialog->open();
}

void Shell::goOnline(const QString& serverUrl, const QString& token)
{
    if (m_reconnect)
        m_reconnect->stop();
    if (m_signInBtn) {
        // deleteLater, not delete: this can be reached from the button's own
        // clicked handler, and a slot must never delete its sender.
        m_signInBtn->deleteLater();
        m_signInBtn = nullptr;
    }
    say(tr("Back online — syncing."), 5000);
    enableSync(serverUrl, token);

    // AND ACTUALLY SYNC. v30.4.4, and the second time this exact class of bug
    // has been found by using the thing: the message above said "syncing"
    // while the code merely switched the service on.
    //
    // setAutoSync(true) does catch up "with unsent edits" — but only edits it
    // KNOWS about, and while offline there was no SyncService at all, so
    // nothing marked the session's changes dirty. A service constructed after
    // the fact starts clean and pushes nothing, and the edits made offline sit
    // there looking saved.
    //
    // syncNow() is the same entry the Sync button uses: same truth table, same
    // never-auto-resolve rule. A conflict here still goes to a human.
    //
    // markDirty() first, for the reason spelled out in enableSync(): an
    // offline session's edits were never seen by any sync service, and asking
    // an undirty service to sync against a moved server means PULL — which
    // overwrites them.
    if (m_sync) {
        if (session::offlineEditsPending(m_username))
            m_sync->markDirty();
        m_sync->syncNow();
    }
}

void Shell::addSignInButton()
{
    m_signInBtn = new QToolButton(this);
    m_signInBtn->setObjectName("nav"); // same name, same stylesheet, for free
    m_signInBtn->setText(tr("⇅  Sign in to sync"));
    m_signInBtn->setCursor(Qt::PointingHandCursor);
    m_signInBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_signInBtn, &QToolButton::clicked, this,
            &Shell::promptSignIn);
    placeAccountButton(m_signInBtn);
}

void Shell::beginOffline(const QString& serverUrl,
                              LoginDialog::ServerField serverField)
{
    m_offlineServerUrl   = serverUrl;
    m_offlineServerField = serverField;

    const QString token = session::deviceToken(m_username);

    // Say only what is true. v30.4.3: the first field run started offline with
    // no device token — which is the normal state for anyone upgrading from
    // before v30.2, or anyone who unticks "Remember this device" — and sat
    // there forever while the status bar promised it would sync by itself.
    // A promise the code cannot keep is worse than no promise.
    say(token.isEmpty()
            ? tr("Working offline — your changes are saved here. Sign in to "
                 "sync them.")
            : tr("Working offline — your changes are saved here and will sync "
                 "when the server is back."));

    // ALWAYS offer a way back, whether or not a silent one exists. Without
    // this the only route online was restarting the app, which the offline
    // door never mentioned.
    addSignInButton();

    // Remember that this session EDITED something, so whatever sync service
    // is built later knows there is work to send. Nothing else is watching:
    // an offline session has no SyncService, so its changes are invisible to
    // the one constructed afterwards. Persisted, because "offline session"
    // very often ends with closing the app.
    connect(&m_data, &AppData::changed, this, [this]() {
        session::setOfflineEditsPending(m_username, true);
    });

    // A silent retry needs something to retry WITH. Without a remembered
    // device there is no credential to offer — but the app can still WATCH
    // for the server and say when it is worth signing in.
    //
    // v30.4.3, from the first field run: "the user won't know when the server
    // will come up." Quite right. A button that is always there and only
    // sometimes works asks a person to guess, and guessing wrong looks like
    // the app being broken.
    if (token.isEmpty()) {
        m_reconnectClient = new AuthClient(serverUrl, this);
        connect(m_reconnectClient, &AuthClient::reachable, this,
                [this](bool isReachable) {
            if (!isReachable || !m_signInBtn)
                return; // still gone, or we already went online
            m_reconnect->stop(); // it is back; no reason to keep asking
            m_signInBtn->setText(tr("⇅  Server is back — sign in"));
            say(tr("The server is back. Sign in to sync your changes."));
        });

        m_reconnect = new QTimer(this);
        m_reconnect->setInterval(60 * 1000);
        connect(m_reconnect, &QTimer::timeout,
                m_reconnectClient, &AuthClient::probeReachable);
        m_reconnect->start();
        m_reconnectClient->probeReachable(); // ask once now, not in a minute
        return;
    }

    m_reconnectClient = new AuthClient(serverUrl, this);
    connect(m_reconnectClient, &AuthClient::resultReady, this,
            [this](AuthClient::Outcome outcome, const QString&,
                   const QString& sessionToken, const QString&) {
        if (outcome == AuthClient::Outcome::Success) {
            goOnline(m_offlineServerUrl, sessionToken);
            return;
        }
        if (outcome == AuthClient::Outcome::BadCredentials) {
            // The server answered and refused us. Retrying a revoked device
            // every minute forever is a slow failure nobody can see, so stop
            // and forget it — the next launch will ask for a password, which
            // is the honest thing to ask for.
            m_reconnect->stop();
            session::clearDeviceToken(m_username);
            say(tr("This device is no longer signed in. Log in again to "
                   "sync."));
        }
        // Anything else (still unreachable, a puzzling reply) — say nothing
        // and let the timer come round again. An offline app that nags about
        // every failed poll is worse than one that waits quietly.
    });

    m_reconnect = new QTimer(this);
    // A minute: long enough that a phone in a pocket is not paying for it,
    // short enough that walking back into Wi-Fi feels like it just worked.
    m_reconnect->setInterval(60 * 1000);
    connect(m_reconnect, &QTimer::timeout, this, [this]() {
        m_reconnectClient->resumeSession(session::deviceToken(m_username));
    });
    m_reconnect->start();
}

QString Shell::plannerError() const
{
    return m_store.errorMessage();
}

void Shell::enableSync(const QString& serverUrl, const QString& token)
{
    // v30.2 — beginOffline()'s retry can reach this mid-session, and the
    // window may only have one sync stack: a second would mean two services
    // racing to push the same planner, and two Sync buttons in the rail.
    if (m_sync)
        return;

    m_syncClient = new SyncClient(serverUrl, token, this);
    m_sync       = new SyncService(&m_data, m_syncClient, m_username, this);

    // The button sits BELOW the rail's stretch — pinned to the bottom, away
    // from the page navigation it isn't part of. Same objectName as the nav
    // buttons so the stylesheet dresses it for free.
    auto* b = new QToolButton(this);
    b->setObjectName("nav");
    b->setText(tr("⇅  Sync"));
    b->setCursor(Qt::PointingHandCursor);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(b, &QToolButton::clicked, this, &Shell::openSyncDialog);
    placeAccountButton(b);

    // v30.4.4 — work stranded by an offline session. Checked HERE rather than
    // only on the reconnect path, because an offline session often ends by
    // closing the app: the next launch logs in normally, never touches
    // goOnline(), and would otherwise leave those edits sitting on disk
    // forever, looking saved and never sent.
    //
    // Cleared only on a SUCCESSFUL sync. A failed one must leave the flag
    // standing, or one bad moment loses the work permanently.
    if (session::offlineEditsPending(m_username)) {
        // MARK DIRTY FIRST, and the order is the whole point (v30.4.5).
        //
        // syncNow() alone was not just insufficient, it was dangerous: with
        // dirty false and the server moved, the truth table says PULL, which
        // overwrites the very offline changes this branch exists to rescue.
        // Marked dirty, the same situation is a CONFLICT — and a conflict is
        // a question put to a human, which is exactly what an unresolvable
        // divergence deserves.
        m_sync->markDirty();

        connect(m_sync, &SyncService::finished, this,
                [this](bool ok, const QString&) {
            if (ok)
                session::setOfflineEditsPending(m_username, false);
        });
        QTimer::singleShot(0, m_sync, &SyncService::syncNow);
    }

    // Auto-sync on: edits push themselves 5s after a burst goes quiet.
    // The one thing autonomy must NOT hide is a conflict — that's a human
    // decision (never auto-WHO-WINS). With no dialog open, the nudge is
    // the Sync button itself turning ⚠; opening it shows the resolution
    // box (SyncDialog checks hasPendingConflict on construction).
    m_sync->setAutoSync(true);
    // The ⚠ is DERIVED from service state after every event, never toggled
    // by the events themselves — an event-toggled icon can strand (a failed
    // force-push once left ⚠ lit with no conflict behind it). Derive,
    // don't store: the same §3.5 rule, applied to one glyph.
    const auto reflectSyncState = [this, b]() {
        b->setText(m_sync->hasPendingConflict() ? tr("⚠  Sync")
                                                : tr("⇅  Sync"));
        b->setToolTip(m_sync->hasPendingConflict()
                          ? tr("A sync conflict needs your decision — "
                               "click to choose which version wins.")
                          : tr("Auto-sync is on; edits push themselves. "
                               "Click to sync manually or pull."));
    };
    connect(m_sync, &SyncService::conflictDetected, this,
            [reflectSyncState](int) { reflectSyncState(); });
    connect(m_sync, &SyncService::finished, this,
            [reflectSyncState](bool, const QString&) { reflectSyncState(); });
    reflectSyncState();

    // Share & compare rides the same capability gate as sync: both exist
    // only once a session token exists, so this is their shared front door.
    // The client is created ONCE here (it holds the token); the dialog is
    // created per click and thrown away — services persist, glass doesn't.
    m_shareClient = new ShareClient(serverUrl, token, this);
    auto* shareBtn = new QToolButton(this);
    shareBtn->setObjectName("nav");
    shareBtn->setText(tr("👥  Share"));
    shareBtn->setCursor(Qt::PointingHandCursor);
    shareBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(shareBtn, &QToolButton::clicked, this,
            &Shell::openSharingDialog);
    placeAccountButton(shareBtn);

    // ---- update check (networked arc part 4) ------------------------------
    // Fire-and-forget on launch, riding the same "we know where the server
    // is" moment as sync/share. The division of labour, one line each:
    // UpdateClient FETCHES, version::decideBanner JUDGES (pure — the non-nag
    // truth table lives in the domain tests), UpdateBanner RENDERS. Every
    // outcome except "show it" is deliberate silence — a check the user
    // never asked for has no right to report its failures.
    auto* updates = new UpdateClient(serverUrl, this);
    connect(updates, &UpdateClient::checkFinished, this,
            [this](UpdateClient::Outcome outcome, const QString& latest,
                   const QString& url, const QString& notes) {
                if (outcome != UpdateClient::Outcome::Success)
                    return; // unreachable / unconfigured — invisible
                const QString dismissed =
                    QSettings()
                        .value(QStringLiteral("update/lastDismissed"))
                        .toString();
                if (version::decideBanner(version::current(), latest,
                                          dismissed)
                    != version::Banner::Show)
                    return; // up to date, or this one was waved away
                auto* banner = new UpdateBanner(latest, url, notes,
                                                centralWidget());
                // Top of the window, above the header — visible, not modal.
                if (auto* root = qobject_cast<QVBoxLayout*>(
                        centralWidget()->layout()))
                    root->insertWidget(0, banner);
            });
    updates->checkForUpdate();
}

// ---------------------------------------------------------------------------
// shell:: - choosing and building a shell (design-addendum-shells.md, SH-1).
//
// These three live in Shell.cpp rather than in ShellKind.h because they are
// the IMPURE half: they read the environment, the preprocessor and the
// screen. The decision itself, shell::kindFor, stays a pure function in a
// header with no Qt include, where a table of tests pins it.
// ---------------------------------------------------------------------------
namespace shell {

Platform currentPlatform()
{
#if defined(Q_OS_ANDROID)
    return Platform::Android;
#elif defined(Q_OS_WASM)
    return Platform::Web;
#else
    return Platform::Desktop;
#endif
}

Kind pick()
{
    if (qEnvironmentVariableIsSet("TICKTIMER_SHELL")) {
        const QByteArray word = qgetenv("TICKTIMER_SHELL");
        if (const auto kind = parseKind(
                std::string_view(word.constData(), size_t(word.size()))))
            return *kind;
    }
    if (qEnvironmentVariableIsSet("TICKTIMER_COMPACT"))
        return qEnvironmentVariable("TICKTIMER_COMPACT") != QLatin1String("0")
                   ? Kind::Android
                   : Kind::Desktop;
    return kindFor(currentPlatform(), screenIsCompact());
}

std::unique_ptr<Shell> make(Kind kind, const QString& username)
{
    switch (kind) {
    case Kind::Ios:
        return std::make_unique<IosShell>(username);
    case Kind::Android:
        return std::make_unique<AndroidShell>(username);
    case Kind::Desktop:
        break;
    }
    return std::make_unique<DesktopShell>(username);
}

} // namespace shell
