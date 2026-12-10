#pragma once
// ---------------------------------------------------------------------------
// features — the registry of SWITCHABLE features (UX-1, slice 3).
//
// WHY THIS EXISTS. By 31.2.0 thirteen QSettings families could TUNE a feature
// and none could REMOVE one: the Assistant tab, the Pomodoro tab, the cards,
// the nudges and the morning check-in were always there, for the person who
// wanted a calendar and nothing else as much as for the owner who wants all
// of it. "Having a clean setting is very important. Giving the user the
// ability to turn off some feature if they feel like it's too heavy."
//
// THE SHAPE. A closed `enum class Feature` and ONE constexpr table that says,
// for each feature, its settings key, its user-facing name, one line of
// "what appears", its group and its default. Two free functions, enabled()
// and setEnabled(), are the only readers and writers. The Settings dialog's
// first page renders the table; Shell::applyFeatures() rebuilds the
// navigation from it; every policy service asks enabled() at the top of its
// sweep(); every card asks it at the top of its refresh(). "Off" therefore
// means GONE - no tab, no card, no chip, no settings page, no sweep - and
// the data behind the feature is kept, so "on" restores everything.
//
// THE C++ UNDER IT (LEARNING.md: "enum class and a constexpr registry table").
//   * A SCOPED enum: Feature::Pomodoro never leaks into the surrounding
//     scope and never converts to int by itself, so enabled(3) will not
//     compile. `Count` as the last enumerator sizes the table.
//   * A constexpr std::array of plain structs: built by the compiler, lives
//     in read-only memory, no constructor to run at startup. The static
//     assertions below make "every enumerator has a row, in order" a BUILD
//     error rather than a runtime surprise - the same move MobileNavBar.h
//     argued for in prose ("the mapping is data, not position").
//   * A namespace of free functions, like prefs::, because there is no
//     invariant to protect: the state lives in QSettings. A class with no
//     responsibilities would be ceremony (GRASP: a class earns its existence).
//
// DEFAULTS ARE THE PRODUCT (UX_RESEARCH.md §2.12: under 5% of users ever
// change a setting). Core - calendar, life areas and tasks, Upcoming, quick
// capture - is not a switch at all. Planning cards and the Pomodoro start
// ON. Anything that INTERRUPTS or LEAVES THE MACHINE starts OFF: nudges, the
// daily check-in, and the assistant - except that an install that already
// has a provider key reads as "on", because configuring a key IS a choice
// (QSettings falls back to the default only when the key is ABSENT, the same
// asymmetry the v22 Pomodoro flip relied on).
//
// Header-only, like Prefs.h: a table and five tiny functions. Core-only
// includes, so a policy service in the domain list may read it.
//
// WHY THE FILE IS NOT CALLED Features.h. It was, for one commit, and the
// Android build died inside the NDK's own C++ headers: libc++'s <__config>
// does `#include <features.h>` (bionic's C header), `include/` is on the
// include path, and Windows's filesystem is case-insensitive - so the
// compiler found THIS file instead and every std:: header after it failed
// to parse. The desktop never includes <features.h>, so it built there.
// Same family as the `namespace sync` trap in CLAUDE.md: a name that is
// also a system name is a collision waiting for the platform that uses it.
// ---------------------------------------------------------------------------

#include "LlmProvider.h" // the assistant's default: is a provider usable?
#include "ShellKind.h"   // shells SH-5: enabled() also asks the shell

#include <QCoreApplication>
#include <QSettings>
#include <QString>
#include <QtGlobal>

#include <array>
#include <cstddef>

namespace features {

enum class Feature : quint8 {
    NeedsBlock,
    CatchUp,
    SpecialDays,
    Pomodoro,
    BlockAlarms,
    Assistant,
    Nudges,
    CheckIn,
    Glance,
    Count // not a feature: sizes the table
};

// Grouped by what the user is DOING, not by how the code is organised
// (UX_RESEARCH.md §4: Planning · Focus · Assistant · Reminders · Appearance).
enum class Group : quint8 { Planning, Focus, Assistant, Reminders, Appearance };

struct Info
{
    Feature     id;
    const char* key;     // QSettings: features/<key>
    const char* title;   // a noun phrase that reads as "<title>: on"
    const char* appears; // one line: what shows up when it is on
    Group       group;
    bool        defaultOn;
};

// The strings are wrapped for translation at the point of display
// (QCoreApplication::translate("features", ...)) - a constexpr table cannot
// hold a QString, and tr() needs a QObject.
inline constexpr std::array<Info, std::size_t(Feature::Count)> kTable{{
    {Feature::NeedsBlock, "needsBlock", "Needs-a-block card",
     "A card on the day and the week listing dated tasks with no time set "
     "aside, with Find time and Not today.",
     Group::Planning, true},
    {Feature::CatchUp, "catchUp", "Catch-up card",
     "A chip and a drawer for planned blocks that did not happen: move "
     "them, mark them done, or skip them.",
     Group::Planning, true},
    {Feature::SpecialDays, "specialDays", "Special days",
     "A page of birthdays, holidays and exams with countdowns, reached from "
     "Upcoming and the menu.",
     Group::Planning, true},
    {Feature::Pomodoro, "pomodoro", "Pomodoro timer",
     "The Pomodoro page and tab, with focus and break rounds. Tracking a "
     "block works without it.",
     Group::Focus, true},
    {Feature::BlockAlarms, "blockAlarms", "Block alarms",
     "A chime and a toast when a planned block starts and when it ends.",
     Group::Focus, true},
    {Feature::Assistant, "assistant", "AI assistant",
     "The Assistant page and tab, the interview that sizes tasks, and Ask AI "
     "in quick capture. Text you wrote is sent to the provider you chose, "
     "with your key. Nothing is sent while this is off.",
     Group::Assistant, false},
    {Feature::Nudges, "nudges", "Nudges",
     "A short alert, and a TIGHT mark on Upcoming, when a deadline is "
     "getting close for the time set aside.",
     Group::Reminders, false},
    {Feature::CheckIn, "checkIn", "Daily check-in",
     "A morning knock on a heavy day, asking how you are and offering to go "
     "through what is due.",
     Group::Reminders, false},
    {Feature::Glance, "glance", "Day summary",
     "The At-a-glance column (desktop) or drawer (phone): focused, break and "
     "distracted time by life area.",
     Group::Appearance, true},
}};

// Every enumerator has a row, in enumerator order. Add a Feature without a
// row and the build stops here, with the table in front of you.
namespace detail {
constexpr bool rowsMatchEnumerators()
{
    for (std::size_t i = 0; i < kTable.size(); ++i)
        if (std::size_t(kTable[i].id) != i)
            return false;
    return true;
}
} // namespace detail
static_assert(kTable.size() == std::size_t(Feature::Count),
              "features::kTable needs one row per Feature");
static_assert(detail::rowsMatchEnumerators(),
              "features::kTable rows must be in Feature order");

inline const Info& info(Feature f)
{
    return kTable[std::size_t(f)];
}

inline QString settingsKey(Feature f)
{
    return QStringLiteral("features/") + QLatin1String(info(f).key);
}

inline QString title(Feature f)
{
    return QCoreApplication::translate("features", info(f).title);
}

inline QString appears(Feature f)
{
    return QCoreApplication::translate("features", info(f).appears);
}

inline QString groupTitle(Group g)
{
    switch (g) {
    case Group::Planning:   return QCoreApplication::translate("features", "Planning");
    case Group::Focus:      return QCoreApplication::translate("features", "Focus");
    case Group::Assistant:  return QCoreApplication::translate("features", "Assistant");
    case Group::Reminders:  return QCoreApplication::translate("features", "Reminders");
    case Group::Appearance: return QCoreApplication::translate("features", "Appearance");
    }
    return QString();
}

// The assistant's default is "a provider is usable": a configured key, a
// developer environment variable, or a local server that needs none. An
// install that went to the trouble of a key did not ask to lose its
// assistant on upgrade; a fresh install starts with nothing leaving the
// machine.
inline bool assistantDefault()
{
    const ai::Provider p = ai::configured();
    if (!p.needsKey)
        return true;
    if (!QSettings().value(ai::settingsKeyForKey(p.id)).toString().isEmpty())
        return true;
    return !p.envVar.isEmpty() && qEnvironmentVariableIsSet(p.envVar.constData());
}

inline bool defaultFor(Feature f)
{
    return f == Feature::Assistant ? assistantDefault() : info(f).defaultOn;
}

} // namespace features

// Shells SH-5: the SHELL's half of the answer lives in ShellFeatures.h, which
// needs the Feature list above - so it is declared here and included on this
// file's last line. Either header may be included first.
namespace shell {
inline bool offeredHere(features::Feature f);
}

namespace features {

// THE ONE DOOR. Shown on this device = the shell offers it AND the user has
// it on. "Not offered" answers off WITHOUT touching QSettings, so the
// user's choice survives and returns with the feature.
inline bool enabled(Feature f)
{
    if (!shell::offeredHere(f))
        return false;
    return QSettings().value(settingsKey(f), defaultFor(f)).toBool();
}

inline void setEnabled(Feature f, bool on)
{
    QSettings().setValue(settingsKey(f), on);
}

} // namespace features

#include "ShellFeatures.h" // last on purpose: see the note above enabled()
