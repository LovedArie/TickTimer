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

## 7. What the phone found (2026-12-11): PZ-5 and PZ-6

**The report.** On the real phone, with every suite green: the pinch did
nothing at all, and no more of a description was visible.

### PZ-5: two fingers on the calendar are nobody's hold

**Cause.** A hand does not spread the instant it lands. The fingers REST
first. In the week view each finger is alone on its own column (PZ-3), so
each column saw one ordinary finger and started its own timer: 500 ms to
lift a block, 450 ms to plan a free slot. Fingers that rested half a second
lifted a block, and PZ-3 says a carried block refuses the pinch. From then
on that touch could not zoom. Section 3's tests all spread the fingers in
the same instant they landed, so no timer ever fired in them. The emulated
touch in the browser did the same.

The same two one-finger streams were also being fed to the page's
`QScroller`, which read them as ONE finger jumping between two places.

**Choice.** The "watching" state of PZ-3 is no longer passive. From the
moment the second finger lands:

1. `CalendarPinch` tells every grid `setTwoFingersOnCalendar(true)`. A grid
   drops its pending hold and tap, and while the flag is on a lone finger
   on that grid starts nothing. The flag goes off when fewer than two
   fingers remain.
2. The page's flick is released at once (not at the 16 px threshold) and
   handed back when fewer than two fingers remain.

A two-finger TAP on one block still works: both of its fingers are on the
same grid, which handles that case itself and never needed the flag.

**Why a flag and not a one-time cancel.** The first attempt cancelled the
pending holds when the second finger landed. It failed its own test: the
event filter runs BEFORE the grid handles the same event, so the second
finger's own column armed a fresh hold a moment after it was cancelled.

**Two more exits closed.** With the flick released earlier, a finger whose
lift is never reported would leave a page that cannot scroll. A watched
grid being hidden (the view was switched mid-touch) or destroyed now ends
the gesture and returns the flick.

**A log, on purpose.** `CalendarPinch` prints four kinds of line in the
category `ticktimer.pinch`, at turning points only: two fingers down, pinch
begins, pinch ends, and why a pinch was refused. If the phone still does
not zoom, `adb logcat -d | findstr ticktimer.pinch` says which step is
missing. This follows TROUBLESHOOTING ("log what the device delivers
before choosing a fix").

**Honest limit.** This cause is proven by a test that failed before the fix
and passes after it. It is NOT proven to be the only cause on the phone:
nothing here is a real phone. The log exists for that case.

**Test.** `aPinchStillWorksAfterTheFingersRest`: fingers land on two
columns 120 ms apart, rest 700 ms, then spread 2 px per event. Run on two
blocks and on two free slots, on both phone shells. Before the fix: "a
resting finger lifted a block". Also `aPinchWorksTheWayARealHandDoesIt`
(late second finger, small steps; week across columns, week in one column,
day view).

### PZ-6: zoomed in, a name and a time wrap

**The problem.** A week column on a phone is about 44 px wide. The block's
name is cut to one line ("S..."), the time to one line ("7:..."). Zooming
in made the block taller and the cut text stayed cut, above an empty
block. PZ-4 only helps a block that HAS a description; most blocks in a
week do not, so the user saw nothing new.

**Choice.** When the zoom is above 1.0 and the block is `Detail::Full`:

- the name wraps onto up to 3 lines;
- the time line wraps onto up to 3 lines;
- everything below starts lower by the lines used.

A line that fits is still one line, so a wide block (the day view) looks
the same. At zoom 1.0 and below, and on a desktop, nothing changes: the
rule only spends height that the zoom created. The live "Focusing 12:34"
badge keeps the name on one line, because the badge shares that line.

**Alternative rejected: wrap at every zoom.** It would change how every
existing week looks at the normal zoom, which nobody asked for.

**Test.** `test_ui` paints a one-hour block with a long name in a 60 px
wide grid: at zoom 1.0 the name's ink stays inside the first line; at zoom
2.0 it reaches further down the block.

### Built (2026-12-11)

PZ-5: `AgendaWidget::setTwoFingersOnCalendar(bool)`; `CalendarPinch`
gained `twoFingersDown()` and `fewerThanTwoFingers()`, ends on a watched
grid's `Hide` or `destroyed`, and logs to `ticktimer.pinch`. PZ-6: two
`drawFlowedText` calls in `AgendaWidget::paintEvent`, behind
`zoom() > 1.0 && detail == Full`.

Measured in `test_ui`, both phone shells: after a 700 ms rest the pinch
goes from zoom 1.0 to 1.65 (row 44 to 72 px) and lifts nothing; a long
name's ink spans 13 pixel rows at zoom 1.0 and 57 at zoom 2.0. In the
WebAssembly build (Chromium, emulated touch): two fingers rested 0.8 s on
two blocks in two columns, then spread; the week zoomed and "Coding",
"Gym" and "Walk" were readable where zoom 1.0 shows "C...", "G...".

Seen there and left: in a 44 px column the wrapped time line shows the
start time on three short lines ("11:", "00", "AM") and the end time is
cut. More than "1..." and less than good.

Still not done on a real phone: all of it.
