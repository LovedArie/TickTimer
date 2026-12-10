#pragma once
// ---------------------------------------------------------------------------
// AndroidShell — the Android shell (design-addendum-shells.md, SH-2).
//
// EMPTY in slice S1. What only Android needs - the hardware Back key, the
// AndroidNotifier, the scheduled block alarms - moves here in slice S7.
// ---------------------------------------------------------------------------

#include "PhoneShell.h"

class AndroidShell : public PhoneShell
{
    Q_OBJECT

public:
    explicit AndroidShell(const QString& username = QString());
};
