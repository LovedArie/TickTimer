#pragma once
// ---------------------------------------------------------------------------
// PhoneShell — what the two phone shells share (design-addendum-shells.md,
// SH-2).
//
// WHY THIS CLASS EXISTS AT ALL. The tab bar, the capture button, the header
// and its chevron are the same on an iPhone and on an Android phone. If
// IosShell and AndroidShell each inherited Shell directly, every phone fix
// would be typed twice and one copy would one day be forgotten. So the
// shared part has ONE home, and a leaf holds only what its platform alone
// needs (Back, notifications, scheduled alarms — slice S7).
//
// Since slice S2 this class OWNS the chrome only a phone has:
//
//   the bottom tab bar          the avatar (the door to Settings, Sync...)
//   the floating + (capture)    the chevron while a page is pushed
//   no status bar               a window born at the screen's size
//
// You cannot build a PhoneShell: its constructor is protected. It is a
// parent, not a product. It does NOT call build() — its leaves do, because
// only a final class may (see DesktopShell.h).
// ---------------------------------------------------------------------------

#include "Shell.h"

class MobileNavBar;
class QPushButton;

class PhoneShell : public Shell
{
    Q_OBJECT

protected:
    // `kind` says which leaf this is; it travels up to Shell.
    PhoneShell(shell::Kind kind, const QString& username);

    // ---- Shell's hooks ----------------------------------------------------
    void prepareWindow() override;
    void buildChrome(ChromeSlot slot) override;
    void pageChanged(int index) override;
    void featuresChanged() override;
    void chromeModeChanged(responsive::Mode mode) override;
    int  bottomRightClearance() const override;
    // say() is inherited: Shell's toast is the phone's voice.

    // Feeds refitToScreen() and keeps the + in its corner.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // One function per ChromeSlot this shell uses.
    void buildHeaderLeading(); // HeaderLeading: the chevron and the avatar
    void buildCaptureFab();    // OverThePages
    void buildTabBar();        // BelowThePages

    // Hand back any width the window is holding beyond its screen. See the
    // clamp-up-never-down note in the .cpp; called from anything that can
    // LOWER the window's minimum.
    void refitToScreen();
    bool m_refitQueued = false; // at most one queued refit in flight

    void placeCaptureFab();
    void updateCaptureFabVisibility();
    // Two independent reasons the + can be absent, tracked separately so
    // neither can clobber the other's decision.
    bool m_fabPageAllows = true;  // this page has no bottom-right action
    bool m_fabCovered    = false; // a sheet is over the page

    MobileNavBar* m_mobileNav  = nullptr;
    QPushButton*  m_profileBtn = nullptr; // the way to Settings / Sync / Share
    QPushButton*  m_captureFab = nullptr; // the big +
    QPushButton*  m_backBtn    = nullptr; // ‹ while a page is pushed (UX-3)
};
