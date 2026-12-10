#pragma once
// ---------------------------------------------------------------------------
// AndroidShell — the Android shell (design-addendum-shells.md, SH-2).
//
// Holds nothing of its own yet: the phone chrome is PhoneShell's (S2). What only Android needs - the hardware Back key, the
// AndroidNotifier, the scheduled block alarms - moves here in slice S7.
// ---------------------------------------------------------------------------

#include "PhoneShell.h"

class AndroidShell final : public PhoneShell
{
    Q_OBJECT

public:
    explicit AndroidShell(const QString& username = QString());
};
