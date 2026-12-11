# Design addendum: no calendar screen pans sideways on a phone

**Status: BUILT 2026-12-11 (see "Built" at the end); written before the code.** Answers backlog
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

---

## 4. Built (2026-12-11)

The new test, `noCalendarModePansSidewaysOnAPhone`, on the unfixed code
(360 px, a week with tracked time and one long life-area name):

| Shell | View | Machine font | Phone font |
|---|---|---|---|
| iPhone | week | pans 376 px | pans 408 px |
| iPhone | month | pans 114 px | pans 138 px |
| Android | week | pans 376 px | pans 408 px |
| Android | month | pans 114 px | pans 138 px |

The week is far worse than section 1 measured (68 px) because section 1
used an empty planner: **the long life-area name alone added about
340 px.** After the fix all sixteen cases read 0.

| Check | Result |
|---|---|
| the new test, both shells, both fonts, three views | pass |
| all 8 ctest entries, native, offscreen | pass |
| `test_ui` | 191 pass |
| emulated iPhone, 390 x 844: week and month | whole screen visible, no sideways bar |
| emulated iPhone: a 270 px sideways drag on week and on month | the picture does not move |

### As built

| # | Planned | Built |
|---|---|---|
| a | the month caption wraps | as planned |
| b | 12 px side margins on a phone | as planned (`reviewSideMargin()`) |
| c | month cell 40 px on a phone | as planned (`cellSize()`; one function read by the size hint and the paint) |
| d | stat boxes in two rows on a phone | as planned |
| e | legend under the pie on a phone; rows wrap | as planned. The legend now takes the row's stretch in place of a trailing spacer, so on a desktop a row still gets the full width and wraps only when it must |
| f | week columns may shrink | the wrapper has no side margin on a phone, and **the day headers are two lines there** ("Wed" over "9"): a header's text was each column's minimum width, 45 px times seven |

### Not verified

- A real iPhone or Android phone.
- A desktop window by eye: changes b, c, d, f and "legend under the pie"
  are phone only, but the legend rows' wrap and stretch (e) apply
  everywhere. The suites pass; nobody has looked.
- Other pages with data-dependent text. The existing gate covers them
  empty or with its own seeded rows; this test covers the calendar only.

### Seen, not changed

- Seven columns on a 360 px phone are about 44 px each: a block shows one
  or two letters of its title. The three-day phone week (backlog F25) is
  the real answer; this slice only stops the pan.

---

## 5. PS-3: the month grid fills the phone's width

**Status: BUILT 2026-12-11 (results below); written before the code.** Reported by the
owner on a 402 px phone (Firefox iPhone emulation) after PS-1 went live.

### Measured

PS-1c made the cell a fixed 40 px on a phone so that the grid fits 360 px.
A fixed cell fits the narrowest phone and nothing else:

| Phone width | Room for the grid (width - 24) | Grid (7 x 40 + gaps) | Empty strip on the right |
|---|---|---|---|
| 360 | 336 | 316 | 20 |
| 390 | 366 | 316 | 50 |
| 402 | 378 | 316 | **62** |

### Choice

On a phone the grid takes the page's whole width and derives the cell from
it:

```
cell = (width - 6 gaps) / 7        clamped to 32 .. 64 px
```

| Rule | Why |
|---|---|
| column edges come from exact sevenths of the width | no ragged strip from rounding: the last column ends on the last pixel |
| cells stay square, so the grid's HEIGHT follows its width | a day cell is a tile, not a bar |
| at least 32 px | the grid's minimum width is 7 x 32 + gaps = 260 px: it can never ask for more than a phone has, so the no-pan gate still holds |
| at most 64 px | a phone held sideways or a small tablet in a phone shell does not get a grid taller than the screen; past the cap the grid stops growing and sits at the left, as before |
| desktop: 44 px, fixed, left-aligned | unchanged |

One function, `cellRect(day)`, gives a day's rectangle; the paint uses it
and the test asks it, so what is drawn and what is checked cannot differ.

**Alternative rejected: stretch the cells sideways only.** Simpler (no
height change), but at 402 px a cell would be 49 x 40: the dot and the
number sit in a wide box, and it reads as a table row.

**Alternative rejected: centre the 316 px grid.** Two 31 px strips in
place of one 62 px strip; the stat cards above it still start at the left
edge, so nothing lines up.

### Acceptance

| Check | How |
|---|---|
| at 360, 390 and 402 px the last column ends on the grid's last pixel and the first starts at 0 | new test on `MonthGrid::cellRect` |
| in a phone shell at 402 px the grid is as wide as the page minus its margins | same test, through the shell |
| the desktop cell is 44 px whatever the width | same test |
| nothing pans sideways | `noCalendarModePansSidewaysOnAPhone` still passes |

### Built (2026-12-11)

| Phone width | Cell before | Cell after | Empty strip on the right |
|---|---|---|---|
| 360 | 40 | 42 or 43 | 0 |
| 390 | 40 | 46 or 47 | 0 |
| 402 | 40 | 48 or 49 | 0 |

(Two values because the columns come from exact sevenths: some are one
pixel wider than others. Rows are the smaller value high.)

| Check | Result |
|---|---|
| `theMonthGridFillsAPhonesWidth` (first column at 0, last column on the last pixel, at 336 / 366 / 378; bounds 32 and 64; desktop 44; both phone shells at 402) | pass |
| `noCalendarModePansSidewaysOnAPhone` | still passes |
| all 8 ctest entries; `test_ui` 192 | pass |
| emulated phone at 402 and at 360 px wide | the grid runs margin to margin; nothing pans |

Deviation from the plan: none in behaviour. The height is set as a fixed
height from `resizeEvent` and not through `heightForWidth`, for the reason
written at `MonthGrid::syncHeight`.

Not verified: a real phone; a phone held sideways (the 64 px cap is pinned
by the test, not looked at); the desktop by eye (its numbers are pinned:
44 px cells, 350 px hint).

---

## 6. PS-4: the month's two stat cards share the full width

**Status: BUILT 2026-12-11 (results below); written before the code.** Reported by the
owner after PS-3 went live: on a 402 px phone the grid now runs margin to
margin, and the two cards above it ("Focused this month", "Distracted")
still stop at about two thirds of the width.

### Cause

The row is `[Focused] [Distracted] [stretch 2]`. The stretch takes all the
spare width, so each card stays at its text's width. That is right on a
desktop, where the row is 1000 px wide and two cards stretched over it
would be two long empty boxes.

### Choice

On a phone the row has no trailing stretch and the two cards get equal
stretch: each takes half the row, less half the spacing. The row is in the
same layout, with the same margins, as the grid, so the cards' outer edges
are the grid's edges by construction.

| | Desktop | Phone |
|---|---|---|
| row | card, card, stretch | card, card (equal halves) |
| left edge of "Focused" | page margin | the grid's left edge |
| right edge of "Distracted" | its text's width | the grid's right edge |

The week page needs nothing: its "Focused this week" card already spans
the row on a phone, and the two under it are a grid's equal columns (PS-1d).

**Alternative rejected: stack the two cards, one per row.** Full width
too, but it pushes the grid 60 px down for two numbers that fit side by
side.

**Alternative rejected: weight the halves by text (Focused wider).** The
equal split lines the gap up with a column gap of the grid closely enough,
and "equal" needs no number to maintain.

### Acceptance

| Check | How |
|---|---|
| at 360 and 402 px, both phone shells: Focused starts at the grid's left edge, Distracted ends at the grid's right edge, the two widths differ by at most 1 px | new test |
| nothing pans sideways | `noCalendarModePansSidewaysOnAPhone` |
| the desktop row is unchanged | phone-only branch; all suites pass |

### Built (2026-12-11)

Measured by the new test, `theMonthCardsShareThePhonesWidth`, the same in
the iPhone and the Android shell:

| Phone width | Grid | Focused | Distracted | Gap between |
|---|---|---|---|---|
| 360 | 336 | 161 | 161 | 14 |
| 402 | 378 | 182 | 182 | 14 |

Focused starts on the grid's left edge and Distracted ends on its right
edge, at both widths, in both shells.

| Check | Result |
|---|---|
| the new test | pass |
| `noCalendarModePansSidewaysOnAPhone`, `theMonthGridFillsAPhonesWidth` | still pass |
| all 8 ctest entries; `test_ui` 193 | pass |
| emulated phone at 402 and 360 px | the cards run margin to margin over the grid |

Not verified: a real phone; the desktop by eye (its branch of the code is
the old three lines, unchanged).
