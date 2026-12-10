#include "DesktopShell.h"

#include "FeatureRegistry.h" // UX-1 - the Features registry
#include "Prefs.h"
#include "Theme.h"
#include "Touch.h"
#include "Widgets.h"

#include <QCloseEvent>
#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMoveEvent>
#include <QPainter>
#include <QPushButton>
#include <QRect>
#include <QResizeEvent>
#include <QScreen>
#include <QStatusBar>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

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

DesktopShell::DesktopShell(const QString& username)
    : Shell(shell::Kind::Desktop, username)
{
    // LAST, and only here: this class is final, so the object is already a
    // whole DesktopShell and build()'s hooks reach the overrides below.
    build();
}

void DesktopShell::prepareWindow()
{
    // The FALLBACK size. restoreWindowState() runs at the end of build() and
    // may replace it; setting it here first means every path out of that
    // function — no memory, rejected blob, unreachable screen — lands on a
    // sane window without needing to say so.
    resize(kDefaultWidth, kDefaultHeight);
}

void DesktopShell::buildChrome(ChromeSlot slot)
{
    switch (slot) {
    case ChromeSlot::HeaderLeading:  buildRailToggle();    break;
    case ChromeSlot::HeaderTitle:    buildTagline();       break;
    case ChromeSlot::HeaderTrailing: buildCaptureButton(); break;
    case ChromeSlot::HeaderEnd:      buildWelcome();       break;
    case ChromeSlot::BesideThePages: buildRailFrame();     break;
    case ChromeSlot::OverThePages:   buildRailButtons();   break;
    case ChromeSlot::BelowThePages:  break; // the phone's tab bar goes there
    case ChromeSlot::Finished:
        buildTray();
        // LAST, on purpose. Everything before this added widgets, and adding
        // widgets changes the window's size hint — restore the remembered
        // rectangle before the chrome is built and the layout gets a vote it
        // shouldn't have. Also before show(): restoring geometry to an
        // already-visible window is a visible jump.
        restoreWindowState();
        // Only NOW may the debounce save. Set here rather than inside
        // restoreWindowState(): that function has early returns, and a flag
        // that must be set on every path out of a function belongs after the
        // call, not copy-pasted before each return.
        m_windowStateRestored = true;
        break;
    }
}

void DesktopShell::buildRailToggle()
{
    QWidget* header = headerWidget();
    QHBoxLayout* headerLayout = this->headerLayout();

    // U+2261 "identical to" as the hamburger glyph — deliberately boring.
    // The prettier U+2630 trigram is missing from many fonts and renders
    // as an empty button (caught in testing): Unicode-as-icon is a font
    // lottery, so either ship a real QIcon or pick a glyph every font has.
    auto* navToggle = new QPushButton(QStringLiteral("\u2261"), header);
    // Named, because "≡" is no longer unique: the phone's life-area
    // switcher uses the same glyph, and a test that finds chrome by its
    // TEXT found both of them.
    navToggle->setObjectName(QStringLiteral("railToggle"));
    navToggle->setFixedSize(touch::sizeFor(34, /*compact=*/false),
                            touch::sizeFor(34, /*compact=*/false));
    navToggle->setCursor(Qt::PointingHandCursor);
    navToggle->setToolTip(tr("Show or hide the sidebar (Ctrl+B)"));
    // A shortcut on the button itself: while the window is active,
    // Ctrl+B presses this button — no extra wiring, and the tooltip
    // advertises it (a shortcut nobody can discover doesn't exist).
    navToggle->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    headerLayout->addWidget(navToggle);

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
}

void DesktopShell::buildTagline()
{
    QWidget* header = headerWidget();
    auto* tag = new QLabel(tr("plan vs. actual — see where your time goes"),
                           header);
    tag->setObjectName("sub");
    tag->setStyleSheet("border: none; color:#616974;");
    // A QLabel's minimum width IS its text width — this tagline alone is
    // wider than half a phone screen and would force the whole window past
    // it. When room is tight the brand stays and the slogan yields; the
    // decision now lives on the watcher's signal, below.
    // decision lives in chromeModeChanged(), below.
    m_tagline = tag;
    headerLayout()->addWidget(tag);
}

void DesktopShell::buildCaptureButton()
{
    QWidget* header = headerWidget();
    // The discoverable twin of Ctrl+N (a shortcut nobody finds is a feature
    // nobody has). A phone has the floating + instead: two capture entry
    // points competing for a 360px header is exactly the clutter the phone
    // shell exists to remove.
    auto* captureBtn = new QPushButton(tr("+ Capture"), header);
    captureBtn->setToolTip(tr("Quick-add a task from anywhere (Ctrl+N)"));
    captureBtn->setCursor(Qt::PointingHandCursor);
    captureBtn->setStyleSheet(
        "background:#EEF2F0; border:none; border-radius:8px; padding:6px 12px; "
        "color:#2F7E6E; font-weight:600;");
    connect(captureBtn, &QPushButton::clicked, this,
            [this]() { openCapture(); });
    headerLayout()->addWidget(captureBtn);
}

void DesktopShell::buildWelcome()
{
    QWidget* header = headerWidget();
    QHBoxLayout* headerLayout = this->headerLayout();
    // WHOSE session this is, said out loud (owner request): two accounts on
    // one machine means two planners, and a header that names the account
    // kills the "am I about to plan in mom's calendar?" doubt before it
    // forms. Empty username (tests, tools, the legacy no-login path) —
    // no label at all: greeting a nameless session with "Welcome, " would
    // just advertise the plumbing.
    if (!username().isEmpty()) {
        auto* welcome = new QLabel(tr("Welcome, %1").arg(username()), header);
        welcome->setObjectName("sub");
        welcome->setStyleSheet("border: none; color:#616974;");
        headerLayout->addWidget(welcome);
        m_welcome = welcome;
    }
}

void DesktopShell::buildRailFrame()
{
    auto* nav = new QWidget(bodyWidget());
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
    bodyLayout()->addWidget(nav); // before the page stack: left of it
}

void DesktopShell::buildRailButtons()
{
    // "Life areas", not "Activities" (v31.1). The page holds BOTH the
    // life-area rail and the activities inside it, so naming the tab after
    // its contents made one word cover two levels -- the owner reported it as
    // "activity can mean two things: the action, and the set". Every other
    // string on the page already says "life area", and the PHONE nav has said
    // "Life areas" since the mobile shell shipped; only this array drifted.
    const char* navNames[] = {"Calendar", "Upcoming", "Life areas",
                              "Special days", "Pomodoro"};
    for (int i = 0; i < 5; ++i) {
        auto* b = new QToolButton(m_nav);
        b->setObjectName("nav");
        b->setText(tr(navNames[i]));
        b->setCheckable(true);
        b->setChecked(i == 0);
        b->setAutoExclusive(true); // radio behaviour among siblings
        b->setCursor(Qt::PointingHandCursor);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(b, &QToolButton::clicked, this,
                [this, i]() { showPage(i); });
        m_navButtons.append(b);
        m_navLayout->addWidget(b);
    }

    // The assistant is a DESTINATION (checkable, autoExclusive, above the
    // stretch) — same class of thing as Calendar or Pomodoro, not furniture
    // like Settings. Built outside the loop because its page index (6) is
    // deliberately not its position in the rail; see the addWidget above.
    auto* assistantBtn = new QToolButton(m_nav);
    assistantBtn->setObjectName("nav");
    assistantBtn->setText(tr("✦  Assistant"));
    assistantBtn->setCheckable(true);
    assistantBtn->setAutoExclusive(true);
    assistantBtn->setCursor(Qt::PointingHandCursor);
    assistantBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(assistantBtn, &QToolButton::clicked, this,
            [this]() { showPage(6); });
    m_navLayout->addWidget(assistantBtn);
    // NOT appended to m_navButtons here — see below. The layout decides where
    // the button SITS; m_navButtons decides which button a page index lights
    // up, and those two orders are now deliberately different.

    m_navLayout->addStretch(1);

    // Archive sits BELOW the stretch, with Sync/Share: furniture, not a
    // destination (items 3–5). It's checkable + autoExclusive like its
    // siblings so the rail's radio behaviour keeps working when you're in it.
    auto* archiveBtn = new QToolButton(m_nav);
    archiveBtn->setObjectName("nav");
    archiveBtn->setText(tr("🗄  Archive"));
    archiveBtn->setCheckable(true);
    archiveBtn->setAutoExclusive(true);
    archiveBtn->setCursor(Qt::PointingHandCursor);
    archiveBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(archiveBtn, &QToolButton::clicked, this,
            [this]() { showPage(5); });
    // m_navButtons is indexed BY PAGE INDEX (showPage(i) checks
    // m_navButtons[i]), so Archive (page 5) must be appended before the
    // Assistant (page 6) even though the Assistant sits higher in the rail.
    // Appending in visual order instead would make showPage(5) highlight the
    // Assistant while showing the Archive — a silent off-by-one that no
    // compiler can catch, because both are QToolButton*.
    m_navButtons.append(archiveBtn);
    m_navButtons.append(assistantBtn);
    m_navLayout->addWidget(archiveBtn);

    // Settings is furniture too — but NOT checkable: it opens a dialog and
    // you come straight back, so it must never steal the rail's "where am
    // I" highlight from the page you're actually on. (Archive above is a
    // real destination; that's the whole difference in three property
    // calls.) Unlike Sync/Share it is NOT gated on a session — hours and
    // week start are this machine's taste, meaningful before any login.
    auto* settingsBtn = new QToolButton(m_nav);
    settingsBtn->setObjectName("nav");
    settingsBtn->setText(tr("⚙  Settings"));
    settingsBtn->setCursor(Qt::PointingHandCursor);
    settingsBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(settingsBtn, &QToolButton::clicked, this,
            &DesktopShell::openSettings);
    m_navLayout->addWidget(settingsBtn);
}

void DesktopShell::buildTray()
{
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
}

void DesktopShell::say(const QString& text, int msecs)
{
    // On a desktop the status bar is exactly right for this: a quiet strip
    // that is already part of the window's furniture, costing nothing
    // because the window has room to spare. (A phone has no status bar and
    // inherits Shell's toast.)
    statusBar()->showMessage(text, msecs);
}

void DesktopShell::pageChanged(int index)
{
    if (index >= 0 && index < m_navButtons.size())
        m_navButtons[index]->setChecked(true); // autoExclusive clears the rest
}

void DesktopShell::featuresChanged()
{
    using features::Feature;
    // m_navButtons is indexed by PAGE (3 Special days, 4 Pomodoro,
    // 6 Assistant).
    if (m_navButtons.size() > 6) {
        m_navButtons[3]->setVisible(features::enabled(Feature::SpecialDays));
        m_navButtons[4]->setVisible(features::enabled(Feature::Pomodoro));
        m_navButtons[6]->setVisible(features::enabled(Feature::Assistant));
    }
}

void DesktopShell::chromeModeChanged(responsive::Mode mode)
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
}

void DesktopShell::placeAccountButton(QToolButton* button)
{
    // Below the rail's stretch — pinned to the bottom, away from the page
    // navigation these are not part of.
    if (button && m_navLayout)
        m_navLayout->addWidget(button);
}

QString DesktopShell::startupDiagnostic() const
{
    // The path tells someone at a keyboard where to look. On a phone it
    // names a directory nobody can open, and as a toast it covered the
    // header for eight seconds on every launch (31.2.1) — so only this shell
    // says it.
    return tr("Data file: %1").arg(dataFilePath());
}

void DesktopShell::closeEvent(QCloseEvent* event)
{
    // The window's own memory, captured while the window still HAS geometry
    // to capture: the ordering rule is "read the widget before you let it
    // go". Then Shell commits the live interval, saves, and accepts.
    saveWindowState();
    Shell::closeEvent(event);
}

void DesktopShell::restoreWindowState()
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
    m_nav->setVisible(m_railWanted);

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

void DesktopShell::saveWindowState()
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

void DesktopShell::scheduleWindowStateSave()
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

void DesktopShell::moveEvent(QMoveEvent* event)
{
    Shell::moveEvent(event);
    scheduleWindowStateSave();
}

void DesktopShell::resizeEvent(QResizeEvent* event)
{
    Shell::resizeEvent(event);
    scheduleWindowStateSave();
}

void DesktopShell::changeEvent(QEvent* event)
{
    Shell::changeEvent(event);
    // Maximize/restore/full-screen arrive HERE, not as a move or resize —
    // this is the event the maximized flag lives in, and the reason the trio
    // has three members instead of the two everyone remembers.
    if (event->type() == QEvent::WindowStateChange)
        scheduleWindowStateSave();
}
