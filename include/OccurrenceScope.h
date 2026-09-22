#pragma once
// ---------------------------------------------------------------------------
// OccurrenceScope.h — "only this one, or this and all following?"
//
// The one answer type behind three verbs on an occurrence of a repeating
// rule: deleting it, moving it, and telling it not to repeat. It is a pure
// header - no AppData, no clock, no Widgets - so test_domain can pin the
// sentences and the scope logic without exec()ing a modal, and so the three
// dialogs that ask cannot each grow their own wording (backlog F8: "answering
// it twice, differently, is how the two verbs drift apart").
//
// The words live beside the enum for the reason Merge.h and Recurrence.h keep
// theirs: a sentence that lives in a dialog is a sentence a second dialog
// re-types.
//
// See docs/design-addendum-occurrence-scope.md.
// ---------------------------------------------------------------------------

#include "Event.h"
#include "Schedule.h"

#include <QObject> // tr()
#include <QString>
#include <QVector>

namespace occurrence
{

// What a delete is about to remove, kept so the Undo bar can put it back
// VERBATIM (§O.6, revised): the blocks as they were - note, label, task
// link, tracked time, id - and the rule as it was, end date and skips
// included. Re-materialising from the rule after un-skipping would bring a
// block back, but not the block you had. PAGE memory, like DragUndo: never
// saved, never synced.
struct Removal
{
    QVector<Event> events;     // every block the delete may take, as it was
    Schedule       rule;       // the rule as it was; meaningful iff hasRule
    bool           hasRule = false;
};

// Two answers, never three. "All occurrences" would include the past, and a
// past occurrence may hold tracked time - the one thing a schedule edit may
// never destroy (schedules addendum §S.5). Removing a rule outright stays in
// the activity's rule list, where it keeps the past.
enum class Scope { ThisOnly, ThisAndFollowing };

// Which door is asking. The question reads differently per verb, and the
// verb is the ONLY thing that differs - the answers are the same words.
enum class Verb { Delete, Move, StopRepeating };

// What "this and all following" does with a later occurrence the user moved
// by hand. Asked, never decided (owner, 2026-09-22): a block you moved has
// "kinda broken from the rest". Keep leaves it where you put it; Remove
// takes it with the others. Neither touches a block with tracked time or a
// catch-up verdict - that is not a choice on offer.
enum class MovedOnes { Keep, Remove };

// The question, per verb. `label` is what the block is called on the agenda.
inline QString question(Verb verb, const QString& label)
{
    switch (verb) {
    case Verb::Delete:
        return QObject::tr("\"%1\" repeats. Delete only this one, or this "
                           "and every later one?")
            .arg(label);
    case Verb::Move:
        return QObject::tr("\"%1\" repeats. Move only this one, or this and "
                           "every later one?")
            .arg(label);
    case Verb::StopRepeating:
        return QObject::tr("\"%1\" repeats. Stop repeating only this one, "
                           "or this and every later one?")
            .arg(label);
    }
    return {};
}

// The two buttons, the same on every door.
inline QString thisOnlyLabel()  { return QObject::tr("Only this one"); }
inline QString followingLabel() { return QObject::tr("This and all following"); }

// The follow-up, asked only when there is something to ask about: `n` later
// occurrences were moved by hand and hold nothing.
inline QString movedOnesQuestion(int n)
{
    return QObject::tr("%n of the later ones were moved by hand. Delete "
                       "those too, or keep them where you put them?",
                       nullptr, n);
}
inline QString removeMovedLabel() { return QObject::tr("Delete those too"); }
inline QString keepMovedLabel()   { return QObject::tr("Keep them"); }

} // namespace occurrence
