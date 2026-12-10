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
// needs (Back, notifications, scheduled alarms).
//
// You cannot build a PhoneShell: its constructor is protected. It is a
// parent, not a product. EMPTY in slice S1; the phone chrome moves here from
// Shell in slice S2.
// ---------------------------------------------------------------------------

#include "Shell.h"

class PhoneShell : public Shell
{
    Q_OBJECT

protected:
    // `kind` says which leaf this is. It travels up to Shell, which still
    // owns the phone-or-desktop branches until slice S2 moves them.
    PhoneShell(shell::Kind kind, const QString& username);
};
