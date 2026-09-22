#pragma once
// ---------------------------------------------------------------------------
// ScopePrompt — the ONE place the app asks "only this one, or this and all
// following?" (31.3.0, occurrence-scope addendum §O.1, §O.9).
//
// Glass over OccurrenceScope.h: the words and the answer type live there,
// pure; this file only puts them in a QMessageBox and reads the button back.
// Three doors ask (delete, move, "does not repeat") and all three come here,
// so the question cannot drift between them.
//
// TEST SEAM. A modal blocks a test forever, so setAskerForTests() swaps the
// box for a function for the life of a test - TaskDetailPanel's
// setUnsavedPromptForTests, made process-wide because the dialog that asks
// is created inside the page a test holds, and threading an asker through a
// constructor the test cannot reach would be a seam for the seam. It is the
// only global state the feature adds, and it exists for tests alone.
// ---------------------------------------------------------------------------

#include "OccurrenceScope.h"

#include <QString>
#include <functional>
#include <optional>

class QWidget;

namespace scopeprompt
{

// std::nullopt means Cancel: the caller leaves everything exactly as it was.
std::optional<occurrence::Scope>
askScope(QWidget* parent, occurrence::Verb verb, const QString& label);

// The follow-up about later occurrences moved by hand (`n` of them).
std::optional<occurrence::MovedOnes> askAboutMovedOnes(QWidget* parent, int n);

struct Asker
{
    std::function<std::optional<occurrence::Scope>(occurrence::Verb,
                                                   const QString&)> scope;
    std::function<std::optional<occurrence::MovedOnes>(int)> movedOnes;
};
// Install for a test; an Asker with empty functions restores the real box.
void setAskerForTests(Asker asker);

} // namespace scopeprompt
