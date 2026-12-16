# Design addendum: putting a deleted block back

**Status: AGREED 2026-12-16 (the owner: "Ask, and offer Undo"). Written
before the code.** The surface is `UI_SPEC.md` C57, C64, C68 and C70; this
file is the planner's half.

**Origin.** The owner, after trying the block's menu on the Galaxy: "Delete
needs a confirmation or an Undo." Delete did ask, and two quick taps went
through the question (C70 has the measurement). Nothing could bring the
block back.

## UD-1. The row itself comes back, not a new block like it

*Choice:* `AppData::restoreEvent(const Event& before)`. The caller copies the
`Event` before the delete and hands the copy back. The block returns with
the same id, hours, text, note, links, tracked time and catch-up verdict.

*Why:* tracked time and the note live on the row that was erased, so only a
copy of that row can return them. The same id matters too: a block that was
rescheduled names its replacement by id. `restoreReservedTime` already works
this way for reserved time.

*Rejected:* `addEvent` with the old values. It is a new block with a new id,
and it has no way to say "with this tracked time".

## UD-2. It passes the planner's rules again

*Choice:* `whyCannotRestoreEvent` is the sentence, and the door refuses
exactly when the sentence is not empty. It refuses when the block is already
there, when its hours have no room now, and when nothing is left to name it.
A link to an activity, a task or a rule that was deleted in between is
dropped on the way in.

*Why:* ten seconds is long enough for a sync to fill the hours or remove the
task. A door that skipped the rules because "it was legal a moment ago"
would be the one way to store a block the planner forbids.

## UD-3. A repeating block's date is un-skipped

*Choice:* deleting one block of a series writes its date on the rule as
skipped. `restoreEvent` runs the same reconcile that `removeEvent` runs
(`reconcileOccurrenceSkips`), which now finds a block on that date and
removes the skip.

*Why:* with the skip left behind, the rule and the calendar would disagree
about that date. The reconcile already means "skipped is the same as has no
block there", so the inverse needs no new rule.

*Rejected:* copying the whole rule before the delete and writing it back.
That would also undo any other change made to the rule in between.

## UD-4. The running timer is stopped first

*Choice:* the order is stop the timer, copy the block, delete it.

*Why:* stopping is what writes the last piece of tracked time onto the
block. A copy taken before the stop would lose it, and an Undo would return
a block with less time than it had.

## What this does not do

- **No question of "only this one, or all the following?".** The branch
  `worktree-occurrence-scope` holds that work, with an undo for a whole tail
  of a series (`AppData::reinstateOccurrences`). It is not merged here and it
  conflicts in ten files. When it is merged, that door covers this case
  too, and `restoreEvent` should be removed in favour of it.
- **No change on a desktop or in Compare** (`UI_SPEC.md`, the last table of
  section 10).
- **No change to the file format.** The copy is held by the Undo bar and is
  never saved.
