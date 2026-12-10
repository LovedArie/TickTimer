#include "IosShell.h"

#include "FeatureRegistry.h"
#include "IosTabBar.h"
#include "NavStack.h"
#include "PlannerPage.h"
#include "Touch.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMetaObject>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
// Shell's page stack, by index (Shell::build adds them in this order).
enum Page { Planner = 0, Upcoming = 1, LifeAreas = 2, SpecialDays = 3,
            Pomodoro = 4, Archive = 5, Assistant = 6 };

// PlannerPage's view modes (its setMode slot).
enum PlannerMode { DayMode = 0, WeekMode = 1 };
} // namespace

IosShell::IosShell(CorePort& port)
    : PhoneShell(shell::Kind::Ios, port)
{
    // LAST, and only in a final class: see DesktopShell.h.
    build();
}

void IosShell::buildChrome(ChromeSlot slot)
{
    // Every slot is answered here; PhoneShell::buildChrome is deliberately
    // not called (see the header). Slots arrive in the order of the enum.
    switch (slot) {
    case ChromeSlot::HeaderLeading: {
        // The chevron: plain, tinted, no disc. 44 pt is Apple's minimum
        // target; touch::sizeFor lifts it to the app's own 48.
        m_back = new QPushButton(QStringLiteral("‹"), headerWidget());
        m_back->setObjectName(QStringLiteral("navBack"));
        m_back->setFixedSize(touch::sizeFor(44, 44, /*compact=*/true));
        m_back->setCursor(Qt::PointingHandCursor);
        m_back->setToolTip(tr("Back"));
        m_back->setStyleSheet(
            "#navBack { background:transparent; color:#2F7E6E; border:none; "
            "font-size:30px; font-weight:600; padding-bottom:4px; }");
        m_back->hide();
        connect(m_back, &QPushButton::clicked, this,
                []() { NavStack::app().back(); });
        headerLayout()->addWidget(m_back);
        break;
    }
    case ChromeSlot::HeaderTitle:
        // Shell has just added its brand label. On the iPhone that label
        // names the PAGE (IS-2); it is found by the object name Shell gave
        // it, so Shell.cpp is not edited.
        m_title = headerWidget()->findChild<QLabel*>(QStringLiteral("h1"));
        break;
    case ChromeSlot::HeaderTrailing: {
        // Add lives in the top bar (IS-3): the same quick-add the floating
        // + opened, without a button over the page.
        m_add = new QPushButton(QStringLiteral("+"), headerWidget());
        m_add->setObjectName(QStringLiteral("navAdd"));
        m_add->setFixedSize(touch::sizeFor(44, 44, /*compact=*/true));
        m_add->setCursor(Qt::PointingHandCursor);
        m_add->setToolTip(tr("Add a task"));
        m_add->setStyleSheet(
            "#navAdd { background:transparent; color:#2F7E6E; border:none; "
            "font-size:28px; font-weight:500; padding-bottom:3px; }");
        connect(m_add, &QPushButton::clicked, this, [this]() { openCapture(); });
        headerLayout()->addWidget(m_add);

        // The avatar: the door to Settings, Sync and the pages with no tab.
        m_avatar = new QPushButton(headerWidget());
        m_avatar->setObjectName(QStringLiteral("profileBtn"));
        m_avatar->setFixedSize(touch::sizeFor(36, 36, /*compact=*/true));
        m_avatar->setCursor(Qt::PointingHandCursor);
        m_avatar->setToolTip(tr("Account, settings and more"));
        m_avatar->setText(username().isEmpty()
                              ? QStringLiteral("?")
                              : username().left(1).toUpper());
        // The radius is HALF THE REAL HEIGHT: touch::sizeFor may have
        // lifted 34 to the app's minimum target, and QSS drops a radius
        // larger than half the widget instead of clamping it.
        m_avatar->setStyleSheet(
            QStringLiteral(
                "#profileBtn { background:#2F7E6E; color:#FFFFFF; border:none; "
                "border-radius:%1px; font-weight:700; }"
                "#profileBtn::menu-indicator { image: none; width: 0; }")
                .arg(m_avatar->height() / 2));
        auto* menu = new QMenu(m_avatar);
        connect(menu, &QMenu::aboutToShow, this,
                [this, menu]() { buildMenu(menu); });
        m_avatar->setMenu(menu);
        headerLayout()->addWidget(m_avatar);
        break;
    }
    case ChromeSlot::OverThePages:
        // No floating + (IS-3). The one thing PhoneShell did in this slot
        // that the iPhone still needs: its filter on the central area hands
        // back any width the window holds beyond the screen.
        centralArea()->installEventFilter(this);
        break;
    case ChromeSlot::BelowThePages: {
        m_tabs = new IosTabBar(centralArea());
        m_tabs->addTab(TodayTab,    IosTabIcon::Today,    tr("Today"));
        m_tabs->addTab(CalendarTab, IosTabIcon::Calendar, tr("Calendar"));
        m_tabs->addTab(FocusTab,    IosTabIcon::Focus,    tr("Focus"));
        m_tabs->addTab(TasksTab,    IosTabIcon::Tasks,    tr("Tasks"));
        // web/index.html measures env(safe-area-inset-bottom) and hands it
        // over the way it hands over the server address (IS-5). Absent or
        // zero everywhere but an iPhone without a Home button.
        m_tabs->setBottomInset(
            qEnvironmentVariableIntValue("TICKTIMER_SAFE_BOTTOM"));
        connect(m_tabs, &IosTabBar::tabRequested, this, &IosShell::openTab);
        rootLayout()->addWidget(m_tabs);
        break;
    }
    default:
        break; // the remaining slots are the desktop's
    }
}

void IosShell::openTab(int tab)
{
    switch (tab) {
    case TodayTab:
    case CalendarTab:
        // Two tabs, one page. setMode and goToToday are PlannerPage's own
        // slots; they are private there, so they are invoked by name and
        // the page is not edited (IS-1). A test pins both names.
        m_plannerTab = tab;
        showPage(Planner);
        QMetaObject::invokeMethod(planner(), "setMode", Qt::DirectConnection,
                                  Q_ARG(int, tab == TodayTab ? DayMode : WeekMode));
        if (tab == TodayTab)
            QMetaObject::invokeMethod(planner(), "goToToday",
                                      Qt::DirectConnection);
        break;
    case FocusTab: showPage(Pomodoro); break;
    case TasksTab: showPage(Upcoming); break;
    default: return;
    }
    // showPage on the page already showing changes nothing and reports
    // nothing, but Today -> Calendar is exactly that case.
    reflect(m_page);
}

void IosShell::pageChanged(int index)
{
    PhoneShell::pageChanged(index); // its widgets are unbuilt: a no-op
    m_page = index;
    reflect(index);
}

void IosShell::reflect(int pageIndex)
{
    const bool pushed = pageIsPushed();
    if (m_back)
        m_back->setVisible(pushed);
    if (m_avatar)
        m_avatar->setVisible(!pushed); // a pushed page shows the way back only
    if (m_title)
        m_title->setText(titleFor(pageIndex));
    if (m_tabs) {
        int lit = -1; // a page no tab owns lights none
        if (pageIndex == Planner)       lit = m_plannerTab;
        else if (pageIndex == Pomodoro) lit = FocusTab;
        else if (pageIndex == Upcoming) lit = TasksTab;
        m_tabs->setCurrentTab(lit);
    }
}

QString IosShell::titleFor(int pageIndex) const
{
    switch (pageIndex) {
    case Planner:     return m_plannerTab == TodayTab ? tr("Today") : tr("Calendar");
    case Upcoming:    return tr("Tasks");
    case LifeAreas:   return tr("Life areas");
    case SpecialDays: return tr("Special days");
    case Pomodoro:    return tr("Focus");
    case Archive:     return tr("Archive");
    case Assistant:   return tr("Assistant");
    default:          return QStringLiteral("TickTimer");
    }
}

void IosShell::featuresChanged()
{
    PhoneShell::featuresChanged(); // no-op: its bar is unbuilt
    if (m_tabs)
        m_tabs->setTabVisible(FocusTab,
                              features::enabled(features::Feature::Pomodoro));
}

void IosShell::buildMenu(QMenu* menu)
{
    // Shell fills the menu (who is signed in, Special days, Archive,
    // Settings, Sync...). The two pages that lost their tab on the iPhone
    // go in right under the first separator, as pushed pages.
    buildProfileMenu(menu);

    QAction* anchor = nullptr;
    const QList<QAction*> all = menu->actions();
    for (int i = 0; i + 1 < all.size(); ++i) {
        if (all.at(i)->isSeparator()) {
            anchor = all.at(i + 1);
            break;
        }
    }
    auto* areas = new QAction(tr("Life areas"), menu);
    connect(areas, &QAction::triggered, this, [this]() { pushPage(LifeAreas); });
    menu->insertAction(anchor, areas);
    if (features::enabled(features::Feature::Assistant)) {
        auto* chat = new QAction(tr("Assistant"), menu);
        connect(chat, &QAction::triggered, this, [this]() { pushPage(Assistant); });
        menu->insertAction(anchor, chat);
    }
}
