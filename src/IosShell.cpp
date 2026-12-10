#include "IosShell.h"

IosShell::IosShell(AppCore& core)
    : PhoneShell(shell::Kind::Ios, core)
{
    // LAST, and only in a final class: see DesktopShell.h.
    build();
}
