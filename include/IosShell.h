#pragma once
// ---------------------------------------------------------------------------
// IosShell — the iPhone shell (design-addendum-shells.md, SH-1 and SH-2).
//
// "iOS" here means the WebAssembly build on a small screen: there is no
// native iPhone app, and the browser is the runtime. A laptop browser that
// opens the same URL gets DesktopShell instead (shell::kindFor decides).
//
// EMPTY in slice S1. The one thing only this shell needs - Back through the
// browser's history (WebNav) - moves here in slice S7.
// ---------------------------------------------------------------------------

#include "PhoneShell.h"

class IosShell : public PhoneShell
{
    Q_OBJECT

public:
    explicit IosShell(const QString& username = QString());
};
