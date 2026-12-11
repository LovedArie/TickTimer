# Design addendum: pinch to zoom the calendar, hold the date to come home

**Status: BUILT 2026-12-11 (section 5), written before the code; not yet on a real phone (section 4).** Two touch
features the owner asked for on the phone shells (iPhone web, Android):

1. **Pinch** the calendar's time grid: the hour rows get taller (more
   precision) or shorter (more of the day on screen).
2. **Hold** the date header to jump back to today. This also answers
   backlog **B14** on phones ("Today" is right-click only).

Scope: `AgendaWidget` (the slot height becomes zoomable), `WeekAgendaView`
(its hour axis follows), `PlannerPage` (wires both), three new files
(`CalendarZoom.h`, `CalendarPinch`, `HoldGesture`). Phone shells only; a
desktop builds none of the gesture objects and its rows stay 30 px.

---

## 1. Pinch to zoom (PZ)

### PZ-1: one zoom for every calendar grid

**Choice.** `AgendaWidget::slotHeight()` stays the one place a half hour
becomes pixels. It now answers `base x zoom`, where `zoom` is one number
for the whole app.

| | Value |
|---|---|
| base row (30 minutes) on a phone | 44 px |
| zoom range | 0.5 to 2.5 |
| row at the smallest zoom | 22 px: 6 AM to midnight is 792 px, about one screen |
| row at the largest zoom | 110 px: one hour is 220 px |
| desktop | zoom is never changed: 30 px, as today |

**Why one number.** The day view and the week's seven columns all draw
through `slotHeight()`, and so do the hour axis and the hit tests. One
number means a pinch in the week also shows in the day view, and no two
grids can disagree about where 9:00 is.

**It is a preference**, so it lives in `QSettings` (`calendar/zoom`), read
and written by `PlannerPage` only, on a phone only. It does not sync.

**Alternative rejected: a zoom per view.** Two numbers to store and a
calendar that changes scale when you switch from week to day.

### PZ-2: the arithmetic is a pure function

`CalendarZoom.h` (namespace `calzoom`, no Qt):

```
zoomForPinch(startZoom, startDistance, nowDistance)
    = clamp(startZoom x nowDistance / startDistance, 0.5, 2.5)

scrollForAnchor(startScroll, startY, topPad, startRow, newRow)
    = startScroll + (topPad + (startY - topPad) x newRow / startRow) - startY
```

The second one keeps **the time under the fingers under the fingers**: if
the pinch started on 2 PM, 2 PM stays where it was while the rows grow.
Both are computed from the values at the START of the pinch, never from
the previous step, so rounding cannot pile up over a long pinch.

### PZ-3: who sees the two fingers

**Choice.** A new object, `CalendarPinch`, watches the touch events of
every calendar grid on the page (the day grid and the seven week columns)
and keeps one table: finger id to screen position.

**Why not inside `AgendaWidget`.** Qt sends each finger to the widget it
landed on. In the week view the columns are about 44 px wide, so the two
fingers of a pinch usually land on two different columns, and neither
column ever sees two fingers.

| Fingers down | Distance changed by | State |
|---|---|---|
| 0 or 1 | - | idle: the page scrolls, taps and holds work as before |
| 2 | less than 16 px | watching: still a possible two-finger tap (the block menu) |
| 2 | 16 px or more | **pinching**: every grid drops its pending tap or hold; the page's flick is released; zoom and scroll follow the fingers |
| back to 1 or 0 | - | idle: the flick is given back; the zoom is saved |

The release of the page's flick is flag-guarded and undone in the
destructor (the rule in CLAUDE.md: an unbalanced ungrab leaves a page that
never scrolls again).

`CalendarPinch` has three public functions (`fingerDown`, `fingerMoved`,
`fingerUp`) that its event filter calls. Tests call the same three, so the
gesture is tested without a touchscreen.

**Not in this slice.** A finger that lands on the hour axis or a day
header is not counted (those widgets do not take touches). A pinch needs
both fingers on the grid.

### PZ-4: a block shows what its PIXELS can hold (added 2026-12-11, BUILT, section 6)

**The problem.** A block draws up to three things: its name, its time
line, and the detail (the linked task's name, the task's description, the
block's own comments). The two thresholds were written in SLOTS:

    time line   when height >= 2 x slotHeight() - 6
    detail      when height >= 3 x slotHeight() - 6

`slotHeight()` now grows with the zoom, so both thresholds grow with it. A
one-hour block at zoom 2.0 is 172 px tall and still shows no description:
the block got taller and the bar it must clear got taller by the same
amount. Zooming in revealed nothing.

**Choice.** The thresholds are in pixels, and the unit is the UNZOOMED
row (`baseSlotHeight()`: 44 px on a phone, 30 px on a desktop):

    time line   when height >= 2 x base - 6     (82 px on a phone)
    detail      when height >= 3 x base - 6     (126 px on a phone)

The decision is one pure function in `CalendarZoom.h`:
`calzoom::detailFor(blockHeight, baseRow)` returns `Detail::Name`,
`Detail::NameAndTime` or `Detail::Full`. `AgendaWidget::paintEvent` asks it
once per block and no longer compares against `slotHeight()`.

**Why.** The text is drawn at fixed pixel offsets (name at 0, time at 18,
detail from 36) in a font that does not zoom. So "is there room" is a
question about pixels. At zoom 1.0 the base row IS the row, so nothing
changes there, and a desktop (always zoom 1.0) is untouched.

Once a block is `Full`, the description already takes every pixel down to
the plan-vs-actual bar (`drawFlowedText` wraps and clips). So a taller
block shows more lines with no further rule.

**What each zoom shows on a phone** (block height = slots x row - 4):

| Zoom | Row | 30 min block | 1 hour block | 2 hour block |
|---|---|---|---|---|
| 0.5 | 22 px | 18 px: name | 40 px: name | 84 px: name, time |
| 1.0 | 44 px | 40 px: name | 84 px: name, time | 172 px: full |
| 1.5 | 66 px | 62 px: name | 128 px: full | 260 px: full |
| 2.0 | 88 px | 84 px: name, time | 172 px: full | 348 px: full |
| 2.5 | 110 px | 106 px: name, time | 216 px: full | 436 px: full |

"Full" = name, time, the task's name, its description, the block's
comments, as much as fits. The "Task notes" switch still decides whether a
description is shown at all; the zoom only decides how much room it gets.

**Alternative rejected: scale the font with the zoom.** Bigger text in a
bigger block shows the SAME amount of detail, which is the opposite of the
request, and a week column is about 44 px wide however far the rows zoom.

**Alternative rejected: a separate "detail level" setting.** One gesture
already says "I want to see more here"; a second control for the same wish
is a thing to keep in step.

**Test.** `calzoom::detailFor` gets a table in `test_domain` (the five rows
above). `test_ui` paints the same one-hour task block with and without a
description: the two pictures are identical at zoom 1.0 and differ at zoom
2.0, and the picture at zoom 2.0 differs over more rows than at 1.5.

## 2. Hold the date to come home (HT)

**Choice.** A half-second hold on the planner's period label ("Today",
"Week of Dec 7", "December 2026") calls the existing `goToToday()`. The
view mode does not change: in the week view you land on this week.

| Gesture on the label | Result |
|---|---|
| tap | as today: next view (day, week, month) |
| hold 500 ms without moving | jump to today; the release that follows is swallowed, so it does not also switch the view |
| press, slide off, release | nothing |

A new small object, `HoldGesture`, does the timing as an event filter on
the button and emits `held()`. The page connects it to `goToToday()`.

**Why this label.** It is the header that shows the date in every view,
and it is where the desktop's right-click "today" already lives. The
button's comment claims a touch long-press arrives as a context-menu
event; on the phones it does not (B14), which is why this is built by
hand.

**Alternative rejected: the week's day headers ("Wed 9").** They sit
inside the scrolling page, where a press is held back by the scroller
until it can rule out a pan; and "hold Wednesday to go to today" reads
wrong.

**Alternative rejected: a Today button.** The iPhone shell already has a
Today tab; Android has no room in the row. A hold costs no pixels.

## 3. Tests

| Test | Pins |
|---|---|
| `calzoom` table (test_domain) | clamp at both ends; distance ratio; the anchor keeps its place; no drift from the start values |
| a pinch across two week columns zooms every grid | rows grow, all seven columns and the day grid agree, the axis is as tall as a column |
| the time under the fingers stays put | scroll value after the pinch |
| a two-finger tap is still a tap | under 16 px of change: zoom unchanged |
| the flick is given back | scroller grabbed again after the pinch, and after destroying the page mid-pinch |
| the zoom is remembered | a new page starts at the saved zoom, on a phone; a desktop ignores it |
| hold the label | jumps to today, keeps the mode, does not switch the view; a tap still switches |

## 4. Not possible to check here

A real finger on a real phone: whether iOS Safari delivers both fingers to
the canvas (the page sets `touch-action: none`, which is what allows it),
how the pinch feels, and whether 500 ms is the right hold.
`docs/QA_CHECKLIST.md` gets the rows.

## 5. Built (2026-12-11)

Built as designed. What the code added to the design:

| Piece | File | Note |
|---|---|---|
| The arithmetic | `include/CalendarZoom.h` | `clampZoom`, `rowHeight`, `zoomForPinch`, `scrollForAnchor`. A stored zoom that is not a number reads as 1.0. |
| The zoom | `AgendaWidget` | `baseSlotHeight()` (44 phone, 30 desktop), `slotHeight()` = base x zoom, `zoom()`, `setZoom()`, signal `zoomChanged()`, `abandonTouch()`, `isCarryingBlock()`. Every living grid is in one static set so one call reaches them all. |
| The hour axis | `WeekAgendaView.cpp` | `AgendaAxis::rezoom()`, connected to one column's `zoomChanged()`. `columns()` is new and public. |
| The fingers | `include/CalendarPinch.h`, `src/CalendarPinch.cpp` | As PZ-3. `holdsFlick()` was added for the tests (below). |
| The hold | `include/HoldGesture.h`, `src/HoldGesture.cpp` | As HT. A finger that slides more than the drag distance is not a hold. |
| The wiring | `PlannerPage.cpp` | Inside `if (shell::onPhone())`: a desktop builds neither object and never reads `calendar/zoom`. |

**Two things learned while building it.**

- **Qt cannot be asked "is this page's flick grabbed?"** After
  `QScroller::ungrabGesture()`, both `hasScroller()` and `grabbedGesture()`
  keep their old answer. So `CalendarPinch` keeps its own flag
  (`holdsFlick()`), and the test proves the flick the only honest way: it
  drags one finger and reads the scroll bar, with a control that shows the
  probe fails on a page that was really ungrabbed.
- **The first move that proves a pinch must not zoom.** The start distance
  is taken again at the moment the 16 px threshold is crossed. Otherwise
  those 16 px arrive as a jump.

**Measured** (`test_ui`, both phone shells, 390 px window): fingers on
columns 2 and 4, moved from 200 px to 360 px apart. Zoom 1.0 to 1.53, row
44 px to 67 px, all seven columns and the day grid the same height, the time
under the fingers within 2 px of where it was. In the WebAssembly build in
Chromium (emulated touch): pinch out, one-finger scroll after it, pinch in to
the 0.5 limit, hold on the label from "Week of Dec 21" back to "Week of
Dec 7" with the week view kept, then a tap that still opens the month.

**Tests added:** `test_domain` `aPinchScalesTheRowAndStopsAtItsLimits`,
`aPinchKeepsTheTimeUnderTheFingersInPlace`; `test_ui`
`aPinchAcrossTwoWeekColumnsZoomsEveryGrid`,
`twoStillFingersAreStillATapAndZoomNothing`,
`aPinchAlwaysGivesThePageItsFlickBack`,
`theZoomIsRememberedOnAPhoneAndIgnoredOnADesktop`,
`holdingTheDateGoesBackToTodayAndKeepsTheView`.

## 6. Built: PZ-4 (2026-12-11)

Built as designed: `calzoom::Detail` and `calzoom::detailFor` in
`CalendarZoom.h`; two lines of `AgendaWidget::paintEvent` ask it instead
of comparing against `slotHeight()`. Nothing else in the painter changed.

**Measured** (`test_ui` `zoomingInShowsMoreOfATasksDescription`, both phone
shells, a one-hour task block 360 px wide with a long description): the
number of pixel rows the description draws on.

| Zoom | 0.5 | 1.0 | 1.5 | 2.0 | 2.5 |
|---|---|---|---|---|---|
| Rows of description | 0 | 0 | 66 | 97 | 143 |

With "Task notes" off it is 0 at every zoom. `test_domain`
`aTallerBlockSaysMore` pins the table of PZ-4 and the four edge values
(81, 82, 125, 126 px).

**Not measured:** how readable a description is in a WEEK column, which is
about 44 px wide on a phone. It wraps to a few characters a line there;
the day view is where the extra detail is comfortable. That is for the
real phone to judge (section 4).
