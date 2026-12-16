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
| **C47** | Opening the sheet does not open the keyboard. The keyboard comes only for a text field (the name, "What are you doing?"), and the sheet moves up to stay above it. An hour never asks for it (C38). **While the person types in "What are you doing?", the field and the chips under it are both above the keyboard** (added 2026-12-16): what is above the field scrolls away to make the room, and it stays so as the matches change. Where the room is too small for both, the field and the first line of chips are what shows | P1 |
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

## 10. Every pop-up in the sheet style (added 2026-12-16)

**Status: AGREED 2026-12-16, after the owner tried the chips build on the
Galaxy ("now that is super clean. Can modernize all other pop up to this
style") and then four prototypes ("perfect, document and code it"). Built
so far: the Planned block (C61 to C67), the three shared sheets (C56 to
C58) and the block's menu (C68, C69). Amended the same day, after the owner
tried that menu on the Galaxy: Undo for a deleted block (C70), the big
button changes places with the three quiet ones (C61, C66), and the "More"
screen gets the look (C71 to C74). Then, when those were tried: every pop-up
shades what is behind it (C75). The rest is built one pop-up at a time,
in the order of the last table, and this line is edited with each.**
Wireframe: `diagrams/ui_sheet_style.*`.

*The style is two things, and a pop-up takes one or both.* The **form** is
the bottom sheet of C33: it rises from the bottom edge, it is only as tall
as its content, and the page stays visible above it. The **look** is what
is inside: one header line, fixed spacing, large tiles, chips, one
full-width button. A short pop-up over something the person is still
reading takes both. A long one, which a person works inside, keeps the
full screen and takes the look only. A long form in a sheet reaches the
nine-tenths limit and scrolls, and a sheet that scrolls is what C41
removed.

*The rules for every pop-up.* Phone only, unless a rule says otherwise.

| Id | Rule | Phase |
|---|---|---|
| **C51** | **Which form.** A pop-up that fits in nine tenths of the screen without scrolling is a bottom sheet (C33). A pop-up that does not stays full screen. The two lists below say which is which; a pop-up is moved from one list to the other only here | P1 |
| **C52** | **The header is one line.** What the pop-up is about on the left (a colour dot and a name, or a title), the close mark on the right. No instruction sentences. A sheet also has a small grey handle mark, centred above the header. The handle is a mark and nothing else: a sheet is closed by the close mark, the Back key or the chevron, never by a drag | P1 |
| **C53** | **Spacing is C34's** on every pop-up: 16 at the sides, 12 between groups, 8 inside a group. No row stretches | P1 |
| **C54** | **One full-width button at the bottom**, 48 high, for the one thing most taps are for. No Cancel on a phone (C46). The other actions are quiet buttons in one row above it. **One exception, by the owner: the Planned block**, where the big button is above the quiet ones (C61) | P1 |
| **C55** | **Choices are chips, hours are tiles.** A choice among five or fewer is a row of chips, not a drop-down. The chosen chip is filled green with white text. An hour is a tile with the pad (C37 to C39). A date is a row that opens the calendar sheet (C58) | P1 |
| **C56** | **A menu is an action sheet.** A long press opens a sheet over a dimmed page: the item's name, then one full-width row per action, 56 high, then **Cancel**. A row that deletes is red and is the last action. A tap on the dimmed page cancels. It has no close mark: Cancel is the way out. **On the calendar a long press does not open it** (C68) | P1 |
| **C57** | **A question is a message sheet.** One sentence, the safe answer as the full-width button, the other answers quiet above it. It replaces the stock message box. **For its first 0.6 seconds its answers do nothing**, so a second quick tap meant for the surface before it cannot answer it (amended 2026-12-16) | P1 |
| **C58** | **The calendar is one sheet**, used wherever a date is picked: the month, a quiet "No date" where no date is an answer, one full-width button | P1 |
| **C59** | **A colour is picked from ten swatches**, in two rows of five. The selected one has a ring. Under them, one preview row with the colour's name; then **Save colour**. The stock colour dialog is not used on a phone | P1 |
| **C60** | **A full-screen pop-up** has the header of C52 without the handle. Its rows are grouped in white cards with rounded corners; a row is 56 high, with its value at the right. One full-width button at the bottom saves | P1 |

*Bottom sheets.* The Planned block; Due date; the Date and Until calendar
of the reserve form; "When does this happen?"; Edit special day; New
folder and Rename folder; Sync; Quick capture; the Unsaved changes
question and the activity warning; the long-press menus on a block, a
task, an activity and a life area; the two colour pickers.

*Full screen, with the look.* Task details and Piece details; Activity
details; Settings; Share and compare; Plan with (Compare); What the
assistant can see; Login; the rest of a Planned block (C65).

*Not changed.* Plan a block, Reserve time, Reserved, and All activities and
tasks are section 9 and already in the style; they gain the handle (C52).
The avatar's menu hangs from the avatar, and a sheet would open far from
the tap. The debug panel is a developer's tool. The "planner could not be
loaded" box appears before any shell exists. The task drawer, the Undo bar
and the toast are not pop-ups.

*The Planned block* (the pop-up a tap on a block opens).

| Id | Rule | Phase |
|---|---|---|
| **C61** | **It is a bottom sheet.** Top to bottom: the handle; a colour dot, the block's name and the close mark; **Description** (C62); the From and To tiles with their step buttons (C63); **the big button** (C66); the **More** row (C65); one row of three quiet buttons, **Rename**, **Move**, **Delete** (C64). The big button and the three quiet ones changed places on 2026-12-16, by the owner | P1 |
| **C62** | **Description.** A small label "Description" and under it a text field **two lines tall**, with the placeholder "Add a note for this block". It is the note the block already saves: a note written before this sheet existed appears in it, and nothing new is stored. It is saved as it is typed. **The field stays two lines tall; a longer note scrolls inside it** (the owner, 2026-12-16) | P1 |
| **C63** | **The hours** are the tiles of C37, the step buttons and the pad of C38. A change is applied at once. When the day has no room for the new hours, the tiles go back to what the block is and one red line under them says why, in the planner's own words. When the block is inside reserved time, one grey line says so (C28) | P1 |
| **C64** | **Three quiet buttons in one row**, each 48 high, the last row of the sheet. **Rename** opens a sheet with one field and changes the text shown on this block; it does not rename the activity. **Move** closes the sheet and starts the planner's move mode, where the next tap on a slot or a block moves or swaps; it is shown only where the page behind has that mode. **Delete** is red. It asks with the message sheet (C57), the same one the block's menu uses, and then offers Undo (C70) | P1 |
| **C65** | **More** is one quiet row with "More" on the left. It opens the rest full screen, in the look of C71 to C74: Repeats, the linked task, the planned-against-actual bar, Break and Distracted, and the tracked-time editor. What is in the sheet is not shown again there | P1 |
| **C66** | **The big button follows the block.** It sits under the hours. Not being tracked, and its time is now: **Focus**. Being tracked: **Stop**, with one quiet button beside it, **Break** while focusing and **Focus** otherwise. Its time is not now: the button is greyed, and one line above it says when tracking opens or that the block has passed | P1 |
| **C67** | **A desktop is unchanged**: the dialog it has, with every control in it | P1 |

*The block's menu* (amended 2026-12-16, after the owner tried the Planned
block on the Galaxy: "long press menu isn't there. And long press moves
the block. How about double click?").

| Id | Rule | Phase |
|---|---|---|
| **C68** | **A double tap on a block opens its action sheet**, and so does a tap with two fingers. The rows (the owner, 2026-12-16): **Open** (the Planned block, C61), **Move or swap** (the planner's move mode), **Duplicate** (C69), **Delete** (red). Delete asks with a message sheet (C57): "Delete this block?", **Keep** as the big button, **Delete** quiet and red above it; then it offers Undo (C70). A single tap still opens the Planned block, and a hold of one second still lifts the block to move it. A desktop keeps its right-click menu | P1 |
| **C69** | **Duplicate** plans a second block of the same thing and the same length, on the same day, in the first free time after the block. The copy has the block's text and its note. It has no tracked time, and it does not repeat. The corner bar says "Copied to 14:00" with **Undo**, which removes the copy. When the rest of the day has no free time that long, nothing is planned and the bar says so | P1 |

*Undo for a deleted block* (added 2026-12-16; `design-addendum-undo-delete.md`
is the rule in the planner).

| Id | Rule | Phase |
|---|---|---|
| **C70** | **A block deleted on the planner can be put back.** The corner bar says its name and "deleted", with **Undo**, for the bar's ten seconds. Undo returns the block as it was: its hours, its text, its note, its linked task, its tracked time, and its place in a repeating series. When its hours have been filled since, nothing changes and the bar says why. The question of C57 is still asked first | P1 |

*Why both a question and an Undo.* The question protects against the wrong
tap. Undo protects against the right tap that was a mistake. The owner has
asked for both twice (2026-09-22 on a desktop, 2026-12-16 on the phone).

*What the phone showed.* Delete already asked, and the owner still met a
Delete that neither asked nor undid. Measured on the Galaxy: the menu's
Delete row is 74 to 130 above the bottom edge, and the question's Delete
button is 74 to 122, at the same width. A second quick tap answered the
question before it could be read. So the answers now wait 0.6 seconds (C57).
Rejected: moving the question's Delete instead. The menu's Delete and the
Planned block's Delete are at different heights, so no one place is clear
of both, and the next sheet that asks would have to be measured again.
Rejected: greying the answers while they wait, which is a flicker on every
question.

*The "More" screen* (amended 2026-12-16: "the More pop-up still has the old
look").

| Id | Rule | Phase |
|---|---|---|
| **C71** | **It is a full-screen pop-up with the look of C60**: the header of C52 (the dot, the block's name, the close mark) which stays in place while the rest scrolls, then three white cards. It has no big button, because every change there is applied at once and there is nothing left to save | P1 |
| **C72** | **The first card has two rows**, each 56 high with its value at the right. **Repeats** opens an action sheet of the five choices. "Does not repeat", on a block that repeats, asks first (C57), because it removes the other blocks from today on that have no tracked time. **The block that is open always stays**, with its note, whatever is chosen. **Linked task** opens the full list of open tasks (C42, tasks only); when a task is linked it opens an action sheet instead, **Choose another task** and **Unlink**. Unlink is not offered when the task is the block's only name | P1 |
| **C73** | **The second card is the plan against the actual**: the bar, the line of numbers under it, the state in one line, and two quiet buttons side by side, **Break** and **Distracted**. They are greyed when the block's time is not now. Focus and Stop are the sheet's big button and are not repeated | P1 |
| **C74** | **The third card is the tracked time**: a row for each piece of it, 56 high, with a mark to remove it, and a last row, **Add tracked time**. That row opens a bottom sheet: three chips (Focus, Break, Distracted), the hour tiles (C37), set to the block's hours, and one button, **Add**. An end that is not after the start is refused in one red line | P1 |

*The shade* (amended 2026-12-16: "dim the background behind it with a slight
shade, so the pop-up is the main content").

| Id | Rule | Phase |
|---|---|---|
| **C75** | **A pop-up that leaves part of the page visible shades that page.** One even, slight shade, the ink colour at a quarter strength, the same for every pop-up, the menu of C56 included. The page stays readable under it. It comes and goes with the pop-up, with no animation. **A sheet over a sheet shades the sheet under it too**, so only the top one is bright. A tap on the shade does nothing: what was typed in a sheet is not lost to a stray touch. Two pop-ups keep what they have: the menu of C56 and quick capture close on a tap outside. A full-screen pop-up has nothing behind it to shade | P1 |

*Why the shade is in one place.* The phone's dialog fitter already sees every
pop-up appear and knows which ones fill the screen. It adds the shade there,
so a pop-up written next year has it without asking. The shade is a layer on
the window *behind*, and touches pass through it. Rejected: making every sheet
as large as the screen with the shade inside it, as the menu is. The menu
needs that to hear a tap on the page; the others do not, and each would need
its size, its handle and its place above the keyboard done again.

*Why the text box left this screen.* The desktop's dialog has one box that is
both the block's text and a search for a task. Rename does the first on the
phone (C64) and the Linked task row does the second, so the box would be a
second place to change one fact.

*Why a screen of its own in the code.* The "More" screen was the desktop's
dialog with everything the sheet shows hidden. A look for the phone in that class would
put an "is this a phone" question beside every widget of the dialog a desktop
uses. Rejected for that reason. The two share what is more than a call to
the planner: what choosing a repeat does, and the numbers beside the bar.

*Why a double tap, and not a long press.* On the calendar a hold of one
second lifts a block so a finger can carry it, and a hold on a free slot
plans a block. A hold cannot also mean "menu". The double tap and the
two-finger tap have asked for the block's menu since 2026-09-15; until
this step they opened a small menu of two rows. So no gesture changes
its meaning here; the menu changes its form. The cost is the one already
paid: a single tap waits three tenths of a second to see whether a second
tap follows. Everywhere else (a task, an activity, a life area) a row
does not move by a hold, so a long press opens the action sheet there
(step 4). Rejected: no menu on a block and an instant single tap, which
would leave Move two taps away.

*Why the copy goes after the block, and is not left on top of it.* A
copy at the same hours would hide behind the block it came from, and a
person would then have to move it. "Free" means what the planner means
when it offers time: no block and no reserved hours. The copy is planned
through the same doors a hand-made block uses, so every rule of the
planner applies to it. Rejected: asking where it goes, which is the plan
sheet again.

*Why Description is the saved note and not a new text* (the owner chose
this on 2026-12-16). A block already carries a free text that is never
painted on the calendar. A second one would be the same thing twice, and
a new saved field raises the file format, after which every older
installed copy refuses the planner until it is replaced
(`design-addendum-format-floor.md`). Rejected: a separate Description.

*Why the field does not grow.* The owner's decision. The cost is known: a
finger scrolls the note inside a sheet whose own middle can scroll, and
the outer scroller is offered the gesture first (the trap in `CLAUDE.md`,
"A child widget cannot take a gesture back from `QScroller`"). So the
field is given a scroller of its own, and the phone pass
(`QA_CHECKLIST.md` section 10) has a line for it. Rejected by the owner:
a field that grows to five lines.

*Why More, and not everything in the sheet.* The pop-up of 31.3.0 holds a
label box, a note, four reschedule buttons, a repeat choice, a bar, four
tracking buttons, an editor of tracked time and a delete: taller than the
screen. In a sheet that is the scrolling this section exists to remove.
The sheet keeps what a tap on a block is usually for (read it, note it,
shift its hours, start it) and one row leads to the rest. Rejected:
removing the rest from the phone, which would make repeating a block and
correcting tracked time desktop only.

*Why the big button is above the quiet ones* (the owner, 2026-12-16, from
two layouts). Focus is what the sheet is opened for, and under the hours it
is read in the order it is used. The cost is known: Delete is now nearest
the thumb. It asks, and it can be undone (C70). Rejected by the owner: the
three buttons directly under Focus, with More last.

*Why "Move" and not "Move day".* The prototype said "Move day". The mode
it starts moves a block to any free slot, on the same day too, and swaps
it with another block. The button names what it does.

*What this asks of the code, in words.*

| Need | Where |
|---|---|
| the handle, drawn once for every sheet | `BottomSheetPainter` |
| the shade, added once for every pop-up; its colour | `PageShade` in the phone's dialog fitter; `theme::shade()` |
| the Planned block's sheet, as a surface of its own; the dialog a desktop has stays what it is | `BlockSheet`, `EventDialog` |
| the "More" screen, as a surface of its own | `BlockMoreScreen` |
| what choosing a repeat does, said once for both surfaces | `EventDialog::applyRepeat` |
| the full list as a screen, opened by a function, with a tasks-only form | `ChoiceList.h` |
| putting a deleted block back | `AppData::restoreEvent` |
| one place that decides which of the two a tap opens | `EventDialog::makeFor` |
| a sheet that asks for one line of text | `Sheets.h` |
| the action sheet, the message sheet and the calendar sheet, each built once and opened by a function that takes what to do with the answer | `Sheets.h` |
| the block's menu: the action sheet on a phone, the menu a desktop has | `PlannerPage::showBlockMenu` |
| the copy of a block | `PlannerPage::duplicateBlock` |
| the sentence that says why a block cannot be tracked now, said once for both surfaces | `EventDialog::trackingClosedReason` |

*Order to build.* One commit each, tried on the phone between them.

| Step | What |
|---|---|
| 1 | this section and its wireframe |
| 2 | the Planned block (C61 to C67), the handle (C52), the one-line text sheet |
| 3 | the three shared sheets: calendar (C58), message (C57), action (C56); the block's menu (C68) |
| 3b | Undo for a deleted block (C70); the big button above the quiet ones (C61); the "More" screen (C71 to C74) |
| 3c | the shade behind every pop-up (C75) |
| 4 | Due date; the reserve form's calendar; the long-press menus; the two questions |
| 5 | "When does this happen?"; Edit special day; New and Rename folder; Sync |
| 6 | the colour sheet (C59) |
| 7 | the full-screen look (C60): Settings first, then Task details, Activity details, Share and compare, Compare, the assistant's view, Login |

Quick capture is slice 5's (backlog F24) and takes the form there.

*Built differently from the rules above, and why.*

| Rule | What was built |
|---|---|
| C65 | "More" opens over the sheet, and closing it returns to the sheet |
| C66 | While a block is being tracked, a grey line above the button says Focusing, On a break or Distracted |
| C56, C75 | The action sheet paints its own shade. It is one window as large as the screen, shaded, with the sheet at its bottom edge: a window that is itself the shaded area is the only way a tap there can reach it. Every other pop-up is shaded by a layer on the window behind it. Both use one colour |
| C58 | The calendar sheet is built and tested, and nothing opens it yet. Due date and the reserve form take it in step 4 |
| C72 | The open block staying is a correction to a desktop too, because the two share the rule. Until now "Does not repeat" deleted the very block it was chosen on, when that block was today or later and had no tracked time, and changing Weekly to Daily replaced it with a new one without its note |
| C70 | In Compare a block is deleted after the question and there is no bar: the bar belongs to the window behind that screen. A desktop's dialog still deletes at once, with no bar (C67); its Undo is on the branch `worktree-occurrence-scope` |
