#include "PlannerPage.h"

#include "CalendarPinch.h" // PZ: two fingers on the grid
#include "HoldGesture.h"   // HT: hold the date for today

#include "NowCard.h" // UX-4: the block that is live, one button

#include "FeatureRegistry.h" // UX-1: the Day summary and the needs-a-block strip are switches

#include "Stats.h"

#include "AgendaWidget.h"
#include "DueDateDialog.h" // "the deadline was wrong" — reuse, not a new box
#include "BlockSheet.h"
#include "EventDialog.h"
#include "GlancePanel.h"
#include "NeedsBlockCard.h"
#include "PickActivityDialog.h"
#include "ReservedTimeDialog.h" // the reserved form and the sheet
#include "DayLayout.h"          // daylay::mergeSpans, for freeRunsFor
#include "Prefs.h"         // the dismissal clock, read at fire time
#include "ReviewWidgets.h"
#include "Sheets.h" // C56, C57: the block's menu on a phone
#include "TaskDetailDialog.h"
#include "WeekAgendaView.h"
#include "AppData.h"
#include "Event.h"
#include "Task.h"
#include "TrackerService.h"
#include "SlidePanel.h"
#include "ResponsiveWatcher.h"
#include "Widgets.h"
#include "Touch.h" // v30.7 — the 48dp minimum, as a value

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>    // the block's menu: Open / Move or swap (31.2.0)
#include <QPointer> // the undo bar's callback must not outlive the page
#include <QPushButton>
#include <QCheckBox>
#include <QScrollArea>
#include <QStyle>
#include <QTime>
#include <QTimer>
#include "Prefs.h"

#include <QSettings>
#include <QStackedWidget>
#include <QVBoxLayout>

PlannerPage::PlannerPage(AppData* data, TrackerService* tracker,
                         QWidget* parent)
    : QWidget(parent)
    , m_data(data)
    , m_tracker(tracker)
    , m_date(QDate::currentDate())
{
    m_phoneShell = shell::onPhone();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(26, 16, 26, 20);
    layout->setSpacing(12);
    m_outerLayout = layout;

    // ---- top bar: ‹ Today ›            [Day | Week | Month] --------------
    auto* topBar = new QHBoxLayout;
    m_topBarLayout = topBar;

    auto* prev = new QPushButton(QStringLiteral("\u2039"), this);
    auto* next = new QPushButton(QStringLiteral("\u203A"), this);
    // ‹ and › move the whole day, and they sit either side of the date —
    // the two controls most likely to be aimed at with a thumb. They were
    // 34dp wide against a 48dp guideline (v30.7).
    prev->setFixedWidth(touch::sizeFor(34, m_phoneShell));
    next->setFixedWidth(touch::sizeFor(34, m_phoneShell));
    connect(prev, &QPushButton::clicked, this, [this]() { shiftPeriod(-1); });
    connect(next, &QPushButton::clicked, this, [this]() { shiftPeriod(+1); });

    // The period display is a BUTTON dressed as a label: the moment it
    // became clickable, QLabel stopped being the right class. A button
    // brings the clicked signal, keyboard focus, and Enter-to-activate
    // for free; the costume (no border, label-like text) is stylesheet
    // work — see #periodBtn in Theme.h. Clicking cycles Day -> Week ->
    // Month; the pointing-hand cursor and hover colour are the
    // discoverability cues that make the shortcut findable at all.
    m_viewSwitcher = new QPushButton(this);
    m_viewSwitcher->setObjectName("viewSwitcher");
    m_viewSwitcher->setMinimumWidth(150);
    m_viewSwitcher->setCursor(Qt::PointingHandCursor);
    m_viewSwitcher->setToolTip(
        tr("Left-click: switch view (Day \u2192 Week \u2192 Month)\n"
           "Right-click: jump back to today"));
    connect(m_viewSwitcher, &QPushButton::clicked, this,
            [this]() { setMode((m_mode + 1) % 3); });
    // A QPushButton has no rightClicked signal — Qt routes secondary clicks
    // through the CONTEXT MENU channel instead. Opting into
    // CustomContextMenu turns that channel into a plain signal we can wire to
    // anything, which is the idiomatic way to give a button a second verb
    // without subclassing it just to override mousePressEvent. (Bonus: the
    // same signal fires for the keyboard's Menu key and for a long-press on
    // touch, so the shortcut is reachable without a mouse.)
    m_viewSwitcher->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_viewSwitcher, &QWidget::customContextMenuRequested,
            this, &PlannerPage::goToToday);

    // "Task notes" — a DISPLAY PREFERENCE, so it follows the Pomodoro
    // durations' rule: it lives in QSettings, never in data.json. The
    // classification question ("domain fact, presentation, or setting?")
    // is asked once per new fact; this one changes how blocks LOOK, not
    // what is true — a setting. Default ON: the owner asked to see them,
    // so they show immediately; unticking hides and is remembered.
    auto* taskNotes = new QCheckBox(tr("Task notes"), this);
    {
        QSettings settings;
        taskNotes->setChecked(
            settings.value(QStringLiteral("planner/showTaskNotes"), true)
                .toBool());
    }
    const auto applyTaskNotes = [this](bool on) {
        m_agenda->setShowTaskDescriptions(on);
        m_weekAgenda->setShowTaskDescriptions(on);
    };
    connect(taskNotes, &QCheckBox::toggled, this,
            [applyTaskNotes](bool on) {
                QSettings settings;
                settings.setValue(QStringLiteral("planner/showTaskNotes"), on);
                applyTaskNotes(on);
            });

    // One leading stretch pushes this group to the RIGHT, which is where the
    // owner put the date navigation and where it belongs on a wide page: the
    // eye finds a date in the same corner every time, and the left of the bar
    // stays free for whatever the page is actually about.
    //
    // A SECOND stretch centres it instead, and v30.6's phone-shell work added
    // one unconditionally — so a decision made for a 360dp bar, where centred
    // is right because there is nothing else in the row, quietly moved a
    // desktop control that had been in its corner since v19. Same shape as
    // the three touch affordances in §3.63: a phone rule with no gate on it.
    //
    // Gated on the shell rather than the container mode on purpose. This is
    // not "does it fit" — both arrangements fit at any width. It is a
    // convention that belongs to the device, so it asks the same question the
    // rest of the shell asks, once, at construction.
    topBar->addStretch(1);
    topBar->addWidget(prev);
    topBar->addWidget(m_viewSwitcher);
    topBar->addWidget(next);
    if (m_phoneShell)
        topBar->addStretch(1);


    // The Day/Week/Month segmented control used to live here. Removed by
    // the owner's call once the view switcher covered its job — the
    // switcher's own text ("Today" / "Week of…" / "July 2026") already
    // says which view you're in. Known costs, accepted for a cleaner bar
    // in a single-user tool: no direct jump to a specific view (you cycle
    // through), and less discoverability for a first-time user. If direct
    // access is ever missed, a QMenu on the view switcher is the escape
    // hatch.

    layout->addLayout(topBar);

    // ---- the three views, stacked; only one visible at a time ------------
    m_stack = new QStackedWidget(this);

    // Day view: the agenda panel on the left, the glance panel on the right.
    auto* dayView = new QWidget(this);
    auto* dayLayout = new QHBoxLayout(dayView);
    dayLayout->setContentsMargins(0, 0, 0, 0);
    dayLayout->setSpacing(18);

    auto* agendaPanel = new QFrame(dayView);
    agendaPanel->setObjectName("panel");
    m_agendaPanel = agendaPanel;
    auto* agendaLayout = new QVBoxLayout(agendaPanel);
    agendaLayout->setContentsMargins(16, 14, 16, 14);
    agendaLayout->setSpacing(6);
    m_agendaLayout = agendaLayout;
    auto* agendaTitle = new QLabel(tr("Your day"), agendaPanel);
    agendaTitle->setObjectName("h2");
    m_agendaSub = new QLabel(
        tr("6 AM to midnight · 30-minute slots · click a free slot to say "
           "what you're doing"),
        agendaPanel);
    m_agendaSub->setObjectName("sub");
    // Word wrap changes a QLabel's CONTRACT with the layout: without it the
    // label's minimum width is its full text width (~500px here — wider than
    // a phone), with it the label can fold and stops dictating the window's
    // minimum. On desktop nothing visibly changes; it still fits one line.
    m_agendaSub->setWordWrap(true);

    // The "Due today" strip: tasks whose due date is the viewed day, shown
    // read-only above the timeline. Built empty and hidden; rebuildDueStrip()
    // fills it and reveals it only when the day actually has due tasks — an
    // empty strip is visual noise, so it earns its space or disappears.
    m_duePanel = new QFrame(agendaPanel);
    m_duePanel->setObjectName("duePanel");
    m_duePanel->setStyleSheet(
        "#duePanel { background:#F4F6F2; border:1px solid #E6E9E4; "
        "border-radius:10px; }");
    m_dueLayout = new QVBoxLayout(m_duePanel);
    m_dueLayout->setContentsMargins(12, 10, 12, 10);
    m_dueLayout->setSpacing(6);
    m_duePanel->hide();

    m_agenda = new AgendaWidget(m_data, m_tracker, agendaPanel);
    auto* agendaScroll = new QScrollArea(agendaPanel);
    agendaScroll->setWidgetResizable(true);
    agendaScroll->setWidget(m_agenda);
    makeTouchScrollable(agendaScroll); // finger-flick on Android/touchscreens
    m_agendaScroll = agendaScroll;

    // "Your day" on the left, the Task-notes toggle hugging the right —
    // the toggle sits directly ON the thing it changes (owner request),
    // instead of floating in the page-wide top bar next to date navigation
    // it has nothing to do with. Controls near their effect need no label
    // explaining what they affect; distance is what creates that need.
    auto* agendaHead = new QHBoxLayout;
    m_agendaHead = agendaHead;
    agendaHead->addWidget(agendaTitle);
    agendaHead->addStretch(1);

    // ---- what a phone does with this band instead (v30.7) ------------------
    // On a desktop this row is right, and the comment above says why: the
    // toggle sits ON the thing it changes. On a 360dp phone the same row —
    // heading, toggle, and a two-line hint under it — measured 102dp, against
    // 341dp for the timeline itself. The chrome was taking 53% of the screen
    // and the day was getting 47%.
    //
    // So on compact all three go:
    //   "Your day"   — the page IS the day, and the tab bar already says so;
    //   "Task notes" — a display preference, moved into the Glance drawer
    //                  below, one tap away rather than permanently resident;
    //   the hint     — moved INSIDE the empty agenda (AgendaWidget's
    //                  empty state), where it appears exactly when someone
    //                  has nothing planned and needs to know how to start,
    //                  and costs nothing once they do.
    //
    // Owner's call, and the right one: the space came out of the chrome
    // instead of out of the touch targets, which is what let the 44dp slot
    // height stay. Reclaiming this band alone buys back more of the day than
    // shrinking the slots ever did.
    if (m_phoneShell) {
        agendaTitle->hide();
        m_agendaSub->hide();
        taskNotes->hide(); // shown again inside the drawer, below
    } else {
        agendaHead->addWidget(taskNotes);
        agendaLayout->addLayout(agendaHead);
        agendaLayout->addWidget(m_agendaSub);
    }

    // ---- the placing banner (needs-a-block part 3) ------------------------
    // Lives above the due strip, hidden until "Find time" starts a
    // placement. Everything inside is rebuilt by refreshPlacing() — the
    // banner has no state of its own beyond m_placingTaskId.
    m_placingBanner = new QFrame(agendaPanel);
    m_placingBanner->setObjectName("placingBanner");
    m_placingBanner->setStyleSheet(QStringLiteral(
        "#placingBanner { background: rgba(47,126,110,0.08); "
        "border: 1px solid rgba(47,126,110,0.35); border-radius: 10px; }"));
    {
        auto* v = new QVBoxLayout(m_placingBanner);
        v->setContentsMargins(10, 8, 10, 8);
        v->setSpacing(6);
        auto* top = new QHBoxLayout;
        m_placingLabel = new QLabel(m_placingBanner);
        m_placingLabel->setWordWrap(true);
        top->addWidget(m_placingLabel, 1);
        auto* cancel = new QPushButton(tr("Cancel"), m_placingBanner);
        cancel->setObjectName("placeCancel");
        connect(cancel, &QPushButton::clicked,
                this, &PlannerPage::cancelPlacing);
        top->addWidget(cancel);
        v->addLayout(top);
        m_placingStrip = new QHBoxLayout;
        m_placingStrip->setSpacing(5);
        v->addLayout(m_placingStrip);
    }
    m_placingBanner->hide();
    agendaLayout->addWidget(m_placingBanner);

    // ---- the moving banner (31.2.0, §M.8) ---------------------------------
    // Its OWN banner rather than the placing one, which carries a day strip
    // built for finding time for a task: a block being moved has nothing to
    // say about deadlines, and sharing the widget would mean one of the two
    // features always showing something the other did not mean. Same slot in
    // the layout, same "hidden until it has something to say" rule.
    m_movingBanner = new QFrame(agendaPanel);
    m_movingBanner->setObjectName("movingBanner");
    m_movingBanner->setStyleSheet(QStringLiteral(
        "#movingBanner { background: rgba(47,126,110,0.08); "
        "border: 1px solid rgba(47,126,110,0.35); border-radius: 10px; }"));
    {
        auto* row = new QHBoxLayout(m_movingBanner);
        row->setContentsMargins(10, 8, 10, 8);
        row->setSpacing(8);
        m_movingLabel = new QLabel(m_movingBanner);
        m_movingLabel->setWordWrap(true);
        row->addWidget(m_movingLabel, 1);
        auto* cancel = new QPushButton(tr("Cancel"), m_movingBanner);
        cancel->setObjectName("moveCancel");
        connect(cancel, &QPushButton::clicked,
                this, &PlannerPage::cancelMoving);
        row->addWidget(cancel);
    }
    m_movingBanner->hide();
    agendaLayout->addWidget(m_movingBanner);

    // ---- the Now card (UX-4) -------------------------------------------------
    // In the banner slot above the timeline on every shell: the block that
    // is live (Start / Stop) or the next one. A layout child that pushes the
    // day down, like the banners beside it, never an overlay.
    m_nowCard = new NowCard(m_data, m_tracker, agendaPanel);
    connect(m_nowCard, &NowCard::openRequested,
            this, &PlannerPage::onEventClicked);
    agendaLayout->addWidget(m_nowCard);
    agendaLayout->addWidget(m_duePanel);
    // ---- the strip that SHRINKS the day --------------------------------------
    // Deliberately a layout child in the banner slot beside m_placingBanner
    // and m_duePanel, not an overlay: it pushes the timeline down rather than
    // covering it, so nothing it hides is something you were reading.
    //
    // It exists because the needs-a-block gate's whole job is to MAKE you look
    // at flagged tasks, and on a phone the glance lives behind a tap — a nudge
    // nobody opens is not a nudge.
    if (m_phoneShell) {
        m_attentionStrip = new QPushButton(agendaPanel);
        m_attentionStrip->setObjectName(QStringLiteral("attentionStrip"));
        m_attentionStrip->setCursor(Qt::PointingHandCursor);
        m_attentionStrip->hide(); // shown only when there is something to say
        connect(m_attentionStrip, &QPushButton::clicked, this, [this]() {
            if (m_glanceDrawer)
                m_glanceDrawer->open();
        });
        agendaLayout->addWidget(m_attentionStrip);
    }

    agendaLayout->addWidget(agendaScroll, 1);

    m_glance = new GlancePanel(m_data, m_tracker, dayView);
    m_glance->setFixedWidth(320);
    // Whether it SHOWS is decided in applyLayoutMode(), not here: a fixed
    // 320px sidebar is affordable or it is not, and that depends on the width
    // this page was handed, which changes while the app runs.

    dayLayout->addWidget(agendaPanel, 1);

    // ---- where the glance LIVES, decided once --------------------------------
    // Hosted on `this`, not on dayView: dayView is a page of the inner stack
    // and is hidden in Week and Month view, and a SlidePanel sizes itself to
    // its host's rect — a drawer hosted on a hidden widget cannot open. The
    // Glance button is in the top bar, which is visible in all three views, so
    // its drawer must be too.
    if (m_phoneShell) {
        m_glanceDrawer = new SlidePanel(this);
        m_glanceDrawer->setTitle(tr("At a glance"));
        // A fixed 320 would not fit a sheet that is qMin(340, host-24) wide.
        m_glance->setFixedWidth(QWIDGETSIZE_MAX);
        m_glance->setMinimumWidth(0);
        m_glance->setMaximumWidth(QWIDGETSIZE_MAX);
        // insertWidget, and clearContent() must never be called on this
        // panel — it deletes what it holds. See the header.
        m_glanceDrawer->contentLayout()->insertWidget(0, m_glance);
        // "Task notes" lands here on a phone (v30.7). It is a planner display
        // preference and this drawer is the planner's own secondary surface,
        // so it is the nearest shelf that costs no permanent screen. The
        // reparent is what insertWidget does; it was hidden above only so it
        // would not flash in the header first.
        m_glanceDrawer->contentLayout()->insertWidget(0, taskNotes);
        taskNotes->show();
        // The cards inside the glance open drawers of their own, and their
        // host used to be the glance panel. Inside this drawer that host is a
        // widget in another SlidePanel's scroll area, so a sheet sized to it
        // would be sized to the wrong thing.
        m_glance->setCardDrawerHost(this);
        // The sheet's own title already says "At a glance".
        m_glance->setHeadingVisible(false);
        // The FAB lives in a different parent (Shell's body), so raise()
        // cannot order it behind this sheet. It has to be told to leave.
        connect(m_glanceDrawer, &SlidePanel::openStateChanged,
                this, &PlannerPage::overlayOpenChanged);
    } else {
        dayLayout->addWidget(m_glance);
    }

    // ---- needs-a-block: connect the glance card to the deciding slots -----
    // (Named slots, not lambdas, since v21.5: the week tab's card connects
    // to the SAME five — one target per action is what keeps two surfaces
    // behaviourally identical. The slot bodies live at the end of the file.)
    connect(m_glance, &GlancePanel::planTaskRequested,
            this, &PlannerPage::onNbPlan);
    connect(m_glance, &GlancePanel::editDeadlineRequested,
            this, &PlannerPage::onNbEditDeadline);
    connect(m_glance, &GlancePanel::notUrgentRequested,
            this, &PlannerPage::onNbNotUrgent);
    connect(m_glance, &GlancePanel::dismissRequested,
            this, &PlannerPage::onNbDismiss);
    connect(m_glance, &GlancePanel::bringBackRequested,
            this, &PlannerPage::onNbBringBack);
    connect(m_glance, &GlancePanel::catchUpAcceptRequested,
            this, &PlannerPage::onCuAccept);
    connect(m_glance, &GlancePanel::catchUpResolveRequested,
            this, &PlannerPage::onCuResolve);
    connect(m_glance, &GlancePanel::catchUpShowDayRequested,
            this, &PlannerPage::onCuShowDay);
    connect(m_glance, &GlancePanel::catchUpResolveAllRequested,
            this, &PlannerPage::onCuResolveAll);

    m_week  = new WeekReviewPage(m_data, this);
    m_month = new MonthReviewPage(m_data, this);

    // Week tab: the seven-day agenda on TOP, the review stats BELOW it, in one
    // vertical scroll. The agenda is tall (6 AM–midnight), and you wanted the
    // stats kept — so the tab scrolls to show both rather than choosing one.
    m_weekAgenda = new WeekAgendaView(m_data, m_tracker, this);
    auto* weekInner = new QWidget;
    auto* weekLayout = new QVBoxLayout(weekInner);
    // PS-1f: no side margin on a phone. The seven columns need every pixel
    // of a 360px screen, and 8px of margin was part of what made the week
    // wider than the phone.
    weekLayout->setContentsMargins(shell::onPhone() ? 0 : 4, 4,
                                   shell::onPhone() ? 0 : 4, 4);
    weekLayout->setSpacing(18);
    // The week tab gets its OWN NeedsBlockCard (needs-a-block part 3):
    // the derived list is view-independent (the viewed date is not an
    // input to the flag), so this is the SAME query rendered where the
    // week has room — not a copy that could drift. Both cards connect to
    // the same five slots; the shared lastReview means one "Show my day"
    // opens both gates, which is the correct reading of "one look".
    m_weekCard = new NeedsBlockCard(m_data, this);
    m_weekCard->setMaximumWidth(380);
    connect(m_weekCard, &NeedsBlockCard::planTaskRequested,
            this, &PlannerPage::onNbPlan);
    connect(m_weekCard, &NeedsBlockCard::editDeadlineRequested,
            this, &PlannerPage::onNbEditDeadline);
    connect(m_weekCard, &NeedsBlockCard::notUrgentRequested,
            this, &PlannerPage::onNbNotUrgent);
    connect(m_weekCard, &NeedsBlockCard::dismissRequested,
            this, &PlannerPage::onNbDismiss);
    connect(m_weekCard, &NeedsBlockCard::bringBackRequested,
            this, &PlannerPage::onNbBringBack);
    connect(m_weekCard, &NeedsBlockCard::reviewed,
            this, &PlannerPage::refresh);
    weekLayout->addWidget(m_weekCard);
    weekLayout->addWidget(m_weekAgenda);
    weekLayout->addWidget(m_week);
    weekLayout->addStretch(0);
    auto* weekScroll = new QScrollArea(this);
    weekScroll->setWidgetResizable(true);
    weekScroll->setWidget(weekInner);
    makeTouchScrollable(weekScroll);

    // The week columns report clicks; the page plans, on that column's date —
    // reusing the exact path the single-day agenda uses (planAt / onEventClicked).
    connect(m_weekAgenda, &WeekAgendaView::emptySlotClicked,
            this, &PlannerPage::planAt);
    connect(m_weekAgenda, &WeekAgendaView::eventClicked,
            this, &PlannerPage::onEventClicked);
    connect(m_weekAgenda, &WeekAgendaView::reservedClicked,
            this, &PlannerPage::onReservedClicked);
    connect(m_weekAgenda, &WeekAgendaView::eventResized,
            this, &PlannerPage::onEventResized);
    // Move and swap by drag (31.2.0): the week view resolves which day a drop
    // landed on; the page asks the domain.
    m_weekAgenda->setBlockDragEnabled(true);
    connect(m_weekAgenda, &WeekAgendaView::eventMoveRequested,
            this, &PlannerPage::onEventMoveRequested);
    connect(m_weekAgenda, &WeekAgendaView::eventSwapRequested,
            this, &PlannerPage::onEventSwapRequested);

    // Both views exist now — hand them the loaded preference. The widgets
    // are TOLD; only this page ever touches QSettings for it.
    applyTaskNotes(taskNotes->isChecked());

    // ---- the two phone gestures (design-addendum-week-touch.md) -----------
    // Phone shells only: a desktop builds neither object, never reads the
    // zoom preference, and keeps its 30px rows.
    if (shell::onPhone()) {
        // HT: hold the period label half a second to come back to today.
        // The label's context-menu signal is the desktop's right-click; a
        // phone's long press never arrives there (B14).
        auto* hold = new HoldGesture(m_viewSwitcher);
        connect(hold, &HoldGesture::held, this, &PlannerPage::goToToday);

        // PZ: pinch the grid. The zoom is a PREFERENCE, so it follows the
        // task-notes rule above: QSettings, and only this page touches it.
        {
            QSettings settings;
            AgendaWidget::setZoom(
                settings.value(QStringLiteral("calendar/zoom"), 1.0).toDouble());
        }
        auto* pinch = new CalendarPinch(this);
        pinch->watch(m_agenda);
        for (AgendaWidget* column : m_weekAgenda->columns())
            pinch->watch(column);
        connect(pinch, &CalendarPinch::zoomCommitted, this, [](double zoom) {
            QSettings settings;
            settings.setValue(QStringLiteral("calendar/zoom"), zoom);
        });
    }

    // Month gets the SAME scroll wrapper the week tab already has — a
    // QScrollArea's minimum ignores its content, so the chart page stops
    // dictating the window's minimum width (the layout probe caught it at
    // 498px). On a phone the charts scroll; on desktop nothing changes.
    auto* monthScroll = new QScrollArea(this);
    monthScroll->setWidgetResizable(true);
    monthScroll->setWidget(m_month);
    makeTouchScrollable(monthScroll);

    m_stack->addWidget(dayView);     // index 0 == mode 0 (day)
    m_stack->addWidget(weekScroll);  // index 1 (week: agenda + stats)
    m_stack->addWidget(monthScroll); // index 2 (month)
    layout->addWidget(m_stack, 1);

    // ---- wiring ------------------------------------------------------------
    connect(m_agenda, &AgendaWidget::emptySlotClicked,
            this, &PlannerPage::onEmptySlotClicked);
    connect(m_agenda, &AgendaWidget::eventClicked,
            this, &PlannerPage::onEventClicked);
    connect(m_agenda, &AgendaWidget::reservedClicked, this,
            [this](const QString& reservedId, int minute) {
        onReservedClicked(m_date, reservedId, minute);
    });
    connect(m_agenda, &AgendaWidget::eventResized,
            this, &PlannerPage::onEventResized);
    m_agenda->setBlockDragEnabled(true); // move and swap by drag (31.2.0)
    connect(m_agenda, &AgendaWidget::eventMoveRequested,
            this, &PlannerPage::onEventMoveRequested);
    connect(m_agenda, &AgendaWidget::eventSwapRequested,
            this, &PlannerPage::onEventSwapRequested);

    // The block's menu, from either gesture and from either view (31.2.0,
    // §M.8): a hold on a touchscreen, a right-click with a mouse. Wired here
    // for both agendas at once - the week view is already built above - so the
    // two views cannot end up offering different menus.
    connect(m_agenda, &AgendaWidget::eventMenuRequested,
            this, &PlannerPage::onEventMenuRequested);
    connect(m_agenda, &AgendaWidget::eventContextMenuRequested,
            this, &PlannerPage::onEventContextMenu);
    connect(m_weekAgenda, &WeekAgendaView::eventMenuRequested,
            this, &PlannerPage::onEventMenuRequested);
    connect(m_weekAgenda, &WeekAgendaView::eventContextMenuRequested,
            this, &PlannerPage::onEventContextMenu);

    // A finger-carried block refused where it landed (§M.8a): the reason goes
    // to the corner bar, because a tooltip would sit under the finger.
    const auto sayRefusal = [this](const QString& why) {
        emit undoBarRequested(why, UndoAction()); // said, nothing to undo
    };
    connect(m_agenda, &AgendaWidget::touchDropRefused, this, sayRefusal);
    connect(m_weekAgenda, &WeekAgendaView::touchDropRefused, this, sayRefusal);

    connect(m_data, &AppData::changed, this, &PlannerPage::refresh);

    // The strip is DERIVED from the glance, and at construction the glance has
    // not computed anything yet — so the first answer has to be asked for
    // after the event loop turns, or the calendar opens with the nudge
    // missing until something else happens to change.
    QTimer::singleShot(0, this, [this]() {
        if (m_glance)
            m_glance->refresh();
        refreshAttentionStrip();
    });

    // The 1-second tick repaints the live numbers. The agenda gets a plain
    // update() (repaint me); the glance re-derives its stats. Cheap enough
    // at once a second — measure before optimizing (and it only ticks
    // while a timer runs at all).
    connect(m_tracker, &TrackerService::tick, this, [this]() {
        m_agenda->update();
        m_glance->refresh();
    });
    connect(m_tracker, &TrackerService::stateChanged, this,
            &PlannerPage::refresh);

    applyDisplayPrefs(); // initial read — ends with updateViewSwitcher()
    rebuildDueStrip();
}

// ---- responding to the container's size class --------------------------------

bool PlannerPage::event(QEvent* e)
{
    if (e->type() == ResponsiveModeEvent::type())
        applyLayoutMode(static_cast<ResponsiveModeEvent*>(e)->mode());

    return QWidget::event(e);
}

void PlannerPage::applyLayoutMode(responsive::Mode mode)
{
    // Expanded ONLY — a sharpening, not just a port. The glance is a fixed
    // 320px, so at Medium (600-840) it would leave the agenda, the thing this
    // page is FOR, under 520px. The old screen-based test hid it on phones
    // and showed it everywhere else, including at window widths where it was
    // already crowding the agenda out.
    //
    // Nothing is lost when it goes: every number on it is DERIVED, never
    // stored, and the Week and Month reviews recompute the same truths.
    // ONLY when the glance is a COLUMN. On a phone it lives in a drawer, and
    // the drawer decides when it is seen — driving its visibility from the
    // size class here hid it inside its own sheet, which rendered as an empty
    // grey panel with no error anywhere.
    m_lastMode = mode;
    if (!m_phoneShell)
        m_glance->setVisible(m_glanceEnabled
                             && mode == responsive::Mode::Expanded);

    // ---- give the agenda its room back --------------------------------------
    // The day grid is the reason this page exists, and on a phone it was
    // getting the leftovers: a 64px hour-label gutter and 32px of panel margin
    // out of 360, with a scrollbar taking a slice of what remained.
    const bool compact = mode == responsive::Mode::Compact;

    // The gutter only has to fit "12 PM". 64px is generous on a desktop and
    // 18% of a phone's width.
    m_agenda->setGutter(AgendaWidget::gutterWidth(compact));

    // No scrollbar on a touchscreen. It is not an affordance there — the
    // gesture is the affordance, and makeTouchScrollable() already provides
    // it — so the bar is pure width spent on decoration, drawn over the
    // content it is stealing room from.
    m_agendaScroll->setVerticalScrollBarPolicy(
        compact ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    m_agendaScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    // The subtitle is an instruction, so it has to tell the truth about the
    // gesture THIS device uses. On a touchscreen a tap is how you scroll, so
    // planning moved to a long press (AgendaWidget's header explains why) —
    // and a caption still saying "click" would be teaching the one gesture
    // that no longer works.
    if (m_agendaSub) {
        m_agendaSub->setText(
            compact ? tr("6 AM to midnight · 30-minute slots · press and hold "
                         "a free slot to say what you're doing")
                    : tr("6 AM to midnight · 30-minute slots · click a free "
                         "slot to say what you're doing"));
    }

    if (m_agendaLayout)
        m_agendaLayout->setContentsMargins(compact ? 0 : 16, compact ? 10 : 14,
                                           compact ? 0 : 16, compact ? 10 : 14);

    // ---- edge to edge ---------------------------------------------------
    // The day grid is what this page is FOR, so on a phone it gets the whole
    // width: no page margin, no card, no rounded corner between the timeline
    // and the screen edge.
    //
    // A dynamic property, not an objectName swap. objectName is how findChild
    // and the test suite locate widgets, so renaming one at runtime makes
    // lookups succeed or fail depending on the window's width. QSS property
    // selectors are already this project's hook for exactly this
    // (ResponsiveWatcher's kModeProperty is one).
    if (m_agendaPanel && m_agendaPanel->property("flat").toBool() != compact) {
        m_agendaPanel->setProperty("flat", compact);
        // QSS property selectors DO NOT re-evaluate on their own. Without
        // this pair the style silently does nothing and there is no warning
        // anywhere — the failure mode ResponsiveWatcher.h already warns about.
        m_agendaPanel->style()->unpolish(m_agendaPanel);
        m_agendaPanel->style()->polish(m_agendaPanel);
    }
    if (m_outerLayout)
        // v30.7 — 2px of headroom on a phone, not 8. The date row is not
        // the top of the screen and does not need to be announced.
        m_outerLayout->setContentsMargins(compact ? 0 : 26, compact ? 2 : 16,
                                          compact ? 0 : 26, compact ? 0 : 20);
    if (m_outerLayout)
        m_outerLayout->setSpacing(compact ? 6 : 12);
    // Only the TIMELINE goes edge to edge. The ‹ › chevrons keep their
    // breathing room, or they sit on the bezel.
    if (m_topBarLayout)
        m_topBarLayout->setContentsMargins(compact ? 10 : 0, 0,
                                           compact ? 10 : 0, 0);

    // "Edge to edge" means the TIMELINE, not the prose. With the panel's own
    // margins at 0 the heading and the caption ended up flush against the
    // bezel, which reads as a rendering fault rather than a design. They get
    // their inset back individually; only the grid runs the full width.
    const int textInset = compact ? 12 : 0;
    if (m_agendaHead)
        m_agendaHead->setContentsMargins(textInset, 0, textInset, 0);
    if (m_agendaSub)
        m_agendaSub->setContentsMargins(textInset, 0, textInset, 0);
}

void PlannerPage::openGlanceDrawer()
{
    if (m_glanceDrawer)
        m_glanceDrawer->open();
}

void PlannerPage::setGlanceEnabled(bool on)
{
    if (m_glanceEnabled == on)
        return;
    m_glanceEnabled = on;
    if (!on && m_glanceDrawer && m_glanceDrawer->isOpen())
        m_glanceDrawer->closePanel();
    applyLayoutMode(m_lastMode); // re-decides the column with the new switch
    refreshAttentionStrip();
}

void PlannerPage::refreshAttentionStrip()
{
    if (!m_attentionStrip)
        return;
    const bool wants = m_glanceEnabled
                       && features::enabled(features::Feature::NeedsBlock)
                       && m_glance && m_glance->needsAttention();
    m_attentionStrip->setVisible(wants);
    if (wants)
        m_attentionStrip->setText(tr("Some tasks need a block  ·  tap to review"));
}

void PlannerPage::applyDisplayPrefs()
{
    const auto window = prefs::agendaWindow();
    m_agenda->setVisibleWindow(window.first, window.second);
    m_weekAgenda->setVisibleWindow(window.first, window.second);

    m_firstDay = prefs::firstDayOfWeek();
    m_weekAgenda->setFirstDayOfWeek(m_firstDay);
    m_week->setFirstDayOfWeek(m_firstDay);
    m_month->setFirstDayOfWeek(m_firstDay);
    updateViewSwitcher(); // the "Week of …" label snaps with the same pref
}

void PlannerPage::shiftPeriod(int direction)
{
    // ‹ and › move by whatever the current view shows — a day, a week, or
    // a month. One date field serves all three views; each interprets it.
    switch (m_mode) {
    case 0: m_date = m_date.addDays(direction);      break;
    case 1: m_date = m_date.addDays(7 * direction);  break;
    case 2: m_date = m_date.addMonths(direction);    break;
    }
    applyDate();
}

void PlannerPage::goToToday()
{
    // Deliberately does NOT change the view mode: you asked to come home, not
    // to be moved to a different room. Right-clicking in Month view lands on
    // this month; in Day view, on today. The gesture means one thing
    // everywhere, which is what makes it safe to reach for without looking.
    if (m_date == QDate::currentDate())
        return; // already home; don't churn every sub-view for nothing
    m_date = QDate::currentDate();
    applyDate();
}

void PlannerPage::applyDate()
{
    // The one "the date moved" routine. Every navigation gesture ends here,
    // so none of them can drift apart or forget a sub-view — adding
    // goToToday() cost exactly zero new update logic, which is the whole
    // return on extracting this.
    m_agenda->setDate(m_date);
    m_glance->setDate(m_date);
    m_weekAgenda->setDate(m_date);
    m_week->setDate(m_date);
    m_month->setDate(m_date);
    updateViewSwitcher();
    rebuildDueStrip(); // the viewed day moved — its due tasks changed
    refreshAttentionStrip(); // a different day flags different work
}

void PlannerPage::setMode(int mode)
{
    m_mode = mode;
    m_stack->setCurrentIndex(mode);
    updateViewSwitcher();
}

void PlannerPage::updateViewSwitcher()
{
    const QDate today = QDate::currentDate();
    QString text;
    switch (m_mode) {
    case 0:
        if (m_date == today)                 text = tr("Today");
        else if (m_date == today.addDays(-1)) text = tr("Yesterday");
        else if (m_date == today.addDays(1))  text = tr("Tomorrow");
        else                                  text = m_date.toString("ddd, MMM d");
        break;
    case 1: {
        // The SAME snap the week view and week review use — three screens,
        // one formula, or "Week of Jul 6" could sit above a grid that
        // starts Jul 5.
        const QDate start = stats::weekStart(m_date, m_firstDay);
        text = tr("Week of %1").arg(start.toString("MMM d"));
        break;
    }
    case 2:
        text = m_date.toString("MMMM yyyy");
        break;
    }
    m_viewSwitcher->setText(text);
}

void PlannerPage::onEmptySlotClicked(int slotIndex)
{
    // The day view always plans on the currently-viewed day.
    planAt(m_date, slotIndex);
}

void PlannerPage::planAt(QDate date, int slotIndex)
{
    // Moving mode first (31.2.0, §M.8): this tap is putting a block DOWN, not
    // planning a new one. It intercepts one step ahead of placing because a
    // block already in hand outranks a task being placed - and startMoving()
    // cancels placing anyway, so the two can never both be live.
    if (!m_movingEventId.isEmpty()) {
        const int startMin =
            plan::kDayStartMinutes + slotIndex * plan::kSlotMinutes;
        const QString why =
            m_data->whyCannotMove(m_movingEventId, date, startMin,
                                  m_tracker->nowProvider());
        if (!why.isEmpty()) {
            m_movingWhy = why; // stay in the mode, and say why in the banner
            refreshMoving();
            return;
        }
        const QString id = m_movingEventId;
        cancelMoving();                           // it is down; mode over
        onEventMoveRequested(id, date, startMin); // ...and undoable, as a drag
        return;
    }

    // Placement interception (needs-a-block part 3). Because THIS is the
    // single planning step both the day agenda and every week column route
    // through, one interception makes "Find time" work from both views —
    // the reuse payoff of having refused two planning paths back in the
    // week-agenda session.
    if (!m_placingTaskId.isEmpty()) {
        if (!m_data->taskById(m_placingTaskId)) { // deleted mid-placement
            cancelPlacing();
            return;
        }
        const int slotStart =
            plan::kDayStartMinutes + slotIndex * plan::kSlotMinutes;
        // Place one hour, clamped into the free run under the click — the
        // prototype's rule, kept because drag-to-resize already exists:
        // "an hour to start; stretch the block if it needs more" is
        // honest and one click. A click outside any run does nothing (the
        // highlights say where clicks count).
        for (const auto& run : freeRunsFor(date, plan::kSlotMinutes)) {
            if (slotStart < run.first || slotStart >= run.second)
                continue;
            const int end = qMin(slotStart + 60, run.second);
            m_data->addTaskEvent(date, slotStart, end, m_placingTaskId);
            // Done either way it landed: within the deadline the task just
            // left the list; past it, the card's why-line explains — the
            // system says so, it doesn't nag twice (§A explainability).
            cancelPlacing();
            return;
        }
        return; // stay placing; wrong spot, no side effects
    }

    // UC1, the whole main flow in four lines: ask (dialog), and if the user
    // confirmed, tell the domain. The dialog collected the answer; AppData
    // applies the rules; changed() repaints the world. Parented to `this`
    // (the page) — a stable widget, never deleted mid-dialog.
    // open(), not exec() (UX-3): the answer arrives through accepted(), in a
    // slot, instead of being waited for inside a nested event loop. The
    // dialog owns itself (WA_DeleteOnClose) because this function returns
    // before it closes.
    auto* dialog = new PickActivityDialog(m_data, date, slotIndex, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setOffersReserved(true); // C20: Block / Reserved
    connect(dialog, &QDialog::accepted, this, [this, dialog, date]() {
        const int start = dialog->chosenStartMinutes();
        const int end   = dialog->chosenEndMinutes();

        // Three answers, three domain doors — the switch makes the mapping
        // exhaustive and visible. Note the page still DECIDES nothing about
        // legality: each door re-checks isFree and can refuse.
        switch (dialog->chosenKind()) {
        case PickActivityDialog::Kind::Activity:
            m_data->addEvent(date, start, end, dialog->chosenActivityId(),
                             dialog->enteredTitle()); // typed text = label
            break;
        case PickActivityDialog::Kind::Task:
            m_data->addTaskEvent(date, start, end, dialog->chosenTaskId());
            break;
        case PickActivityDialog::Kind::AdHoc:
            m_data->addAdHocEvent(date, start, end, dialog->enteredTitle());
            break;
        case PickActivityDialog::Kind::Reserved:
            // The other side of the same pop-up (C32). The form already
            // asked reserved::problemWith; the door asks it again, because
            // the door is the rule and the form is only glass.
            m_data->addReservedTime(dialog->chosenReserved());
            break;
        case PickActivityDialog::Kind::None:
            break; // accepted with no choice can't happen, but be exhaustive
        }
    });
    responsive::openAfterKeyboard(dialog);
}

// ---- reserved time (design-addendum-reserved-time.md RT-5, RT-8) -----------

void PlannerPage::onReservedClicked(QDate date, const QString& reservedId,
                                    int minuteTapped)
{
    // "Find time" is placing a task: the shading is its second kind of
    // target, and the tap links the task to THIS day of the reserved time.
    if (!m_placingTaskId.isEmpty()) {
        if (m_data->taskById(m_placingTaskId))
            m_data->linkTaskToReserved(reservedId, date, m_placingTaskId);
        cancelPlacing();
        return;
    }

    // open(), never exec() (UX-3). The sheet owns itself; every lambda
    // below copies what it needs BY VALUE, because this function has
    // returned long before any of them runs.
    auto* sheet = new ReservedSheet(m_data, reservedId, date, minuteTapped,
                                    this);
    sheet->setAttribute(Qt::WA_DeleteOnClose);
    connect(sheet, &ReservedSheet::planHereRequested, this,
            [this, date, minuteTapped]() {
        // The hand's way in (RT-3): the ordinary picker, on the tapped time.
        planAt(date, (minuteTapped - plan::kDayStartMinutes)
                         / plan::kSlotMinutes);
    });
    connect(sheet, &ReservedSheet::editRequested, this, [this, reservedId]() {
        if (const ReservedTime* r = m_data->reservedTimeById(reservedId))
            openReservedForm(*r);
    });
    connect(sheet, &ReservedSheet::freeDayRequested, this,
            [this, reservedId, date]() { freeReservedDay(reservedId, date); });
    connect(sheet, &ReservedSheet::deleteRequested, this,
            [this, reservedId]() { deleteReservedTime(reservedId); });
    responsive::openAfterKeyboard(sheet);
}

void PlannerPage::openReservedForm(const ReservedTime& seed)
{
    auto* form = new ReservedTimeDialog(seed, m_data->reservedTimes(), this);
    form->setAttribute(Qt::WA_DeleteOnClose);
    connect(form, &QDialog::accepted, this, [this, form]() {
        // The form already asked reserved::problemWith; the doors ask it
        // again, because the door is the rule and the form is only glass.
        const ReservedTime r = form->chosen();
        if (r.id.isEmpty())
            m_data->addReservedTime(r);
        else
            m_data->updateReservedTime(r);
    });
    responsive::openAfterKeyboard(form);
}

void PlannerPage::freeReservedDay(const QString& reservedId, QDate date)
{
    const ReservedTime* r = m_data->reservedTimeById(reservedId);
    if (!r)
        return;
    const ReservedTime before = *r; // a COPY: the row is about to change
    if (!m_data->freeReservedDay(reservedId, date))
        return;
    offerReservedUndo(tr("%1 freed on %2")
                          .arg(before.title,
                               date.toString(QStringLiteral("ddd d MMM"))),
                      before);
}

void PlannerPage::deleteReservedTime(const QString& reservedId)
{
    const ReservedTime* r = m_data->reservedTimeById(reservedId);
    if (!r)
        return;
    const ReservedTime before = *r; // copied BEFORE the erase frees it
    if (!m_data->removeReservedTime(reservedId))
        return;
    offerReservedUndo(tr("Reserved time \"%1\" deleted").arg(before.title),
                      before);
}

void PlannerPage::offerReservedUndo(const QString& what,
                                    const ReservedTime& before)
{
    // Same shape as offerUndo: the bar belongs to the shell and can outlive
    // this page, so the callback holds a QPointer and the row BY VALUE.
    const QPointer<PlannerPage> page(this);
    emit undoBarRequested(what, [page, before]() {
        if (page)
            page->m_data->restoreReservedTime(before);
    });
}

void PlannerPage::openBlock(const QString& eventId)
{
    onEventClicked(eventId);
}

void PlannerPage::onEventClicked(const QString& eventId)
{
    // Moving mode (31.2.0, §M.8): a tap on ANOTHER block means "trade places
    // with that one", and a tap on the block in hand means "never mind".
    if (!m_movingEventId.isEmpty()) {
        const QString moving = m_movingEventId;
        if (moving == eventId) {
            cancelMoving();
            return;
        }
        const QString why = m_data->whyCannotSwap(moving, eventId,
                                                 m_tracker->nowProvider());
        if (!why.isEmpty()) {
            m_movingWhy = why; // stay in the mode, and say why in the banner
            refreshMoving();
            return;
        }
        cancelMoving();
        onEventSwapRequested(moving, eventId); // undoable, exactly as a drag
        return;
    }

    // The sheet on a phone, the dialog on a desktop (UI_SPEC C61, C67).
    // This page HAS a moving mode to offer, hence the `true`.
    QDialog* dialog = EventDialog::makeFor(m_data, m_tracker, eventId,
                                           /*offersMove=*/true, this);
    // finished() arrives AFTER the dialog has closed, in an ordinary slot -
    // which is the one safe moment to start a mode that claims the next
    // tap. (The nested-loop trap this used to guard against is gone with
    // exec().) Every other change the dialog made already went through
    // AppData/TrackerService and reached us via changed().
    connect(dialog, &QDialog::finished, this, [this, eventId](int answer) {
        if (answer == EventDialog::MoveOrSwap)
            startMoving(eventId);
    });
    // C70. Only the phone's sheet reports a delete (qobject_cast gives null
    // for the desktop's dialog), so a desktop is unchanged (C67).
    if (auto* sheet = qobject_cast<BlockSheet*>(dialog))
        connect(sheet, &BlockSheet::blockDeleted,
                this, &PlannerPage::offerDeletedUndo);
    responsive::openAfterKeyboard(dialog);
}

void PlannerPage::onEventResized(const QString& id, int startMin, int endMin)
{
    // The whole feature funnels through the ONE guard: resizeEvent enforces
    // in-bounds / no-overlap / one-slot-minimum and refuses otherwise. If it
    // refuses (returns false) nothing changes and the block simply repaints at
    // its old span on the next changed() — no special-case needed here.
    m_data->resizeEvent(id, startMin, endMin);
}

void PlannerPage::onEventMoveRequested(const QString& id, QDate date,
                                       int startMin)
{
    const Event* before = m_data->eventById(id);
    if (!before)
        return;
    // COPIES, taken before the door runs. `before` points into AppData's
    // vector of events, and a reschedule APPENDS a replacement to that
    // vector - which may move every element to new memory and leave this
    // pointer aimed at freed bytes. Values cannot dangle.
    const QDate   fromDate  = before->date;
    const int     fromStart = before->plannedStartMinutes;
    const QString label     = m_data->eventLabel(*before);

    // The same clock the drag's preview used, so the two cannot disagree
    // about what has already passed.
    if (!m_data->moveEventTo(id, date, startMin, m_tracker->nowProvider()))
        return;

    DragUndo undo;
    undo.serial  = ++m_dragSerial;
    undo.eventId = id;
    const Event* after = m_data->eventById(id); // looked up AGAIN, see above
    if (after && after->outcome == BlockOutcome::Moved
        && !after->movedToIds.isEmpty()) {
        undo.kind = DragUndo::Kind::Reschedule; // a missed block (§M.11)
    } else {
        undo.kind      = DragUndo::Kind::Move;
        undo.fromDate  = fromDate;
        undo.fromStart = fromStart;
        undo.toDate    = date;
        undo.toStart   = startMin;
    }
    m_dragUndo = undo;
    QString said = tr("\"%1\" moved to %2, %3")
                       .arg(label, date.toString(QStringLiteral("ddd d MMM")),
                            timeLabel(startMin));
    // The hand is let through into reserved time, and told so (C28).
    const QString notice = m_data->reservedNotice(
        date, startMin, startMin + plan::kMinBlockMinutes);
    if (!notice.isEmpty())
        said += QStringLiteral("  \u00B7  ") + notice;
    offerUndo(said);
}

void PlannerPage::onEventSwapRequested(const QString& id,
                                       const QString& otherId)
{
    const Event* a = m_data->eventById(id);
    const Event* b = m_data->eventById(otherId);
    if (!a || !b)
        return;
    const QString labelA = m_data->eventLabel(*a);
    const QString labelB = m_data->eventLabel(*b);
    const QDate   aLands = b->date;                // where A is about to go,
    const int     aAt    = b->plannedStartMinutes; // so the undo can check

    if (!m_data->swapEvents(id, otherId, m_tracker->nowProvider()))
        return;

    DragUndo undo;
    undo.kind    = DragUndo::Kind::Swap;
    undo.serial  = ++m_dragSerial;
    undo.eventId = id;
    undo.otherId = otherId;
    undo.toDate  = aLands;
    undo.toStart = aAt;
    m_dragUndo = undo;
    offerUndo(tr("\"%1\" and \"%2\" swapped places").arg(labelA, labelB));
}

void PlannerPage::offerUndo(const QString& what)
{
    // The bar that stores this callback belongs to Shell, not to this
    // page, so it can outlive the page (a test, or a window torn down with
    // the bar still up). The callback therefore holds a QPointer - which
    // reads as null once the page is destroyed - never a raw `this`. And
    // only the LATEST drag can be undone: an older offer's callback does
    // nothing.
    const QPointer<PlannerPage> page(this);
    const int serial = m_dragUndo.serial;
    emit undoBarRequested(what, [page, serial]() {
        if (page && page->m_dragUndo.serial == serial)
            page->undoLastDrag();
    });
}

void PlannerPage::undoLastDrag()
{
    const DragUndo undo = m_dragUndo;
    m_dragUndo = DragUndo(); // used once: a second press finds nothing
    const QDateTime now = m_tracker->nowProvider();

    // Each undo is the drag's own inverse, through the same guarded doors -
    // no back door skips the rules, so an undo can be refused and says why.
    // It runs only while the block is still where the drag left it: undoing
    // a block that something else has moved since would be a new move.
    QString refusal;
    switch (undo.kind) {
    case DragUndo::Kind::None:
        return;
    case DragUndo::Kind::Move: {
        const Event* e = m_data->eventById(undo.eventId);
        if (!e || e->date != undo.toDate
            || e->plannedStartMinutes != undo.toStart)
            return;
        refusal = m_data->whyCannotMove(undo.eventId, undo.fromDate,
                                        undo.fromStart, now);
        if (refusal.isEmpty())
            m_data->moveEventTo(undo.eventId, undo.fromDate, undo.fromStart,
                                now);
        break;
    }
    case DragUndo::Kind::Reschedule:
        // Catch-up's own inverse (v29.2): the replacement goes, the original
        // is unresolved again. It refuses once the replacement holds time.
        if (!m_data->undoReschedule(undo.eventId))
            refusal = tr("The new block already has tracked time.");
        break;
    case DragUndo::Kind::Swap: {
        const Event* e = m_data->eventById(undo.eventId);
        if (!e || e->date != undo.toDate
            || e->plannedStartMinutes != undo.toStart)
            return;
        refusal = m_data->whyCannotSwap(undo.eventId, undo.otherId, now);
        if (refusal.isEmpty())
            m_data->swapEvents(undo.eventId, undo.otherId, now);
        break;
    }
    }

    if (!refusal.isEmpty())
        emit undoBarRequested(tr("Could not undo: %1").arg(refusal),
                              UndoAction()); // said, with nothing to undo
}

// ---- moving mode (31.2.0, §M.8) ---------------------------------------------

void PlannerPage::onEventMenuRequested(const QString& eventId,
                                       const QPoint& globalPos)
{
    showBlockMenu(eventId, globalPos);
}

void PlannerPage::onEventContextMenu(const QString& eventId,
                                     const QPoint& globalPos)
{
    showBlockMenu(eventId, globalPos);
}

void PlannerPage::showBlockMenu(const QString& eventId,
                                const QPoint& globalPos)
{
    const Event* block = m_data->eventById(eventId);
    if (!block)
        return;
    if (shell::onPhone()) {
        // C68: the action sheet. Each lambda copies the id and reaches the
        // page through `this`; that is safe because the sheet is a child
        // of this page and is destroyed with it, lambdas included.
        const auto reallyDelete = [this, eventId]() {
            // Stop, copy, delete, in that order (UD-4): stopping writes
            // the last tracked time onto the block, and the copy needs it.
            if (m_tracker->isTrackingEvent(eventId))
                m_tracker->stop();
            const Event* e = m_data->eventById(eventId);
            if (!e)
                return;
            const Event before = *e;
            if (m_data->removeEvent(eventId))
                offerDeletedUndo(before);
        };
        const auto askDelete = [this, reallyDelete]() {
            sheets::ask(this, tr("Delete this block?"), tr("Keep"),
                        {{tr("Delete"), reallyDelete, true}});
        };
        sheets::showActions(
            this, m_data->eventLabel(*block),
            {{tr("Open"), [this, eventId]() { onEventClicked(eventId); }},
             {tr("Move or swap"), [this, eventId]() { startMoving(eventId); }},
             {tr("Duplicate"), [this, eventId]() { duplicateBlock(eventId); }},
             {tr("Delete"), askDelete, true}});
        return;
    }
    // popup(), not exec() (UX-3). This used to ask with exec() and act after
    // it returned, because acting INSIDE a nested event loop was the trap
    // CLAUDE.md records. popup() returns at once and a triggered action
    // fires after the menu has hidden, so connecting the two verbs is now
    // the ordinary - and safe - shape. The menu deletes itself on hide.
    auto* menu = new QMenu(this);
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    QAction* open = menu->addAction(tr("Open"));
    QAction* move = menu->addAction(tr("Move or swap…"));
    connect(open, &QAction::triggered, this,
            [this, eventId]() { onEventClicked(eventId); });
    connect(move, &QAction::triggered, this,
            [this, eventId]() { startMoving(eventId); });
    menu->popup(globalPos);
}

void PlannerPage::offerDeletedUndo(const Event& before)
{
    // Same shape as offerReservedUndo: the bar can outlive this page, so the
    // callback holds a QPointer, and the block BY VALUE.
    const QPointer<PlannerPage> page(this);
    emit undoBarRequested(
        tr("\"%1\" deleted").arg(m_data->eventLabel(before)),
        [page, before]() {
            if (!page)
                return;
            const QString why = page->m_data->whyCannotRestoreEvent(before);
            if (why.isEmpty())
                page->m_data->restoreEvent(before);
            else // said, with nothing to undo
                emit page->undoBarRequested(tr("Could not undo: %1").arg(why),
                                            UndoAction());
        });
}

void PlannerPage::duplicateBlock(const QString& eventId)
{
    const Event* block = m_data->eventById(eventId);
    if (!block)
        return;
    // COPIED OUT FIRST. `block` points into the planner's own container.
    // Adding a block below can make that container move all its elements
    // to a larger piece of memory, and then `block` points at memory that
    // was given back. Values read before the add stay good.
    const QDate   date     = block->date;
    const int     length   = block->plannedEndMinutes
                             - block->plannedStartMinutes;
    const int     after    = block->plannedEndMinutes;
    const QString activity = block->activityId;
    const QString task     = block->taskId;
    const QString title    = block->title;
    const QString note     = block->note;

    // C69: the first free time that long, after the block.
    int start = -1;
    for (const auto& run : freeRunsFor(date, length)) {
        const int from = qMax(run.first, after);
        if (from + length <= run.second) {
            start = from;
            break;
        }
    }
    QString copy;
    if (start >= 0) {
        // The same doors a hand-made block uses, so every rule applies.
        if (!task.isEmpty())
            copy = m_data->addTaskEvent(date, start, start + length, task);
        else if (!activity.isEmpty())
            copy = m_data->addEvent(date, start, start + length, activity,
                                    title);
        else
            copy = m_data->addAdHocEvent(date, start, start + length, title);
    }
    if (copy.isEmpty()) {
        emit undoBarRequested(tr("No free time after it that day for a copy"),
                              UndoAction()); // said, nothing to undo
        return;
    }
    if (!note.isEmpty())
        m_data->setEventNote(copy, note);

    // The bar belongs to the shell and can outlive this page, so the
    // callback holds a QPointer and the id by value.
    const QPointer<PlannerPage> page(this);
    emit undoBarRequested(
        tr("Copied to %1")
            .arg(QTime(0, 0).addSecs(start * 60).toString(
                QStringLiteral("HH:mm"))),
        [page, copy]() {
            if (page)
                page->m_data->removeEvent(copy);
        });
}

void PlannerPage::startMoving(const QString& eventId)
{
    if (!m_data->eventById(eventId))
        return;
    cancelPlacing(); // two modes that both claim the next tap cannot coexist
    m_movingEventId = eventId;
    m_movingWhy.clear();
    refreshMoving();
}

void PlannerPage::cancelMoving()
{
    if (m_movingEventId.isEmpty())
        return;
    m_movingEventId.clear();
    m_movingWhy.clear();
    refreshMoving();
}

void PlannerPage::refreshMoving()
{
    const Event* moving = m_movingEventId.isEmpty()
                              ? nullptr
                              : m_data->eventById(m_movingEventId);
    if (!moving) { // not moving, or the block vanished under us (a sync pull)
        m_movingEventId.clear();
        m_movingWhy.clear();
        m_movingBanner->hide();
        m_agenda->setTargetPicking(QString());
        if (m_weekAgenda)
            m_weekAgenda->setTargetPicking(QString());
        return;
    }

    m_movingBanner->show();
    m_movingLabel->setText(
        tr("Moving <b>%1</b> (%2, from %3 %4). Tap a free slot to put it "
           "there, or another block to swap places. Use ‹ › for another "
           "day.%5")
            .arg(m_data->eventLabel(*moving).toHtmlEscaped(),
                 durationLabel(moving->plannedEndMinutes
                               - moving->plannedStartMinutes),
                 moving->date.toString(QStringLiteral("ddd d MMM")),
                 timeLabel(moving->plannedStartMinutes),
                 m_movingWhy.isEmpty()
                     ? QString()
                     : tr(" <b>%1</b>").arg(m_movingWhy.toHtmlEscaped())));

    // Both views: a block picked up on the day view can be put down on any
    // day of the week view, and the other way round.
    m_agenda->setTargetPicking(m_movingEventId);
    if (m_weekAgenda)
        m_weekAgenda->setTargetPicking(m_movingEventId);
}

void PlannerPage::refresh()
{
    m_agenda->update();
    m_glance->refresh();
    if (m_weekCard) // the SAME derived list, second surface (part 3)
        m_weekCard->refresh(QDateTime::currentDateTime());
    refreshPlacing(); // banner + day strip + highlights, all derived
    refreshMoving();  // the moving banner and the outline, likewise derived -
                      // so a block deleted or pulled in by sync while it was
                      // being moved ends the mode instead of stranding it
    rebuildDueStrip(); // a task's date/title/done may have changed
    refreshAttentionStrip(); // derived from the glance, after IT refreshed
    // Week/month pages listen to AppData::changed themselves.
}

void PlannerPage::rebuildDueStrip()
{
    // Clear the old content. deleteLater (not delete) is deliberate: this
    // method can run as a side effect of clicking a row INSIDE the strip
    // (edit a task -> updateTask -> changed() -> refresh() -> here), and a
    // widget must outlive the signal it is currently emitting. Reparenting
    // to nullptr removes it from view immediately; the event loop frees it.
    while (QLayoutItem* item = m_dueLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->setParent(nullptr);
            w->deleteLater();
        }
        delete item;
    }

    const auto due = m_data->tasksDueOn(m_date);
    if (due.isEmpty()) {
        m_duePanel->hide(); // no due tasks -> the strip disappears entirely
        return;
    }
    m_duePanel->show();

    const QDate today = QDate::currentDate();
    const QString when = (m_date == today)
                             ? tr("DUE TODAY")
                             : tr("DUE %1").arg(m_date.toString("MMM d").toUpper());
    auto* head = new QLabel(when, m_duePanel);
    head->setStyleSheet(
        "color:#616974; font-size:10px; font-weight:700; letter-spacing:1px;");
    m_dueLayout->addWidget(head);

    for (const Task* task : due) {
        auto* rowW = new QWidget(m_duePanel);
        auto* row = new QHBoxLayout(rowW);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);

        auto* dot = new QLabel(rowW);
        const Category* c = m_data->categoryById(task->categoryId);
        dot->setPixmap(colorDot(c ? c->color : QColor("#616974"), 9));

        // Clickable, opening the same detail panel as everywhere else —
        // one editor for a task, reached from wherever the task appears.
        auto* titleBtn = new QPushButton(task->title, rowW);
        titleBtn->setFlat(true);
        titleBtn->setCursor(Qt::PointingHandCursor);
        titleBtn->setStyleSheet(
            "QPushButton { border:none; background:transparent; "
            "text-align:left; padding:1px 0; color:#2B2F36; } "
            "QPushButton:hover { color:#2F7E6E; }");
        if (!task->description.trimmed().isEmpty())
            titleBtn->setToolTip(task->description);

        const QString taskId = task->id;
        connect(titleBtn, &QPushButton::clicked, this, [this, taskId]() {
            // v28.5: one call, fresh read by id — no snapshot to go
            // stale. Note this strip includes DATED PIECES (tasksDueOn's
            // policy), so this click is also how a piece opens straight
            // from the planner — breadcrumb and all.
            runTaskDetail(*m_data, taskId, this);
        });

        row->addWidget(dot);
        row->addWidget(titleBtn, 1);
        // v22: the deadline clock, right where the day is being planned —
        // this strip's whole job is "what does today owe you", and "by 17:00"
        // is half that answer. Sorted into the strip by time upstream
        // (AppData::tasksDueOn), so the chips read top-to-bottom in order.
        if (task->dueTime.isValid()) {
            auto* when = new QLabel(dueTimeLabel(task->dueTime), rowW);
            when->setStyleSheet(
                "background:#FFFFFF; border-radius:8px; padding:2px 7px; "
                "color:#2F7E6E; font-size:11px; font-weight:600;");
            row->addWidget(when);
        }
        if (task->repeat != Task::Repeat::None) {
            auto* chip = new QLabel(
                repeatChip(task->repeat), rowW);
            chip->setStyleSheet(
                "background:#FFFFFF; border-radius:8px; padding:2px 7px; "
                "color:#616974; font-size:11px;");
            row->addWidget(chip);
        }
        m_dueLayout->addWidget(rowW);
    }
}

// ---- needs-a-block: the deciding slots (parts 2–3) -------------------------
// Two cards ask (glance panel, week tab); these five decide — once. Each is
// one obvious step through an existing domain door; the cards never learn
// what any of them cost.

void PlannerPage::onNbPlan(const QString& taskId)
{
    // "Find time" (part 3): enter placing mode, jump to the EARLIEST day
    // that both fits an hour and beats the deadline. If nothing before the
    // deadline fits, land on today anyway — the strip shows the refused
    // days red rather than hiding them (shown-and-refused beats silently
    // absent; the prototype argued this and the owner agreed).
    const Task* task = m_data->taskById(taskId);
    if (!task)
        return;
    m_placingTaskId = taskId;
    setMode(0); // the day strip lives on the day view

    const QDate today    = QDate::currentDate();
    const QDate deadline = coverage::deadlineOf(*task, today);
    const int span = deadline.isValid()
                         ? int(qMin<qint64>(today.daysTo(deadline), 13))
                         : 6;
    QDate best = today;
    for (int d = 0; d <= span; ++d) {
        const QDate day = today.addDays(d);
        if (!freeRunsFor(day, 60).isEmpty()) {
            best = day;
            break;
        }
    }
    m_date = best;
    updateViewSwitcher();
    m_agenda->setDate(m_date);
    refresh();
}

void PlannerPage::onNbEditDeadline(const QString& taskId)
{
    // "The deadline was wrong" reuses DueDateDialog — the owner's call,
    // and the cheaper one: the calendar picker, validation, and TBD
    // handling come free, and setTaskDueDate stays the one door (mirrors
    // ActivitiesPage::chooseDueDate line for line).
    const Task* task = m_data->taskById(taskId);
    if (!task)
        return;
    auto* dialog = new DueDateDialog(task->dueDate, task->dueTime, window());
    dialog->setAttribute(Qt::WA_DeleteOnClose); // open(), not exec() (UX-3)
    connect(dialog, &QDialog::accepted, this, [this, dialog, taskId]() {
        m_data->setTaskDueDate(taskId, dialog->chosenDate(),
                               dialog->chosenTime());
    });
    responsive::openAfterKeyboard(dialog);
}

void PlannerPage::onNbNotUrgent(const QString& taskId)
{
    m_data->setTaskPriority(taskId, Task::Priority::Medium);
}

// ---- catch-up (v26.2 §K) ---------------------------------------------------

void PlannerPage::onCuAccept(const QString& eventId,
                             const reschedule::Option& option)
{
    // One signal, two doors: a single placement takes the simple door, a
    // split takes the all-or-nothing one. The CARD doesn't know the doors
    // exist — it hands over the option verbatim, and this page translates.
    if (option.pieces.isEmpty())
        return;

    if (option.pieces.size() == 1) {
        const reschedule::Piece& p = option.pieces.first();
        m_data->rescheduleBlock(eventId, p.date, p.startMinutes,
                                p.endMinutes);
    } else {
        QVector<AppData::BlockSpan> spans;
        spans.reserve(option.pieces.size());
        for (const reschedule::Piece& p : option.pieces)
            spans.append({p.date, p.startMinutes, p.endMinutes});
        m_data->rescheduleBlockSplit(eventId, spans);
    }
    // No refresh() call here, on purpose: the door emits changed(), and the
    // usual pipeline repaints every surface — including the card, whose
    // fingerprint now differs. Calling refresh here too would be the app
    // updating twice for one fact, the exact duplication changed() exists
    // to prevent. (Both doors can also DECLINE — slot taken between propose
    // and click. Then nothing changed, nothing repaints, and the proposal
    // stays on screen still pressable; the next changed() from any source
    // re-proposes against current reality. Quiet, but never wrong.)
}

void PlannerPage::onCuResolve(const QString& eventId, BlockOutcome outcome)
{
    m_data->resolveBlock(eventId, outcome);
}

void PlannerPage::onCuResolveAll(const QStringList& eventIds,
                                 BlockOutcome outcome)
{
    // The bulk door, NOT a loop over the single one: 46 blocks through
    // resolveBlock would be 46 changed() emissions, each a synchronous
    // repaint of every surface. One decision, one door, one emission.
    m_data->resolveBlocks(eventIds, outcome);
}

void PlannerPage::onCuShowDay(QDate date)
{
    // The dead-end row's escape hatch: put the contested day on screen so
    // the user can clear the way by hand. Reuses the page's one date-moved
    // routine — a navigation added anywhere else would eventually forget
    // the due strip (the exact bug applyDate() was extracted to prevent).
    setMode(0);
    m_date = date;
    applyDate();
}

void PlannerPage::onNbDismiss(const QString& taskId)
{
    // `until` from THIS machine's dismissal clock, read at fire time —
    // change the policy in Settings and the very next dismissal honours
    // it. The domain stores only the resulting fact.
    m_data->dismissTask(taskId,
                        prefs::dismissReturnPolicy().nextReturn(
                            QDateTime::currentDateTime()));
}

void PlannerPage::onNbBringBack(const QString& taskId)
{
    m_data->clearDismissal(taskId);
}

void PlannerPage::cancelPlacing()
{
    m_placingTaskId.clear();
    refreshPlacing();
}

QVector<QPair<int, int>> PlannerPage::freeRunsFor(QDate date,
                                                  int minMinutes) const
{
    // Contiguous free stretches of the planning grid, computed from the
    // day's events on demand — the isFree question asked in bulk. Derived
    // every call, never cached; a handful of events per day makes that
    // free, and stale geometry is exactly what caching would invite.
    //
    // Reserved hours are busy here too (RT-4): this walk is the app
    // OFFERING time. Blocks and reserved spans go into one list and are
    // merged, so a block inside a shift changes nothing.
    QVector<QPair<int, int>> busy = m_data->reservedSpansOn(date);
    for (const Event* e : m_data->eventsOn(date))
        busy.append({e->plannedStartMinutes, e->plannedEndMinutes});
    busy = daylay::mergeSpans(std::move(busy));

    QVector<QPair<int, int>> runs;
    int cursor = plan::kDayStartMinutes;
    for (const auto& span : busy) { // disjoint and ascending
        if (span.first - cursor >= minMinutes)
            runs.append({cursor, span.first});
        cursor = qMax(cursor, span.second);
    }
    if (plan::kDayEndMinutes - cursor >= minMinutes)
        runs.append({cursor, plan::kDayEndMinutes});
    return runs;
}

void PlannerPage::refreshPlacing()
{
    const Task* task = m_placingTaskId.isEmpty()
                           ? nullptr
                           : m_data->taskById(m_placingTaskId);
    if (!task) { // not placing, or the task vanished mid-placement
        m_placingTaskId.clear();
        m_placingBanner->hide();
        m_agenda->setHighlightRuns({});
        m_agenda->setReservedIsTarget(false);
        return;
    }

    const QDate today    = QDate::currentDate();
    const QDate deadline = coverage::deadlineOf(*task, today);
    const bool  late     = deadline.isValid() && m_date > deadline;

    m_placingBanner->show();
    m_placingLabel->setText(
        tr("Placing <b>%1</b>%2.%3 Click a highlighted run — one hour to "
           "start; drag the block's edge if it needs more.")
            .arg(task->title.toHtmlEscaped(),
                 deadline.isValid()
                     ? tr(" — deadline %1")
                           .arg(deadline.toString(QStringLiteral("ddd d MMM")))
                     : QString(),
                 late ? tr(" <b>This day is past the deadline — a block "
                           "here won't count as covered.</b>")
                      : QString()));

    // Rebuild the day strip. takeAt + deleteLater — the freshly-learned
    // deleteLayoutTree lesson applies here too, but this layout holds only
    // direct widgets, so the flat loop is sufficient AND correct.
    while (QLayoutItem* item = m_placingStrip->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }

    const int span = deadline.isValid()
                         ? int(qMin<qint64>(today.daysTo(deadline) + 2, 13))
                         : 6;
    for (int d = 0; d <= span; ++d) {
        const QDate day  = today.addDays(d);
        const auto  runs = freeRunsFor(day, 60);
        int biggest = 0;
        for (const auto& r : runs)
            biggest = qMax(biggest, r.second - r.first);

        auto* b = new QPushButton(m_placingBanner);
        b->setObjectName("placeDay");
        b->setProperty("dayOffset", d);
        b->setCheckable(true);
        b->setChecked(day == m_date);
        b->setEnabled(biggest >= 60);
        const bool dayLate = deadline.isValid() && day > deadline;
        b->setText(tr("%1\n%2")
                       .arg(d == 0 ? tr("Today")
                                   : day.toString(QStringLiteral("ddd d")),
                            biggest >= 60
                                ? tr("%1h%2 free")
                                      .arg(biggest / 60)
                                      .arg(biggest % 60
                                               ? QStringLiteral("%1").arg(
                                                     biggest % 60, 2, 10,
                                                     QLatin1Char('0'))
                                               : QString())
                                : tr("full")));
        if (dayLate)
            b->setStyleSheet(QStringLiteral(
                "color:#C25B54; border-color: rgba(194,91,84,0.5);"));
        connect(b, &QPushButton::clicked, this, [this, day]() {
            m_date = day; // stay placing; just look at another day
            updateViewSwitcher();
            m_agenda->setDate(m_date);
            refresh();
        });
        m_placingStrip->addWidget(b);
    }
    m_placingStrip->addStretch(1);

    // The invitations — only meaningful on the day view; the week's
    // columns still ACCEPT placement clicks (planAt intercepts), they just
    // don't glow. Recorded as a polish fence, not an accident.
    m_agenda->setHighlightRuns(m_mode == 0 ? freeRunsFor(m_date, 60)
                                           : QVector<QPair<int, int>>{});
    m_agenda->setReservedIsTarget(true); // a tap on shading links (RT-8)
}
