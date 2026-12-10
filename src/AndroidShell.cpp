#include "AndroidShell.h"

AndroidShell::AndroidShell(CorePort& port)
    : PhoneShell(shell::Kind::Android, port)
{
    // LAST, and only in a final class: see DesktopShell.h.
    build();
}
