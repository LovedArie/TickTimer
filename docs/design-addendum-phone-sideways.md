# Design addendum: no calendar screen pans sideways on a phone

**Status: PROPOSED 2026-12-10, written before the code.** Answers backlog
**B18** and the owner's report of the same day: on the iPhone web app and
on Android, the calendar's week and month screens can be dragged sideways;
the month screen sits shifted left with its first column cut off.

Scope: `ReviewWidgets` (the week and month review pages), `WeekAgendaView`,
`PlannerPage` (the two scroll wrappers), and the width gate in
`tests/test_ui.cpp`. All shared files; every change is behind
`shell::onPhone()` unless it is harmless on a desktop.

---

## 1. Measured first

A page inside a `QScrollArea` can be wider than the screen without any
error: the area scrolls it. CLAUDE.md already names the trap ("a
`QScrollArea` voids its page's width budget"). Measured in the phone's
font, in both phone shells:

| Screen | Needs | Phone gives | Pans by |
|---|---|---|---|
| Calendar, day | fits | 360 | 0 |
| Calendar, **week** | **428 px** | 360 | 68 px |
| Calendar, **month** | **498 px** | 360 | 138 px |

What asks for the width:

| Widget | Asks for | Why |
|---|---|---|
| month caption ("Each dot is a day's focus level...") | 446 | one unwrapped `QLabel`: its whole text is its minimum width |
| month grid | 350 + 52 of margins | seven fixed 44 px cells, 26 px page margins |
| week review page | 420 | three stat boxes in one row, 26 px margins |
| week columns | 370 + 8 | hour axis + seven columns + the wrapper's margins |
| week legend rows | the longest life-area name | unwrapped labels: grows with the user's data |

**Why the width gate did not catch it.** `everyPageFitsAPhoneScreen` asks
each page's scroll areas whether they can scroll sideways, but only the
ones that are VISIBLE, and the planner shows its day view. Week and month
were never on screen when the question was asked. It also builds only the
Android shell.

---

## 2. The changes

### PS-1: make the content fit (the fix)

| # | Change | Where |
|---|---|---|
| a | the month caption wraps | everywhere: a wrapped label is the same on a wide window |
| b | review pages use 12 px side margins, not 26 | phone only |
| c | the month grid's cell is 40 px, not 44 | phone only |
| d | the week's three stat boxes sit in two rows: Focused on top, Break and Distracted under it | phone only |
| e | the week legend goes UNDER the pie, and its rows wrap | under: phone only; wrap: everywhere |
| f | the week columns' wrapper has no side margins, and the columns may shrink to what is left | phone only |

**Why fit, and not clip.** The alternative is a lock: on a phone, never
let a scroll area's content be wider than its viewport. That stops the
pan and hides the right edge of whatever overflowed, which is the 522 px
bug of v30.5 again (content cut off with no sign). Fitting is the fix;
the gate below is what keeps it fixed.

**Alternative rejected: keep the week at 428 px and let only the week
pan.** Seven columns at about 44 px each are narrow, and a three-day phone
week is already planned (backlog F25). Until then a week that fits is
better than one that slides: the vertical flick and a sideways pan on the
same finger is exactly what was reported.

### PS-2: the gate asks every calendar mode, in both phone shells

A new test builds `IosShell` and `AndroidShell` at 360 px, fills the
planner with a week of blocks, tracked time and one long life-area name,
then shows day, week and month in turn and asserts that **no scroll area
on screen can scroll sideways**. It runs in the machine's font and in the
phone's font (DejaVu Sans), like the existing gate.

**Why data.** The legend rows only exist when time was tracked, and their
width is the user's own text. An empty planner fits by accident.

---

## 3. Acceptance

| Check | How |
|---|---|
| day, week and month: sideways range 0 at 360 px, both phone shells, both fonts | the new test |
| it FAILS before the fix | run it first, on the unfixed code |
| the desktop looks the same | changes b to f are phone only; all suites pass |
| the emulated iPhone shows the whole month and week | screenshots at 390 x 844 |

Not available: a real phone. `docs/QA_CHECKLIST.md` gets the rows.
