#pragma once
// ---------------------------------------------------------------------------
// DesktopShell — the desktop window (design-addendum-shells.md, SH-2).
//
// Since slice S2 this class OWNS the chrome only a desktop has:
//
//   the rail and its toggle (Ctrl+B)   the tray icon
//   the status bar                     the window's memory (size, position)
//   the tagline and "Welcome, x"       the header's "+ Capture" button
//
// It adds them through Shell's hooks. Shell knows that hooks exist; it does
// not know what a rail is.
//
// `final`, and that word is load-bearing: the constructor ends with build(),
// which calls virtual hooks. Inside the constructor body of a final class the
// object is already its full type, so the hooks reach this class. A subclass
// of DesktopShell would break that promise, so there cannot be one.
// ---------------------------------------------------------------------------

#include "Shell.h"

#include <QVector>

class QLabel;
class QSystemTrayIcon;
class QTimer;
class QToolButton;
class QVBoxLayout;

class DesktopShell final : public Shell
{
    Q_OBJECT

public:
    // The default argument is the bare window every older test builds: no
    // account, the legacy global data file.
    explicit DesktopShell(const QString& username = QString());

protected:
    // ---- Shell's hooks ----------------------------------------------------
    void prepareWindow() override;
    void buildChrome(ChromeSlot slot) override;
    void say(const QString& text, int msecs = 5000) override;
    void pageChanged(int index) override;
    void featuresChanged() override;
    void chromeModeChanged(responsive::Mode mode) override;
    void placeAccountButton(QToolButton* button) override;
    bool headerNamesTheWayBack() const override { return true; }
    QString startupDiagnostic() const override;

    // Saves the window's memory, then lets Shell shut the session down.
    void closeEvent(QCloseEvent* event) override;

    // v23.1 — the debounce trio. Every way a window's rectangle can change
    // arrives through one of these three events; each just pokes the same
    // debounced save. See scheduleWindowStateSave() for why this exists
    // (short version: closeEvent turned out to be a hook you can't rely on).
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    // One function per ChromeSlot this shell uses.
    void buildRailToggle();    // HeaderLeading
    void buildTagline();       // HeaderTitle
    void buildCaptureButton(); // HeaderTrailing
    void buildWelcome();       // HeaderEnd
    void buildRailFrame();     // BesideThePages
    void buildRailButtons();   // OverThePages (created where they always were)
    void buildTray();          // Finished

    // The window's own memory (v23). A matched pair, deliberately adjacent:
    // any key one of them touches, the other must too, and putting them side
    // by side is the cheapest guard against the classic "we started saving a
    // new field and forgot to read it back" drift.
    void restoreWindowState();
    void saveWindowState();

    // v23.1: geometry also saves itself ~1s after the window stops
    // moving/resizing, not only at close — write-on-close protects nothing
    // when the process is killed instead of closed.
    void scheduleWindowStateSave();
    QTimer* m_saveWindowTimer = nullptr;
    // Gate: move/resize events also fire while build() makes the chrome and
    // while restoreWindowState() itself moves the window. A save scheduled
    // then would overwrite the stored blob with the half-built default.
    // False until restore has finished; nothing schedules before that.
    bool m_windowStateRestored = false;

    // The user's INTENT for the rail, which is not the same as whether the
    // rail is on screen. Remembered across launches.
    bool m_railWanted = true;

    QLabel* m_tagline = nullptr; // hidden when the content area is tight
    QLabel* m_welcome = nullptr; // ditto — chrome yields before content
    QSystemTrayIcon* m_tray = nullptr; // presence + click-to-raise only;
                                       // null where there is no tray
    // Indexed BY PAGE INDEX, not by position in the rail: showPage(i) lights
    // m_navButtons[i]. See buildRailButtons() for why the two orders differ.
    QVector<QToolButton*> m_navButtons;
    QWidget*     m_nav       = nullptr; // the rail itself
    QVBoxLayout* m_navLayout = nullptr; // kept so Sync / Share can be added
};
