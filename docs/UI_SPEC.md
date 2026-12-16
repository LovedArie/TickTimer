# UI specification — the shared part

**Status: PROPOSED 2026-12-10. Nothing here is built.** This is the plan
before the code, as the owner's rule requires. It has four files:

| File | Covers |
|---|---|
| `UI_SPEC.md` (this one) | what every shell shares: the habit loop, progress, notifications, what is never done |
| `UI_SPEC_DESKTOP.md` | the desktop shell |
| `UI_SPEC_IOS.md` | the iPhone shell, and why it lags today |
| `UI_SPEC_ANDROID.md` | the Android shell |

**The request, in the owner's words:** *"I want to have a ui specification
build."* The findings it rests on are two research docs the owner
commissioned: the *TickTimer UI guide* and the *Calendar app retention
research* (both 2026-12-10). Their numbers are quoted here as they were
reported; none was re-measured.

**How it connects to the shells.** `design-addendum-shells.md` splits the app
into three shells over one core. This spec says what each shell should look
like and do. A rule that appears in this file belongs in the **core**, so it
is written once. A rule in a shell file belongs to that shell alone.

**Reading a requirement.** Each has an id, and a phase:

| Phase | Means |
|---|---|
| **P1** | Qt only. Can be built inside the shell today |
| **P2** | needs a small piece of platform code (Kotlin, JavaScript, Win32) |
| **P3** | needs something the project does not have yet (a Mac, a store account) |

---

## 1. The habit loop

![The habit loop](../diagrams/ui_habit_loop.svg)

*Source: `diagrams/ui_habit_loop.puml`.*

| Id | Step | The rule | Exists today? |
|---|---|---|---|
| **C1** | Cue | The next block is visible without opening a page | partly: the Now card (UX-4) |
| **C2** | Start | One press starts tracking the block under the clock | yes: Now card, `TrackerService::canTrackNow()` |
| **C3** | Stay | A running timer is visible from every screen | yes in the app: tracking pill. Not outside the app |
| **C4** | Finish | A finished block gets one quiet signal and a one-line summary | partly: the "finished" toast |
| **C5** | Progress | Progress is shown as a weekly focus goal | no |

*Why this loop.* The research's strongest pattern: people come back when the
plan and the running timer are visible **without opening the app**, and when
the day has one short ritual with a clear end.

*Where it lives.* The loop's facts (what is next, is something tracking, how
much focus this week) come from the core through `CorePort`. A shell only
decides where each step is drawn.

---

## 2. Progress that forgives

| Id | Rule |
|---|---|
| **C6** | Progress counts **focus minutes and finished work**. Never app opens |
| **C7** | The unit is a **weekly focus goal** (default 5 hours), not a daily streak |
| **C8** | A "days planned" count sits beside it. It never resets to zero |
| **C9** | Rest days are chosen once (default Saturday, Sunday) and never count against the week |
| **C10** | Vacation mode pauses the goal. Nothing is lost when it ends |
| **C11** | A missed day changes nothing but that day. No message is sent about it |

*Why.* The research reports that a broken streak lowered repeat behaviour from
about 66% to 58%, and that freezes and repairs brought more people back.

*Where it lives.* One pure header, `Progress.h`, in the family of
`Affordability.h`: segments and rest days in, a small struct out. No shell
computes any of it.

---

## 3. The two rituals

| Id | Ritual | What happens | Length |
|---|---|---|---|
| **C12** | Morning plan | Today's unplanned tasks are offered; drag or tap them onto the day; a warning if the day is over-full | about 2 minutes |
| **C13** | Evening shutdown | Focus time done today, what is left, one tap to roll the rest forward, then "day closed" | about 1 minute |

Both are **offered, never forced**. Each can be turned off in Features (UX-1).
They reuse what exists: the needs-a-block card feeds C12, the catch-up card
and `Reschedule.h` feed C13, `Affordability` gives the over-full warning.

---

## 4. Notifications

| Id | Rule |
|---|---|
| **C14** | The app asks for notification permission **only** when the person first sets a reminder or starts a timer. Never at first launch |
| **C15** | The ask is one sentence that says what will be sent |
| **C16** | One reminder per event. If it is ignored, it is not sent again |
| **C17** | Every reminder carries its actions: **Start**, **Snooze**, **Done** |
| **C18** | Kinds are separate (block start, block end, daily plan, shutdown), so one can be muted alone |
| **C19** | No notification ever carries news, a feature tip or an upsell |

This agrees with the existing rule in `FeatureRegistry.h`: a feature that
interrupts starts **off**.

---

## 5. Never done, on any shell

| Never | Instead |
|---|---|
| Guilt copy ("You broke your streak!") | say nothing |
| Wiping progress after a missed day | C6 to C11 |
| Permission prompts at first launch | C14 |
| Marketing in notifications, widgets or the live timer | C19 |
| A tray icon, mini window or timer that cannot be hidden | every always-on surface has an off switch |
| Private task titles on a lock screen with no way to hide them | a "hide titles" switch wherever a lock-screen surface exists |

---

## 6. What this asks of the core

Each row becomes functions on `CorePort` (shells addendum, SH-4), added when
its phase is built. `CorePort` only grows.

| Need | Used by |
|---|---|
| the block under the clock, and the next one | C1, C2 |
| tracking state and time left | C3 |
| today's focus minutes, this week's, the goal | C5, C7, C13 |
| unplanned tasks for today | C12 |
| what is left today, and "roll it forward" | C13 |

---

## 7. Not decided here

- **Sharing and booking links** (research idea 5). It needs the server to
  serve public pages. It gets its own addendum.
- **Sign-up at first run.** The research says no sign-up before first use.
  The app has a login gate today (`design-addendum-login.md`). Changing that
  is an accounts decision, not a UI one.
- **Prices and paid tiers.** Out of scope.

---

## 8. Reserved time and linked tasks (added 2026-12-14)

**Status: BUILT 2026-12-14 except C29 and the desktop extras, and not yet
seen on a phone** (`design-addendum-reserved-time.md` section 6). The rules of the feature are in
`design-addendum-reserved-time.md` (RT-1 to RT-8). This section says what it
looks like. What other apps do is in `UX_RESEARCH.md` section 9; the "Seen
in" column points there.

The owner's two cases: "the user works, from 6:15 to 13:30", and "the user
gets a call to come in, creates a quick task, and later links it to the
shift."

| Id | Rule | Seen in | Phase |
|---|---|---|---|
| **C20** | Reserved time is made **where the day is drawn**. The empty-slot gesture opens the picker; at its top is a two-way switch, **Block** and **Reserved** | Google's type switch, Akiflow, Morgen | P1 |
| **C21** | The Reserved form asks four things, in this order: name, from and to, repeats (with weekday boxes), until. It opens on the tapped slot, one hour, "Does not repeat" | Morgen | P1 |
| **C22** | **Reuse.** Under the name field there is one chip for each reserved time the app already knows ("Work 06:15 to 13:30"). One tap fills the name and the hours. The chips are read from the existing reserved times; nothing new is stored | shift apps' templates | P1 |
| **C23** | Reserved time is drawn as **shading behind the blocks**, across the whole column, with its name at the top. It is never drawn as a block and never takes one of the three block columns | Outlook, Morgen | P1 |
| **C24** | Tap the shading: one surface with the name, the hours, the linked tasks, and five actions: **Plan a block here**, **Link a task**, **Edit**, **Free this day**, **Delete**. A tap on the shading never plans a block by itself | Akiflow | P1 |
| **C25** | **Free this day** and **Delete** ask no question. Each is answered by the corner Undo bar | the app's own rule | P1 |
| **C26** | Linked tasks are a list with a checkbox each. Ticking one is the person's act; the app never ticks one because the hours passed. On the shading itself there is a count: "2 of 3" | Akiflow | P1 |
| **C27** | When the linked tasks have estimates and their total is more than the reserved hours, the surface says so in one plain line ("9h of tasks in 7h15"). No colour, no refusal | Akiflow's open complaint | P1 |
| **C28** | **The person's hand is never refused.** A block planned, dragged or typed into reserved time lands. The dialog that made it carries one plain line, "Inside Work, 06:15 to 13:30": no colour, no question. The app's own suggestions (the "+" hint, free runs, reschedule offers, the assistant) never appear there | Google working hours, Reclaim, Motion | P1 |
| **C29** | Every reserved time is listed in one place: Settings, **Reserved times**: name, one summary line, Edit. It is the list, not the door (C20 is the door) | Google, Reclaim, Motion | P1 |
| **C30** | One word in the UI: **Reserved**. Not "busy", "shift" or "unavailable" | | P1 |
| **C31** | Reserved time sends no reminder and takes no part in the weekly focus goal (C7) | RT-1 | P1 |

*The two cases, as taps.*

| Case | Taps |
|---|---|
| Regular hours | hold 06:00 on Monday; Reserved; type "Work"; set 06:15 and 13:30; Weekly; tick Mon to Fri; Save |
| Called in on Saturday | hold any slot on Saturday; Reserved; tap the chip "Work 06:15 to 13:30"; Save |
| Link the quick task, later | tap Saturday's shading; Link a task; pick it |
| A dentist at 09:00 during work | tap the shading at 09:00; Plan a block here; Save. The block sits on the shading |

*Why a chip and not a stored template.* A template is a second thing to
name, edit and delete. The reserved times that exist already say what the
person's shifts look like.

*C28 is the owner's ruling of 2026-12-14* (addendum RT-3): "let the user's
own hand through inside reserved hours; only the app's own suggestions are
kept out." It is also what the apps read do: the hours bind the app, and
the person may overrule them.

*What this asks of the core.* Added to `CorePort`, each with a do-nothing
default body:

| Need | Used by |
|---|---|
| the reserved spans on a date, with name and linked-task count | C23, C26 |
| the distinct reserved times known (name, hours) | C22, C29 |
| the tasks linked to one day; link; unlink | C24, C26 |
| free one day; delete; undo for both | C25 |
| which reserved time covers a span, if any | C24, C28 |

*A diagram is owed when this is built:* `diagrams/ui_reserved_time.puml`
(the picker with its switch, the shading, the surface).

## 9. The plan pop-up and the reserve form, redrawn (added 2026-12-14)

**Status: BUILT 2026-12-14, agreed by the owner the same day; the phone
pass is `QA_CHECKLIST.md` section 9.** The owner tested 31.3.0 on the phone
and asked for a complete redesign. This section replaces the *look* of C20 to
C22 and C24. The rules of the feature (RT-1 to RT-8, C23, C25 to C31) do not
change. Wireframe: `diagrams/ui_reserve_popup.*`.

*What 31.3.0 draws, measured on the Galaxy S21.*

| Seen | Cause |
|---|---|
| The reserve form fills the screen, with large gaps between its rows | it is fitted as a full screen, and its layout shares the spare height between the rows |
| The hours are small | they are two desktop spin boxes: small digits, arrows a few pixels wide |
| Block and Reserved are two separate squares | two plain buttons, not one control |
| The duration pills read "1m 2m 3m 4m" | a bug: the label takes minutes since exact minutes, and the pills still pass a count |
| The bottom of the picker is a long list | it lists every activity and every open task of every life area |
| An empty box before each task in that list | the glyph U+2610 is not on Android |
| Two lines of instructions under the title | text doing the work the layout should do |

*The rules.*

| Id | Rule | Phase |
|---|---|---|
| **C32** | **One surface.** The picker and the reserve form are the same pop-up. The Block / Reserved switch changes its content in place: nothing closes and nothing opens | P1 |
| **C33** | **On a phone it is a bottom sheet**: full width, as tall as its content and no taller, at most 90% of the screen, fixed to the bottom edge, top corners rounded. The calendar stays visible above it. It is never full screen | P1 |
| **C34** | **Spacing is fixed**: 16 at the sides, 12 between groups, 8 inside a group. No row stretches. A shorter form makes a shorter sheet | P1 |
| **C35** | **Header: one line.** The day ("Mon 14 Dec") on the left, the close mark on the right. No instruction sentences | P1 |
| **C36** | **The switch is one control**: full width, two halves joined, the chosen half filled. 44 high | P1 |
| **C37** | **The hours are the largest thing in the sheet.** Two tiles side by side, From and To, each half the width and at least 64 high, digits at 28 and bold. Under them, one plain line with the length ("7 h 15 min") | P1 |
| **C38** | **Setting an hour** (amended 2026-12-14, after the owner tried the first build). A row of four buttons acts on the selected tile: **-1 h**, **-15**, **+15**, **+1 h**, each 48 high. **On a phone, the first tap on a tile opens a number pad inside the sheet**, in place of those four buttons: 1 to 9, then Erase, 0, Done, each key 48 high. Four digits make a time: 0, 6, 1, 5 is 06:15. The tile shows the time after every key. A key that cannot make a time does nothing. **Done** closes the pad and the four buttons return. **The phone's own keyboard never opens for an hour** | P1 |
| **C39** | The same hours control is used on the Block side, the Reserved side, and when a reserved time is edited. One control, drawn once | P1 |
| **C40** | **Block side**, top to bottom: hours; four length pills (**30m, 1h, 1h 30m, 2h**) that set To; one field "What are you doing?"; the chips (C41); **Plan it**, full width | P1 |
| **C41** | **The suggestions are chips** (amended 2026-12-15, a second time: the owner tried three prototypes and chose chips with the full list on its own screen). On a phone, under the field, chips on **at most two lines**: the activities and tasks most recently planned, newest first, at most six, read from the blocks that exist. Then one last chip that opens the full list (C42). A suggestion that does not fit in the two lines is left out; the last chip is never left out. It reads "All", or "All activities and tasks" when it is the only chip. Typing in the field searches all activities and all open tasks, and the chips become the matches. **A tap on a chip selects it and plans nothing**: the chip is filled, and a second tap empties it. **Plan it** plans the selected chip. With no chip selected it plans what is typed, as before. A selected chip stays the first chip while the person types | P1 |
| **C42** | **A chip, and the full list** (amended 2026-12-15, a second time). A chip is **44 high**: colour dot, name, and for a task the word "(task)" after the name. No box glyph. A name too long for one line of the sheet is cut short. **The full list is its own screen on a phone**: one title line with the close mark, a search field, and under it every activity and every open task by life area. A row there is one line, 56 high: colour dot, name, and for a task the grey word "task" and its due date at the right. A life area's name is a row of its own, 40 high. **A tap on a row selects it and returns to the sheet**, where it is the first chip, selected. Nothing is planned on that screen; Back, the chevron and the close mark return with nothing selected | P1 |
| **C43** | **Reserved side**, top to bottom: the reuse chips (C22) on one line that scrolls sideways; Name; hours; Repeat; the date line; **Save**, full width | P1 |
| **C44** | **Repeat is five chips**, not a drop-down: Once, Daily, Weekly, Monthly, Yearly. Weekly shows seven round day buttons (two letters each, 48 target). The other choices show none | P1 |
| **C45** | **The date line.** Once: one row, "On Mon 14 Dec". Repeating: two rows, "From Mon 14 Dec" and "Until: no end". A tap on a row opens the calendar. "Until" has a small mark that clears it back to no end | P1 |
| **C46** | **One button at the bottom on a phone** (Plan it, or Save), full width, 48 high. No Cancel: the close mark, the Back key and the chevron cancel. A reason the form cannot be saved is one line above the button, as today | P1 |
| **C47** | Opening the sheet does not open the keyboard. The keyboard comes only for a text field (the name, "What are you doing?"), and the sheet moves up to stay above it. An hour never asks for it (C38) | P1 |
| **C48** | **The surface behind a tap on the shading (C24)** uses the same sheet and the same spacing. **Plan a block here** is the full-width button; Edit, Free this day and Delete are one row of three quiet buttons under it | P1 |
| **C49** | Only glyphs the app already draws on the phone. U+2610 is removed from the picker on every shell | P1 |
| **C50** | **A scroll never chooses** (2026-12-15; amended the same day for the full list's own screen). On a phone a row of the full list is chosen only by a tap: the finger comes up where it went down, and the list did not move in between. A touch that travelled, or that scrolled the list, chooses nothing and leaves no row marked. A chip needs no such rule: a chip only selects, and a second tap takes the selection back | P1 |

*What changes on the desktop, and what does not.* The hours control (C37,
C38), the joined switch (C36), the repeat chips (C44), the date line (C45),
the fixed pill labels and the removed glyph are shared: there is one form,
not two. The sheet (C33), the single button (C46), the chips (C41), the
full list's own screen (C42), select-then-plan and the tap rule (C50) are
phone only. On the desktop the pop-up stays a dialog of its natural size
with Cancel and Save, the full list stays in it, because there is room for
it, and one click on a row still plans it (`UI_SPEC_DESKTOP.md` D24).

*Why step buttons and not a wheel.* A wheel is a drag inside a surface that
scrolls, and on a touchscreen the scroller takes those moves before the
widget sees them (the trap in `CLAUDE.md`, "A child widget cannot take a
gesture back from `QScroller`"). Four buttons need only taps.

*Why a pad drawn in the sheet and not the phone's keyboard.* Measured on
the Galaxy S21 with the first build. The phone's keyboard takes half the
screen, and the sheet above it shrinks to a strip: the pills were cut in
half and the list was gone. A pad in the sheet takes the room of four rows
and nothing else moves. It is also the same on Android, on the iPhone's
web app and in a narrow desktop window, where the phone's keyboard is
three different things. (The first build showed a keyboard with letters:
that was this app's tile, not Android, which gives a plain time field a
number pad.)

*How four digits become a time.* The rule is one pure function
(`TimePad.h`), so a table of tests pins it. A first digit of 3 to 9 is
taken as the hour by itself: 7, 3, 0 is 07:30. So is a 2 followed by 4 to
9: 2, 5 is 02:50. After a full time the next digit starts again. Erase
removes the last digit; with none left, the tile shows what it showed
before the pad opened.

*Why four roomy rows and not five tight ones* (2026-12-15, the owner on
the Galaxy: "the options feels too claustrophobic. The top half feels
great though"). The top half is kept as it is and the sheet stops at nine
tenths of the screen, so room for the rows can only come from the rows.
Four rows of 56 and the last row take the height that five rows of 48
took, so the sheet still fits without scrolling. A fifth suggestion would
push the list off the sheet and bring back the scrolling the next rule is
about. Rejected: five rows of 56, which makes the first view scroll.

*Why a scroll chose a row, and what stops it* (same day: "it's too
sensitive. When I scroll down and accidentally click on an option, it
instantly selects it"). The list does not scroll; the sheet under it does.
The scroller watches the finger, but the row still receives a press and a
release, and to a list a press and a release on one row is a click. One
click chooses and closes the sheet, so the slip cost a planned block. The
list now measures the touch itself: how far the finger went and whether
the sheet moved. The judgement is one pure function (`TapGuard.h`).
Rejected: a second tap on Plan it to confirm a row, which makes every
plan one tap longer to cure a slip.

*Why chips, and the full list on its own screen* (2026-12-15, the owner
after 4801aea on the Galaxy: "I still feel like the options can be better
adjusted, changed entirely or removed"; then, after three prototypes, chips
with "All" opening the full list as its own screen; "Keep the most recent.
Also have an option to select"). This replaces the two paragraphs above:
the card of four rows is gone, and so is the full list inside the sheet.
By this section's own numbers the card was about 280 high, four times an
hour tile, in a sheet whose first rule is that the hours are the largest
thing (C37). It offered a few short names, and a few short names are
chips: two lines of 44 take about 96. The full list is the opposite case.
It is long, it is searched, and it scrolls, so it gets the whole screen
and its own scroller, and the sheet under it no longer has two things to
scroll. Rejected: the card with a better ranking (the same height for the
same job), and no suggestions at all (every plan one screen longer,
including the commonest one, which repeats a recent activity).

*Why a tap selects and Plan it plans* (same day). This is the choice the
paragraph above rejected when the list was a card, and the reason has
changed. A chip is a smaller target than a row 56 high, and a planned
block is a change to the day; a selection is not. With selection, **Plan
it** is also one button that works for every path, where it worked only
for typed text. The cost is one tap more for each plan, and the owner
asked for it. The full list follows the same rule, so a slip there costs a
return to the sheet and nothing else.

*Which chips fit is one pure function* (`ChipFlow.h`): the widths of the
chips, the width of the row and the two-line limit go in; the place of
each chip comes out. A table of tests pins it without a screen. Rejected:
a layout class that wraps its children, because which suggestion is left
out is a judgement, and a judgement belongs where a test can reach it.

*Why not the phone's own time picker.* Android has one; the web build the
iPhone uses does not. It would be a second look for the same act, and one
shell could not use it.

*Why not keep the full screen and remove the gaps.* The complaint is the
whole screen, not only the gaps. A full screen also hides the day the
person is planning on.

*What this asks of the code, in words.*

| Need | Where |
|---|---|
| a fifth way for a dialog to be fitted on a phone: bottom sheet. An addition to the closed list `screen`, `card`, `sheet`, `none` | `ResponsiveWatcher` |
| one hours control with tiles and step buttons, in place of the two spin boxes | `TimeRangeEdit` |
| the number pad, and the rule that turns digits into a time | `TimeRangeEdit`, `TimePad.h` |
| the reserve form as content of the picker, not a second dialog. Edit opens the same surface on its Reserved side | `PickActivityDialog`, `ReservedTimeDialog` |
| "the most recently planned", as a read-only question to the planner | `AppData` |
| which chips fit in two lines, as a pure function | `ChipFlow.h` |
| the full list as one widget, used by the desktop dialog and by the phone's full-list screen | `ChoiceList` |

*Tests written with the code* (`tests/test_ui.cpp`, `tests/test_domain.cpp`):
the sheet is never taller than its content, sits on the bottom edge and
follows its content when the switch flips; it has nothing to scroll
sideways on a 360 screen (the phone-width gate); the pills read 30m, 1h,
1h 30m, 2h; the list holds no U+2610; the switch keeps the hours; the
chips are the most recent, newest first, with "All" last; a tap on a chip
selects and plans nothing, a second tap unselects, and Plan it plans the
selected one; typing makes the chips the matches and keeps the selected
one first; "All" opens the full list on its own screen, where a row is 56
high, and a row tapped there comes back as the first chip, selected; a
touch that travelled or scrolled the full list chooses nothing; the
chips-in-two-lines table; the step buttons
stay inside the day; the first tap on a tile opens the pad and gives the
field no focus; the digits-to-time table; the desktop dialog still has Cancel and the full list.

*Built differently from the table above, and why.*

| Rule | What was built |
|---|---|
| C44 | The seven day buttons are 48 high and share the width equally (about 43 wide on a 360 screen), not round: seven 48-wide circles do not fit in 328 |
| C45 | The calendar a date row opens is a small dialog with OK and Cancel |
| C41 | With nothing planned yet there is nothing to suggest, so the one chip is "All activities and tasks" |
| C41 | A typed text still rides along as the label of a selected activity, as it always did. So the letters typed to find an activity become its block's label unless the field is cleared first |
