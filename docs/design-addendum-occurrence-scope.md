# Design Addendum — "Only this one, or this and all following?" (31.3.0)

*Status: **approved by direction (2026-09-22)**. Extends
`design-addendum-schedules.md` (occurrences are real Events, and the rule
remembers what you removed) and completes `design-addendum-move-and-swap.md`
§M.4, which shipped "move only this occurrence" and deferred the question
this file answers. Backlog items F6, F7, F8 and B9 close here.*

**Origin:** the owner, looking at the iteration after 31.2.0: *"if the
planned block was to repeat weekly ... if it is a recurring block, and we
only want to move this occurrence or all future occurrences, it needs to be
specified."*

| Request | Classification | Why |
|---|---|---|
| Delete one occurrence of a rule, or this and every later one | **domain change** | "this and all following" has no door; "only this" is what delete silently did |
| Move one occurrence, or this and every later one | **domain change** | "only this" shipped in 31.2.0; the other half needs a rule to be split |
| The Repeats combo's "Does not repeat" destroys the rule on the click (B9) | **domain change** | the same question through a third door — and a new verb, *detach* |
| Ask the question the same way everywhere (F8) | **glass** | one helper, one answer type, so three verbs cannot drift apart |

---

## §O.1 One question, one answer type, asked by one helper

*Choice:* `occurrence::Scope { ThisOnly, ThisAndFollowing }` in
`OccurrenceScope.h`, a pure header that also holds the sentences a person
reads (the question per verb, the two button labels, the follow-up about
blocks moved by hand). One glass helper, `ScopePrompt`, puts the question on
screen for all three verbs and returns the answer, or nothing for Cancel.

*Why:* F8's own text names the risk — *"answering it twice, differently, is
how the two verbs drift apart."* A delete that says "this and all future"
and a move that says "this and following ones" would be two features to a
user, and two to a test. The words sit beside the enum for the reason
`Merge.h` and `Recurrence.h` keep theirs: a sentence that lives in a dialog
is a sentence a second dialog re-types.

*Alternative rejected:* a `QMessageBox` built inline at each of the three
sites. It is fewer files, and it is exactly the drift F8 warns about.

## §O.2 Two answers, never three

*Choice:* the question offers *Only this one* and *This and all following*.
There is no *All occurrences*.

*Why:* every calendar app offers the third answer, and this one must not,
because "all" includes the past, and a past occurrence may hold tracked time.
§S.5's sentence is the whole argument: *the time you already spent belongs
to the day you spent it.* Removing a rule outright stays where it was — the
activity's rule list — where `removeSchedule` keeps the past and clears
only the untouched future. A block's own dialog is the wrong place to reach
for a rule's entire life.

## §O.3 Delete, this and following: end the rule the day before

*Choice:* `AppData::endScheduleBefore(scheduleId, cut, MovedOnes)` withdraws
this rule's occurrences on or after `cut` and sets the rule's `endDate` to
the day before. If the trimmed rule would produce nothing at all — the cut
lands on its first occurrence — the rule is removed instead, and any
surviving linked block is downgraded to a standalone block, exactly as
`removeSchedule` does. `removeOccurrenceAndFollowing(eventId, MovedOnes)` is
that door applied from the block's own date, then the block itself is
removed if it survived.

*Why "the day before" rather than a skip per date:* a skip is "not this
one"; an end date is "no more". Writing one hundred skips to say "no more"
would leave a rule that still claims to run to December, and every reader
of the rule (the summary, the editor, the alarm's forward schedule) would
believe it.

**Blocks moved by hand are asked about, never decided** (owner, 2026-09-22:
*"it needs to ask the user, not automatically"*). A future occurrence you
moved to another day has, in the owner's words, *"kinda broken from the
rest"*. So the door takes `occurrence::MovedOnes { Keep, Remove }`, and the
glass asks a second question only when there is something to ask about —
`AppData::movedByHandAfter(scheduleId, cut)` lists them, and an empty list
asks nothing. Blocks with tracked time, a catch-up verdict, or the running
timer are never removed by either answer; that is not a choice on offer.

The predicate behind this is split, not re-pointed (`CLAUDE.md`'s rule):
`occurrenceIsUntouched` keeps its name and its meaning — nothing happened to
the block AND it is where its rule put it — and the half that means "nothing
happened to it" is now its own named question, `occurrenceHasHistory`.
`Remove` uses the second; `Keep` uses the first.

**Skips after the cut are pruned.** A rule that ends on October 5 has no use
for "November 10 is skipped", and a stale date in that list is exactly the
kind of fact a later reader trusts (§M.4 found one such stray in
`removeEvent`). The list never names a date outside the rule's window.

*Alternative rejected:* routing through `updateSchedule` with a trimmed end
date. It withdraws with the wrong predicate for a delete (it deliberately
spares a moved block, §M.5, which is the question the owner wants asked), and
it regenerates afterwards, which a delete never needs.

## §O.4 Move, this and following: split the rule at this date

*Choice:* `AppData::moveOccurrenceAndFollowing(eventId, date, startMin, now)`.
The old rule ends the day before this occurrence's date. A new rule starts
on the destination date with the destination times, everything else copied
from the old one. The moved block is adopted into the new rule, the old
rule's untouched future is withdrawn, and the new rule materialises forward.

*Why a split and not an edit in place:* editing the rule — advance its start
date, change its weekday — is fewer lines, and it makes the rule lie. A term
of real Tuesday blocks would point at a rule that says "Wednesdays since
September 29". §S.5 forbids a schedule edit from rewriting history; a split
keeps the old rule true for the dates it governed, with its skips and its
end date intact, and the derived "is this block where its rule put it"
question (`blockmove::isDisplaced`) keeps working, because it judges a block
against the rule it belongs to.

*The weekday moves with the block.* A weekly rule's day set has the origin
weekday replaced by the destination weekday. "Tuesday and Thursday" moved
Tuesday → Wednesday becomes "Wednesday and Thursday"; moved Tuesday →
Thursday becomes "Thursday" — one day, because the set dedupes and because
`whyCannotMove` refuses the move outright if Thursday already holds that
rule's block (§M.2's "its rule already has a block on that day"). The split
is only reached for a destination the rule does not already occupy.

*The end date is clamped.* Moving the last occurrence of a rule that ends
December 15 to December 17 gives a new rule whose window would close before
it opens; the new rule's end becomes the destination date. It then produces
exactly one occurrence — the block — which is the truth.

*Order of operations, and the trap it avoids.* The block is re-linked to the
new rule BEFORE the old rule's untouched future is withdrawn. Withdrawal
filters on the old rule's id, so the block is out of its reach regardless of
where it landed. Relying on "it is displaced from the old rule, so it counts
as touched" is not enough: a destination the old rule also produces, at the
same time, is not displaced at all — beyond the 120-day horizon that date
holds no block to refuse the move, and the block would have been withdrawn
by the door that moved it.

*A moved-by-hand block on a date the new rule produces is adopted.* A future
occurrence you had already shifted to Wednesday keeps the old rule's id (it
"broke away", §O.3). The new Wednesday rule would then materialise a second
block beside it: `syncSchedules` keys on `scheduleId@date`, and since v31.3
a slot may hold three. So the split re-links every surviving old-rule block
whose date the new rule produces. It IS that occurrence, and a block is not
asked about because nothing is deleted or moved by this; it is bookkeeping
that keeps one block per lecture. A survivor on a date the new rule does not
produce stays with the old, ended rule, as any moved-by-hand block does.

*Skips after the cut are dropped* (owner, 2026-09-22). A skip names a date,
not a week. "Tuesday November 10 is skipped" says nothing about Wednesday
November 11, and shifting it by a day would invent a reason nobody gave. The
cost is one extra delete in the rare case a holiday covers both days; the
alternative is a block that silently fails to appear.

*Alternative rejected:* asking `MovedOnes` on the move path too. Nothing on
that path removes a block, so the question would have no consequence to
describe.

## §O.5 "Does not repeat" detaches, then ends

*Choice:* the combo's *Does not repeat* asks the same question with the
verb *StopRepeating*. *Only this one* calls `detachOccurrence(eventId)`: the
block loses its rule link and stays as a standalone block, and the rule
skips that date (the same reconcile `removeEvent` uses, §M.4). *This and all
following* detaches, then `endScheduleBefore` from this date — with the
second question about moved-by-hand blocks, as for a delete. Cancel puts the
combo back, under the dialog's `m_updatingUi` guard, because Qt emits
`currentIndexChanged` for a programmatic `setCurrentIndex` too.

*Why detach is a new verb:* "this block does not repeat" is not "delete this
block" — the user is looking at it and keeping it — and it is not "delete
the rule". It is the one verb that makes the block a peer of every
hand-placed block, which is what the combo's own label says.

The skip that detach writes for the cut date is pruned by the end door that
follows it (§O.3), so the order detach-then-end leaves no stale date. A rule
that does not repeat at all (a single dated block, `Repeat::None`) is not
asked: there is nothing following, and the rule is removed as before.

## §O.6 A delete is always undoable; a split is not (revised the same day)

*As first written:* "asked, or undoable — never neither, and never both."
The modal was to be the safeguard on the all-following paths and the Undo
bar the safeguard on the drag. The owner, testing the first build within the
hour: *"there should also be the undo button."* He was right, and the
principle was wrong in the way principles usually are — tidy, and one step
removed from the person using the thing. A confirmation and a way back are
different safeguards: the box protects against the wrong click, the bar
against the right click that turns out to be wrong five seconds later.
Every calendar app offers both after a delete.

*Choice:* every delete — *only this one* and *this and all following* — is
undoable from the same corner bar a drag uses. The block dialog takes a
snapshot BEFORE it deletes (`AppData::removalSnapshot`: the block, its rule's
later occurrences, and the rule as it was) and keeps it in
`EventDialog::removal()`; the page reads that after `exec()` returns and
offers the bar; Undo calls `AppData::reinstateOccurrences`, which puts every
missing block back **verbatim** — id, note, label, task link, tracked time —
and restores the rule's end date and skips, or the whole rule if the delete
erased it, re-linking its downgraded survivors. It refuses, changing nothing,
if a slot has since filled up.

*Why verbatim and not "un-skip and let the rule re-make it":* the rule would
bring a block back, but not the block you had. The note, the label, the
linked task and any tracked segment were on the row that was erased, and
only a copy of that row can return them. The snapshot is page memory, like
`DragUndo`: never saved, never synced.

*Why the dialog carries the snapshot rather than a result code:* `refresh()`
has already `reject()`ed the dialog by the time the delete returns, so the
result code says Rejected; and the bar belongs to the window, which outlives
the modal. The dialog reports, the page decides — the same division as
"Move or swap…".

*What stays without Undo:* the **split** (§O.4). Its inverse is a merge of
two rules back into one, and the bar's "only while things are still where
the gesture left them" rule would rarely hold — the new rule has already
materialised a term. It is confirmed in words instead. The nudge buttons
and the Repeats combo also stay as they are: neither deletes.

## §O.7 What stays this-only, deliberately

- **Swap.** "Swap this and all following" has no meaning: the other block
  may be a one-off. `swapEvents` is untouched.
- **The dialog's ▲/▼ nudge buttons.** They apply on every click; a modal per
  click would defeat a nudge. A time change for every future occurrence goes
  through a drag (which asks) or the rule editor.
- **Undo.** `undoLastDrag` calls `moveEventTo` directly and is never asked;
  an undo that asked a question would be a new action.
- **A missed block.** A block whose time has passed is rescheduled, not
  moved (§M.11); its replacement belongs to no rule, and there is no
  "following" to ask about. The question is asked only for a real move.

## §O.8 Where the question is asked

Delete and *Does not repeat* ask inside `EventDialog`, the only delete door
in the app. A move asks in `PlannerPage::onEventMoveRequested`, which every
move reaches — mouse drag, week-view drag, and the phone's moving mode — and
which already takes its copies of the block's date and start before any
door runs. The rule id is now copied too: a modal runs an event loop, and a
sync pull inside it can reallocate the events vector under a pointer.

The agenda clears its drag state before it emits, so a modal inside the
handler is safe; the nested-loop trap `CLAUDE.md` records is acting INSIDE
the loop, which nothing here does.

## §O.9 The test seam

`ScopePrompt::setAskerForTests` replaces the modal with a function for the
life of a test — the shape `TaskDetailPanel::setUnsavedPromptForTests`
already has. It is process-wide rather than per-object because the dialog
that asks is created inside the page that a test holds, and threading an
asker through a constructor a test cannot reach would be a seam for the
seam. The override is the only global state the feature adds, and it exists
for tests alone.

## §O.10 No format change, and what sync sees

Nothing new is stored: an end date, a skip list and a rule link already
exist. The file stays at format 16 and older copies are not refused by the
floor. A split edits three rows — the old rule, a new rule, the block — so a
rule edited at the same moment on another device becomes a merge question,
as §M.9 already says of a cross-day move. That is the merge doing its job.

## Coda — what this addendum tidied on the way

- `AppData::skipOccurrence` is gone. It had no caller outside a test since
  31.2.0 (`removeEvent` reconciles instead, §M.4), and its header comment
  claimed both that `removeEvent` called it and that it deleted the
  occurrence — neither true. A door nobody walks through with a comment that
  lies is worse than no door; the backlog's F6 line pointed at it as the
  answer.
- The backlog's F7 line said moving one occurrence had "no domain door yet".
  It had, since 31.2.0 (§M.4). The queue drifted from the record for one
  release; both are corrected here.
