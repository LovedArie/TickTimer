# UI specification — the desktop shell

**Status: PROPOSED 2026-12-10. Nothing here is built.** Read `UI_SPEC.md`
first: the habit loop, progress and notification rules there apply here.
Class: `DesktopShell` (`design-addendum-shells.md`, SH-2).

**The one idea.** Desktop wins on speed and visibility. Keep the timer in
view all day, and make capture instant from the keyboard.

![The desktop Today view](../diagrams/ui_desktop_today.svg)

*Source: `diagrams/ui_desktop_today.puml`.*

---

## 1. Layout

| Id | Requirement | Phase | Exists today? |
|---|---|---|---|
| **D1** | Three panes: sidebar, main, detail. No page is more than one click from the sidebar | P1 | sidebar yes (the rail); detail pane on two pages |
| **D2** | **Today** shows calendar and tasks side by side | P1 | no: they are separate pages |
| **D3** | The detail pane opens beside the list, never as a modal dialog | P1 | partly: `TaskDetailPanel`; blocks still open a dialog |
| **D4** | The sidebar folds (Ctrl+B) and the choice is remembered | P1 | yes |
| **D5** | A narrow window drops panes in order: detail first, then sidebar. It never turns into the phone shell | P1 | new rule (shells SH-1, SH-6) |

## 2. Timer in view

| Id | Requirement | Phase | Exists today? |
|---|---|---|---|
| **D6** | The tray icon shows the running timer and the next block | P1 | tray icon yes; no live text |
| **D7** | Tray menu: Pause, Open mini timer, Quick add, Hide | P1 | no menu |
| **D8** | A small always-on-top mini timer window | P1 | yes: `PomodoroMiniWindow` |
| **D9** | The tray timer and the mini window can each be switched off | P1 | new |

## 3. Keyboard first

| Id | Requirement | Phase | Exists today? |
|---|---|---|---|
| **D10** | **Command palette**, Ctrl+K: type to jump to a page, a task, a block, or run a command | P1 | no |
| **D11** | **?** shows every shortcut on one sheet | P1 | no |
| **D12** | Quick add in plain language ("Lunch Fri 1pm"), Ctrl+N | P1 | yes: `QuickCaptureOverlay`, `QuickAddParser` |
| **D13** | Quick add from **anywhere**, with a global hotkey, even when the window is hidden | P2 | no: needs a system hotkey per OS |
| **D14** | Every action reachable by keyboard; nothing needs the mouse | P1 | partly (UX-14) |

## 4. The day's rituals (C12, C13)

| Id | Requirement | Phase |
|---|---|---|
| **D15** | A **Plan my day** button on Today opens the morning plan in the main pane, not in a dialog | P1 |
| **D16** | A **Shut down** entry appears on Today after the last planned block | P1 |

## 5. Notifications

| Id | Requirement | Phase | Exists today? |
|---|---|---|---|
| **D17** | Reminders carry Start, Snooze, Done (C17) | P1 | the app's own toast has no buttons yet |
| **D18** | Reminders stay quiet while the OS is in Do Not Disturb or Focus | P2 | no: needs an OS query |
| **D19** | No pop-ups at login. Old reminders are cleared, not replayed | P1 | to verify |

## 6. Not on desktop

| Not this | Why |
|---|---|
| Bottom tab bar, a floating + button | phone patterns; the sidebar and Ctrl+N do those jobs |
| Full-screen dialogs | a desktop has room for a pane |
| Desktop widgets (Windows Widgets board) | P3, low evidence; the tray covers the same need |

## 7. Order to build

| Step | Requirements | Depends on |
|---|---|---|
| 1 | D6, D7, D9 (tray timer and menu) | shells S2 |
| 2 | D10, D11 (palette, shortcut sheet) | shells S4 |
| 3 | D2, D3 (Today side by side, block detail as a pane) | shells S4 |
| 4 | D15, D16 (rituals) | `UI_SPEC.md` C5 to C13 in the core |
| 5 | D13, D18 (global hotkey, Focus mode) | per-OS code |

## 8. Reserved time (added 2026-12-14)

Shared rules: `UI_SPEC.md` section 8 (C20 to C31).

| Id | Requirement | Phase | Exists today? |
|---|---|---|---|
| **D20** | The reserved-time surface (C24) opens in the detail pane, beside the calendar | P1 | no: a dialog until D3 is built |
| **D21** | Drag a task from the task list onto the shading to link it to that day. The shading lights up as a drop target | P1 | no: needs Today side by side (D2) |
| **D22** | Hover on the shading: name, hours, "2 of 3 tasks done" | P1 | no |
| **D23** | The switch in the picker (C20) is reached by Tab and changed by the arrow keys; the command palette has "Reserve time" (D10) | P1 | no |

Build with step 3 of section 7 (D2, D3). Until then C20 to C31 work through
the picker and a dialog.

## 9. The plan pop-up, redrawn (added 2026-12-14)

**BUILT 2026-12-14** (D24 and D25). Shared rules: `UI_SPEC.md` section 9 (C32 to C49).

| Id | Requirement | Phase | Exists today? |
|---|---|---|---|
| **D24** | The pop-up stays a dialog of its natural size, about 380 wide, with Cancel and Save. It gets the joined switch, the hours tiles, the repeat chips and the date line. The full list of activities and tasks stays | P1 | no |
| **D25** | In a hours tile: type the time directly; Up and Down step 15 minutes; the mouse wheel does nothing unless the tile has focus. No number pad: a desktop has a keyboard | P1 | yes |

## 10. Every pop-up in the sheet style (added 2026-12-16)

Shared rules: `UI_SPEC.md` section 10 (C51 to C74).

| Id | Requirement | Phase | Exists today? |
|---|---|---|---|
| **D26** | Nothing in section 10 changes a desktop pop-up. The Planned block stays the dialog it is, with every control in it (C67) | P1 | yes |
