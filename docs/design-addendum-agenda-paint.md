# Design addendum: what one calendar frame paints (`AgendaWidget`)

**Status: BUILT 2026-12-10 (see "Built" at the end); written before the code.** Answers backlog
**B16**: flicking the week view costs 20 to 21 ms a frame on the iPhone
build; the budget is 16.7 ms. The owner asked for the fix on 2026-12-10,
for the week view and the month view.

Scope: `AgendaWidget` (a **shared** file: the day view and the week view of
every shell draw through it) and one new helper, `RoundTile`. No page, no
shell, no domain file. What a block looks like does not change.

---

## 1. Measured first

Emulated iPhone (390 x 844, render ratio 2), the 735-block test planner,
twelve flicks, a build linked with function names. 372 frames, 8 073 ms of
CPU: **21.7 ms a frame**.

| Where the frame goes | ms / frame | Share |
|---|---|---|
| `AgendaWidget::paintEvent`, seven columns | 13.9 | 64 % |
| - smooth rounded rectangles (`drawRoundedRect`) | 7.1 | 33 % |
| - - of which: the rasteriser's error exit (`longjmp`) | 2.3 | 11 % |
| - the widget's own floor fill | 4.2 | 19 % |
| - text | 1.5 | 7 % |
| - `eventsOn` + `slottingFor`, asked per block | 1.6 | 7 % |
| Background fills UNDER the columns (parents) | 1.9 | 9 % |
| Sending the picture to the browser (`putImageData`) | 1.0 | 5 % |
| The hour axis | 0.7 | 3 % |

Three things in that table are waste, not work:

1. **Each block is drawn as a curve, every frame.** A block is a rounded
   rectangle with a border, plus the same shape again clipped to a 5 px
   stripe, plus a rounded track and up to three rounded bar pieces: up to
   six curved paths per block. Qt's smooth-edge rasteriser handles each one
   separately, and on WebAssembly its internal `longjmp` is itself slow.
2. **The floor is filled twice.** The columns do not say they are opaque,
   so the parent fills under them and then they fill themselves.
3. **The day's layout is recomputed for every block.** `slottingFor` sorts
   the day's blocks and lays out the columns each time it is asked, and the
   paint asks twice per block.

### The month view

Measured the same way: **12 frames in twelve flicks, 141 ms of CPU in all.**
On a 390 x 844 phone the month fits the screen, so a flick scrolls nothing.
It is also not `AgendaWidget`: it is `MonthReviewPage`. **There is no month
scroll cost to fix.** One thing was seen there and is queued, not fixed:
the caption under the grid is one unwrapped label, so the page pans
sideways (the trap in CLAUDE.md, "an unwrapped QLabel").

---

## 2. The four changes

![A block drawn from a tile](../diagrams/agenda_block_tile.svg)

### AP-1: corners from a cached tile, the middle from plain fills

**Choice.** A new helper, `roundtile::draw()`, paints a rounded rectangle
(fill, optional 1 px border, optional left stripe) like this:

| Piece | How | Cost |
|---|---|---|
| 4 corners | copied from a small picture drawn ONCE per colour | 4 small copies |
| 4 edges | thin plain fills in the picture's edge colours (first built as a stretched slice; see "Built") | fast path |
| the stripe between the left corners | one plain fill | fast path |
| the middle | plain fills in the fill colour | fast path |

The small picture (the "tile") is drawn with the **same Qt calls the block
uses today**, so the corners are the same pixels. It is cached by colours,
radius, stripe width and device pixel ratio.

**Why.** The curve is the cost, and a curve only exists in the corners.
Plain rectangle fills are Qt's fastest path (section 1 of the performance
addendum).

**Guards.** The helper falls back to today's direct drawing when
- the device pixel ratio is not a whole number (Android's 2.81, a desktop
  at 125 %): pieces cut at fractions of a pixel would leave seams;
- the rectangle is too small to hold four corners;
- the painter is faded (`opacity < 1`, a carried or moved-away block): the
  overlapping pieces would show through each other.

**Alternative rejected: cache each whole block as a picture.** One copy per
block, but a day-view block is about half a megabyte at ratio 2, and
copying a picture with transparency is the slow path that a plain fill
avoids.

**Alternative rejected: drop the rounding, or the smoothing.** It would
change how every shell looks to speed up one.

### AP-2: the column says it is opaque

**Choice.** `AgendaWidget` sets `WA_OpaquePaintEvent`. It already fills
every pixel it owns as its first act (the comment there explains why).

**Why.** Qt then skips the parent's fill under it. One fill, not two.

### AP-3: one layout per paint

**Choice.** `paintEvent` reads `eventsOn(m_date)` once and
`daylay::columns()` once, and passes each block's column to `spanRect`.
`slottingFor` and `eventRect` stay as they are for the hit tests, which ask
once per tap.

**Why.** Same answers, asked once.

### AP-4: paint only what is dirty

**Choice.** `paintEvent` takes the event's rectangle: the floor fill is
limited to it, and grid lines and blocks that do not touch it are skipped.

**Why.** The column is 18 hours tall and the screen shows about six. Qt
clips the rest away, but only after the path was built.

**Not chosen: scrolling by moving pixels.** The largest remaining cost
would be the fill of the whole visible area on every frame; a real scroll
moves the old picture and paints only the new strip. Qt for WebAssembly's
backing store has no scroll, so that is a change to Qt, not to this file.

---

## 3. Acceptance

| Check | How |
|---|---|
| Week view flick under **16.7 ms a frame** | `tools/webperf/exp.js`, emulated phone, ratio 2 |
| Day view and task list do not get slower | same script |
| A tiled block equals a directly drawn block | new test: both drawn into images at ratio 1 and 2, compared pixel by pixel |
| The fallbacks are taken | same test at ratio 1.5 and for a too-small rectangle |
| All seven ctest entries pass | native, offscreen |

A real iPhone is not available; the numbers are before/after on the same
emulated phone, as in the performance addendum.

## 4. Files

| File | Change |
|---|---|
| `include/RoundTile.h`, `src/RoundTile.cpp` | new |
| `src/AgendaWidget.cpp` | AP-1 to AP-4, inside `paintEvent` and the constructor |
| `CMakeLists.txt` | two lines in `UI_SOURCES` |
| `tests/test_ui.cpp` | the pixel tests |
| `tools/webperf/exp.js` | already measures the week view |

`AgendaWidget.cpp` is also being changed by the S5 work on `shells-s4`.
The edit is kept inside `paintEvent` and one constructor line so that a
merge has one place to look.

---

## 5. Built (2026-12-10)

Same emulated phone, same flick script (`tools/webperf/exp.js`), three runs
after. CPU ms per frame; the budget is 16.7.

| Screen | Before | After | |
|---|---|---|---|
| Calendar (week view) | 20.1 to 21.1 | **11.4 to 13.4** | under budget |
| Today (day view) | 8.6 to 9.5 | **5.7 to 6.9** | also `AgendaWidget` |
| Tasks | 14.1 to 14.6 | 12.3 to 13.9 | not touched; shows the run-to-run noise |

The profiled twelve-flick run: 8 073 ms of CPU before, 4 889 ms after
(39 % less).

| Check | Result |
|---|---|
| all 7 ctest entries, native, offscreen | pass |
| `test_ui` | 186 pass (183 before, plus the 3 below) |
| a tiled block equals a direct block, ratios 1, 2, 3 | worst channel difference 1 of 255 |
| screenshots of Today and Calendar, before and after | no pixel differs by more than 1 of 255 |

Tests added: `aTiledBlockEqualsADirectlyDrawnBlock`,
`theTileStepsAsideWhereItCouldDiffer`,
`aPartOfTheCalendarPaintsLikeTheWhole` (AP-2 and AP-4: a part painted alone
equals that part of the whole, and no pixel is left unpainted).

### Two things the plan did not know

**1. With smoothing on, a plain fill is not plain.** The first build of
AP-1 measured 14.3 to 15.8 ms: better, but the profile showed every
`fillRect` and every corner copy going through Qt's line rasteriser.
The cause is the painter's `Antialiasing` hint: Qt's raster engine takes
its fast rectangle road only with the hint off. So:

- `paintEvent` now fills the floor BEFORE it turns smoothing on;
- `roundtile::draw` turns it off for its pieces (all on whole device
  pixels, so no pixel changes) and back on after.

This one was a tenth of the frame by itself, and it applies to any custom
widget in the app that fills rectangles under a smoothing painter.

**2. A stretched picture is the slow road too.** The edges were first the
tile's 1 px slice, stretched. They are now thin plain fills, one per device
row, in colours read from the tile once. Same pixels; 13.8 to 15.2 became
11.4 to 13.4.

Also found by the pixel test: `QPainter::drawPixmap`'s source rectangle is
in the picture's own pixels, not the painter's units. At ratio 1 the two
agree, at ratio 2 every corner came from the wrong place.

### What is left in a week frame (after)

| Where | Share |
|---|---|
| `AgendaWidget::paintEvent` | 54 % |
| - its floor fill | about 20 % |
| - `roundtile::draw` (was `drawRoundedRect`, 33 %) | 16 % |
| - text, of which eliding is half | 8 % |
| Qt clearing the dirty area before painting (`beginPaint`) | 15 % |
| `putImageData` | 7 % |

The floor fill and Qt's clear are the same pixels filled twice, and both
are whole-screen costs that only a pixel-moving scroll would remove (see
"Not chosen" in AP-4). Eliding each block's title every frame is the next
cheap thing; it is not done here.

### Not verified

- A real iPhone. These are emulated-phone numbers; the phone's own
  `?probe` HUD is the check (`docs/QA_CHECKLIST.md`).
- Android and a fractional-ratio desktop take the fallback (pinned by the
  guard test), so they draw as before and gain only AP-2 to AP-4 and the
  floor-fill order. Not measured there.
- A desktop at ratio 1 or 2 DOES take the tile. The pixel test covers the
  block; nobody has looked at a real desktop window.
