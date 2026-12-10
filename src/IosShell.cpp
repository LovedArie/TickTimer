#include "IosShell.h"

IosShell::IosShell(CorePort& port)
    : PhoneShell(shell::Kind::Ios, port)
{
    // LAST, and only in a final class: see DesktopShell.h.
    build();
}
