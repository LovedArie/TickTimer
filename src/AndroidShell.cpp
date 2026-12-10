#include "AndroidShell.h"

AndroidShell::AndroidShell(AppCore& core)
    : PhoneShell(shell::Kind::Android, core)
{
    // LAST, and only in a final class: see DesktopShell.h.
    build();
}
