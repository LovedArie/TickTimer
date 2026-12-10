#include "AndroidShell.h"

AndroidShell::AndroidShell(const QString& username)
    : PhoneShell(shell::Kind::Android, username)
{
}
