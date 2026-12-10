#include "PhoneShell.h"

#include "ActivitiesPage.h"
#include "FeatureRegistry.h"
#include "MobileNavBar.h"
#include "NavStack.h" // UX-3 - the one Back stack
#include "PlannerPage.h"
#include "Touch.h" // v30.7 — the 48dp minimum, as a value
#include "Widgets.h"

#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMenu>
#include <QMetaObject>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

PhoneShell::PhoneShell(shell::Kind kind, const QString& username)
    : Shell(kind, username)
{
    // No build() here: this is not the final class. IosShell and
    // AndroidShell call it, when the object is whole.
}

void PhoneShell::prepareWindow()
{
    // NO STATUS BAR ON A PHONE (v30.7). QMainWindow creates one lazily on the
    // first statusBar() call and it then reserves its strip forever, saying
    // nothing most of the day — 14dp measured on the device, taken from a
    // timeline that only had 47% of the screen to begin with. say() routes
    // those messages to a toast instead, so nothing is lost; this line is
    // what stops the empty band from ever being built.
    //
    // setStatusBar(nullptr) rather than hide(): a hidden one would be
    // re-shown by the next statusBar() call, and there are seven of those.
    setStatusBar(nullptr);

    // THE SIZE THE WINDOW IS BORN AT.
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
    // (isCompactScreen() retires in slice S6; the shell kind will answer.)
    const QScreen* s = QGuiApplication::primaryScreen();
    if (isCompactScreen() && s)
        resize(s->availableGeometry().size());
    else
        resize(1150, 780); // the desktop default, as before this slice
}

void PhoneShell::buildChrome(ChromeSlot slot)
{
    switch (slot) {
    case ChromeSlot::HeaderLeading: buildHeaderLeading(); break;
    case ChromeSlot::OverThePages:  buildCaptureFab();    break;
    case ChromeSlot::BelowThePages: buildTabBar();        break;
    default:
        break; // the other slots are the desktop's
    }
}

void PhoneShell::buildHeaderLeading()
{
    QWidget* header = headerWidget();
    QHBoxLayout* headerLayout = this->headerLayout();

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
    m_profileBtn->setFixedSize(touch::sizeFor(34, /*compact=*/true),
                               touch::sizeFor(34, /*compact=*/true));
    m_profileBtn->setCursor(Qt::PointingHandCursor);
    m_profileBtn->setToolTip(tr("Account, settings and sync"));
    m_profileBtn->setText(username().isEmpty()
                              ? QStringLiteral("?")
                              : username().left(1).toUpper());
    // 17 is exactly half of 34 — QSS silently drops a larger radius.
    m_profileBtn->setStyleSheet(
        "#profileBtn { background:#2F7E6E; color:#FFFFFF; border:none; "
        "border-radius:17px; font-weight:700; }"
        // setMenu() gives a QPushButton a drop-down arrow, which turns a
        // round avatar into a lopsided badge. The button IS the affordance.
        "#profileBtn::menu-indicator { image: none; width: 0; }");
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
    m_backBtn->setFixedSize(touch::sizeFor(34, /*compact=*/true),
                            touch::sizeFor(34, /*compact=*/true));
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
}

void PhoneShell::buildCaptureFab()
{
    QWidget* body = bodyWidget();

    // LayoutRequest on the central widget feeds refitToScreen() — see
    // eventFilter() below.
    centralArea()->installEventFilter(this);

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
            [this]() { openCapture(); });
    body->installEventFilter(this); // reposition on resize

    // A + floating over a modal sheet is a button that looks tappable and
    // is not what the user meant. The FAB and the sheet live in different
    // parents, so z-order cannot separate them — the FAB simply leaves.
    const auto hideFabWhileCovered = [this](bool open) {
        m_fabCovered = open;
        updateCaptureFabVisibility();
    };
    connect(planner(), &PlannerPage::overlayOpenChanged, this,
            hideFabWhileCovered);
    connect(activities(), &ActivitiesPage::overlayOpenChanged, this,
            hideFabWhileCovered);
}

void PhoneShell::buildTabBar()
{
    QWidget* central = centralArea();
    QVBoxLayout* rootLayout = this->rootLayout();

    // ---- the phone's navigation -------------------------------------------
    // A LAYOUT child, below the body, so it reserves its height and no page
    // ever paints underneath it. (The capture FAB is the opposite: it floats,
    // so it is positioned by geometry instead. That is the whole distinction.)
    //
    // The tab order is the PHONE's order — Calendar, Upcoming, Assistant,
    // Activities, Pomodoro — which is stack indices 0, 1, 6, 2, 4. Each tab
    // carries the page it opens, so the two orders never have to agree.
    // Special days and Archive have no tab, by decision.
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

int PhoneShell::bottomRightClearance() const
{
    // The + owns the bottom-right corner, so the Undo bar sits above it.
    return m_captureFab ? m_captureFab->height() + 24 : 0;
}

void PhoneShell::pageChanged(int index)
{
    // The chevron and the avatar share one corner: exactly one shows.
    if (m_backBtn && m_profileBtn) {
        const bool pushed = pageIsPushed();
        m_backBtn->setVisible(pushed);
        m_profileBtn->setVisible(!pushed);
    }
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
}

void PhoneShell::featuresChanged()
{
    using features::Feature;
    if (m_mobileNav) {
        m_mobileNav->setTabVisible(4, features::enabled(Feature::Pomodoro));
        m_mobileNav->setTabVisible(6, features::enabled(Feature::Assistant));
    }
}

void PhoneShell::chromeModeChanged(responsive::Mode)
{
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
void PhoneShell::updateCaptureFabVisibility()
{
    if (m_captureFab)
        m_captureFab->setVisible(m_fabPageAllows && !m_fabCovered);
}

void PhoneShell::placeCaptureFab()
{
    if (!m_captureFab)
        return;
    QWidget* host = m_captureFab->parentWidget();
    if (!host)
        return;
    // 24, not 16: the bar's rightmost tab sits directly below this circle, and
    // the extra clearance is what stops the two becoming one fat-finger
    // target. See the risks in design-addendum-shells.md.
    const int margin = 24;
    m_captureFab->move(host->width() - m_captureFab->width() - margin,
                       host->height() - m_captureFab->height() - margin);
    m_captureFab->raise();
}

void PhoneShell::refitToScreen()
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

bool PhoneShell::eventFilter(QObject* watched, QEvent* event)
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

    return Shell::eventFilter(watched, event);
}
