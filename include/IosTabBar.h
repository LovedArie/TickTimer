#pragma once
// ---------------------------------------------------------------------------
// IosTabBar — the iPhone shell's bottom bar (design-addendum-ios-shell.md,
// IS-1).
//
// WHY NOT MobileNavBar. That bar is Android's too, and it is five icons with
// no words. An iPhone tab bar is an icon over a one-word label, and the spec
// (UI_SPEC_IOS.md, I3) names the four words. Changing the shared bar would
// change another shell, so the iPhone gets its own.
//
// A TAB HAS AN ID, NOT A PAGE. On the iPhone two tabs (Today, Calendar) open
// the SAME page in two modes, so "which page is showing" cannot say which
// tab is lit. The bar knows ids only; IosShell decides what an id opens and
// which one is current. setCurrentTab(-1) lights none, for a pushed page
// that no tab owns (the reason MobileNavBar is not an autoExclusive group).
//
// PAINTED FLAT, ON PURPOSE. The performance addendum measured that plain
// fills are half of every frame and that rounded, smooth-edged shapes are
// the costly kind. So: one opaque fill, one hairline, no pill behind the
// selected tab. Selection is colour alone, as on iOS. WA_OpaquePaintEvent
// tells Qt this widget fills itself, so nothing is filled underneath it.
//
// THE SAFE AREA. An iPhone without a Home button draws its Home bar over the
// bottom of the page. setBottomInset() adds that much empty bar BELOW the
// tabs, so the labels sit above it and the bar's colour runs to the edge.
// ---------------------------------------------------------------------------

#include <QVector>
#include <QWidget>

enum class IosTabIcon { Today, Calendar, Focus, Tasks };

class IosTabBar : public QWidget
{
    Q_OBJECT

public:
    explicit IosTabBar(QWidget* parent = nullptr);

    void addTab(int id, IosTabIcon icon, const QString& label);
    void setCurrentTab(int id); // -1: none
    int  currentTab() const { return m_current; }
    void setTabVisible(int id, bool visible);
    bool isTabVisible(int id) const;
    QStringList labels() const; // visible tabs, left to right (for tests)

    // Extra height under the tabs, in logical pixels.
    void setBottomInset(int px);

    // Apple's tab bar height, in points.
    static constexpr int kBarHeight = 49;

signals:
    void tabRequested(int id);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct Tab
    {
        int id = -1;
        class IosTabButton* button = nullptr;
    };

    QVector<Tab> m_tabs;
    class QHBoxLayout* m_row = nullptr;
    int m_current = -1;
};
