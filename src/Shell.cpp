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

namespace
{
// The size the window opens at when it has no memory of a previous session.
// Named because it is now used TWICE — first run, and the rescue path when a
// remembered rectangle turns out to be unreachable. A magic number used once
// is a value; used twice it is a decision, and decisions get names.
constexpr int kDefaultWidth  = 1150;
constexpr int kDefaultHeight = 780;

// Would a window at this rectangle be reachable on the screens attached
// RIGHT NOW? Two lines, because the interesting half — what "reachable"
// means — lives in Widgets.h as a pure function over rectangles so the tests
// can hand it monitor layouts nobody here owns. This is the impure adapter:
// it knows about today, and nothing else.
bool isReachable(const QRect& frame)
{
    return overlapsAnyScreen(frame, availableScreenRects());
}
} // namespace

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

    // THE SHELL DECISION, made once and never revisited. Everything that is
    // "a phone is a different product" hangs off this line; everything that is
    // "this container got narrower" still goes through applyLayoutMode().
    //
    // Slice S1: the decision is no longer made HERE. The leaf class that is
    // being constructed already is the answer (shell::kindFor chose it in
    // main()); this line only turns it into the bool the branches below read.
    m_phoneShell = shell::isPhone(m_kind);

    // NO STATUS BAR ON A PHONE (v30.7). QMainWindow creates one lazily on the
    // first statusBar() call and it then reserves its strip forever, saying
    // nothing most of the day — 14dp measured on the device, taken from a
    // timeline that only had 47% of the screen to begin with. say() routes
    // those messages to a toast instead, so nothing is lost; this line is
    // what stops the empty band from ever being built.
    //
    // setStatusBar(nullptr) rather than hide(): a hidden one would be
    // re-shown by the next statusBar() call, and there are seven of those.
    if (m_phoneShell)
        setStatusBar(nullptr);

    // The FALLBACK size. restoreWindowState() runs at the end of this
    // constructor and may replace it; setting it here first means every path
    // out of that function — no memory, rejected blob, unreachable screen —
    // lands on a sane window without needing to say so.
    //
    // ON A COMPACT DEVICE THIS MUST NOT BE THE DESKTOP DEFAULT, and the
    // reason is a Qt-on-Android trap that cost a full measurement round:
    // a top-level window is clamped UP to its minimumSizeHint and is never
    // clamped back DOWN. Born 1150 wide, the window laid out in Expanded, so
    // the glance panel was showing and the minimum was ~571. Android then
    // sized the window to the screen (360) — Qt refused, clamping to 571 —
    // and although the size class immediately became Compact and the minimum
    // fell to 386, NOTHING asked the window to shrink again. It sat at 571 on
    // a 360px screen with a third of every page off the edge.
    //
    // Being born the right size means the first layout is already Compact and
    // the inflation never happens. isCompactScreen() is the correct question
    // here: this runs before any layout exists, so no container has a width
    // to ask about yet, and "how big is this machine's screen" is exactly
    // what is being decided.
    if (isCompactScreen()) {
        if (const QScreen* s = QGuiApplication::primaryScreen())
            resize(s->availableGeometry().size());
        else
            resize(kDefaultWidth, kDefaultHeight);
    } else {
        resize(kDefaultWidth, kDefaultHeight);
    }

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
    const bool migrated = JsonStore::migrateLegacyData();
    // 0b. The accounts adoption: if THIS user has no file yet but the global
    //     data.json exists, it becomes this account's data (your old planner
    //     transfers to your account, once). Runs before load so the very
    //     next line reads the adopted file.
    const bool adopted =
        JsonStore::adoptGlobalDataForUser(m_username);

    QString recoveryMessage;
    // FOUR outcomes, not two (design-addendum-format-floor.md §F.2). The old
    // `if (load) ... else seedDefaults()` answered "no file yet" and "could
    // not read it" with the same starter categories — which the next
    // autosave would have written over a planner this binary merely failed to
    // understand. Each case now says what it means.
    switch (m_store.load(m_data)) {
    case JsonStore::LoadResult::Loaded:
        recoveryMessage = m_data.recoverInterruptedTracking();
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

    // U+2261 "identical to" as the hamburger glyph — deliberately boring.
    // The prettier U+2630 trigram is missing from many fonts and renders
    // as an empty button (caught in testing): Unicode-as-icon is a font
    // lottery, so either ship a real QIcon or pick a glyph every font has.
    auto* navToggle = new QPushButton(QStringLiteral("\u2261"), header);
    // Named, because "≡" is no longer unique: the phone's life-area
    // switcher uses the same glyph, and a test that finds chrome by its
    // TEXT found both of them.
    navToggle->setObjectName(QStringLiteral("railToggle"));
    navToggle->setFixedSize(touch::sizeFor(34, m_phoneShell),
                            touch::sizeFor(34, m_phoneShell));
    navToggle->setCursor(Qt::PointingHandCursor);
    navToggle->setToolTip(tr("Show or hide the sidebar (Ctrl+B)"));
    // A shortcut on the button itself: while the window is active,
    // Ctrl+B presses this button — no extra wiring, and the tooltip
    // advertises it (a shortcut nobody can discover doesn't exist).
    navToggle->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    headerLayout->addWidget(navToggle);
    navToggle->setVisible(!m_phoneShell);

    // The phone's top-left. Both buttons are built and exactly one is shown,
    // so Ctrl+B keeps working on a desktop and the ≡ lookup in the test suite
    // keeps finding its button.
    //
    // A LETTER, not a glyph: every font has A-Z, and this project has already
    // shipped one icon (✦) that renders as an empty box on Android. The
    // initial also answers "whose planner is this?", which is otherwise
    // unanswerable on a phone once the welcome label is hidden.
    m_profileBtn = new QPushButton(header);
    m_profileBtn->setObjectName(QStringLiteral("profileBtn"));
    // The phone's ONLY door to Settings, Sync, Share, Special days and
    // Archive, and it was a 34dp circle (v30.7). Grown to Material's 48
    // on a phone and left alone under a mouse, where 34 is a comfortable
    // avatar and 48 is a dinner plate.
    m_profileBtn->setFixedSize(touch::sizeFor(34, m_phoneShell),
                               touch::sizeFor(34, m_phoneShell));
    m_profileBtn->setCursor(Qt::PointingHandCursor);
    m_profileBtn->setToolTip(tr("Account, settings and sync"));
    m_profileBtn->setText(m_username.isEmpty()
                              ? QStringLiteral("?")
                              : m_username.left(1).toUpper());
    // 17 is exactly half of 34 — QSS silently drops a larger radius.
    m_profileBtn->setStyleSheet(
        "#profileBtn { background:#2F7E6E; color:#FFFFFF; border:none; "
        "border-radius:17px; font-weight:700; }"
        // setMenu() gives a QPushButton a drop-down arrow, which turns a
        // round avatar into a lopsided badge. The button IS the affordance.
        "#profileBtn::menu-indicator { image: none; width: 0; }");
    m_profileBtn->setVisible(m_phoneShell);
    {
        auto* menu = new QMenu(m_profileBtn);
        // Rebuilt on every popup so it reads m_sync / m_shareClient AS THEY
        // ARE NOW. That is why this is a menu and not a panel: enableSync()
        // needs no third place to remember to append to.
        connect(menu, &QMenu::aboutToShow, this,
                [this, menu]() { buildProfileMenu(menu); });
        m_profileBtn->setMenu(menu);
    }
    // THE WAY BACK (UX-3), in the avatar's slot. Apple puts Back at the
    // top-leading edge and says to use the standard chevron, never a text
    // label naming the destination - which is exactly what the header's old
    // "Upcoming" link was. Shown only while a page is pushed; the avatar
    // steps aside for it so the corner keeps one meaning at a time.
    // ‹ (U+2039) is already drawn by the date navigation on every device.
    m_backBtn = new QPushButton(QStringLiteral("\u2039"), header);
    m_backBtn->setObjectName(QStringLiteral("backBtn"));
    m_backBtn->setFixedSize(touch::sizeFor(34, m_phoneShell),
                            touch::sizeFor(34, m_phoneShell));
    m_backBtn->setCursor(Qt::PointingHandCursor);
    m_backBtn->setToolTip(tr("Back"));
    m_backBtn->setStyleSheet(
        "#backBtn { background:#EEF2F0; color:#272C33; border:none; "
        "border-radius:17px; font-size:22px; font-weight:700; }");
    m_backBtn->hide();
    connect(m_backBtn, &QPushButton::clicked, this,
            []() { NavStack::app().back(); });
    headerLayout->addWidget(m_backBtn);
    headerLayout->addWidget(m_profileBtn);
    headerLayout->addSpacing(14);

    auto* brand = new QLabel(tr("TickTimer"), header);
    brand->setObjectName("h1");
    brand->setStyleSheet("border: none;");
    auto* tag = new QLabel(tr("plan vs. actual — see where your time goes"),
                           header);
    tag->setObjectName("sub");
    tag->setStyleSheet("border: none; color:#616974;");
    headerLayout->addWidget(brand);
    headerLayout->addSpacing(10);
    headerLayout->addWidget(tag);
    // A QLabel's minimum width IS its text width — this tagline alone is
    // wider than half a phone screen and would force the whole window past
    // it. When room is tight the brand stays and the slogan yields; the
    // decision now lives on the watcher's signal, below.
    m_tagline = tag;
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
    auto* captureBtn = new QPushButton(tr("+ Capture"), header);
    captureBtn->setToolTip(tr("Quick-add a task from anywhere (Ctrl+N)"));
    captureBtn->setCursor(Qt::PointingHandCursor);
    captureBtn->setStyleSheet(
        "background:#EEF2F0; border:none; border-radius:8px; padding:6px 12px; "
        "color:#2F7E6E; font-weight:600;");
    connect(captureBtn, &QPushButton::clicked, this,
            [this]() { m_capture->popup(); });
    // The phone's per-page action, far right of the header. Built before the
    // capture button so it sits at the end of the row on the desktop too
    // (where it is never shown).
    m_headerAction = new QPushButton(header);
    m_headerAction->setObjectName(QStringLiteral("headerAction"));
    m_headerAction->setCursor(Qt::PointingHandCursor);
    m_headerAction->hide();
    headerLayout->addWidget(m_headerAction);
    headerLayout->addSpacing(10);

    headerLayout->addWidget(captureBtn);
    // On a phone this is the floating + at the bottom right instead: two
    // capture entry points competing for a 360px header is exactly the
    // clutter the phone shell exists to remove. Ctrl+N still works.
    captureBtn->setVisible(!m_phoneShell);
    headerLayout->addSpacing(10);
    // ApplicationShortcut: fires with focus on ANY page — that is the point.
    auto* captureShortcut =
        new QShortcut(QKeySequence(QStringLiteral("Ctrl+N")), this);
    captureShortcut->setContext(Qt::ApplicationShortcut);
    connect(captureShortcut, &QShortcut::activated, this,
            [this]() { m_capture->popup(); });

    // WHOSE session this is, said out loud (owner request): two accounts on
    // one machine means two planners, and a header that names the account
    // kills the "am I about to plan in mom's calendar?" doubt before it
    // forms. Empty username (tests, tools, the legacy no-login path) —
    // no label at all: greeting a nameless session with "Welcome, " would
    // just advertise the plumbing.
    if (!m_username.isEmpty()) {
        auto* welcome = new QLabel(tr("Welcome, %1").arg(m_username), header);
        welcome->setObjectName("sub");
        welcome->setStyleSheet("border: none; color:#616974;");
        headerLayout->addWidget(welcome);
        m_welcome = welcome;
    }

    auto* body = new QWidget(central);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    auto* nav = new QWidget(body);
    nav->setFixedWidth(190);
    nav->setStyleSheet("border-right: 1px solid #E2E6E0;");
    // Visibility is NOT decided here any more (v23). It used to be one line —
    // "hidden on compact screens" — but the moment the rail became something
    // the user's choice can outlive a launch, that one line became two rules
    // that must agree (the remembered choice, and the screen's default when
    // there is no choice yet). Two rules in two places drift; both now live
    // in restoreWindowState(), and this is just the widget.
    m_nav = nav;
    auto* navLayout = new QVBoxLayout(nav);
    navLayout->setContentsMargins(12, 18, 12, 18);
    navLayout->setSpacing(4);
    m_navLayout = navLayout; // enableSync() appends the Sync button later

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
    central->installEventFilter(this); // see refitToScreen()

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

    // "Life areas", not "Activities" (v31.1). The page holds BOTH the
    // life-area rail and the activities inside it, so naming the tab after
    // its contents made one word cover two levels -- the owner reported it as
    // "activity can mean two things: the action, and the set". Every other
    // string on the page already says "life area", and the PHONE nav has said
    // "Life areas" since the mobile shell shipped; only this array drifted.
    const char* navNames[] = {"Calendar", "Upcoming", "Life areas",
                              "Special days", "Pomodoro"};
    for (int i = 0; i < 5; ++i) {
        auto* b = new QToolButton(nav);
        b->setObjectName("nav");
        b->setText(tr(navNames[i]));
        b->setCheckable(true);
        b->setChecked(i == 0);
        b->setAutoExclusive(true); // radio behaviour among siblings
        b->setCursor(Qt::PointingHandCursor);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(b, &QToolButton::clicked, this,
                [this, i]() { m_pages->setCurrentIndex(i); });
        m_navButtons.append(b);
        navLayout->addWidget(b);
    }

    // The assistant is a DESTINATION (checkable, autoExclusive, above the
    // stretch) — same class of thing as Calendar or Pomodoro, not furniture
    // like Settings. Built outside the loop because its page index (6) is
    // deliberately not its position in the rail; see the addWidget above.
    auto* assistantBtn = new QToolButton(nav);
    assistantBtn->setObjectName("nav");
    assistantBtn->setText(tr("✦  Assistant"));
    assistantBtn->setCheckable(true);
    assistantBtn->setAutoExclusive(true);
    assistantBtn->setCursor(Qt::PointingHandCursor);
    assistantBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(assistantBtn, &QToolButton::clicked, this,
            [this]() { m_pages->setCurrentIndex(6); });
    navLayout->addWidget(assistantBtn);
    // NOT appended to m_navButtons here — see below. The layout decides where
    // the button SITS; m_navButtons decides which button a page index lights
    // up, and those two orders are now deliberately different.

    navLayout->addStretch(1);

    // Archive sits BELOW the stretch, with Sync/Share: furniture, not a
    // destination (items 3–5). It's checkable + autoExclusive like its
    // siblings so the rail's radio behaviour keeps working when you're in it.
    auto* archiveBtn = new QToolButton(nav);
    archiveBtn->setObjectName("nav");
    archiveBtn->setText(tr("🗄  Archive"));
    archiveBtn->setCheckable(true);
    archiveBtn->setAutoExclusive(true);
    archiveBtn->setCursor(Qt::PointingHandCursor);
    archiveBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(archiveBtn, &QToolButton::clicked, this,
            [this]() { m_pages->setCurrentIndex(5); });
    // m_navButtons is indexed BY PAGE INDEX (showPage(i) checks
    // m_navButtons[i]), so Archive (page 5) must be appended before the
    // Assistant (page 6) even though the Assistant sits higher in the rail.
    // Appending in visual order instead would make showPage(5) highlight the
    // Assistant while showing the Archive — a silent off-by-one that no
    // compiler can catch, because both are QToolButton*.
    m_navButtons.append(archiveBtn);
    m_navButtons.append(assistantBtn);
    navLayout->addWidget(archiveBtn);

    // Settings is furniture too — but NOT checkable: it opens a dialog and
    // you come straight back, so it must never steal the rail's "where am
    // I" highlight from the page you're actually on. (Archive above is a
    // real destination; that's the whole difference in three property
    // calls.) Unlike Sync/Share it is NOT gated on a session — hours and
    // week start are this machine's taste, meaningful before any login.
    auto* settingsBtn = new QToolButton(nav);
    settingsBtn->setObjectName("nav");
    settingsBtn->setText(tr("⚙  Settings"));
    settingsBtn->setCursor(Qt::PointingHandCursor);
    settingsBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(settingsBtn, &QToolButton::clicked, this,
            &Shell::openSettings);
    navLayout->addWidget(settingsBtn);

    bodyLayout->addWidget(nav);
    bodyLayout->addWidget(m_pages, 1);

    // ---- the capture button, on a phone -----------------------------------
    // Parented to `body` and NOT in bodyLayout: it floats over the page
    // instead of reserving space, the same construction TaskDetailPanel uses
    // below. Parenting it to `body` specifically is what makes "keep clear of
    // the bottom bar" free — body's rect ENDS where the bar begins, because
    // the bar is body's sibling in rootLayout. A hard-coded offset would drift
    // the day the bar's height changes.
    //
    // Created BEFORE TaskDetailPanel on purpose: child order decides z-order
    // among unlayouted siblings, and the detail drawer calls raise() when it
    // opens. Reversed, the + would float over a drawer that is meant to be
    // covering everything — a bug that is invisible in review and obvious in
    // the hand.
    if (m_phoneShell) {
        m_captureFab = new QPushButton(QStringLiteral("+"), body);
        m_captureFab->setObjectName(QStringLiteral("captureFab"));
        m_captureFab->setFixedSize(56, 56); // 168 physical at dpr 3, against
                                            // a 144 minimum thumb target
        m_captureFab->setCursor(Qt::PointingHandCursor);
        m_captureFab->setToolTip(tr("Capture a task (Ctrl+N)"));
        // 28 is EXACTLY half of 56. QSS silently drops a border-radius larger
        // than half the height, so 29 would quietly give a square.
        m_captureFab->setStyleSheet(
            "#captureFab { background:#2F7E6E; color:#FFFFFF; border:none; "
            "border-radius:28px; font-size:28px; font-weight:600; }"
            "#captureFab:pressed { background:#276B5D; }");
        connect(m_captureFab, &QPushButton::clicked, this,
                [this]() { m_capture->popup(); });
        body->installEventFilter(this); // reposition on resize

        // A + floating over a modal sheet is a button that looks tappable and
        // is not what the user meant. The FAB and the sheet live in different
        // parents, so z-order cannot separate them — the FAB simply leaves.
        const auto hideFabWhileCovered = [this](bool open) {
            m_fabCovered = open;
            updateCaptureFabVisibility();
        };
        connect(m_planner, &PlannerPage::overlayOpenChanged, this,
                hideFabWhileCovered);
        connect(m_activities, &ActivitiesPage::overlayOpenChanged, this,
                hideFabWhileCovered);
    }
    // ---- the Undo bar (31.2.0, move-and-swap §M.12) -------------------------
    // The capture button's construction: a child of `body`, kept out of
    // bodyLayout, so it floats over the page's bottom-right corner and
    // reserves nothing - "I don't want it on the calendar as it takes up
    // space". It moves itself when body resizes. On a phone the capture
    // button owns that corner, so the bar sits above it. Created before the
    // detail panel for the z-order reason given above.
    m_undoBar = new UndoBar(body);
    if (m_captureFab)
        m_undoBar->setBottomClearance(m_captureFab->height() + 24);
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

    // The whole show/hide feature is ONE call: hiding a widget releases
    // its space and the QHBoxLayout hands it to the pages automatically.
    // Layouts reflow; they don't reserve. (Remembering this state across
    // restarts is a QSettings exercise for later.)
    connect(navToggle, &QPushButton::clicked, this, [this]() {
        m_railWanted = !m_nav->isVisible();
        const bool showing = m_railWanted;
        m_nav->setVisible(showing);
        // Written HERE, not at close. The asymmetry with the geometry (saved
        // once, in closeEvent) is deliberate and worth naming: write
        // immediately when the USER makes a decision, batch when the WINDOW
        // MANAGER does. Pressing Ctrl+B is an intent — it deserves to survive
        // a crash, a force-quit, a pulled power cable. Dragging a window edge
        // is not; saving on every resize event would mean hundreds of
        // settings writes to record one decision, and losing the last of them
        // costs the user nothing they'd notice.
        prefs::setSidebarVisible(showing);
    });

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

    // ---- the phone's navigation -------------------------------------------
    // A LAYOUT child, below the body, so it reserves its height and no page
    // ever paints underneath it. (The capture FAB is the opposite: it floats,
    // so it is positioned by geometry instead. That is the whole distinction.)
    //
    // The tab order is the PHONE's order — Calendar, Upcoming, Assistant,
    // Activities, Pomodoro — which is stack indices 0, 1, 6, 2, 4. Each tab
    // carries the page it opens, so the two orders never have to agree.
    // Special days and Archive have no tab, by decision.
    if (m_phoneShell) {
        m_mobileNav = new MobileNavBar(central);
        m_mobileNav->addTab(0, NavIcon::Calendar,   tr("Calendar"));
        m_mobileNav->addTab(1, NavIcon::Upcoming,   tr("Upcoming"));
        m_mobileNav->addTab(6, NavIcon::Assistant,  tr("Assistant"));
        m_mobileNav->addTab(2, NavIcon::Activities, tr("Life areas"));
        m_mobileNav->addTab(4, NavIcon::Pomodoro,   tr("Pomodoro"));
        connect(m_mobileNav, &MobileNavBar::pageRequested,
                this, &Shell::showPage);
        rootLayout->addWidget(m_mobileNav);
    }

    // The initial page never emits currentChanged — it was already current
    // when the connection was made — so the very first state has to be pushed
    // by hand. Without this the app opens on the Calendar with no Glance
    // button until you visit another page and come back, which is the kind of
    // "only wrong once, at the start" bug that survives a lot of testing.
    reflectCurrentPage(m_pages->currentIndex());
    setCentralWidget(central);

    // The path is a desktop diagnostic: it tells someone at a keyboard
    // where to look. On a phone it names a directory nobody can open
    // (/home/web_user/... on the web build), and as a toast it covered the
    // header for eight seconds on every launch — the first thing the first
    // iPhone user saw (31.2.1). The rarer notes below still show: those say
    // something happened to the planner, which every platform must hear.
    QString startupNote =
        m_phoneShell ? QString() : tr("Data file: %1").arg(m_store.filePath());
    if (adopted)
        startupNote = tr("Welcome — your existing planner was moved into "
                         "your account. ") + startupNote;
    if (migrated)
        startupNote = tr("Welcome to TickTimer — your existing data "
                         "moved in with the new name.");
    if (!recoveryMessage.isEmpty())
        startupNote = recoveryMessage; // rarer and more important: it wins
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
    restoreWindowState();
    // Only NOW may the debounce save. Set here rather than inside
    // restoreWindowState(): that function has three early returns, and a
    // flag that must be set on every path out of a function belongs after
    // the call, not copy-pasted before each return.
    m_windowStateRestored = true;
}

void Shell::applyChromeMode(responsive::Mode mode)
{
    const bool compact = mode == responsive::Mode::Compact;

    // The header was the LAST thing over the phone budget, and by a margin
    // that surprised: 386px against a 360px screen, while every page had
    // already been brought under 361. Nothing in it is individually large —
    // it is four small things and 48px of margin in a row.
    //
    // Both labels that yield here are chrome ABOUT the session rather than
    // content in it. The slogan is decoration. The account name answers "am I
    // about to plan in someone else's calendar?", which is a real question on
    // a shared desktop and a much quieter one on a phone that holds exactly
    // one signed-in account — and the answer is still in Settings and on the
    // Sync screen.
    // THE TAGLINE YIELDS AT MEDIUM, NOT MERELY AT COMPACT, and the reason is
    // structural rather than aesthetic — it is the one rule here that a
    // reader must not "tidy" back to `!compact`.
    //
    // A mode ladder has to be DESCENDABLE: the layout at one mode must be
    // able to shrink past the breakpoint that enters the next one, or that
    // next mode is unreachable. The slogan is 236px of unwrappable QLabel, so
    // with it showing, Medium's floor was 644px — comfortably above the 576px
    // a window must get under to become Compact. The window settled at 644,
    // stayed Medium, and Compact could never be entered by narrowing at all.
    // Every page was under budget and the app was still broken.
    if (m_tagline)
        m_tagline->setVisible(mode == responsive::Mode::Expanded);
    if (m_welcome)
        m_welcome->setVisible(!compact);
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

    refitToScreen();
}

// The safety net for the clamp-up-never-down trap described at the top of the
// constructor: Qt grows a window to its minimum and never shrinks it again
// when that minimum later falls, and on Android nothing re-offers a size.
//
// WHY MODE CHANGES ALONE ARE NOT ENOUGH — the bug that taught it: open the
// rail, switch page, close the rail. Opening the rail adds its 190px to the
// window's minimum, so the window inflates. Closing it drops the minimum again
// WITHOUT changing the size class, so a mode-change hook never runs and the
// window stays wide with a third of the page off the edge. Any layout change
// can lower the minimum, so any layout change is a chance to give width back.
//
// FENCED TO COMPACT DEVICES, and the fence is the difference between fixing a
// platform bug and inventing a policy. On a desktop a window wider than the
// screen is the window manager's business and the user's choice; taking it
// upon ourselves to shrink it broke the documented 1150px default the moment
// the test suite's virtual screen was narrower than that.
void Shell::updateCaptureFabVisibility()
{
    if (m_captureFab)
        m_captureFab->setVisible(m_fabPageAllows && !m_fabCovered);
}

void Shell::placeCaptureFab()
{
    if (!m_captureFab)
        return;
    QWidget* host = m_captureFab->parentWidget();
    if (!host)
        return;
    // 24, not 16: the bar's rightmost tab sits directly below this circle, and
    // the extra clearance is what stops the two becoming one fat-finger
    // target. See "What could go wrong" in design-addendum-shells.md.
    const int margin = 24;
    m_captureFab->move(host->width() - m_captureFab->width() - margin,
                       host->height() - m_captureFab->height() - margin);
    m_captureFab->raise();
}

void Shell::refitToScreen()
{
    if (!isCompactScreen() || m_refitQueued)
        return;
    m_refitQueued = true;

    // QUEUED, and this is the whole reason the first attempt did not work.
    // LayoutRequest arrives while the layout is being INVALIDATED, so
    // minimumSizeHint() still reports the old, larger value — the test is
    // "has the minimum dropped below the screen?" and asking mid-invalidation
    // always answers no. One hop through the event loop and the layout engine
    // has recomputed. (Same lesson as ResponsiveWatcher's queued dispatch: do
    // the reading when the event loop owns the stack, not the layout engine.)
    QMetaObject::invokeMethod(
        this,
        [this] {
            m_refitQueued = false;
            const QScreen* screen = QGuiApplication::primaryScreen();
            if (!screen)
                return;
            const QSize room = screen->availableGeometry().size();
            if (width() > room.width()
                && minimumSizeHint().width() <= room.width())
                resize(room.width(), height());
        },
        Qt::QueuedConnection);
}

bool Shell::eventFilter(QObject* watched, QEvent* event)
{
    // LayoutRequest is Qt's own "a layout below me has been invalidated"
    // notification — the general form of "the minimum may just have changed".
    // Watching it rather than each individual cause (the rail toggle, a page
    // switch, a widget hidden by a mode handler) means a future cause is
    // covered without anyone remembering to add a hook.
    if (event->type() == QEvent::LayoutRequest)
        refitToScreen();

    // The FAB is unlayouted, so nothing moves it for us.
    if (event->type() == QEvent::Resize && m_captureFab
        && watched == m_captureFab->parentWidget())
        placeCaptureFab();

    return QMainWindow::eventFilter(watched, event);
}

void Shell::restoreWindowState()
{
    // ---- the rail ---------------------------------------------------------
    // The remembered choice, falling back to what this SCREEN wants when
    // there is no memory yet: on a phone-sized display the 190px rail would
    // eat half the width, so it starts folded there. Because QSettings is
    // per-machine, a compact device gets the compact default on its first run
    // and its OWN choice ever after — a laptop's preference can never leak
    // onto a phone.
    // The user's INTENT, remembered; whether it is on screen is a separate
    // question the shell answers. Conflating the two persists `false` from a
    // phone session and folds the rail on the next desktop launch.
    m_railWanted = prefs::sidebarVisible(!isCompactScreen());
    m_nav->setVisible(m_railWanted && !m_phoneShell);

    // ---- the window -------------------------------------------------------
    // Compact screens take whatever the window manager hands them (on Android
    // the window is the screen). Restoring a 1150x780 desktop rectangle onto
    // a 5-inch display isn't a preference, it's a bug — so we don't save or
    // restore geometry there at all. Note this is a NON-SYMMETRIC skip that
    // saveWindowState() must match; that's exactly why the two functions are
    // declared side by side in the header.
    if (isCompactScreen())
        return;

    const QByteArray blob = prefs::windowGeometry();
    // Two failures, one response. Empty = first run on this machine. False =
    // Qt looked at the bytes and refused them (wrong version, corrupt, hand-
    // edited). Neither is recoverable and neither is worth telling the user
    // about; both mean "no memory", and the default size set in the
    // constructor already stands.
    if (blob.isEmpty() || !restoreGeometry(blob))
        return;

    // The monitor check restoreGeometry() cannot do for us. See isReachable().
    if (!isReachable(frameGeometry())) {
        // Drop any maximized/full-screen flag the blob carried too: it was
        // maximized ON A SCREEN THAT'S GONE, and re-applying it here would
        // maximize onto whatever screen we land on — a second surprise while
        // recovering from the first.
        setWindowState(Qt::WindowNoState);
        resize(kDefaultWidth, kDefaultHeight);
        if (const QScreen* primary = QGuiApplication::primaryScreen())
            move(primary->availableGeometry().center() - rect().center());
    }
}

void Shell::saveWindowState()
{
    // The rail is already written on every toggle (see the ☰ handler); this
    // is the belt-and-braces pass, and it also covers any future code path
    // that hides the rail without going through the button.
    // The INTENT, not the visibility — see restoreWindowState(). On a phone
    // m_nav is never visible, and writing that would record a preference the
    // user never expressed.
    prefs::setSidebarVisible(m_railWanted);

    // Mirror of the restore-side skip. saveGeometry() on a compact device
    // would store a phone-shaped rectangle that a later desktop session on
    // the same settings file would happily restore.
    if (!isCompactScreen())
        prefs::setWindowGeometry(saveGeometry());
}

// ---- v23.1: the debounced save ---------------------------------------------
// v23.0 saved geometry in closeEvent only, and the tradeoff table said the
// cost was acceptable: "a hard crash loses the window geometry." That shipped
// at midnight and was wrong by morning, because "a hard crash" quietly
// included "the developer pressing Qt Creator's Stop button" — which is how
// the person testing the feature ends the app dozens of times a day. A save
// hook that a NORMAL workflow skips isn't a tradeoff, it's a bug with a
// justification attached.
//
// The fix keeps the original objection intact. The objection was never
// "don't save outside close" — it was "a drag is a hundred resizeEvents
// describing one decision, and one decision deserves one write." So: every
// geometry-changing event restarts a 1-second single-shot timer, and only
// silence fires it. Drag for ten seconds, get one write, one second after
// you let go. The window's memory is now at most one second stale no matter
// how the process dies; closeEvent's save remains as the final word for the
// (common) case where the app outlives its last resize by hours.

void Shell::scheduleWindowStateSave()
{
    // The gate (see the header): during construction and restore, these
    // events describe the DEFAULT rectangle, and saving that would erase the
    // real memory on every startup.
    if (!m_windowStateRestored || !isVisible())
        return;
    // A minimized window's rectangle is nobody's decision — Windows parks it
    // wherever it likes. Skip; the un-minimize fires changeEvent and catches
    // the real geometry a second later.
    if (isMinimized())
        return;
    if (!m_saveWindowTimer) {
        m_saveWindowTimer = new QTimer(this);
        m_saveWindowTimer->setSingleShot(true);
        m_saveWindowTimer->setInterval(1000);
        connect(m_saveWindowTimer, &QTimer::timeout, this,
                [this]() { saveWindowState(); });
    }
    m_saveWindowTimer->start(); // start() on a running timer RESTARTS it —
                                // that one Qt fact is the entire debounce
}

void Shell::moveEvent(QMoveEvent* event)
{
    QMainWindow::moveEvent(event);
    scheduleWindowStateSave();
}

void Shell::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    scheduleWindowStateSave();
}

void Shell::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    // Maximize/restore/full-screen arrive HERE, not as a move or resize —
    // this is the event the maximized flag lives in, and the reason the trio
    // has three members instead of the two everyone remembers.
    if (event->type() == QEvent::WindowStateChange)
        scheduleWindowStateSave();
}

void Shell::say(const QString& text, int msecs)
{
    // On a desktop the status bar is exactly right for this: a quiet strip
    // that is already part of the window's furniture, costing nothing
    // because the window has room to spare.
    //
    // A phone has no room to spare, and QStatusBar reserves its strip even
    // while empty — an unbroken grey band at the bottom of every screen for
    // the sake of a sentence shown a few seconds a day. So there is no
    // status bar there, and the same words arrive as a toast: transient by
    // construction, and already the app's voice for the block alarms.
    if (m_phoneShell) {
        ToastSpec spec;
        spec.title = text;
        spec.msecs = msecs;
        m_notifier->announce(spec);
        return;
    }
    statusBar()->showMessage(text, msecs);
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

    // ---- the tray, guarded where it is actually used ------------------------
    // Presence and click-to-raise ONLY — it carries no notification traffic
    // any more (see the note at the top). Platforms without a tray (Android,
    // the offscreen test platform, some desktops) simply skip it and keep
    // every notifier below. The icon is painted, not shipped: a 64-px disc
    // in the app's focus green with a white minute-hand tick — no resource
    // file, identical on every platform.
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        QPixmap pix(64, 64);
        pix.fill(Qt::transparent);
        {
            QPainter p(&pix);
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(theme::focus());
            p.setPen(Qt::NoPen);
            p.drawEllipse(QRect(4, 4, 56, 56));
            p.setPen(QPen(Qt::white, 6, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPoint(32, 34), QPoint(32, 16)); // minute hand at 12
            p.drawLine(QPoint(32, 34), QPoint(44, 40)); // hour hand at ~4
        }
        m_tray = new QSystemTrayIcon(QIcon(pix), this);
        m_tray->setToolTip(tr("TickTimer"));
        m_tray->show();
        // Clicking the tray brings the window back — earns its keep the
        // moment the mini timer is floating over a maximized browser.
        connect(m_tray, &QSystemTrayIcon::activated, this, [this]() {
            showNormal();
            raise();
            activateWindow();
        });
    }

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
    // The window's own memory, captured while the window still HAS geometry
    // to capture. Doing this after event->accept() would work today and
    // break the day someone adds a hide() above it; the ordering rule is
    // "read the widget before you let it go".
    saveWindowState();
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
    if (m_phoneShell && m_backBtn && m_profileBtn) {
        const bool pushed = m_pageNavToken != 0;
        m_backBtn->setVisible(pushed);
        m_profileBtn->setVisible(!pushed);
    }
    if (m_pill)
        m_pill->setPageSuppressed(index == 0); // the Now card has the calendar
    if (index >= 0 && index < m_navButtons.size())
        m_navButtons[index]->setChecked(true); // autoExclusive clears the rest
    if (m_mobileNav)
        m_mobileNav->setCurrentPage(index); // clears every tab if none owns it

    // The + belongs where the page has no bottom-right action of its own.
    // It does not on the Assistant (whose Send button sits exactly there) or
    // on Activities (whose Add does) — verified on the phone, where the
    // circle landed squarely on top of both. Capture is still one tap away
    // from the two pages people capture FROM, and Ctrl+N still works
    // everywhere.
    m_fabPageAllows = (index == 0 || index == 1); // Calendar, Upcoming
    updateCaptureFabVisibility();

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
    } else if (index == 3 && !m_phoneShell) {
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

    // The rail: m_navButtons is indexed by PAGE (3 Special days, 4 Pomodoro,
    // 6 Assistant - see the index comment in Shell.h).
    if (m_navButtons.size() > 6) {
        m_navButtons[3]->setVisible(special);
        m_navButtons[4]->setVisible(pomodoro);
        m_navButtons[6]->setVisible(assistant);
    }
    if (m_mobileNav) {
        m_mobileNav->setTabVisible(4, pomodoro);
        m_mobileNav->setTabVisible(6, assistant);
    }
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
    m_navLayout->addWidget(m_signInBtn);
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
    m_navLayout->addWidget(b);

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
    m_navLayout->addWidget(shareBtn);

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
