#include "AndroidShell.h"

#include "Notifier.h"
#ifdef Q_OS_ANDROID
#include "AndroidNotifier.h"
#endif

AndroidShell::AndroidShell(CorePort& port)
    : PhoneShell(shell::Kind::Android, port)
{
    // LAST, and only in a final class: see DesktopShell.h.
    build();
}

// THE ONE PLACE that picks the Android way of speaking. The #ifdef is here,
// in the leaf, and nowhere else (the ctest platform_ifdefs holds that line).
std::unique_ptr<Notifier> AndroidShell::makeNotifier()
{
#ifdef Q_OS_ANDROID
    return std::make_unique<AndroidNotifier>();
#else
    return PhoneShell::makeNotifier();
#endif
}
