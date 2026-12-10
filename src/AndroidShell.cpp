#include "AndroidShell.h"

AndroidShell::AndroidShell(const QString& username)
    : PhoneShell(shell::Kind::Android, username)
{
    // LAST, and only in a final class: see DesktopShell.h.
    build();
}
