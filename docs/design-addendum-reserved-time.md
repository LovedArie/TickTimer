# Design addendum: exact times, and reserved time

**Status: BUILT 2026-12-14, not yet released. Written before
the code; section 6 lists what was built and what was not.**

The use case, in the owner's words: "the user works, from 6:15 to 13:30. We
need a smooth way to add that." And the ruling that shaped it: the shift
"should block those hours for other planning, not be an ordinary long block."

**Owner's ruling, 2026-12-14, after the research in `UX_RESEARCH.md`
section 9:** "let the user's own hand through inside reserved hours; only
the app's own suggestions are kept out." RT-3 is written to that ruling.

That is two changes, and they ship separately:

1. **Exact minutes (EM).** A block may start and end on any minute. The
   30-minute grid stays as lines on the screen, not as a rule about which
   times exist.
2. **Reserved time (RT).** A new domain concept: hours that are spoken for.
   Not a plan, never tracked, and kept clear of the app's own suggestions.

Added the same day (RT-8): a task can be linked to one day of a reserved
time. The owner's example: "the user gets a call to come in, creates a
quick task, and later links it to the shift."

Scope: `Event.h`, `DayLayout.h`, `Recurrence.h`, `Reschedule.h`,
`Affordability.h`, `AppData`, `JsonStore` (format 16 to 17, RT only),
`AgendaWidget`, `PickActivityDialog`, `EventDialog`, `ActivityDetailDialog`,
`PlannerPage`, `DayBriefing`, plus three new files (`ReservedTime.h`,
`TimeRangeEdit`, `ReservedTimeDialog`).

---

## 0. What the code does today

Read from the code on 2026-12-14, not run.

| Fact | Where |
|---|---|
| The domain accepts any minute between 06:00 and midnight. It checks order, the day's bounds and the three-at-once capacity. Nothing else. | `daylay::problemWith` |
| `Event.h` says times are "slot-aligned" and the grid is "a DOMAIN rule". No code enforces either. | `Event.h` |
| The 2-hour cap exists in one dialog only. `Reschedule.h` says "the longest single block AppData will accept"; AppData has no such check. | `PickActivityDialog::maxFreeSlots`, `reschedule::maxPieceMinutes` |
| The schedule editor takes free `HH:mm` times, so it can already store 06:15 to 13:30. | `ScheduleEditDialog` |
| A block is drawn by whole slots, with integer division. 06:15 to 13:30 is drawn as 06:00 to 13:00. | `AgendaWidget::spanRect` |
| The schedule editor cannot end a rule at midnight: 00:00 reads as minute 0, and the rule is refused as "end before start". | `fromClock` in `ActivityDetailDialog.cpp` |

So the comment and the code disagree, and one door already writes what the
painter cannot draw. EM settles which of the two is right.

---

## 1. Exact minutes (EM)

### EM-1: the grid is where the lines are, not which times exist

**Choice.** The domain rule becomes what the code already enforces, plus one
floor:

| Rule | Value |
|---|---|
| A block lies inside | 06:00 to 24:00 (unchanged) |
| A block is at least | 15 minutes (`plan::kMinBlockMinutes`, new) |
| A block starts and ends on | any minute |

The floor goes in `daylay::problemWith` and in `recur::problemWith`, so a
rule that would make 10-minute blocks is refused in the editor with a
sentence, instead of producing nothing on the calendar. `resizeEvent`'s own
"at least one slot" check is replaced by it.

`Event.h`'s header comment and the "slot-aligned" field comment are
rewritten to say this.

**Why.** Real commitments do not start on the half hour. The app's own
schedule editor has accepted them since v31, so the strict reading of the
comment was already false.

**Alternative rejected: keep the grid strict and make the schedule editor
snap.** Smaller, and consistent, but 06:15 becomes impossible to enter,
which is the use case.

**Not in this slice.** The day still starts at 06:00. A shift that starts
at 05:45 cannot be entered. Moving `kDayStartMinutes` changes the grid, the
hour axis and the display-window preference, and is its own decision.

### EM-2: the 2-hour cap leaves the domain

**Choice.** `plan::kMaxSlotsPerEvent` is deleted from `Event.h`.

- The picker stops capping a new block at 2 hours.
- `Reschedule.h` keeps a 2-hour limit on a *proposed* piece, as its own
  constant (`reschedule::kMaxPieceMinutes`). Its comment is corrected: it
  is a choice about what the app offers, not a limit AppData enforces.

**Why.** A constant in the domain header that only one dialog reads tells
every later reader that a rule exists. `Reschedule.h` believed it.

### EM-3: pixels come from minutes

**Choice.** `AgendaWidget::spanRect` computes each edge from the minute:

```
y(minute) = kTopPad + (minute - windowStart) * slotHeight() / 30
```

This is the conversion the red "now" line already uses, so the line and the
blocks agree. A block is drawn at least 18 px tall on a desktop and 28 px
on a phone, so a 15-minute block can be read and tapped.

The call sites that divide a block's own times by `plan::kSlotMinutes`, and
what each becomes:

| Site | Today | After |
|---|---|---|
| `AgendaWidget::spanRect` | whole slots | the formula above |
| `AgendaWidget` time line (about line 774) | slot count into `durationLabel` | minutes |
| `EventDialog::refresh` planned line | slot count into `durationLabel` | minutes |
| `EventDialog` nudge buttons | `start + delta * 30`, length from slot count | same step, length in minutes |
| `PlannerPage` (about line 1147) | slot count | minutes |
| `AgendaWidget::windowCovering` | floors the start, ceils the end | unchanged, already safe |
| `reschedule::freeOn` | shrinks each free gap to the grid | unchanged, see EM-6 |

`durationLabel` takes minutes and prints "7h15".

### EM-4: a drag snaps to 15 minutes

**Choice.** `plan::kSnapMinutes = 15`. Dragging to move or to resize snaps
to it. The drawn lines stay every 30 minutes.

**Why.** With a 30-minute snap, dragging a 06:15 block puts it on :00 or
:30 and the :15 is lost with nothing said. With 15, every quarter-hour
block survives a drag. A block on an odd minute (06:10) still snaps when
dragged; the time fields in EM-5 are the exact door.

**Alternative rejected: keep the offset while dragging.** A 06:10 block
would land on :10 and :40 only. Harder to predict than "a drag lands on a
quarter hour".

### EM-5: one time-range control, used by every dialog that asks "from when to when"

**Choice.** A new widget, `TimeRangeEdit`: a start field, an end field, and
two functions, `startMinutes()` and `endMinutes()`.

| Rule it owns | |
|---|---|
| `00:00` in the END field means midnight (1440) | `QTime` cannot say 24:00 |
| It reports minutes, never `QTime` | the domain's unit |
| It guards its own feedback loop | the `m_updatingUi` idiom |

Used by:

| Dialog | Today | After |
|---|---|---|
| `ScheduleEditDialog` | two bare `QTimeEdit`s | `TimeRangeEdit` (fixes the midnight row in section 0) |
| `PickActivityDialog` | duration pills, 30 min to 2 h, start fixed to the tapped slot | `TimeRangeEdit` seeded with the tapped slot and one hour; the pills stay as shortcuts that set the end |
| `EventDialog` | no way to type a time | a TIME row; a change goes through `AppData::resizeEvent` and snaps back if the domain refuses |
| `ReservedTimeDialog` (RT-5) | new | `TimeRangeEdit` |

**Why one widget.** The midnight rule and the minutes conversion would
otherwise be written four times, and the schedule editor shows what the
second copy looks like.

### EM-6: the app's own offers stay on the grid

`reschedule::freeOn` rounds a free gap's start up and its end down to 30
minutes. With a neighbour that ends at 13:20 the offer starts at 13:30.
That is correct and stays: an offer may be smaller than the gap, never
larger.

### EM needs no format change

Times are already minute integers in the file, and a shipped binary can
already read an off-grid block because the schedule editor can write one.

---

## 2. Reserved time (RT)

### RT-1: a reserved time is its own thing, not a kind of Event

**Choice.** A new value struct and a new collection in `AppData`:

```
struct ReservedTime {
    id, title                      // "Work"
    startDate, endDate             // endDate invalid = open-ended
    startMinutes, endMinutes
    repeat, weekdays               // the Schedule vocabulary
    skipDates                      // a day off
    taskLinks                      // RT-8: (date, taskId) pairs
};
```

**Why not `Event.kind = Reserved`.** Count who reads events, and what each
would do with a 7-hour block it was not told about:

| Reader | Should it see a shift? | With a flag on Event, by default it would |
|---|---|---|
| `missed::judge`, the catch-up card | no | report a missed 7-hour block every workday |
| `Stats`, the glance panel, week review | no | count 36 planned hours a week, 0 tracked |
| `TrackerService`, `NowCard` | no | offer to start a timer on it |
| `BlockAlarmService` | no | chime at 06:15 |
| `CheckIn`, `coverage::` | no | treat it as the live block |
| `daylay::columns` (the three-at-once cap) | no | spend one of three columns for the whole shift |
| `reschedule::freeOn` | yes | see it |
| `afford::affordability` free minutes | yes | see it |
| `PlannerPage::freeRunsFor`, the "+" hint | yes | see it |

RT-8 adds two more readers that opt in, for linked days only: task
coverage, and a task's planned minutes in `afford`.

Six readers must not see it and three must. As a separate collection, the
six are right without an edit and the three opt in. As a flag, the three
are right for free and each of the six is a bug until someone remembers
the `if`. Protected Variations: put the new thing where the fewest existing
readers have to change.

**Alternative rejected: a `Schedule` with `kind = Reserved`.** `Schedule.h`
states "a Schedule's occurrences ARE Events". A schedule that makes no
events is the re-pointed-predicate trap applied to a struct.

### RT-2: derived on demand, never materialised

**Choice.** No rows are generated. One pure function answers per day:

```
reserved::spansOn(reservedTimes, date) -> merged [start, end) spans
```

It lives in `ReservedTime.h`, namespace `reserved`, no Qt Widgets. The
recurrence walk is not written twice: `ReservedTime::rule()` returns a
`Schedule` value carrying only the when-fields, and `recur::occurrences`
walks it.

**Why derived here, when `Schedule.h` chose to materialise.** That header
gives two reasons for real events: every reader would need a second code
path, and a ghost cannot be tracked. Here both reverse. Only three readers
want the answer (RT-1), and reserved time is never tracked. So "derive,
don't store" applies, and with it nothing can go stale: edit the rule and
every day is right at the next paint.

**Alternative rejected: split `Schedule` into a shared `When` struct.** The
honest shape, but it renames every `s.startDate` in the codebase to
change no behaviour.

### RT-3: what it keeps out, by who is asking

**Choice (the owner's ruling).** Reserved time binds the app. It does not
bind the person.

| Who asks | Answer |
|---|---|
| The app's own offers and numbers: reschedule options, free minutes, free runs, the "+" hint | reserved time is not free. Always. |
| The assistant: a block proposed by Intake | not offered there, and refused at `apply()` if it lands there. A proposal is the app's suggestion, even when a person taps to accept it. |
| Your hand: create, move, resize, split | **allowed.** The block is drawn on the shading, and the dialog that made it says so in one line ("Inside Work, 06:15 to 13:30"). |
| A repeating rule you wrote (`syncSchedules`) | lands |
| A sync merge | lands |

A block inside reserved time is an ordinary block: tracked, moved, deleted
and judged like any other.

**The predicates.** Nothing is re-pointed, and the hand doors do not change
at all.

| Name | Meaning | Change |
|---|---|---|
| `isFree` | nothing is there | none |
| `hasRoomFor` / `whyNoRoomFor` | fewer than three blocks there | none. `appendGuardedEvent`, the split, `moveEvent`, `resizeEvent`, the move-and-swap path and `syncSchedules` keep asking this. |
| `isUnclaimed` (new) | `isFree` and not reserved | the "+" hint and the picker's free-run walk move to this |
| `reservedAt` (new) | which reserved time covers this span, or none | the one-line notice; the tap test (RT-5); the assistant's `apply()` |

**Why.** Three reasons, and the third settles it.

1. The evidence. In the calendar apps read, working hours bind the app's
   scheduling and the person may overrule them (`UX_RESEARCH.md` section 9).
2. Real days. "I leave at 11 this Friday" and "dentist at 9" need no extra
   step. Under a refusal they needed a per-day change of hours, which this
   slice does not have.
3. A refusal could never be an invariant. A merge works row by row and
   cannot see across two collections, and a block may already sit in hours
   that are reserved later. A rule that the doors enforce and the data can
   still break is a rule some reader will one day trust.

> **Nothing may assume a reserved span is empty.** No sum, no painter and
> no comment. A reader that wants "free and unreserved" asks `isUnclaimed`.

**Alternative rejected: refuse the hand at the doors.** This was the first
draft of this section, written to the owner's first sentence ("should block
those hours for other planning"). It was withdrawn for the three reasons
above. What it protected against, a block dropped into a shift by accident,
is answered by the notice and by the Undo bar that every drag already has.

### RT-4: one accessor feeds the three free-time readers

**Choice.** `AppData::reservedSpansOn(date)` wraps `reserved::spansOn`.

| Reader | Change |
|---|---|
| `afford::affordability` | appends the day's reserved spans to `spans` before `daylay::busyMinutes` |
| `reschedule::freeOn` | `Context` gains a `reserved` list; its spans join `busy` before `mergeSpans`. The function stays pure. |
| `PlannerPage::freeRunsFor` | same merge |

Both pure functions already take the union of busy spans, so reserved time
that overlaps a block is counted once.

### RT-5: the doors

*How these look on each shell is in `UI_SPEC.md` section 8 (C20 to C31).
One thing there adds to this section: the form offers a reuse chip for each
reserved time already known (C22).*

Every surface is `new` + `open()`, registered with `NavStack`. No `exec()`.

| You do | You get |
|---|---|
| Tap (desktop) or hold (phone) an empty, unreserved slot | the picker, as today, with a two-way switch at the top: **Block**, **Reserved** |
| Choose Reserved | `ReservedTimeDialog`: name, `TimeRangeEdit`, Repeats, weekday boxes, first date, until. Seeded from the slot. |
| Tap a reserved band where no block is | a small sheet: the name and hours, the tasks linked to this day, **Plan a block here**, **Link a task**, **Edit**, **Free this day**, **Delete** |
| Plan a block here | the picker, seeded with the time that was tapped. This is the hand's way in (RT-3); a tap on the shading itself never plans by accident. |
| Drag a block onto the shading, or type hours that fall inside it | it lands, with the one-line notice |
| Free this day | adds the date to `skipDates`; the corner Undo bar offers it back |
| Delete | removes the rule; the corner Undo bar offers it back |

The shift in the use case is: hold 06:00, Reserve this time, type "Work",
set 06:15 and 13:30, Weekly, Monday to Friday, Save.

**How it is drawn.** A flat neutral tint across the column's full width,
behind the blocks, with the name at the top. A flat fill and not a hatch
pattern: the calendar is paint-bound on the iPhone
(`design-addendum-agenda-paint.md`), and a pattern brush is the slow road
that file measured. It takes no column, so three blocks still fit beside
each other on top of it. `AgendaWidget::windowCovering` stretches over
reserved spans the way it stretches over blocks, so a preference cannot
hide them.

The phone shells get the same doors. Nothing here is behind a
`shell::onPhone()` branch except the minimum drawn height in EM-3.

### RT-6: persistence and sync

| | |
|---|---|
| Storage | a new top-level array `reservedTimes` in `data.json`. Domain data: it syncs. |
| Format | **16 to 17.** A format-16 binary would read the file, drop the array it has never heard of, and write the loss back. The floor refuses that, but only in binaries that have the floor. |
| Release | so this is a release that must replace every installed copy: the Windows installer, the APK, and `/app/` (`docs/GITHUB.md`). |
| Old files | no `reservedTimes` key reads as an empty list. No migration branch. |
| Merge | `Merge.h` is generic over id-bearing collections; the new one is added to the list the merge driver walks, and to the base document. |
| Compare | a peer's reserved times are painted by the same widget, read-only. |

### RT-7: the assistant

- `brief::` lists the day's reserved spans as facts ("Reserved 06:15 to
  13:30: Work"), so a model does not suggest those hours. A linked task's
  name follows on the same line (RT-8).
- `AssistantVerbs.h` is **not** widened. No new `Verb`, no change to any
  role's list. `apply()` gains one re-validation, the `reservedAt` check of
  RT-3: a proposed block inside reserved time is refused there with the
  sentence "06:15 to 13:30 is reserved for Work." A tighter check at the
  tap, never a looser one.

### RT-8: a task can be linked to one day of a reserved time

**What exists today.** Read from the code on 2026-12-14.

| Need | Today |
|---|---|
| Create a quick task | yes: quick capture (Ctrl+N, the phone's +) |
| Link a task to a calendar BLOCK afterwards | yes: the label box in `EventDialog` searches open tasks and calls `AppData::setEventTask`; one task per block (F17 asks for several) |
| Give a task a block from the task side | yes: "Find time" puts `PlannerPage` in placing mode; the next tap calls `addTaskEvent` |
| Link a task to reserved time | no: reserved time does not exist yet, and RT-1 made it not an Event, so `Event.taskId` cannot carry it |

**Choice.** The link is stored on the reserved time, as a list of
`(date, taskId)` pairs: `ReservedTime::taskLinks`.

| Question | Answer |
|---|---|
| What is linked | one DAY of the reserved time, not the whole rule. "Come in Saturday" belongs to Saturday's shift. |
| How many tasks per day | any number. A list from the start. |
| One task on two days | allowed. |
| Who stores it | the reserved time only. "Which shift is this task linked to?" is a scan, as with `Event::movedToIds`. |

**What a link does.**

| Reader | Effect |
|---|---|
| The calendar | the reserved band lists its linked tasks under its name, a done one with a tick |
| The task's detail | a line: "Reserved: Work, Sat Dec 19, 06:15 to 13:30" |
| Needs a block (`coverage::`) | the linked date is handed to `isCovered` beside the task's block dates. `AppData` gathers both; the pure function does not change. |
| `afford::affordability` | a linked day still ahead counts in `minutesPlannedAhead`. Without this the hours leave the free total (RT-4) and appear nowhere, and the task reads tighter than it is. |
| `Stats`, `missed::`, the tracker | nothing. A link plans time; it tracks none. |

**What a link does NOT do.** It never ticks the task. The app does not
decide that work happened.

**The doors.**

| You do | You get |
|---|---|
| Tap the reserved band, **Link a task** | a search box over open tasks, the same completer `EventDialog` uses; pick one and it is linked to this day |
| Tap a linked task's **Unlink** | the pair is removed |
| "Find time" on a task, then tap a reserved band | the task is linked to that day. Today a tap outside a free run does nothing; the band becomes a second kind of target and is highlighted with the free runs. |

The owner's example is: quick capture "Come in Saturday"; hold Saturday
06:00, Reserve this time, 06:15 to 13:30, Does not repeat; tap the band,
Link a task, pick it. The last two steps can happen days apart.

**Lifetimes.** A link never outlives either end.

| Event | The link |
|---|---|
| The task is deleted | removed by `removeTask`, the same downgrade it performs on the task's blocks |
| The task is ticked or archived | stays; the band shows the tick |
| Free this day | that day's pairs go with it; the Undo bar brings both back |
| The reserved time is deleted | all its pairs go with it; the Undo bar brings them back |
| The rule is edited so the date no longer occurs | the pair is ignored by every reader. Readers ask "does this rule occur on that date?" and never trust the pair alone. |

**Why on the reserved time and not on the task.** A task field
(`reservedId` plus a date) allows one link per task, and F17 exists
because one-per-side was the wrong cardinality for blocks. A list on the
task as well would be two records of one fact, which can disagree.

**Alternative rejected: make the shift an Event after all, because
`Event.taskId` already exists.** This is the strongest case for the flag
in RT-1, and it still loses. `taskId` on an Event is also an IDENTITY: the
block is renamed after the task, offers a timer, and is judged missed. A
shift linked to "bring the badge" is none of those. The six readers in
RT-1 are unchanged by this requirement.

**Persistence.** `taskLinks` is part of the new `reservedTimes` rows, so
it rides the same format-17 bump (RT-6) and needs no bump of its own. Two
devices that both edit one reserved time's links become one merge
question on that row.

---

## 3. What is pinned by test

EM, in `test_domain` and `test_ui`:

- a 06:15 to 13:30 block is accepted; a 10-minute block is refused with a
  sentence; so is a rule that would make one
- `spanRect` puts 06:15 a quarter of an hour below 06:00, at zoom 1 and at
  zoom 2
- a drag of a 06:15 block lands on a quarter hour and keeps its length
- `TimeRangeEdit`: 00:00 in the end field is 1440; in the start field it
  is 0
- the schedule editor can end a rule at midnight

RT, in `test_domain`:

- `reserved::spansOn` over a table: weekly with a day set, a skipped date,
  before the first date, after the until date, two rules that overlap
- every hand door (create, move, resize, split, move-and-swap) accepts a
  block inside reserved time, and `hasRoomFor` answers as it did before
- `syncSchedules` still materialises an occurrence inside reserved time
- `isUnclaimed` is false inside reserved time and equals `isFree` outside
- the assistant's `apply()` refuses a proposed block inside reserved time
  and quotes the sentence
- a block inside reserved time is tracked and judged like any other
- `afford` free minutes and `reschedule::freeOn` both drop by the reserved
  span, and by no more when a block overlaps it
- a format-16 file loads with an empty list; a format-17 document is
  refused by a binary pinned to 16
- a three-way merge of one side adding a reserved time and the other
  adding a block inside it keeps both
- RT-8: a link needs a real task and a date the rule occurs on; two tasks
  link to one day; deleting the task removes the pair; freeing the day
  removes it and undo restores it
- RT-8: a linked, flagged task leaves the needs-a-block list; unlinking
  puts it back
- RT-8: a linked day ahead adds to `minutesPlannedAhead`, a linked day
  behind does not, and `minutesTracked` never moves
- RT-8: a pair whose date the edited rule no longer produces covers
  nothing

---

## 4. Build order, and what is not in it

| Slice | Contents | Ships alone? |
|---|---|---|
| EM-a | EM-1, EM-2, EM-3: the rule, the cap, the painter | yes, no format change |
| EM-b | EM-4, EM-5: the snap, `TimeRangeEdit` in three dialogs | yes |
| RT-a | RT-1, RT-2, RT-6: the struct (with `taskLinks`, so format 17 is written once), the pure function, merge | no surface yet |
| RT-b | RT-3, RT-4: the two new predicates, the three readers, the `apply()` check | |
| RT-c | RT-5, RT-7: the dialog, the sheet, the paint, the briefing | |
| RT-d | RT-8: the link, its two doors, coverage and `afford` | the release |

With RT-a, the domain model diagram in `diagrams/` gains `ReservedTime`
(PlantUML source, rendered, indexed), and `docs/QA_CHECKLIST.md` gains the
manual pass on both phones.

**Not in this slice.**

- Different hours on one date, so the shading itself is shorter that day.
  It needs the "only this one, or all?" question, which is backlog F8.
  Since RT-3 lets the hand through, nothing is blocked while it waits.
- A reminder before a reserved time starts.
- Keeping nudges and check-ins quiet during reserved time.
- Tracking time spent at work. Reserved time has no segments by design.
- A day that starts before 06:00.

---

## 5. Decisions that are the owner's

1. **RT-3. DECIDED 2026-12-14:** the hand is let through; only the app's
   own suggestions are kept out.
2. **RT-1.** Reserved time is never tracked, so work hours never appear in
   the plan-versus-actual numbers.
3. **EM-1, EM-4.** The shortest block is 15 minutes and a drag snaps to 15
   minutes.
4. **RT-8.** A task is linked to one day of a reserved time, not to the
   whole rule, and the link never ticks the task.

---

## 6. What was built, and what was not (2026-12-14)

All six slices of section 4 are in the tree. The full suite is green: 8 of
8 ctest entries, with 19 new functions in `test_domain` and 8 in `test_ui`.
Nothing has run on a phone.

| Part | Built | Where |
|---|---|---|
| EM-1, EM-2 | yes | `Event.h` (`kMinBlockMinutes`, `kSnapMinutes`), `DayLayout.h`, `Recurrence.h`, `Reschedule.h` |
| EM-3, EM-4 | yes | `AgendaWidget::yForMinute`, `minutesAtY` |
| EM-5 | yes | `TimeRangeEdit`, used by the schedule form, the block dialog, the picker and the reserved form |
| RT-1, RT-2 | yes | `ReservedTime.h` |
| RT-3 | yes | `AppData::isUnclaimed`, `reservedAt`, `reservedNotice`, `whyReserved`; no hand door changed |
| RT-4 | yes | `Affordability.h`, `Reschedule.h` (`Context::reserved`), `PlannerPage::freeRunsFor` |
| RT-5 | yes | `ReservedTimeDialog`, `ReservedSheet`, the shading in `AgendaWidget::paintEvent`, `windowCovering` |
| RT-6 | yes | `JsonStore` format 17; `Merge.h` needed no edit |
| RT-7 | yes | `DayBriefing.cpp`; `validateMove` in `AssistantVerbs.cpp`; `AssistantVerbs.h` not widened |
| RT-8 | yes | `AppData::linkTaskToReserved` and its neighbours; coverage; `afford`; the sheet; "Find time" then tap; the task detail line |

**Not built, each for a stated reason.**

| Item | Why not |
|---|---|
| The Settings list of reserved times (UI spec C29) | `SettingsDialog.h` states that nothing in Settings touches `AppData`. A list of domain rows there breaks that rule, so where the list lives is the owner's call. Every reserved time is still reachable from its shading. |
| The desktop extras D20 to D23 | they sit on D2 and D3, which are not built |
| A wireframe diagram of the surfaces (`ui_reserved_time.puml`) | only the model diagram was drawn (`diagrams/reserved_time_model.*`) |
| A UI test of a drag landing on a quarter hour; the split door in the hand-door test | the snap is one function (`minutesAtY`), exercised by the existing drag tests on the half hour; the split goes through the same `hasRoomFor` as the doors that are tested |
| A pass on the two phones | not possible from the session that built it. The shading, the tap on it and the sheet are unverified on a device (`QA_CHECKLIST.md` section 8). |

**One decision made while coding, CONFIRMED by the owner 2026-12-14.** The form
never shows a reserved time's links, so `updateReservedTime` keeps the
stored links whatever the form sends back. A link whose date the edited
rule no longer produces is kept and ignored (RT-8, lifetimes), and counts
again if the rule is edited back.

**Before this is released.** Format 17 makes every installed older copy
destructive, not stale (RT-6). The Windows installer, the APK and `/app/`
must all be replaced in the same release (`docs/GITHUB.md`).
