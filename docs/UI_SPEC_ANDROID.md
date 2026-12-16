# UI specification — the Android shell

**Status: PROPOSED 2026-12-10. Nothing here is built.** Read `UI_SPEC.md`
first: the habit loop, progress and notification rules there apply here.
Class: `AndroidShell` (`design-addendum-shells.md`, SH-2).

**The one idea.** TickTimer is a *plan versus actual* tracker. So the Android
shell shows exactly that, and nothing else, on its first screen: **two tracks
and one button.**

![The Android Today screen, idle and tracking](../diagrams/ui_android_today.svg)

*Source: `diagrams/ui_android_today.puml`. A coloured mockup is
`prototypes/android-shell.html`; a picture of it is
`docs/screenshots/android-shell-mockup.png`.*

---

## 1. The two-track day

| Id | Requirement | Phase |
|---|---|---|
| **A1** | Today is one timeline with two columns: **Plan** on the left, **Actual** on the right | P1 |
| **A2** | The Actual column fills in as time is tracked. Focus, break and distracted time keep their colours | P1 |
| **A3** | A planned block with nothing beside it is simply empty on the right. No red, no warning | P1 |
| **A4** | The now-line crosses both columns | P1 |
| **A5** | Tap a block: it opens as a bottom sheet, not a full-screen dialog | P1 |

*Why.* The app's core idea is the gap between the plan and the day. Today the
phone shows the plan and hides the actual inside a review page. Side by side,
the gap is visible at a glance and needs no words.

*What it reuses.* `AgendaWidget` already paints planned blocks and reads
segments for the live badge. The second column is the same data, drawn beside
instead of on top.

## 2. The Focus button

![The Focus button's four faces](../diagrams/ui_android_focus_button.svg)

*Source: `diagrams/ui_android_focus_button.puml`.*

| Id | Requirement | Phase |
|---|---|---|
| **A6** | One large button sits above the bottom bar on every page | P1 |
| **A7** | No block under the clock: it reads **+ New** | P1 |
| **A8** | A block is live: it reads **Start** and the block's name | P1 |
| **A9** | Tracking: it **is the timer**. A ring drains around it and the time left is its label. Tap to pause | P1 |
| **A10** | Long-press, in any state: a small menu with Task, Block, Focus | P1 |
| **A11** | When the block ends the ring closes once, the button returns to + New, and one summary line appears (C4) | P1 |

*Why one button.* Today the phone has three controls for this: the Now card's
Start, the tracking pill, and the capture +. That is three places to look.
The research the owner commissioned reports that emphasis on one key action
helps people find it up to four times faster. The button's face *is* the
habit loop: cue, start, stay, finish.

*What it replaces.* The capture + (`m_captureFab`), the tracking pill, and
the Now card's button. The Now card's text line stays as the first row of the
timeline.

*The rule stays in the core.* Which face to show is one question to
`CorePort`. "May this block be tracked now?" is still answered only by
`TrackerService::canTrackNow()`.

## 3. Navigation that adapts

| Width | Navigation | Tabs |
|---|---|---|
| under 600 dp | bottom bar | Today, Tasks, Review, More |
| 600 to 839 dp | rail on the left | the same four, plus Assistant |
| 840 dp and up | rail with labels, and Today gains a third column: the open block | all pages |

| Id | Requirement | Phase |
|---|---|---|
| **A12** | The widths above use the existing `responsive::modeFor()` breakpoints (600, 840) | P1 |
| **A13** | Four tabs, one word each. Everything else is under More | P1 |
| **A14** | Back closes the top surface, with the predictive-back animation Android 16 expects | P2 |
| **A15** | Every touch target is at least 48 dp (the existing gate in `test_ui`) | P1 |

*Tablets.* Shells SH-1 gives an Android tablet this shell. A12 is what makes
that a good answer: at tablet width the shell is a rail and three columns,
not a stretched phone.

## 4. Outside the app (needs Kotlin)

| Id | Requirement | Phase |
|---|---|---|
| **A16** | The running timer is an ongoing notification with Pause and Stop. On Android 16 and later it is a **Live Update** with the countdown in the status bar | P2 |
| **A17** | The end of a timer is scheduled with `setAlarmClock()`. The app never asks to skip battery optimisation | P2 |
| **A18** | A home-screen widget, **Next up**: the next block and a Start button | P2 |
| **A19** | The app offers to pin that widget once, after the first finished session. Never again if declined | P2 |
| **A20** | A Quick Settings tile, **Start focus** | P2 |
| **A21** | Long-press the app icon: New task, New block, Start focus, Today | P2 |
| **A22** | One notification channel per kind (C18) | P2 |

*Where this code goes.* Kotlin under `android/`, reached from `AndroidShell`
only. The existing `AndroidNotifier` and `AlarmService` schedule are the
pattern: C++ derives the facts, the OS holds the schedule.

## 5. Not on Android

| Not this | Why |
|---|---|
| Ads or tips in notifications | Play policy, and C19 |
| `USE_EXACT_ALARM` without declaring it | Play reviews it; A17 avoids the need |
| The old Back handling | A14 |
| A permission prompt at first launch | C14 |

## 6. Order to build

| Step | Requirements | Depends on |
|---|---|---|
| 1 | A6 to A11 (the Focus button) | shells S2, S4 |
| 2 | A1 to A5 (two tracks, block sheet) | shells S4 |
| 3 | A12, A13 (adaptive navigation) | shells S6 |
| 4 | A16, A17, A22 (timer notification) | shells S7 |
| 5 | A18 to A21 (widget, tile, shortcuts) | step 4 |
| 6 | A14 (predictive back) | shells S7, a Qt version that supports it |

## 7. Not verified

Whether Qt Widgets can take part in Android's predictive-back animation
(A14), and how a Live Update is posted from a Qt app (A16), were not checked
against the Qt documentation. Each is checked when its step is written up.

## 8. Reserved time (added 2026-12-14)

Shared rules: `UI_SPEC.md` section 8 (C20 to C31).

| Id | Requirement | Phase |
|---|---|---|
| **A23** | Hold an empty slot: the picker opens with the Block / Reserved switch (C20). Tap the shading: the surface (C24) is a bottom sheet, like a block (A5) | P1 |
| **A24** | In the two-track day (A1) the shading crosses both columns. The Actual column stays empty beside it: no red, no warning (A3) | P1 |
| **A25** | In a week column, which is too narrow for a name, the shading shows its tint and the count (C26) only. The name is in the day view and in the sheet | P1 |
| **A26** | Linking from the task: **Find time**, then tap the shading. The shading is lit like the free runs. There is no drag to link on a phone, because a drag belongs to the scroll | P1 |
| **A27** | Every row and action in the sheet is at least 48 dp (A15) | P1 |

Build with step 2 of section 6 (the block sheet).

## 9. The plan pop-up, redrawn (added 2026-12-14)

**BUILT 2026-12-14** (A31 is the open one: the device pass). Shared rules: `UI_SPEC.md` section 9 (C32 to C49). This
replaces the look in A23.

| Id | Requirement | Phase |
|---|---|---|
| **A28** | The pop-up is a bottom sheet (C33). The tab bar is covered by it; the status bar and the top of the calendar are not | P1 |
| **A29** | The Back key closes the sheet. An hour is typed on the pad in the sheet (C38), so there is no keyboard for Back to close first | P1 |
| **A38** | With the keyboard open over the plan sheet, the matches of what is typed are seen without scrolling (C47). Checked on the device | P1 |
| **A39** | **The keyboard makes the app shorter; it does not slide it up** (added 2026-12-16). The manifest says so (`adjustResize`). Left unsaid, Qt asks Android to slide the window until the typing line is just above the keys, and everything under that line is hidden with no way to scroll to it: the chips, Plan it, Save. A sheet that is told its real room can place itself in it (C47) | P1 |
| **A40** | **A pop-up opens after the keyboard has closed, never while it is closing** (added 2026-12-16). A new pop-up is a new window, and Qt must ask Android's main thread for it. While the keyboard closes, that thread is itself waiting for Qt. Qt sees the deadlock and ends the app ("Failed to acquire deadlock protector"). It happened on All, tapped with the keyboard open. The wait is about a quarter of a second, and only when the keyboard was up | P0 |
| **A41** | A40 holds for **every** window a form can open, not only pop-ups: a long-press menu, a drop-down list, a date's calendar, and quick capture. A second tap during the wait opens nothing more. Nothing may open a window **while** text is typed, so on a phone "Link a task" (C24) is a button that opens the full list of tasks, not a field with a list of suggestions (added 2026-12-16) | P0 |
| **A42** | A full-screen form that is taller than the room above the keyboard slides up, only as far as the field being typed in needs, and comes back when the keyboard closes. A39 took away Android's own slide, and a form that does not scroll then hid its lower fields behind the keys (added 2026-12-16) | P0 |
| **A43** | Back with a menu or a drop-down list open closes that list and nothing else: the form under it stays, with what was typed. The next Back closes the form. Both halves of the key, the press and the release, are taken, because Qt closes the app's window on a release that nobody took (added 2026-12-16) | P0 |
| **A30** | Every tile, chip, day button and row is a 48 dp target (A15). The hours digits are 28 sp | P1 |
| **A31** | The sheet is checked on the device before it is called done, in both fonts (the width gate runs with DejaVu Sans) | P1 |

## 10. Every pop-up in the sheet style (added 2026-12-16)

**AGREED 2026-12-16; built so far: the Planned block, the three shared
sheets and the block's menu.** Shared rules: `UI_SPEC.md` section 10
(C51 to C75).

| Id | Requirement | Phase |
|---|---|---|
| **A32** | The Back key closes the top surface only: the action sheet, then the sheet under it. On the Planned block, Back from "More" returns to the sheet, which stays open under it; from a sheet or a list opened on "More", Back returns to "More" | P1 |
| **A33** | Every row, chip and quiet button in a sheet is a 48 dp target (A15); an action row is 56 | P1 |
| **A35** | A double tap or a two-finger tap on a block opens its action sheet (C68). A tap on the dimmed page, or the Back key, closes it and does nothing else | P1 |
| **A36** | Two quick taps on Delete, in the block's menu and on the Planned block, leave the question on the screen and the block in place (C57). Checked on the device | P1 |
| **A37** | The shade (C75) covers the whole app behind a pop-up, its header and its tab bar, and is gone when the pop-up is. Android's own two bars are not the app's to shade. After a tap on the shade the Back key still closes the pop-up. Checked on the device | P1 |
| **A34** | The Description field scrolls under a finger while the sheet stays still (C62). Checked on the device | P1 |
