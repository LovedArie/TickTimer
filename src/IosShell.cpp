#include "IosShell.h"

IosShell::IosShell(const QString& username)
    : PhoneShell(shell::Kind::Ios, username)
{
    // LAST, and only in a final class: see DesktopShell.h.
    build();
}
