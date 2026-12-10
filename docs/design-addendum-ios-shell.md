# Design addendum: the iPhone chrome (`IosShell`, first slice)

**Status: IS-1 to IS-5 BUILT 2026-12-10 (see "Built" at the end); written before the code.** Builds step 3 of
`UI_SPEC_IOS.md` section 8: requirements **I3**, **I7** (chevron) and the
"no floating +" rule of its section 7, in the current Qt shell.

Scope: `IosShell`, one new widget (`IosTabBar`), `web/index.html`. No shared
page, no other shell, nothing removed from `CorePort`.

---

## 0. What this slice can and cannot do

![The iPhone chrome, before and after](../diagrams/ui_ios_chrome.svg)

*Source: `diagrams/ui_ios_chrome.puml`.*

| It changes | It does not change |
|---|---|
| where things are: tabs, title, Add, Back | how scrolling feels (still Qt's) |
| what they are called: four one-word tabs | the font (still DejaVu Sans) |
| sizes and lines: 44 pt bar, 49 pt tab bar, hairlines | text selection, VoiceOver, haptics |

The right column is requirement **I2**'s hard half. It needs Safari to draw
the screen, which is option B: `design-addendum-ios-web-shell.md`.

## IS-1 · Four labelled tabs

*Choice.* A new `IosTabBar` replaces `MobileNavBar` on this shell.

| Tab | Opens | How |
|---|---|---|
| **Today** | the planner, day view, on today | `showPage(0)`, then the page's `setMode(0)` and `goToToday()` |
| **Calendar** | the planner, week view | `showPage(0)`, then `setMode(1)` |
| **Focus** | the Pomodoro page (4) | hidden when the Pomodoro feature is off |
| **Tasks** | Upcoming (1) | |

Each tab is an icon over a 10 pt label. Selected is the app's green; the
rest are grey. A one-pixel line sits on top. The bar is 49 pt high, plus the
phone's bottom safe area (IS-5).

*Why.* The spec asks for these four words (I3). Labels are also UX-12's
finding: both Apple's and Google's guidelines label tab bars.

*Two tabs, one page.* The planner is one widget with a day and a week mode.
`IosShell` remembers which of the two tabs was tapped last and lights that
one. **Limit, named:** if the person changes the mode with the page's own
button, the lit tab does not follow.

*Today also fixes B14.* A phone user who stepped away from today had no way
back but tapping the arrows. The Today tab is that way back.

*How the page is driven.* `setMode` and `goToToday` are private slots of
`PlannerPage`. `IosShell` invokes them by name (`QMetaObject::invokeMethod`),
so `PlannerPage` is not edited. A missing slot would print a Qt warning and do
nothing; a test pins both names. When the S5 work is done they should become
public and this note goes.

*Where the other pages went.* Life areas and the Assistant lose their tabs.
They open from the avatar menu, beside Special days and Archive, as pushed
pages with a chevron back.

*Alternatives rejected.*
- **A fifth "More" tab.** iOS allows it; the spec asks for four, and the
  avatar menu already holds two pushed pages.
- **Adding labels to `MobileNavBar`.** That is Android's bar too; this slice
  may not change another shell.
- **A new Today screen** (the grouped list in the spec's wireframe). It needs
  "focus so far" from the core (`Progress.h`, not built) and it is the first
  screen option B would draw. Not built twice.

## IS-2 · The top bar names the page

*Choice.* The bar reads, left to right: **‹** (only on a pushed page), the
**page's title** in bold where "TickTimer" stood, the page's own action
("Glance"), **+**, the avatar.

| Page | Title |
|---|---|
| planner, Today tab | Today |
| planner, Calendar tab | Calendar |
| Upcoming | Tasks |
| Pomodoro | Focus |
| Life areas, Assistant, Special days, Archive | their own names |

*Why.* An iPhone screen is titled with where you are. The brand is on the
Home Screen icon.

*How.* `Shell` builds the brand label; `IosShell` finds it by its object
name and sets its text in `pageChanged()`. No edit to `Shell.cpp`.

## IS-3 · Add lives in the top bar; no floating +

*Choice.* `IosShell` builds no capture button over the pages. A **+** in the
top bar opens the same quick-add (`openCapture()`), on every page.

*Why.* `UI_SPEC_IOS.md` section 7: a floating + is an Android pattern. It
also covered the bottom-right block of the day (visible in every screenshot
of the performance addendum).

*Consequence.* The Undo bar no longer needs to clear a button:
`bottomRightClearance()` is 0.

## IS-4 · Back

*Choice.* The chevron becomes a plain green **‹** with no grey disc, at the
left edge, 44 pt square. It calls `NavStack::app().back()` as before.

*Not built: an edge swipe of our own.* In Safari the browser's edge swipe
already pops history and `WebNav` turns that into Back. Whether Home Screen
mode gives the same swipe is the spec's open question. A second recogniser
in the page could fire together with Safari's and go back twice. It waits
for one reading on a phone (`QA_CHECKLIST.md`).

## IS-5 · The page stops fighting the finger

*Choice.* Four lines of CSS on the canvas container in `web/index.html`
(UX-11 step 4), and one number passed to Qt.

| Change | What it stops |
|---|---|
| `touch-action: none` | Safari starting its own pan or double-tap zoom on a drag |
| `-webkit-user-select: none`, `-webkit-touch-callout: none` | the text-selection loupe and the callout menu on a long press |
| `-webkit-tap-highlight-color: transparent` | the grey flash on every tap |
| `TICKTIMER_SAFE_BOTTOM` = the CSS `env(safe-area-inset-bottom)`, in px | the tab labels sitting under the Home bar. `IosTabBar` adds that much empty height below its tabs |

*Why an environment variable.* It is how this page already hands Qt the
server address and the probe switch; `IosShell` reads it once.

## IS-6 · The mini timer bar (I4): what exists

`TrackingPill` (UX-4) already sits between the pages and the tab bar while
tracking, on every page but the planner, where the Now card says the same.
I4 also asks for **pause** and **tap to open the block**. Both are changes to
`TrackingPill`, a shared widget. **Not in this slice**; recorded as owed.

## Tests

In `tests/test_ui.cpp`, appended at the end (a shared file: named here
because the S5 work edits it too):

| Test | Pins |
|---|---|
| the iPhone shell has four labelled tabs | Today, Calendar, Focus, Tasks, in order |
| Today and Calendar drive one page | page 0 both times; the lit tab differs; the slot names exist |
| the title follows the page | "Tasks" on Upcoming, "Focus" on Pomodoro |
| no floating + | no `captureFab`; a `navAdd` button exists |
| Focus hides with its feature | the tab is gone when Pomodoro is off |

And the harness: screenshots of each tab, and the scroll numbers must not
get worse.

## Files

| File | Change |
|---|---|
| `include/IosTabBar.h`, `src/IosTabBar.cpp` | new |
| `include/IosShell.h`, `src/IosShell.cpp` | overrides `buildChrome`, `pageChanged`, `featuresChanged` |
| `CMakeLists.txt` | two lines in `UI_SOURCES` (shared file, smallest possible edit) |
| `web/index.html` | IS-5 |
| `tests/test_ui.cpp` | five tests added; two older assertions now accept `IosTabBar` |
| `tools/webperf/exp.js`, `measure.js` | tap positions for four tabs; `exp.js` also measures the week view |

## Built (2026-12-10)

Status: **IS-1 to IS-5 built**, on the emulated phone only. IS-6 unchanged.

| Check | Result |
|---|---|
| all 7 ctest entries, native, offscreen | pass |
| `test_ui` | 183 pass (178 before, plus the 5 above) |
| `shell_includes` | pass: `IosShell` includes no core-owned header |
| WASM build on the stock kit | builds, signs in, all four tabs open |
| `?safe=34` | the bar grows to 83 px; labels sit above the inset |

Scroll cost, same flick script, emulated 390 x 844 at ratio 2 (CPU ms per
frame; the budget is 16.7):

| Screen | Before this slice | After | |
|---|---|---|---|
| Today (day view) | 8.0 to 8.2 | 8.6 to 9.5 | about 1 ms more |
| Tasks | 13.3 | 14.1 to 14.6 | about 1 ms more |
| Calendar (week view) | not measured | **20.1 to 21.1** | over budget |

**The 1 ms is not explained.** This branch also merged `shells-s4` between
the two measurements, so the chrome and the merge are not separated. The
acceptance line "must not get worse" is therefore **not met**, by a small
amount; it is stated here and not rounded away.

**The week view is the new finding.** The Calendar tab puts it one tap
away, and it costs more per frame than any screen measured so far. It is
`AgendaWidget` (shared; see the performance addendum, section 5). Queued as
a backlog line, not fixed here.

### Deviations from the plan above

| Planned | Built | Why |
|---|---|---|
| avatar 34 pt | 48 px circle | `touch::sizeFor` lifts every target to the app's 48 minimum; the radius is now computed from the real height |
| tests "appended at the end" | placed after the shell factory test | they belong with the other shell tests |
| nothing about `?safe` | `?safe=N` URL switch | the only way to see the inset without an iPhone |
| harness untouched | `tools/webperf` tap positions changed | the old positions were for five tabs; one of them now hit Calendar |

### Seen in the screenshots, owned by shared pages (not changed)

- The planner still draws its own "‹ Today ›" row under a top bar that
  already says "Today". The row is `PlannerPage`'s.
- The header action ("Glance", "Special days") is a text button from
  `Shell`. It reads as a second title next to the page title.
- The avatar menu is a desktop-sized `QMenu`: rows about 23 px high, under
  Apple's 44 pt. An iPhone would show a sheet.

### Not verified

- Anything on a real iPhone: the four CSS rules of IS-5, the measured
  `env(safe-area-inset-bottom)`, and typing after `user-select: none`
  (inputs are exempted in the CSS for that reason, untested on iOS).
- `tools/build-wasm.bat` on Windows with the two new source files.
