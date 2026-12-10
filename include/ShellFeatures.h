#pragma once
// ---------------------------------------------------------------------------
// ShellFeatures.h — which feature each shell OFFERS (shells SH-5, slice S5).
//
// Two tables answer "is this feature shown on this device?":
//
//     FeatureRegistry.h   what the USER switched on            (UX-1)
//     this file           what the SHELL offers at all         (SH-5)
//
// Both are asked through ONE door, features::enabled(). A feature the shell
// does not offer reads as OFF there, so its tab hides, its settings row is
// not built and its service declines - the "off means gone" behaviour that
// already exists and is already tested. There is no second path.
//
// TO REMOVE A FEATURE FROM ONE SHELL: change one cell below to `false`.
// Nothing else. The user's stored choice is NOT erased; offer the feature
// again and the old choice is back.
//
// THE FIRST TABLE IS ALL `true` ON PURPOSE. Slice S5 builds the switch; it
// removes nothing. A `false` is the owner's decision, one feature at a time.
//
// TRY A CELL WITHOUT A REBUILD: TICKTIMER_WITHHOLD=pomodoro,assistant
// (registry keys, comma separated). A named feature reads as not offered on
// whatever shell is running. Tests use it, because a constexpr table cannot
// be changed at run time - and must not be: a table code can write to is no
// longer the one place that says what a shell shows.
//
// INCLUDE ORDER. This header and FeatureRegistry.h need each other (the
// table needs the Feature list; enabled() needs the table). FeatureRegistry.h
// includes this file on its LAST line, so either can be included first.
// ---------------------------------------------------------------------------

#include "FeatureRegistry.h"
#include "ShellKind.h"

#include <QByteArray>
#include <QList>

#include <array>
#include <cstddef>

namespace shell {

struct Offer
{
    features::Feature id;
    bool desktop;
    bool ios;
    bool android;
};

inline constexpr std::array<Offer, std::size_t(features::Feature::Count)> kOffers{{
    //                               desktop  ios    android
    {features::Feature::NeedsBlock,  true,    true,  true},
    {features::Feature::CatchUp,     true,    true,  true},
    {features::Feature::SpecialDays, true,    true,  true},
    {features::Feature::Pomodoro,    true,    true,  true},
    {features::Feature::BlockAlarms, true,    true,  true},
    {features::Feature::Assistant,   true,    true,  true},
    {features::Feature::Nudges,      true,    true,  true},
    {features::Feature::CheckIn,     true,    true,  true},
    {features::Feature::Glance,      true,    true,  true},
}};

namespace detail {
constexpr bool offersMatchEnumerators()
{
    for (std::size_t i = 0; i < kOffers.size(); ++i)
        if (std::size_t(kOffers[i].id) != i)
            return false;
    return true;
}
} // namespace detail
static_assert(kOffers.size() == std::size_t(features::Feature::Count),
              "shell::kOffers needs one row per Feature");
static_assert(detail::offersMatchEnumerators(),
              "shell::kOffers rows must be in Feature order");

// The table, and nothing else. Pure: no environment, no settings.
constexpr bool offers(Kind kind, features::Feature f)
{
    const Offer& row = kOffers[std::size_t(f)];
    switch (kind) {
    case Kind::Ios:     return row.ios;
    case Kind::Android: return row.android;
    case Kind::Desktop: break;
    }
    return row.desktop;
}

// The hook. IsSet first: it allocates nothing, and enabled() is asked from
// paint code (a task card asks about Nudges for every row it draws).
inline bool withheldByHook(features::Feature f)
{
    if (!qEnvironmentVariableIsSet("TICKTIMER_WITHHOLD"))
        return false;
    const QByteArray key(features::info(f).key);
    const QList<QByteArray> words = qgetenv("TICKTIMER_WITHHOLD").split(',');
    for (const QByteArray& word : words)
        if (word.trimmed() == key)
            return true;
    return false;
}

// What the RUNNING shell offers: the question features::enabled() and the
// Features page ask. No shell chosen (a suite that builds no window) means
// offered - the table is one shell's answer, and there is no shell to ask.
inline bool offeredHere(features::Feature f)
{
    if (withheldByHook(f))
        return false;
    const std::optional<Kind> kind = chosen();
    return !kind || offers(*kind, f);
}

} // namespace shell
