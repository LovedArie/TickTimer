#pragma once
// ---------------------------------------------------------------------------
// IosShell — the iPhone shell (design-addendum-shells.md, SH-1 and SH-2;
// its chrome: design-addendum-ios-shell.md, IS-1 to IS-4).
//
// "iOS" here means the WebAssembly build on a small screen: there is no
// native iPhone app, and the browser is the runtime. A laptop browser that
// opens the same URL gets DesktopShell instead (shell::kindFor decides).
//
// WHAT IS ITS OWN. Since the iOS chrome slice this shell builds every piece
// of chrome itself, in the slots Shell offers, and does NOT call
// PhoneShell::buildChrome:
//
//   four labelled tabs (IosTabBar)     Today, Calendar, Focus, Tasks
//   a top bar that names the page      where "TickTimer" stood
//   + in the top bar                   no floating button over the page
//   a plain chevron                    only while a page is pushed
//
// WHAT IT STILL TAKES FROM PhoneShell: no status bar, a window born at the
// screen's size, the toast voice, and the refit-to-screen filter. PhoneShell
// checks each of its own widgets for null before using it, so leaving them
// unbuilt is safe; a test builds this shell to keep that true.
//
// Back through the browser's history (WebNav) moves here in slice S7.
// ---------------------------------------------------------------------------

#include "PhoneShell.h"

class IosTabBar;
class QLabel;
class QPushButton;

class IosShell final : public PhoneShell
{
    Q_OBJECT

public:
    explicit IosShell(CorePort& port);

    // The four tabs. Two of them open the planner (page 0) in two modes.
    enum Tab { TodayTab, CalendarTab, FocusTab, TasksTab };

protected:
    void buildChrome(ChromeSlot slot) override;
    void pageChanged(int index) override;
    void featuresChanged() override;

private:
    void openTab(int tab);
    void reflect(int pageIndex); // title, chevron, avatar, lit tab
    QString titleFor(int pageIndex) const;
    void buildMenu(class QMenu* menu);

    IosTabBar*   m_tabs   = nullptr;
    QLabel*      m_title  = nullptr; // Shell's brand label, re-used
    QPushButton* m_back   = nullptr;
    QPushButton* m_add    = nullptr;
    QPushButton* m_avatar = nullptr;
    // Which of the two planner tabs was tapped last. The page cannot say.
    int m_plannerTab = TodayTab;
    int m_page = 0;
};
