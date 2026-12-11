# Design addendum: pinch to zoom the calendar, hold the date to come home

**Status: PROPOSED 2026-12-11, written before the code.** Two touch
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
