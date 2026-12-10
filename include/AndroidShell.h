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
    explicit AndroidShell(CorePort& port);

protected:
    // Slice S7: on an Android build this shell speaks through the OS
    // (AndroidNotifier), so an alarm fires with the app closed. On any other
    // build - the tests construct this class on a desktop - it keeps the
    // base's answer, because AndroidNotifier does not exist there.
    std::unique_ptr<Notifier> makeNotifier() override;
};
