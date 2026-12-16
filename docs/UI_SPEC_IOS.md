# UI specification — the iPhone shell

**Status: PROPOSED 2026-12-10. Nothing here is built.** Read `UI_SPEC.md`
first: the habit loop, progress and notification rules there apply here.
Class: `IosShell` (`design-addendum-shells.md`, SH-2).

**The request, in the owner's words:** *"The biggest complaints from the ios
user is that the app was very laggy and did not feel like an ios apps."*

Those two complaints are requirements **I1** and **I2**. Everything else in
this file ranks below them.

---

## 1. Why it lags today

The iPhone app is the WebAssembly build: the desktop's C++ and Qt Widgets,
compiled to run inside Safari. Five facts from the code and `docs/WEB.md`:

| # | Cause | Evidence | Size of it |
|---|---|---|---|
| 1 | **Every pixel is drawn by Qt's software painter into one canvas.** Safari's own fast drawing is not used | `WEB.md`, "Known limits" | at 3 device pixels per point, one full-window frame is about 3 million pixels painted and about 11.8 MB copied (UX-11) |
| 2 | **All of it runs on the browser's one main thread.** While C++ works, no frame can be shown and no touch is read | the single-threaded kit; UX-11 | a long C++ call *is* a frozen screen |
| 3 | **The Qt kit is built with asyncify** (it rewinds the C++ stack by hand) | `WEB.md`, "THE QT KIT" | Emscripten prices it at roughly half again in size and speed; the download grew from 5.8 to 8.1 MB |
| 4 | **Start-up downloads and compiles 8.1 to 8.5 MB.** No service worker, so every launch asks the server | `WEB.md`, "Status" and "Known limits" | 23.3 MB once unpacked |
| 5 | **Scrolling is imitated.** `QScroller` moves the content; it is not Safari's scroll | 6 source files use `QScroller` | each scroll frame is cause 1 again |

**Measured 2026-12-10, in an emulated phone, not on an iPhone**
(`design-addendum-ios-performance.md`). Cause 1 dominates: about 50% of a
scroll frame is plain rectangle fills and 7 to 14% is the whole-window copy.
Everything that is not painting is under 5%. The task list costs 27 ms of CPU
per frame against a 16.7 ms budget. Rendering at ratio 2 instead of 3 halves
it. Cause 3 is gone from the build: the stock kit (no asyncify) runs the app.
No number has been recorded on a real iPhone yet (`BACKLOG.md` B11).

## 2. Why it does not feel like iOS

| What an iPhone user expects | Today | Can the current build reach it? |
|---|---|---|
| Scroll with momentum and a bounce at the end | imitated, no bounce | **no**: it is not Safari's scroll |
| Swipe from the left edge to go back | history is wired (`WebNav`, UX-3) | **partly**: must be checked in Home Screen mode |
| A tab bar with a blurred, translucent background | a painted bar | **partly**: the bar yes, live blur no |
| Sheets that slide up, stop half-way, and drag down to close | full-screen dialogs | **partly**: can be painted, costs frames (cause 1) |
| The system font, and text that follows the user's size setting | DejaVu Sans, fixed | **no**: Qt draws its own bundled font |
| The system keyboard, selection handles, autocorrect | Qt's input bridge | **partly**, and not ours to fix (`WEB.md`) |
| A light tap on success (haptics) | none | **no**: Safari gives web pages no haptics |
| Content clear of the notch and the home bar | handled (`viewport-fit=cover`) | **yes** |
| VoiceOver can read the screen | a canvas is one silent picture | **no** |
| Timer on the Lock Screen and Dynamic Island | none | **no**: needs a native app |
| Reminders while the app is closed | none | **partly**: Web Push works for Home Screen apps since iOS 16.4, with a service worker |

**The plain answer.** Tuning the current build can make it *faster*. It
cannot make it *feel like iOS*, because Qt Widgets paints its own controls
into a picture. Five rows above are "no" for that single reason.

## 3. The top two requirements

| Id | Requirement |
|---|---|
| **I1** | **It is not laggy.** It meets every number in the table below on the reference phone |
| **I2** | **It feels like an iPhone app.** Scrolling, back, sheets, text and the tab bar behave the way the table in section 2 says a user expects |

**I1, as numbers.** Measured with the `?probe` HUD on the oldest iPhone a
tester owns (named in `QA_CHECKLIST.md` with the reading), in Home Screen
mode:

| Measure | Target | HUD line |
|---|---|---|
| Warm start to the first frame | 2.0 s or less | `startup`, `first-contentful-paint` |
| Cold start (nothing cached) on Wi-Fi | 5.0 s or less | `startup` |
| Scrolling the day, 95th-percentile frame gap | 20 ms or less | `frames` p95 |
| Frame gaps over 50 ms during one flick | 0 | `frames` count |
| Tap to visible response | 100 ms or less | `frames` max after a tap |
| Switching tabs | 150 ms or less | `frames` max |

These are targets, not measurements. The first job is to record today's
numbers beside them.

## 4. Four ways to get there

![Four ways to build the iPhone shell](../diagrams/ui_ios_options.svg)

*Source: `diagrams/ui_ios_options.puml`.*

| | Option | Meets I1? | Meets I2? | Needs |
|---|---|---|---|---|
| **A** | Tune today's Qt canvas: measure, drop asyncify, cache, paint less (UX-11) | partly | **no** | nothing new |
| **B** | A web shell: screens in HTML and CSS, drawn by Safari, over the C++ core compiled to WebAssembly without Qt Widgets | **yes**, expected | mostly: no haptics, no Lock Screen | a JavaScript bridge to `CorePort` |
| **C** | A Qt Quick app from the App Store | yes | mostly | a Mac, Xcode, an Apple developer account |
| **D** | A Swift shell over the C++ core | yes | **yes**, fully | the same, plus Swift |

**Recommended: A now, then B.**

- **A** is already planned and cheap. It gives the first real numbers.
- **B** is the only option that reaches I2 without a Mac. Safari does the
  scrolling, the text, the keyboard and the accessibility, because the
  screens are real web elements.
- **B keeps one implementation of every rule.** `WEB.md` rejected "a normal
  web app" because JavaScript would have to re-implement `AppData`. Here it
  does not: the core stays C++, and only the glass is HTML. This is what the
  shell contract (SH-4) is for.
- **C and D** are P3: they wait for a Mac. D is the only way to the Lock
  Screen and Dynamic Island.

**What B changes in the shells plan, to be decided before it is built.**
`IosShell` would no longer be a `QMainWindow`. It would be a web page that
calls `CorePort`. That decision gets its own addendum. Slices S1 to S8 do not
depend on it.

## 5. The screen

![The iPhone Today screen and a block sheet](../diagrams/ui_ios_today.svg)

*Source: `diagrams/ui_ios_today.puml`.*

| Id | Requirement | Phase |
|---|---|---|
| **I3** | A tab bar with four one-word tabs: Today, Calendar, Focus, Tasks | P1 |
| **I4** | A mini timer bar above the tab bar while tracking: block, time left, pause. Tap it to open the block | P1 |
| **I5** | Large title at the top that shrinks on scroll | P2 (option B) |
| **I6** | A block opens as a sheet with a half-way stop; drag down or swipe from the edge to close | P2 (option B) |
| **I7** | Back is a left-edge swipe everywhere, and a chevron at top left | P1 chevron (UX-3); swipe to verify |
| **I8** | System font and the user's text size | P2 (option B) |
| **I9** | Nothing under the notch or the home bar | P1, done |
| **I10** | The app opens and shows the last day with no network (service worker) | P2 |
| **I11** | Reminders when closed, through Web Push, asked for in context (C14) | P2 |
| **I12** | A "hide titles" switch before anything appears on a lock screen | with I11 |

## 6. Later, with a Mac (P3)

| Id | Requirement |
|---|---|
| **I13** | Live Activity for the running timer: Lock Screen, Dynamic Island, one control (pause), time left |
| **I14** | Widgets: "Next up" with Start; today's tasks with checkboxes |
| **I15** | "Start focus" in Control Center and on the Action button; a Siri shortcut |
| **I16** | A success haptic when a block or task is finished |

## 7. Not on iPhone

| Not this | Why |
|---|---|
| Marketing pushes | App Review 4.5.4, and C19 |
| Every permission at first launch | App Review 5.1.1, and C14 |
| Upsells in widgets or Live Activities | Apple's guidelines, and C19 |
| A floating + button | an Android pattern; iOS puts Add in the top bar |

## 8. Order to build

| Step | What | Depends on |
|---|---|---|
| 1 | Record today's numbers with `?probe` (closes the measuring half of B11) | a tester's iPhone |
| 2 | Option A: stock kit without asyncify, caching, smaller repaints (UX-11 steps 2 to 5) | step 1 |
| 3 | I3, I4 in the current shell | shells S2 |
| 4 | Decide on option B, in its own addendum | shells S4 (the contract must exist) |
| 5 | Option B screens: Today first, then I5 to I8 | step 4 |
| 6 | I10, I11, I12 (offline, Web Push) | step 5 |
| 7 | I13 to I16 | a Mac |

## 9. Not verified

- No measurement on a real iPhone exists. Section 1 is an emulated phone
  (`design-addendum-ios-performance.md`, section 6 lists what is left).
- Whether the left-edge back swipe works in Home Screen mode on current iOS.
- That option B meets the I1 numbers: expected, because Safari draws web
  elements on the graphics chip, but unproven until a first screen is built
  and measured in step 5.

## 10. Reserved time (added 2026-12-14)

Shared rules: `UI_SPEC.md` section 8 (C20 to C31).

| Id | Requirement | Phase |
|---|---|---|
| **I17** | Hold an empty slot: the picker opens with the Block / Reserved switch (C20) | P1 |
| **I18** | Tap the shading: the surface (C24) is a sheet with a half-way stop (I6). In today's shell it is a fitted full-screen dialog with the chevron | P2 for the sheet (option B); P1 for the dialog |
| **I19** | In a week column the shading shows its tint and the count only, as on Android (A25) | P1 |
| **I20** | Linking from the task: Find time, then tap the shading. No drag to link | P1 |
| **I21** | Opening the surface pushes its history entry inside the same tap, so the back swipe closes it | P1 |

## 11. The plan pop-up, redrawn (added 2026-12-14)

**BUILT 2026-12-14** (not yet seen on an iPhone). Shared rules: `UI_SPEC.md` section 9 (C32 to C49). This
replaces the look in I17 and I18.

| Id | Requirement | Phase |
|---|---|---|
| **I22** | The pop-up is a bottom sheet (C33), in today's shell too. It has no title bar, so the web build draws no close mark of its own | P1 |
| **I23** | When the keyboard comes, the sheet is placed against the visible part of the page, not the whole page (the `visualViewport` rule) | P1 |
| **I25** | An hour is typed on the pad in the sheet (C38). The iPhone keyboard does not open for it, so the visible page does not shrink | P1 |
| **I24** | The history entry is pushed in the tap that opens the sheet (I21). Flipping the switch pushes nothing | P1 |

## 12. Every pop-up in the sheet style (added 2026-12-16)

**AGREED 2026-12-16; built so far: the Planned block, the three shared
sheets and the block's menu.** Shared rules: `UI_SPEC.md` section 10
(C51 to C68).

| Id | Requirement | Phase |
|---|---|---|
| **I26** | A sheet has no title bar, so the web build draws no close mark of its own (I22). The chevron closes the top surface only | P1 |
| **I28** | The action sheet is a surface like any other: the chevron closes it, and so does a tap on the dimmed page (C56, C68) | P1 |
| **I27** | Typing a Description raises the iPhone keyboard; the sheet is placed against the visible part of the page (I23) | P1 |
