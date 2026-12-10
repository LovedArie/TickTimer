#include "IosShell.h"

IosShell::IosShell(const QString& username)
    : PhoneShell(shell::Kind::Ios, username)
{
}
