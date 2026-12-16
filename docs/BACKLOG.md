# Backlog — TickTimer

*The one queue. Read it at the start of every working session; it is the
answer to "what next?". Everything else in `docs/` is a **record** — written
once, kept forever. This file is the opposite: an item exists in order to be
**deleted**.*

---

## How this file works

**One line per item.** A title, an id, and just enough to find the thing
again. If an entry wants a second paragraph it has stopped being a queue item:

| It needs more than a line because… | Then it belongs in |
|---|---|
| you already understand the bug and how it bites | `docs/TROUBLESHOOTING.md` (+ the trap indexes) |
| you are about to design the feature | a new `docs/design-addendum-*.md` |
| it is a manual check to run before a release | `docs/QA_CHECKLIST.md` |

**Delete the line when it ships.** There is no "Done ✅" section, deliberately:
`git log -p docs/BACKLOG.md` is a complete, dated archive of every item this
file ever held, and it costs nothing to keep. A queue that accumulates its own
history stops being read — that is exactly how §4 of `06_IterationPlan.md`
turned into a 30-row museum that drifted for six versions without anyone
noticing.

**Order is the ranking, highest first.** Re-rank the top of each section when
you pick up work, not on a schedule. The three criteria are the Unified
Process's, and they are worth applying in this order (Larman, *Applying UML and
Patterns*, "Planning the Next Iteration"):

- **Risk** — technical unknowns, and anything whose effort you cannot estimate.
- **Coverage** — does it touch a part of the system nothing has exercised yet?
- **Criticality** — how much you actually want it as the person using this app.

**Ids are permanent and never reused.** `B7` means the seventh bug ever filed,
even after B1–B6 are gone. That way "do B7" is unambiguous in a session months
from now, and the git history stays searchable by id.

**A cap, not a target: ~25 open items.** Past that, the list has stopped being
a plan and become a wish. Farley's argument in *Modern Software Engineering*
for small batches applies directly — the smaller the batch, the shorter the
window in which the world can invalidate your assumptions. A feature written
down six months before it is built is very often the wrong feature by then, and
you pay to re-read it every session in between. Delete freely; a genuinely good
idea comes back on its own.

---

## Now

*The iteration in progress: ids only, in the order they will be done. The
whole section is deleted when its release ships, along with the items' own
lines below.*

**Next — delete one occurrence, asking the scope question** (owner decision
2026-09-11, after 31.2.0 shipped move and swap).

- **F6** · **F8** · **B9** (the same missing "only this one, or all?"
  question, reached through the Repeats combo)

---

## Bugs

*Found in use. One line: what you did, what you expected, what you saw.*

- **B12** **The Pomodoro page's summary footnote is clipped to one line on the desktop** ("25 min focus, 5 min break, a 15"): the label wraps but its row never grows (`PomodoroPage.cpp` ~564). Seen in a fresh screenshot 2026-11-09.
- **B14** **"Today" is right-click only** on the period label, and synthesised context-menu events never arrive on touch — a phone user who stepped away from today gets back by tapping ‹ › repeatedly. Part of UX-6. **Phones: answered by holding the period label (`design-addendum-week-touch.md`, HT) and, on iPhone, the Today tab (IS-1); still open on desktop touch, and nothing on screen tells a phone user the hold exists.**
- **B11** **The iPhone web app feels slow.** Measured in an emulated phone 2026-12-10 (`design-addendum-ios-performance.md`): it is paint-bound. IP-1 to IP-5 are built (ratio cap, HUD, stock kit, brotli and hashed names). Owed before the next deploy: run `build-wasm.bat` once on Windows, and update the live Caddyfile to the example. Still owed: the same readings on a real iPhone with `?probe`, into `QA_CHECKLIST.md`.
- **B17** **iPhone chrome, what shared widgets still owe** (`design-addendum-ios-shell.md`): pause and tap-to-open on `TrackingPill` (I4); the planner's own "Today" row doubles the top bar title; the avatar menu rows are 23 px, under the 44 pt target.
- **B19** **A plain `fillRect` under a smoothing painter takes Qt's slow road** (`design-addendum-agenda-paint.md` section 5). Fixed in `AgendaWidget`; `TaskCardDelegate` and the other custom-painted widgets have not been checked, and the task list is the slowest screen left (12 to 14 ms a frame). Also owed there: each calendar block's title is elided on every frame (4 % of a week frame).
- **B21** **Back with a drop-down list open closes the whole app on Android** (seen 2026-12-16 on Repeat in a task's details; `main()` returned 0, so it is a quit and not a crash). It should close the list.
- **B22** **A task's details do not scroll on the phone**: with four pieces, Cancel and Save are below the screen and cannot be reached.
- **B23** **The × of a piece is an empty box on the phone** (`TaskDetailForm`): a character Android's font does not have.
- **B9** **Changing a block's recurrence destroys a rule with no confirmation
  and no scope question.** Even by deliberate click, picking "Does not repeat"
  removes the whole Schedule instantly. This is the same missing question as
  **F8** — "only this occurrence, or all of them?" — arriving through a
  different door. The accident that made it bite — a mouse wheel over the
  combo — was stopped in 31.2.0 (`WheelGuard`); this is the silent loss that
  remains when the change is deliberate.
- **B7** **The installer declares a version it does not verify it is shipping
  — and this is the root cause of B3.** `%LOCALAPPDATA%\Programs\TickTimer\`
  was installed on **4 Sep** by an installer stamped **31.0.0**, and the two
  exes it laid down are **30.8.1, built 28 Aug**. Add/Remove Programs says
  "TickTimer version 31.0.0", so the owner had every reason to believe the
  Start Menu icon was current — and it was the binary that stripped the
  planner. `deploy-windows.bat`'s apply check compares `Version.h` to
  `ticktimer.iss`: **two declarations, neither of them evidence.** Nothing
  compares the `.iss` string to the `ProductVersion` actually stamped on the
  exe being packaged, which is the only check that would have caught this.
  Same shape as the APK stamp trap in `CLAUDE.md`, on the Windows side, and it
  belongs in `design-addendum-deployment.md` — "a config is not evidence that
  anything was served" was already that file's thesis.
- **B4** **A downgraded document propagates through sync as a deletion.**
  After B3, the local planner has zero schedules while `base-data-<user>.json`
  still lists five, so a three-way merge reads it as "the user deleted them"
  and pushes that to the server and every other device. The base being the
  survivor here is luck, not design.
- **B5** **`syncSchedules` dedupes only on `scheduleId@date`, so a rule cannot
  adopt occurrences that already exist.** Combined with v31.3 relaxing the
  guard from `isFree` to `hasRoomFor` (up to three blocks in a slot), adding
  the weekly rule back onto LOG635 - TP would stack a second identical block
  onto all 13 Tuesdays, silently. The comment above the guard still claims
  "the block you put there by hand outranks the one a rule predicted" — true
  under `isFree`, false now. `CLAUDE.md`'s own trap: a comment that justifies
  code by citing an invariant IS a dependency on it.
- **B6** **"in use (13)" and "Not on the calendar yet." contradict each other
  in plain English**, one inch apart on the same activity. They answer
  different questions — `eventCountUsing()` counts blocks, the dialog asks
  whether a *rule* exists — and both were telling the truth. The word
  "calendar" is doing two jobs. Same class as the folder-delete complaint in
  `design-addendum-folder-archiving.md`: the rule was right, the reason was
  invisible.

<!-- Add yours here, newest concern at the top of the section. -->

## Features

*One line of intent only. The reasoning belongs in the design addendum you
write when you pick it up — never here.*

- **F31** **Reserved time, what is left** — built and green 2026-12-14. Left: where the list of reserved times lives (UI spec C29 asks for Settings, which may not touch `AppData`); desktop D20 to D23; `ui_reserved_time.puml`; the pass on both phones (`QA_CHECKLIST.md` section 8); a release that replaces every installed copy (format 17). `design-addendum-reserved-time.md` section 6.
- **F32** **The plan pop-up, what is left** — built 2026-12-14 (`UI_SPEC.md` section 9). Left: the phone pass (`QA_CHECKLIST.md` section 9); an iPhone has not seen it; the keyboard over a typed hours tile and the sideways scroll of the reuse chips can only be judged by hand.
- **F33** **The plan sheet's chips** — the owner chose chips and the full list on its own screen, with select-then-plan (2026-12-15; `UI_SPEC.md` C40 to C42, C50). Left: the feel on the phone by hand (`QA_CHECKLIST.md` section 9); the iPhone, which gets it only when `/app/` is redeployed; and one open question: the letters typed to find an activity still become its block's label.
- **F34** **Every pop-up in the sheet style** — agreed 2026-12-16 (`UI_SPEC.md` section 10, C51 to C67). Built: the Planned block (step 2); the action, message and calendar sheets and the block's double-tap menu (step 3, C68); Undo for a deleted block, the big button moved and the "More" screen (step 3b, C70 to C74); the shade behind a pop-up (step 3c, C75). Left: steps 4 to 7 of its last table, one commit each, each tried on the phone (`QA_CHECKLIST.md` section 10). Undo for a block deleted on a desktop or in Compare is still owed (with F24; a desktop's is built on the branch `worktree-occurrence-scope`).
- **F29** **UI specification, three shells** — `UI_SPEC.md` (shared: habit loop, forgiving weekly goal, two rituals, notification rules) plus `UI_SPEC_DESKTOP.md`, `UI_SPEC_IOS.md`, `UI_SPEC_ANDROID.md`. PROPOSED, nothing built; each file ends with its build order. First step is on the iPhone: record `?probe` numbers (B11).
- **F30** **CI/CD for the core and the shells** — GitHub Actions with path filters: a core change tests and builds all; a change to one shell builds only that shell (APK, WebAssembly, desktop). Outputs: APK file, web deploy, desktop installer. Depends on shells S8. Needs its own design doc before any workflow file is written.
- **F28** **Three shells, one core, one contract** — `MainWindow` → `Shell` + `DesktopShell` / `IosShell` / `AndroidShell`, `AppCore`, `CorePort` + `CoreAdapter`, a per-shell feature table. Slices S1–S8 in `design-addendum-shells.md`. **S1 to S8 shipped in code** (`main()` picks a leaf; the chrome lives in the shell that uses it; `AppCore` owns the data and a shell borrows it; shells reach the core through `CorePort` only; `ShellFeatures.h` says what each shell offers; "is this a phone?" is `shell::onPhone()`; the notifier is the leaf's choice; each build compiles only its own leaves, `TICKTIMER_SHELLS`). **Open:** the owner's APK and `/app/` builds, from `merge/shells-s8-ios` (S8 merged with the iPhone branch, 2026-12-10). Then the UI spec phases (F29).
- **F24** **Small-surface pass** — capture gets Add/Done and removable chips; undo on every delete; one painted icon set, labelled phone tabs, 48 dp floors, a copy pass. Slice 5 (UX-9, UX-12, UX-13); closes B12, B13.
- **F25** **Calendar legibility** — inline block creation + a block sheet (absorbs F10, settles F9 halfway, opens F20), Today + `T`, a direct view picker, a three-day phone week with tappable headers, a density setting before F19. Slice 6 (UX-5, UX-6, UX-14); closes B14.
- **F26** **Cards as per-item triage, and manners for the assistant** — gate default off, Today/Later/Done/Skip with undo, nudge/check-in budget + snooze + inline off. Slice 7 (UX-7, UX-8).
- **F27** **Empty states and a shared sample day** — `SampleData` moves out of `tools/screenshot.cpp`; every page's empty state is one sentence and one action. Slice 8 (UX-10).
- **F6** Delete a single occurrence of a recurring block, leaving the rule and
  every other date alone. **The domain already does this** —
  `AppData::skipOccurrence(scheduleId, date)` exists and `Schedule::skipDates`
  is persisted; `Schedule.h` calls it "the one piece of state a purely-derived
  design would not need". This is a missing UI door, not a domain change.
- **F8** The scope question F6 and F7 both need: **"only this occurrence" or
  "this and all future ones"**, asked once and answered the same way by both.
  Every calendar app has this; the reason it is its own item is that answering
  it twice, differently, is how the two verbs drift apart.
- **F17** **A block should be able to carry SEVERAL tasks, because "what the
  block is" and "what I plan to work on in it" are two questions the model
  currently answers with one field.** `Event.h` gives a block three possible
  IDENTITIES — `activityId`, `taskId`, or a bare `title` — as alternatives.
  So `taskId` is doing double duty: it says what the block *is*, and it is
  also the only way to say which deliverable the block is *about*. A
  three-hour "LOG635 - TP" can therefore name exactly one lab. **This is the
  same defect the project already fixed once**: v29.3 turned `movedToId` into
  `movedToIds` after concluding the problem "was the link's CARDINALITY not
  its direction" (`design-addendum-split-inverse.md`). Same shape, one field
  over. Identity stays singular (activity, or ad-hoc title); contents become a
  `taskIds` list, read additively beside the old `taskId` exactly as
  `movedToIds` was. **F9 is the UI half of this same change** — a picker that
  offers only activities makes sense precisely because tasks stop being a
  block's identity and become its contents — so the two want one addendum,
  not two. The question that must be answered in it: when a block covering
  three tasks is tracked, does the time split between them, or does the block
  stay the unit of tracking with the tasks recording only intent? (Splitting
  invents minutes nobody measured, which is the thing "derive, don't store"
  exists to prevent.)
- **F18** **The week agenda should stay put on the phone** — it moves around
  under the finger instead of staying anchored on screen (iPhone, 31.2.0).
  Establish first which part moves: the day headers scrolling away, or the
  whole grid panning.
- **F19** Pinch to zoom the calendar's time scale with two fingers, the way
  Google Calendar does. Note `AgendaWidget` already runs one set of gesture
  functions from both the touch and mouse routes (§M.8a), and the page's
  `QScroller` sees every touch first — that is the seam a pinch has to fit.
- **F20** **A visible grab band at a block's bottom edge, dragged with a
  finger to change its duration** — the touch door onto the resize path
  `AgendaWidget::edgeAt`/`eventResized` already serves by mouse, which draws
  no band and cannot be hit on a phone.
- **F13** **Make the day summary drillable.** The glance panel says you spent
  time in a life area; clicking one should open what you actually worked on
  inside it. The data is already there and already derived — Segments carry
  their Event, and `Stats` computes the totals — so this is a view, not a new
  fact.
- **F14** **The assistant should behave like one.** Today it answers when
  spoken to. Wanted: it notices — an open block with nothing tracked, a day
  drifting off plan — and asks. Deliberately large and deliberately vague at
  this stage; needs its own conversation before any addendum. Note it lands
  squarely on ground the project has already surveyed: the v28 arc's whole
  thesis is "code decides WHEN, code computes WHAT IS TRUE, the model only
  PHRASES", and `AssistantVerbs.h` gives Nudge and CheckIn deliberately EMPTY
  verb lists. Anything here is a change to that boundary and must be argued as
  one.
- **F15** An expand icon, top-right of every description box, opening the text
  larger for reading and editing. One control, applied everywhere a description
  is edited — activity notes, task notes, block notes — rather than per screen.
- **F16** **Pieces do not serve a repeating routine, and that needs a
  conversation.** A morning routine is the case: a repeating parent with a
  checklist you want back, unticked, every morning. Two things to establish
  before designing — (a) whether ticking a repeating parent regenerates its
  pieces at all (the spawn carries `parentId` and size, but nothing in
  `setTaskDone` clones a parent's children, so the next occurrence looks empty)
  and (b) what "link multiple pieces" means: one piece shared by several
  parents, or ticking several at once. The owner should say which; guessing
  here would design the wrong feature.
- **F7** Move a single occurrence of a recurring block to another date. Unlike
  F6 there is no domain door yet, and it has to answer what happens to the
  occurrence's `scheduleId` — a moved lecture is still that lecture, but the
  rule must not re-materialise the slot it left.
- **F9** When picking what to put in an open block, show **only activities** —
  a task gets linked onto the activity afterwards instead of appearing as a
  peer. **Reverses a deliberate decision**: `PickActivityDialog::
  buildChoiceList` lists activities *and* open tasks on purpose ("the picker
  mirrors what the rail already teaches: activities and tasks live side by
  side under a category"), and task blocks were their own arc (design-doc
  §3.25–§3.29). Worth doing, but it is a real design reversal and needs the
  addendum to say why the old reason no longer holds.
- **F10** Make the picker's text box a **live search** over existing
  activities, creating a new one only when nothing matches — instead of
  scrolling a grouped list. The two halves already exist separately
  (`confirmAdHoc`/`enteredTitle` creates; the list browses); this joins them so
  one box does both. Pairs naturally with F9, which is what makes a single flat
  result list possible.
- **F11** **Tell two activities in the same life area apart on the agenda.**
  Restated from the owner after the first filing got the problem wrong: this
  is not "override the life area's colour", it is that "LOG635 - COURS" and
  "LOG635 - TP" are drawn identically, because `AgendaWidget` takes a block's
  colour from `categoryById(eventCategoryId(e))` — the life area — and nothing
  below that level has a colour at all. The lead worth trying first: a block
  already paints TWO colour surfaces, a pastel fill and a 5px raw-hue
  "identity stripe". Fill stays the life area (so a day still reads by area at
  a glance, which is what design-doc §3.4 actually protects), stripe carries
  the activity. An unset activity colour follows its area, which keeps
  §3.4's promise — recolour "Health" and everything that never overrode it
  moves with it — and keeps the JSON additive.
- **F5** A door from "these 13 blocks look weekly" to a Schedule that **adopts**
  them instead of duplicating them — the thing B5 makes impossible today, and
  the only way an activity planned before v31 can ever get a rule.
- **F1** Push notifications, via a narrow `{when, title}` schedule uploaded to
  the server, which fires it blindly. Named in the phones arc as the iOS answer
  (Safari 16.4+ home-screen web apps); it also fixes Android, where
  `BlockAlarmService`'s in-process timer is equally dead when the app is closed.
- **F2** The memory write path — §L.4's confirm loop. Held back deliberately at
  v30.0: memory would be the first thing a model writes that a model later
  reads as prompt.
- **F3** Drag-and-drop a category into a folder in the rail. Carried over from
  the old §4b "polish & habits"; check what v31's manual ordering already gave
  you before designing anything.
- **F4** SQLite instead of one JSON document. Deferred, not rejected — the
  format is versioned and has survived fourteen additive growths plus a
  location migration, so the migration muscle exists. No pressing need while
  JSON holds up; revisit when load time is felt rather than imagined.

## Tests owed

*Code that shipped without a test, and manual passes not yet done.*

- **T1** No automated test covers `Merge.h` when both sides delete the same
  row — the three-way merge's most obviously symmetrical case.
- **T2** v31.1.0 has had no manual QA pass at all: overlapping blocks,
  schedules, folder archiving and manual ordering all shipped since the last
  checklist was written. Run `docs/QA_CHECKLIST.md`.

## Housekeeping

*Documentation and process debt. Small, but it is what rots first.*

- **H2** **Twelve places where the docs disagree with the code**, found during the UX review and tabled in `UX_RESEARCH.md` §7 (hold is 500 ms not 1 s, the grip is 32 not 0 on a phone, a cited `design-addendum-mobile-shell.md` does not exist, three clients say "Settings → AI" for a page titled Assistant, …). Each is a one-line fix; do them in one pass.
- **H4** **The backlog is over its ~25 cap after the UX review (F21–F27, B12–B14, H2–H4 were added 2026-11-09).** Owner decision: prune or merge the older F-items the slices absorb (F10 into F25; F20 opened by F25; F9 settled halfway) rather than carry both.
- **H1** `docs/05_RiskList.md` is stamped "reflects the shipped v11 app" and
  declares itself "re-ranked at the start of each iteration". It has not been
  touched in twenty versions. Either re-rank it against v31 (risks #1, #3 and
  #5 read as retired; Android and the web build are live risks it never names)
  or record in `08_DevelopmentCase.md` that it has been retired — the one
  unacceptable state is a document that claims to be living and is not.
