#include "DesktopShell.h"

DesktopShell::DesktopShell(const QString& username)
    : Shell(shell::Kind::Desktop, username)
{
}
