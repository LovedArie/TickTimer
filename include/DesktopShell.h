#pragma once
// ---------------------------------------------------------------------------
// DesktopShell — the desktop window (design-addendum-shells.md, SH-2).
//
// EMPTY ON PURPOSE in slice S1. The class exists so that main() and the
// tests can already say WHICH shell they mean; the rail, the tray, the
// status bar and the window's memory move here from Shell in slice S2, one
// group per commit. Until then this is Shell with a name.
// ---------------------------------------------------------------------------

#include "Shell.h"

class DesktopShell : public Shell
{
    Q_OBJECT

public:
    // The default argument is the bare window every older test builds: no
    // account, the legacy global data file.
    explicit DesktopShell(const QString& username = QString());
};
