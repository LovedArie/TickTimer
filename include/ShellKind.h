#pragma once
// ---------------------------------------------------------------------------
// ShellKind.h — "which shell is this app?", as a pure function.
//
// design-addendum-shells.md, SH-1. The app has three shells: the desktop
// window, the iPhone one (the web build on a small screen) and the Android
// one. Exactly one is chosen, ONCE, before any window exists, and the answer
// never changes while the app runs.
//
// WHY IT IS A FUNCTION AND NOT AN #ifdef. The platform half of the question
// can only be answered by the preprocessor, but the DECISION can be written
// down as a table and tested as one. So the impure half (which platform was
// I built for? is the screen small?) is fetched by the caller and passed in,
// and this header has no Qt include at all - which is why test_nlp, the
// Core-only suite, can pin every row. Same split as Responsive.h.
//
// WHAT IT REPLACED. `m_phoneShell = <a screen check>` (gone since slice S2) in the window's
// constructor: one bool, decided from the screen alone. Two things were
// wrong with it. A bool has no room for a third shell. And "is the screen
// small?" is not "which product is this?" - see the two rows of the table
// below where they now differ.
// ---------------------------------------------------------------------------

#include <optional>
#include <string_view>

namespace shell {

enum class Kind { Desktop, Ios, Android };

// What the binary was built for. Three values because there are three
// builds: the desktop app, the WebAssembly app, and the APK.
enum class Platform { Desktop, Web, Android };

// THE TABLE (SH-1), one row per line:
//
//   Android   any screen    -> Android
//   Web       compact       -> Ios       the iPhone app IS the web build
//   Web       not compact   -> Desktop   a laptop browser, same URL
//   Desktop   any screen    -> Desktop
//
// Two rows changed an old answer, on purpose. An Android TABLET used to get
// the desktop window (the old rule asked only about room); it now gets the
// Android shell, because the APK will not carry a desktop shell at all
// (SH-7). And a desktop build on a very small screen used to get the phone
// layout; it now stays a desktop app, which narrows by width like any other
// desktop window (SH-6).
constexpr Kind kindFor(Platform platform, bool compactScreen)
{
    switch (platform) {
    case Platform::Android:
        return Kind::Android;
    case Platform::Web:
        return compactScreen ? Kind::Ios : Kind::Desktop;
    case Platform::Desktop:
        break;
    }
    return Kind::Desktop;
}

// A phone shell is either of the two that are not the desktop. Written once
// so no caller spells the comparison its own way.
constexpr bool isPhone(Kind kind)
{
    return kind != Kind::Desktop;
}

// The words TICKTIMER_SHELL accepts. Anything else is "no answer", so a typo
// falls back to the real decision instead of silently meaning desktop.
constexpr std::optional<Kind> parseKind(std::string_view word)
{
    if (word == "desktop")
        return Kind::Desktop;
    if (word == "ios")
        return Kind::Ios;
    if (word == "android")
        return Kind::Android;
    return std::nullopt;
}

constexpr const char* name(Kind kind)
{
    switch (kind) {
    case Kind::Ios:
        return "ios";
    case Kind::Android:
        return "android";
    case Kind::Desktop:
        break;
    }
    return "desktop";
}

// The shell main() chose, for code that has no window to ask (a dialog
// opened before the window exists, a delegate painting a row). Empty until
// main() calls choose(); the test suites never call it, so there the old
// screen rule still answers. An inline function-local static: one object for
// the whole program, built on first use, no .cpp needed.
inline std::optional<Kind>& chosenStorage()
{
    static std::optional<Kind> kind;
    return kind;
}
inline void choose(Kind kind) { chosenStorage() = kind; }
inline std::optional<Kind> chosen() { return chosenStorage(); }

// "Is this a phone?" - THE question 62 call sites ask (slice S6). It is asked
// of the SHELL, never of the screen: a page, a dialog and a delegate then
// cannot disagree with the window they sit in. It reads no environment and
// no screen; shell::pick() did that once, in main().
//
// No shell chosen (a suite that builds no window, a tool that forgot) reads
// as DESKTOP - the layout that needs no touch affordance to be usable.
//
// It replaced a function named after the screen. The NAME changed because
// the meaning did (the project's rule): the compiler then listed every call.
inline bool onPhone()
{
    const std::optional<Kind> kind = chosen();
    return kind && isPhone(*kind);
}

} // namespace shell
