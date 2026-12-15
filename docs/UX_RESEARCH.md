# UX Research — TickTimer page by page, against the apps people already know

*Record · written 2026-11-09 against **31.2.0** · companion to
`design-addendum-ux-simplification.md` (the decisions) and `ARCHITECTURE.md`
(the overview). This file says what was **found**; it decides nothing.*

> **The request this answers.** *"Do an extensive research for the UI of our
> app and go through it page by page. Look up other applications that have
> similar features… What drives user engagement. I want our app to be easy
> and intuitive to use. Right now, our app feels a bit clunky. I want the iOS
> version to be smooth to use as well. Having a clean setting is very
> important — giving the user the ability to turn off some feature."*

## How this was done, and how far to trust it

| Source | What it gives | Trust |
|---|---|---|
| **The code**, read file by file (`include/`, `src/`, every settings key in `Prefs.h`, every `tr()` string) | what the app actually does today; every claim below about TickTimer carries a `path:line` | high — code beats docs, and twelve places where the docs disagree with the code are listed in §7 |
| **Fresh screenshots** of every page, desktop (1280 px) and phone (390×844, DejaVu font, demo planner), from the project's own `screenshot-tool` | what a user sees, not what a comment says they see | high for layout; the demo planner is synthetic |
| **The live web build** (`/app/`, 31.2.0) loaded in desktop Chrome | load phases and wire sizes | medium — desktop Chrome, not an iPhone; see §5 |
| **Four research threads** over ~45 products and the platform guidelines (Apple HIG, Material 3, Android settings pattern, Nielsen Norman Group, Microsoft's Human-AI guidelines, WebKit and Qt sources) | what users of this category expect, and what they complain about | medium — vendor help centres and reviews; anything a single or affiliate source carried is marked *unverified* in the thread notes and is not relied on here |

The named references in `CLAUDE.local.md` (Larman, Bass / Clements / Kazman,
Farley, Sites, Stroustrup, the Qt docs, the Core Guidelines) cover almost none
of interaction design. Where a principle below has a source, it is named
(Nielsen's progressive disclosure, Apple's HIG, Microsoft's G1–G18). Where it is
this document's own judgement, it says so.

---

## 0. The findings in one screen

Ten things make the app feel clunky. Each is expanded in §2 with evidence, and
each maps to a decision (UX-n) in the addendum.

| # | Finding | Where it bites most | Decision |
|---|---|---|---|
| 1 | **Nothing can be turned off.** Thirteen `QSettings` families tune features; none removes one. The Assistant tab, Pomodoro tab, nudges, check-in, cards and chips are always there (`Prefs.h`; §2.12). | everyone who wants "just a calendar" | UX-1, UX-2 |
| 2 | **There is no Back.** No history, no handler for Android Back on a page, and four full-screen dialogs with no close button at all — on the iPhone they are dead ends (B10). | iPhone, Android | UX-3 |
| 3 | **The core loop costs too much.** Starting the block happening now is 2–3 taps through a dialog with no exit; "today" is a right-click; planning a block is 3–4 taps; moving one across weeks is 4+ clicks. | every day | UX-4, UX-5, UX-6 |
| 4 | **The first screen interrogates before it informs.** The desktop day opens on a *gate* ("First, the one most worth your next hour") that hides the day's numbers until reviewed; catch-up is suppressed behind it. Research says gating rituals are the most complained-about pattern in the category. | first impression | UX-7 |
| 5 | **Proactive features have no manners switch.** Affordability nudges and the morning check-in have no setting at all; "nudge" and "check in" are things done *to* the user. | anyone who tried the AI once | UX-8 |
| 6 | **Capture depends on a keyboard.** The capture sheet has no buttons: Enter commits, Esc or click-away dismisses, Ctrl+Enter asks the AI. On a phone two of those three do not exist. | phone | UX-9 |
| 7 | **Empty states explain the implementation, not the next step.** "Every dated, unfinished task across all your life areas — derived live, stored nowhere." A new user has no life areas, no activities, no idea what a block is. | first run | UX-10 |
| 8 | **The iPhone build is unmeasured, and the one number we have is bad.** 8.2 MB on the wire, 24.8 MB decoded, no first-frame timing anywhere. The build uses asyncify, which Emscripten itself prices at roughly half again in size and speed. | iPhone | UX-11 |
| 9 | **The visual language is assembled, not designed.** Five painted icons on the phone bar, seven typed glyphs on the desktop rail (two of them known to draw as boxes on Android), eight hex colours outside `Theme.h`, five controls under the 48 dp floor, developer vocabulary on user surfaces. | everywhere, quietly | UX-12 |
| 10 | **Delete is instant almost everywhere.** Tasks, blocks, special days, archive entries: × and it is gone, no confirmation, no undo — only calendar moves have the Undo bar. | trust | UX-13 |

The two headline numbers that frame all of this:

| Measurement | Value |
|---|---|
| Taps to start tracking the block happening now, on the phone | 3, via a full-screen dialog with no exit on iPhone |
| Settings that remove a feature from the screen | 0 of 13 families |

---

## 1. Navigation: how the app is moved through today

**Desktop.** A 190 px rail: Calendar · Upcoming · Life areas · Special days ·
Pomodoro · ✦ Assistant, then below a stretch 🗄 Archive · ⚙ Settings, and after
login ⇅ Sync · 👥 Share (`src/MainWindow.cpp:564-636, 1744-1816`). One global
action, "+ Capture". Three shortcuts exist in the whole app: Ctrl+B (rail),
Ctrl+N (capture), Ctrl+Shift+D (debug). No key for today, previous/next day, or
a view (`MainWindow.cpp:231, 337-341, 782-783`).

**Phone.** A bottom bar of five **unlabelled** painted icons in a deliberately
different order (Calendar, Upcoming, Assistant, Life areas, Pomodoro —
`MainWindow.cpp:740-744`); a 48 px avatar top-left opening a menu that holds
Special days, Archive, Settings, Sync, Share (`:1481-1528`); a per-page text
link top-right ("Glance" / "Special days" / "Upcoming", `:1429-1476`); a FAB on
two of the seven pages (`:1426`). Special days and Archive have no tab, so on
those pages nothing in the bar is lit (`MobileNavBar.cpp:180-187`).

**Back.** There is no back stack. Android Back calls `reject()` on a dialog
(`ResponsiveWatcher.cpp:332-339`) and does nothing defined on a page. On the
web build full-screen dialogs are made frameless so Qt's title-bar × goes away
(`:261-273`) — correct, because that × exits the app — and **EventDialog,
SyncDialog, SharingDialog and CompareDialog have no close button of their
own** (`EventDialog.cpp:118-470`; `SyncDialog.cpp:16-203`;
`SharingDialog.cpp:21-219`; `CompareDialog.cpp:42-348`). On an iPhone, opening a
block is a one-way door. That is B10, and it is why testing the iPhone build
stalls.

**What the category does.** Every phone app studied uses a labelled tab bar
for its areas and a top-leading chevron Back inside a hierarchy; a sheet has
Cancel/Close leading and Done trailing; switching tabs never pushes history
(Apple HIG *Toolbars* and *Sheets*; Material navigation principles). Apple's
rule is blunt: use the standard Back and Close symbols, "don't use a text
label that says Back or Close". Structured, Tiimo, Things, Todoist all follow
it. **A text link in the header that names the *destination* ("Special days")
rather than a chevron that means *back* is the single most visible place
TickTimer departs from the convention.**

**On the web specifically.** Since iOS 16, a `history.pushState()` made
*outside user activation* is skipped by the edge-swipe and fires no
`popstate` (WebKit bug 248303 — deliberate, matches Blink). Qt's wasm plugin
delivers pointer events synchronously inside the DOM handler, so a push made
from the slot that opens the dialog is inside activation; one made from a
timer, from `changed()` or from a `deleteLater` rebuild is silently dropped.
Emscripten's `html5.h` has no popstate callback; the clean seam is JS in
`web/index.html` owning `pushState`/`popstate` and calling one exported C++
function. Edge-swipe back *does* work in standalone mode since iOS 12.2.

---

## 2. Page by page

Each page: **what it is** · **what I saw** (friction, with the line) · **what
comparable apps do** · **lesson**.

### 2.1 The shell and header

*What it is.* Desktop: ≡, brand, a permanent tagline, header action,
"+ Capture", "Welcome, name". Phone: avatar, brand, header action; capture
moves to a FAB.

*What I saw.*
- The tagline "plan vs. actual — see where your time goes" is permanent
  chrome on every page (Expanded widths). It is a slogan, not information.
- On the phone the avatar shows the user's initial or **"?"** when there is
  no username (`MainWindow.cpp:253-254`). A "?" in a circle reads as *Help*
  on every platform; in the demo screenshots it is the most prominent thing
  on screen.
- The header action under "Glance" draws a stray clipped pill beneath the
  label on the phone (visible in `docs/screenshots/phone-day.png` and the
  fresh Upcoming shot) — a frame clipped by the header height.
- Status messages on the phone become **system notifications** on Android,
  including "Data file: …" style chatter, because there is no status bar
  (`MainWindow.cpp:120-121, 1182-1201`; `AndroidNotifier.cpp:44-55`).
- No version is shown anywhere; no About; no log out or switch account
  (`version::current()` is only used by the update check,
  `MainWindow.cpp:1835`). The QA checklist asserts both exist
  (`QA_CHECKLIST.md:32, 83`).

*What comparable apps do.* Header = title of *this* screen plus at most one
contextual action; identity and settings behind the avatar; version under
Settings → About. Nobody keeps a slogan in the chrome.

*Lesson.* The header should name the page and offer Back; the avatar should
look like a person, never a question; the phone shell should never turn
housekeeping into a notification. (UX-3, UX-12)

### 2.2 Calendar — the day

*What it is.* `AgendaWidget` in a "Your day" card, 36 half-hour rows, red
now-line, blocks with a plan-vs-actual bar; a right column "At a glance"
(desktop ≥ 840 px only); on the phone a "Glance" drawer and an amber strip
"Some tasks need a block · tap to review" (`PlannerPage.cpp:169-366`).

*What I saw.*
- **Starting the block happening now:** click the block → EventDialog → *Start
  focus* → close (`EventDialog.cpp`, no Done button). On the phone: tap
  (0.3 s delay), full-screen dialog, Start focus, Back — **3 taps and a dead
  end on iPhone**. The Pomodoro tab is the better path (2 taps) because the
  tracker link adopts the live block (`PomodoroPage.cpp:489-503`), which no
  screen tells you.
- **Today** is reachable only by right-clicking the period label, advertised
  by tooltip (`PlannerPage.cpp:79-93, 671-681`). On a touchscreen, synthesised
  context-menu events never arrive (the code says so for another widget,
  `ActivitiesPage.cpp` ~780), so a phone user who has stepped away from today
  gets back by tapping ‹ › repeatedly.
- **Views** cycle Day → Week → Month on a label-styled button; there is no
  direct jump (`:82-83, 142-149`).
- **Planning a block:** click a slot → PickActivityDialog (duration pills, a
  grouped list of activities *and* tasks, an ad-hoc field) → tap an item.
  2–3 clicks; on the phone tap-to-arm, tap again or hold, pill, item: 3–4.
- The permanent subtitle "6 AM to midnight · 30-minute slots · click a free
  slot to say what you're doing" is instruction text on a loaded screen; on
  the phone it reads "press and hold" (`:169-180, 576-582`). The gesture set
  on the phone (tap-arm, hold-to-lift, double-tap or two-finger-tap for the
  menu) is taught only by the empty-day hint.
- The placing banner tells phone users to "Click a highlighted run" and
  "drag the block's edge" — edge drag does not exist on touch
  (`:247-271`; `Widgets.h:310-314`).
- "Delete this block" has no confirmation and no undo (`EventDialog.cpp:727-735`).
- The glance column vanishes between 600 and 839 px with no way to ask for it.
- Slot height is 44 px on the phone, deliberately under the 48 dp floor
  (`AgendaWidget.h:52-63`); the week columns are ~41 dp.

*What comparable apps do.*
- **Start lives on the item.** Structured's "Focus Now" on the current task,
  Tiimo's auto-start, Sunsama's Space bar, Clockify's hover-play on an event,
  Reclaim's "Up Next" group with a Start button. A separate timer page that
  makes you re-pick the item is what apps *without* a plan do (Forest,
  Pomofocus).
- **The running timer is visible from every other screen**: Sunsama's
  floating focus bar, Toggl's mini-timer and Live Activity, Structured's
  Dynamic Island. A timer that vanishes when you leave the page is read as
  stopped (Toggl's open Live-Activity thread).
- **Tap an empty slot creates something there at the app's unit** (Structured
  15 min, Toggl 30 min, Google per setting); long-press is the touch
  equivalent in Akiflow, Toggl, Apple, Fantastical. Google's inline creation
  box has draggable start/end handles.
- **Resize handles appear after a tap or hold on the block** (Fantastical,
  Google); always-visible edge grabs are a touch trap on short rows.
- **Nobody fills the planned block with a progress bar the way TickTimer
  does.** Timely draws planned striped / logged solid side by side; Sunsama
  (June 2025) draws actual as a second, differently styled block next to the
  planned one; Rize uses parallel columns. The fill is a genuine
  differentiator — and it cannot show time that started late or ran over,
  which is exactly the case Sunsama had to add side-by-side blocks for.
- **`T` for today and arrows for prev/next** are universal on desktop (Toggl,
  Notion Calendar, Sunsama).
- Apple HIG: a drag is "touch and hold, then drag"; offer an alternative to
  every gesture; "prefer letting people undo a drag-and-drop operation".

*Lesson.* The day page needs a *Now* surface with one-tap Start/Stop and a
visible Today; creation should be one gesture with the dialog as "more"; the
plan-vs-actual fill stays but needs an overrun channel. (UX-4, UX-5, UX-6,
UX-13)

### 2.3 Calendar — week and month

*What I saw.*
- **Phone week view is illegible**: seven ~41 dp columns truncate every title
  to one letter ("M…", "A…"), a horizontal scrollbar appears, and about 170 px
  of blank space sits between the date band and the day headers (fresh shot
  `phone-week.png`). F18 reports the grid moving under the finger.
- Day headers are plain labels: **tapping a day does not open it**
  (`WeekAgendaView.cpp:95-98`).
- **The Month view is not a calendar.** It is a dot heat-map with stat boxes
  and no mouse handling — you cannot tap a day to go there
  (`ReviewWidgets.cpp:372-385`). A dead end that looks like a view.
- The week page stacks its own NeedsBlockCard, the grid and the week review
  in one scroll (`PlannerPage.cpp:391-445`).

*What comparable apps do.* On a phone: Google's 3-Day and Notion Calendar's
1/2/3-day pages (vertical = time, horizontal = *paged* swipe, headers
pinned); Apple's two-day "Multi Day"; Structured compresses seven columns to
icons only and docks the tapped day below. Users complain more about a
*missing* week view (Notion) than a dense one, but the dense ones stop
drawing text. Zoom: pinch in Fantastical/Google/Tiimo, **buttons or a menu in
Toggl, Clockify and Notion** (three density levels; Toggl ties drag snap to
zoom level). The button camp exists because it never collides with the
vertical pan — the collision TickTimer has already documented.

*Lesson.* Phone week = three paged days with pinned, tappable headers; the
month grid either becomes tappable or stops pretending to be a view; density
is a setting with two or three steps before it is a pinch. (UX-6)

### 2.4 The glance column and the cards

*What it is.* "At a glance": focused/break/distracted boxes, per-area bars, a
calm sentence — behind a **gate**: while the needs-a-block gate is closed the
card *is* the panel ("First, the one most worth your next hour", one hero
task, Find time / Not today, "Show my day →") and catch-up is suppressed
(`NeedsBlockCard.cpp:290-348`; `GlancePanel.cpp:204-206`). The gate is on by
default (`needsBlock/gateEnabled`, `Prefs.h`).

*What I saw.* The first thing a desktop user sees on opening the app is a
question. The screenshot shows seven lines of prose and three buttons before
any number. The catch-up chip has a third, "muted grey dashed" state when its
moments are switched off — the feature is off and its chip is still there
(`CatchUpCard.h:16-18`). The phone's amber strip is a fourth surface for the
same list.

*What comparable apps do.* Sunsama's planning ritual is the most praised and
the most complained-about feature in the category at once: "you can't skip
past it without at least acknowledging the ritual", "a twenty-minute chore".
Structured's *Replan* — off by default, one card at a time, swipe to
reschedule/inbox/done/delete, undo arrow — is the best-liked ritual UI found.
Any.do's *Moment* is one screen, one decision per task. Akiflow: skip the
shutdown and it becomes step one tomorrow, and the automation that *moved*
tasks was removed "giving you more control". Pattern: **time-anchored,
short, one decision per item, skippable, never a gate.**

*Lesson.* The gate reverses the category's lesson; the cards should be one at
a time, per-item triage, with "Later" and undo, and the whole family should
be switchable. (UX-7)

### 2.5 Upcoming

*What I saw.* Four lenses (All / Urgent / Medium / Low), sections Overdue /
This week / Later, cards with checkbox, × (**immediate delete**,
`UpcomingPage.cpp:71-72`), priority chip, "TIGHT" affordability chip,
countdown. No add field on the page (capture is Ctrl+N or the FAB). On the
phone the title truncates to "L…" because the URGENT badge and the countdown
own the row (fresh shot). The subtitle is developer prose ("derived live,
stored nowhere"). Priority does not reorder within a lens.

*What comparable apps do.* Todoist pins Overdue at the top with a one-tap
**Reschedule all**; Things moves an Upcoming item into Today by itself when
its date arrives; Microsoft To Do's manual My Day draws complaints precisely
because due-today items are *not* auto-added — pick one rule and say it in
the empty state. Rows: checkbox + title + one quiet metadata line; tap
expands in place (Things) or opens a side panel, never a page.

*Lesson.* Row layout must protect the title; delete needs undo; the overdue
group needs a bulk verb; the copy must speak to the user. (UX-12, UX-13)

### 2.6 Life areas — tree, tasks, activities, detail

*What I saw.*
- Six grey buttons before any content on the phone: "Archive area",
  "Reorder", "Add", "Reorder", "Add" plus the area switcher. **Archive area**
  (no confirmation, `ActivitiesPage.cpp:1100-1185`) sits in the page's prime
  position.
- Folder management is right-click only on desktop and long-press only on
  the phone; drag-into-folder is desktop only (`:523-597`).
- **"Add a piece" exists only in a hidden row menu** (right-click or hold) and
  inside the detail form (`:1028-1078`).
- The empty state says "Add a life area **on the left**" on a phone, where
  there is no left (`:609`).
- The phone's modal task form removes a piece with ✕ U+2715, which the code
  itself records as rendering as an empty box on Android
  (`TaskDetailForm.cpp:380`; `SlidePanel.cpp:52-55`).
- The colour swatch is 34×32 (`:160-286`), under the touch floor.
- The quick-add placeholder teaches the grammar — good — and a live preview
  line sits under the field (`:631-720`).
- Detail: a 440 px overlay drawer on desktop with explicit Save and a
  Save/Discard/Cancel guard (`TaskDetailPanel.cpp:60-97`); a full-screen
  modal on the phone with Cancel/Save (correct per HIG sheets).

*What comparable apps do.* Things: tap expands the row into a card in place;
swipe left selects, swipe right opens the date picker; headings and areas but
a shallow hierarchy; sub-items one level deep with a count badge. Apple
Reminders: swipe right indents into a subtask. Todoist: swipe actions
user-chosen, with Undo. Destructive actions never in a prime position;
archive/delete behind the row menu or a detail screen.

*Lesson.* Promote *Add a piece*, demote *Archive area*, make reorder a mode
you enter from the row, fix the glyph and the floor, and give the page an
empty state that fits the device. (UX-12, UX-13)

### 2.7 Quick capture

*What I saw.* A frameless sheet: a field, a live parse preview (title, date
chip, priority, repeat, landing area with a grey "?" when the #tag is
unknown), and a 10 px hint "Enter adds · Ctrl+Enter asks AI ✨ · click away or
Esc closes" (`QuickCaptureOverlay.cpp:84-86`). **No buttons at all.** Commit
is Enter; AI parse is Ctrl+Enter; dismissal is Esc or window deactivation.
The FAB that opens it exists on two pages only. Parsed words stay in the
title.

*What comparable apps do.* Todoist highlights the recognised date as you type
and lets you click it to un-parse; Apple Reminders shows the parse as a
suggestion above the keyboard and applies it on tap; Akiflow lists its
symbols along the bottom of the bar; TickTick and Microsoft To Do both had to
add an opt-in "remove the date words from the title" because users wanted the
clean title. Microsoft's documented false positive is "buy food for April" —
the pet. Capture is three steps everywhere: hotkey, type, Enter — and on a
phone a visible **Add** button.

*Lesson.* The preview becomes removable chips, the sheet gets Add and Done,
the AI parse becomes a button, parsed words leave the title by default, the
FAB is on every page. (UX-9)

### 2.8 Plan a block, and the planned-block dialog

*What I saw.*
- PickActivityDialog: "What are you doing at 9:00 AM?", duration pills
  30m–2h, an ad-hoc field with *Plan it*, a grouped list of activities and
  open tasks; tapping an item confirms (`PickActivityDialog.cpp:22-305`). F9
  and F10 already ask for activities-only and a live search.
- EventDialog is a long form: label editor that doubles as task search,
  reschedule nudges, PvA bar, state line, four tracking buttons, note,
  tracked-time rows with a 22 px × (under even the 24 dp floor,
  `EventDialog.cpp:831`), a Repeats combo that **destroys a schedule
  instantly** (B9), Move or swap…, Delete this block — and no Close/Done.

*What comparable apps do.* Structured's recurring prompt wording is the
clearest found: "Update this task only — … Tasks on other days will not be
affected" / "Update all future tasks" / "Update all tasks — past, present and
future", asked on drag-move as well as on Save. Google's "this and following"
delete cannot be restored from trash — a documented regret. A block's quick
actions (start, move, delete) are a context menu or a compact sheet; the
long form is "Edit".

*Lesson.* Split the block dialog into a compact sheet (Start · Move · Edit ·
Delete) and an edit form with Done; adopt the three-way recurring question
(F8) with consequence sublines; make the tracked-time × a real target.
(UX-3, UX-5, UX-13)

### 2.9 Pomodoro and the mini timer

*What I saw.* Phase label, painted ring, Start/Reset/Skip (+ Mini timer on
desktop), three duration controls, two toggles, a link-status sentence
("Link on, waiting: no block is planned for right now"). The phone version
(stepper rows, toggle switches) is the most native-looking page in the app.
The desktop page's summary footnote is **clipped to one line** ("25 min focus,
5 min break, a 15" — fresh shot; the label wraps but the row does not grow,
`PomodoroPage.cpp:564`). The page cannot show *what* you are working on, only
whether a block is live. The mini window is desktop only
(`design-addendum-responsive.md` §3.56).

*What comparable apps do.* One action from the planned item (§2.2); the
running state visible from every screen (Sunsama bar: title, phase,
remaining, pause, done, click-to-return; appears on start, hides on stop
unless pinned); per-phase sounds with a pre-warning (Sunsama's 10/5/0,
Session's 2-minute nudge); **extend** as a first-class verb (+5 / +15 / to
block end — the Rize reviewer's whole complaint); time counted from a stored
end instant so backgrounding cannot stop it (Apple DTS: "iOS will suspend
your app… your timers won't run"); end the persistent surface the instant the
session ends (HIG Live Activities; Flow's force-quit bug).

*Lesson.* The Pomodoro page stays as the no-plan entry; the *tracking pill*
becomes the global surface; end-instant persistence and "+5" are the
engine-side work. (UX-4)

### 2.10 Assistant, nudges, check-in

*What I saw.* A clean empty state with three starter prompts and "What can it
see?" — the latter is exactly the transparency the HAX guidelines ask for
(G1, G11). Proposal cards live only in the transcript with Apply/Discard.
Without a key every send fails pointing to **"Settings → AI"**, a page that is
titled *Assistant* (`ChatClient.cpp:100-141`; `SettingsPages.h:219`). The
affordability nudge (red toast, 9 s) and the morning check-in (toast with a
"Check in" action — dropped on Android, where notifications carry no actions)
have **no setting at all** (`AffordabilityService.h` ~70: "a future Settings
page edits this"; `MainWindow.cpp:452-485`).

*What comparable apps do.* The autonomous end (Motion, Reclaim, Copilot's
auto-reschedule) earns the complaints: "moved X and told me later",
notification storms during reshuffles, no pause. Products TickTimer's size
advertise the opposite ("AI never schedules on your behalf" — Akiflow,
Sunsama). Todoist's whole suite is invocation-only with exactly one toggle
for the one feature that acts on incoming data. Structured AI reviews each
suggestion with Update / Edit / Discard / Show. Nielsen Norman Group:
narrow-scope features beat open chat; "an unnecessary AI chat that blocks a
useful feature" is worse than none. Interruption research (Horvitz; IBM
"snooze-less" agents): desensitisation makes people miss the important
alert, so aggregate and cap.

*Lesson.* TickTimer's write boundary already enforces propose-never-apply;
the UI contract must be as visible. Proactive output needs a budget, a snooze,
an inline off, and a three-tier switch: Off / Ask-only / Proactive. (UX-8)

### 2.11 Special days and Archive

*What I saw.* Special days: a small card on an empty canvas, cards with Edit
and × (immediate delete); **not shown on the calendar at all** — consumed only
by the day briefing and the Pomodoro page. Archive: four sections, Restore,
and "Delete forever" with tooltip-only wording and no confirmation
(`ArchivePage.cpp:56-204`). Both are reachable on the phone only through the
avatar menu and leave no tab lit.

*Lesson.* Special days should appear on the day and week they fall on, or be
switchable off; Archive should live under Settings or the areas page, not as
a destination of equal rank. (UX-1, UX-13)

### 2.12 Settings

*What it is.* Five pages — Agenda, Needs a block, Catch-up, Assistant, Memory
(`SettingsDialog.cpp:71-80`) — a nav list on desktop, a section combo on the
phone, OK/Cancel. Every key, default and clamp is in `Prefs.h`; the inventory
of all thirteen families is in `ARCHITECTURE.md` §8 and the addendum.

*What I saw.*
- Four of five page names are **feature names a new user has not met**
  ("Needs a block", "Catch-up", "Memory").
- Pomodoro's five preferences live on the Pomodoro page, task-notes on the
  calendar heading, the sidebar under Ctrl+B — defensible per
  `design-addendum-settings.md` §F ("a preference lives closest to where you
  think about it"), but it means there is no one place to see what the app
  will do to you.
- **Nothing is an off switch.** Catch-up "off" leaves a grey chip; needs-a-
  block "off" leaves a "✓ Everything's on the calendar" line and the week
  card; Pomodoro and Assistant cannot be hidden; nudges and the check-in have
  no knob; `agenda/notifyBlockStart` is read by the in-process toasts but
  **not by `AlarmService`**, so Android's OS alarms appear to ignore it
  (`AlarmService.cpp:52-80`).

*What comparable apps do.*
- **Amazing Marvin's Strategies** (the canonical feature registry): a card
  grid, each card a name, a one-line description, an on/off button and a cog
  *only when the feature has settings*; with zero strategies on, the app is a
  basic day planner. Its lesson is the sobering one: a hundred cards produced
  "overwhelming… no clear starting point" reviews and a Workflow Library
  built to reduce the overwhelm the toggles created. **Toggles do not make an
  app simple; the default set and the first screen do.**
- **Obsidian core plugins**: ~30 switches, each with a cog when it has
  options; off removes the ribbon icon, commands and view.
- **TickTick**: Settings → Tab bar (choose which tabs exist) and Settings →
  Functions (Pomo, Matrix, Habit hidden until enabled) — reviewers note users
  do not discover what is hidden.
- **Todoist**: Karma's off switch is worded as relief ("the pressure of
  earning or losing points"); experiments behind one toggle under Advanced.
- **Apple HIG Settings**: provide defaults that serve the most people;
  minimise settings; put task-specific options (show/hide part of a view) in
  the view, infrequent ones in Settings; never duplicate system settings.
- **Android settings pattern**: call it *Settings*; a **main switch at the top
  of a feature's page disables all its dependents**; "Advanced" only if three
  or more items qualify; labels start with the key noun, no "Enable/Manage",
  no "Don't/Never"; show current status as secondary text.
- **Nielsen Norman Group**: toggles act immediately and read as "<label>: on";
  progressive disclosure is **two levels, maximum**, labelled by content.
  Nielsen on "expert mode": "your expert is a regular user having a rare
  moment" — a global Simple/Advanced switch divides *people* when the real
  split is *tasks* by frequency.
- **Do people use toggles?** Spool/UIE: under 5 % of several hundred Word
  users had changed any setting; designers and programmers changed 40–80 %.
  NN/g: users "rarely — if ever — customize". **Defaults are the product.**

*Lesson.* One *Features* page of fewer than fifteen noun-phrase cards grouped
by what the user is doing, each with a one-line "what appears", a switch that
removes the surface and silences the service, and a cog only when on; the
interruptive and network-bound features default **off**; no global mode; two
levels. (UX-1, UX-2)

### 2.13 Login, sync, share, compare

*What I saw.* The login dialog is the gate and auto-resumes a remembered
device — good. At desktop widths on the web it still shows Qt's drawn title
bar with a × that exits the app (seen live). Sync, Share and Compare dialogs
have no close button (§1). There is no log out.

*Lesson.* Every dialog gets Close/Done; the web login is frameless at every
width; "Sign out" lives under the avatar. (UX-3)

---

## 3. What drives engagement — the evidence, not the folklore

- **First value, not first tutorial.** NN/g's empty-state guidance: say the
  state, give one contextual cue, give a direct path (a Create button or demo
  data). Structured seeds two framing tasks ("Rise and Shine", "Wind Down")
  instead of a blank timeline. Duolingo's own retention is most fragile in
  the first seven days. Forced onboarding before the first task is the
  friction trap (Sunsama: "about a week, not plug-and-play").
- **Streaks are double-edged.** Silverman & Barasch (JCR 2023): an intact
  logged streak raises engagement and a broken one depresses it,
  *independent of actual behaviour*; the effect is attenuated when the streak
  can be repaired. Mobbin's survey of 859 streak UIs: nearly all count opens,
  not effort. Lally et al. 2010: missing one day did not measurably affect
  habit formation. Todoist found its own goal-celebration pop-ups "a bit too
  disruptive" and words Karma's off switch as relief. Forest's "dead trees
  stay in your forest as an honest record, not a verdict" is the right tone
  for a plan-vs-actual app — and TickTimer's vision statement already says
  it credits rest.
- **Rituals**: short, time-anchored, one decision per item, skippable, and
  the celebration is for *finishing the ritual or the day*, not each tick
  (Sunsama's one animation; its 38-vote request for a per-task ding is a
  minority).
- **Notifications**: opt-in is about 44 % on iOS; 37–42 % of users disable
  after two to five pushes a week; "irrelevant and frequent" is the top
  reason for deleting an app; yet productivity users who keep them on are
  retained about half again as long (Airship, vendor benchmarks). The
  resolution is manners: a cap, quiet hours, an inline off on every message,
  no two within one block.
- **Friction budget**: NN/g's interaction cost is physical *and* mental, so
  tap counts mislead on their own — but the category's core loop is three
  steps (hotkey, type, Enter) for capture and one action for start, and
  TickTimer is at three to four for both.
- **ADHD-aware design** (the vision names "anxiety-driven procrastination"
  as the user's problem): a 2026 ACM interview study finds lists fail on
  *initiation*, *shame* ("every time I write a plan I get anxious because I
  know I won't follow it"), *rigidity* (plans written for rare high-energy
  days) and *planning-as-avoidance*. Tiimo greys past tasks so the next one
  stands out; Llama Life does one thing at a time with a timer on it. The
  *Now* strip (UX-4) and the gate's removal (UX-7) are the two decisions this
  evidence most directly supports.
- **What the words mean in reviews** of Structured, Tiimo, Sunsama and
  Marvin: *clean* = little chrome and one visual focus; *simple* = the first
  screen already works with no setup; *overwhelming* = many options with no
  starting point, or long configuration before value; **clunky** = multi-step
  setup for something done daily, manual fix-ups, or a phone build that
  trails the desktop. All four apply to TickTimer today, and the last one is
  the most repeated complaint in the whole category (Sunsama: "mobile app
  basically useless").

---

## 4. Feature switches: the model the evidence supports

Stated here as findings; the decision and its mechanics are UX-1 in the
addendum.

1. **Name**: a *Features* page inside Settings. Items are noun phrases that
   pass the read-aloud test "<label>: on" — *Pomodoro timer*, *AI assistant*,
   *Nudges*, *Daily check-in*, *Needs-a-block card*, *Catch-up card*,
   *Special days*, *Block alarms*.
2. **Group by what the user is doing** (Planning · Focus · Assistant ·
   Reminders), three or four groups, one screen, no sub-screens below the
   Android threshold of fifteen.
3. **Defaults are the product**: core (calendar, life areas, tasks, capture,
   Upcoming) is not a toggle; planning cards and Pomodoro on; **anything that
   interrupts or leaves the machine — nudges, check-ins, the AI — off** until
   turned on, or chosen once at first run (Duolingo's "you chose it" effect).
4. **Off means gone**: no tab, no card, no chip, no settings page, no parser
   hint, no service sweep — and the data is kept (sessions, keys) so on
   restores everything. Positions never move (spatial memory).
5. **Per-feature settings behind a cog, visible only when on**; preferences
   stay in `QSettings` and never sync — the lifetime rule the project
   already has.
6. **No Simple/Advanced mode**; two levels only.
7. **If a feature is off by default, mention it once where it would have
   helped** (TickTick's hidden tabs are never found) — an empty-state line,
   not a nag.

---

## 5. The iPhone build: what was measured, what is known

### 5.1 Measured here (desktop Chrome, 31.2.0, 2026-11-09)

| Phase | Cold load | Warm load |
|---|---|---|
| HTML + JS glue (`ticktimer.js` 277 kB decoded, 70 kB wire) | ~0.7 s to DOMContentLoaded | — |
| `ticktimer.wasm` download | **8,231,676 B on the wire, 24,779,214 B decoded**, 1.0 s on a fast line | revalidated from cache (300 B) |
| App visible (boot screen replaced) | not measurable — the tab was hidden and Chrome deferred painting | ≤ 6.3 s from navigation (upper bound; the poll started late) |
| `crossOriginIsolated` / `SharedArrayBuffer` | false / absent — single-threaded, as `docs/WEB.md` says | |

Two honest conclusions. First, the wire size is as `WEB.md` records (8.1 MB
zstd / 8.5 MB gzip measured 2026-08-31); the decode ratio of 3:1 says
compression is working. Second, **nothing on the page or in the app records
the compile, instantiate and first-frame phases**, so B11 is unanswerable
with the current build. The number on an iPhone will be several times the
desktop's, because WebKit does not persist compiled WebAssembly across loads
(no evidence it does; a 2017 WebKit bug says it cannot) — every cold launch
recompiles the module, mitigated only by WebKit's tiering interpreter.

### 5.2 What a Widgets frame costs on an iPhone (from Qt's wasm plugin source)

`QWasmBackingStore` rasterises at `size × devicePixelRatio` in RGBA8888;
dirty rects wider than half the image are widened to full width; the bytes
are copied into a canvas `ImageData` and drawn with `putImageData` — **no
WebGL in the Widgets path**; the frame cadence is `requestAnimationFrame`,
which is 60 Hz in a home-screen web app. A 390×844 iPhone at DPR 3 is
1170×2532 ≈ 2.96 Mpx, so **a full-window repaint is roughly 11.8 MB
rasterised and copied, per frame it happens** — nine times the work of DPR 1.
Every whole-page `update()` on `changed()` and every scroll frame that
invalidates the whole viewport pays it. This arithmetic is the research's,
not a measurement; it is the hypothesis the HUD must test first.

### 5.3 What is known about the platform

- **Asyncify costs.** The web kit is built with asyncify because fifteen
  `exec()` call sites need a nested loop (`docs/WEB.md`). Emscripten prices
  asyncify at "something like 50 % or so" in size and speed; `WEB.md` itself
  records the wire size rising from 5.8 MB to 8.1 MB when asyncify arrived.
  Rewriting `exec()` as `open()` plus signals is the one change with a
  documented, large, platform-independent payoff — and it is also what makes
  every dialog a proper member of a back stack (UX-3).
- **Measuring without a Mac.** Safari has no `longtask` observer; a gap
  between consecutive `requestAnimationFrame` callbacks much longer than
  16.7 ms *is* a long task, and `first-contentful-paint` fires at Qt's first
  `putImageData`, which is the "first Qt frame" mark for free.
  `performance.now()` is quantised to 1 ms in WebKit. Resource Timing gives
  the wasm entry's `transferSize` (0 = cache hit). Qt's `qtloader.js` exposes
  `onProgress`, `onLoaded`, and accepts a precompiled module, so download,
  compile and instantiate can be timed separately in `index.html`. The house
  rule already says: draw it on the page, behind `?probe`.
- **Startup.** Streaming compile works in Safari and Qt uses it; HTTP
  caching wants content-hashed names with `immutable`; a service-worker
  precache makes launch network-independent but is a third copy of "the
  current version" that a release must bump.
- **Gestures.** Qt's default shell sets no `touch-action`,
  `overscroll-behavior` or `user-select`; iOS ignores `user-scalable=no`
  since iOS 10, so double-tap and pinch zoom need `touch-action: none` on the
  canvas container; a bottom bar under the home indicator needs
  `env(safe-area-inset-bottom)` (only non-zero with `viewport-fit=cover`,
  which `web/index.html` already sets). No haptics exist in WebKit, so
  hold-to-drag needs a visual confirmation.
- **Qt fixes to be on.** 6.11.0 carries three iOS-relevant fixes: combobox
  not unfocusing after touch (QTBUG-143428), `inputmode` from
  `inputMethodHints` (QTBUG-143294), touch loss after a system back gesture
  (QTBUG-141505). Combo popups inside dialogs regressed in 6.8.1
  (QTBUG-139991) and should be re-tested on the phone.
- **Capabilities.** Web Push and badging exist for home-screen apps (iOS
  16.4+; declarative push 18.4+) — F1's premise holds. Storage of a
  home-screen app is exempt from the seven-day cap.

---

## 6. Visual language audit

- **Icons**: five painted bottom-bar glyphs and a painted tray disc; every
  other icon is a Unicode character in a label. Desktop rail: ≡ ✦ 🗄 ⚙ ⇅ ⚠ 👥.
  Close/delete uses *both* × U+00D7 and ✕ U+2715; the code records U+2715
  and ▾ U+25BE as drawing empty boxes on Android (`SlidePanel.cpp:52-55`),
  and both are still on phone surfaces (`NeedsBlockCard.cpp:303`,
  `TaskDetailForm.cpp:380`). Phone tabs have no labels; Apple and Material
  both label tab bars.
- **Colour**: `Theme.h` defines the palette; eight hex values live outside it
  (`PlannerPage.cpp:189,1146`; `GlancePanel.cpp:298`; `ActivitiesPage.h:194`;
  `SpecialDaysPage.cpp:143-144`; `TaskDetailForm.cpp:373`;
  `ChatPage.cpp:185`), which the theme's own header forbids.
- **Type**: system font, 13 px base, h1 19/800, h2 15/700, captions 10/700
  letter-spaced. The 10 px capture hint is the smallest text in the app and
  carries the only instructions.
- **Touch**: `Touch.h` sets a 48 floor on compact screens; still under it:
  SlidePanel × 28, PickActivity × 32, UpdateBanner ✕ 28 wide, the colour
  swatch 34×32, EventDialog's segment × 22 — under even the 24 dp absolute
  floor.
- **Copy**: "derived live, stored nowhere", "Calculated live from what you
  tracked — nothing is stored twice", "Data file: …" are sentences for the
  developer. Users of this category describe the apps they like as *clean*
  and *simple*; both words are about what is *not* on the screen.

---

## 7. Where the docs and the code disagree (found on the way)

Code wins; each is a one-line housekeeping item for the backlog.

| # | Doc / comment | Code |
|---|---|---|
| 1 | `QA_CHECKLIST.md:32` — Help → About shows the version | no About exists |
| 2 | `QA_CHECKLIST.md:83` — log out, log in as another account | no log out exists |
| 3 | `QA_CHECKLIST.md:182-184` — grip is 0 wide on a phone | `reorder::gripWidth()` is 32 (`ReorderListView.h:108`) |
| 4 | `AgendaWidget.h:237` — hold is 1 s | 500 ms (`AgendaWidget.cpp:1347`) |
| 5 | `PlannerPage.h:217-221` — "hold it, choose Move or swap" | hold lifts; menu is double-tap / two-finger (`AgendaWidget.h:202-208`) |
| 6 | `PlannerPage.cpp:88-90` — long-press the period button jumps to today | synthesised context-menu events never arrive on touch |
| 7 | responsive addendum "explicitly NOT done" list | rail hidden, areas in a drawer since v30.7 |
| 8 | android addendum §3.30 — rail starts collapsed, glance hidden | superseded by bottom bar and drawer |
| 9 | `MainWindow.h:233` cites `design-addendum-mobile-shell.md` | file does not exist |
| 10 | header action "never shown" on desktop (`MainWindow.cpp:320-322`) | shown on pages 1 and 3 on every shell |
| 11 | error text "Settings → AI" (three clients) | the page is titled *Assistant* |
| 12 | `PlannerPage.h:3-5` — Day/Week/Month switch | the segmented control was removed |

Plus two behaviours that are bugs, not drift: the Pomodoro summary footnote
is clipped (§2.9), and `agenda/notifyBlockStart` is not read by
`AlarmService` (§2.12).

---

## 8. Sources

Grouped; each was read in the research threads this session. Vendor help
pages are primary for behaviour; review sites were used only where two
agreed.

**Calendar and time-blocking.** Structured help: articles 380546, 338050,
338114, 338306, 4511874, 331010, 3561154 (help.structured.app); Tiimo:
tiimoapp.com/product/visual-planning, /faq/focus-timer; Sunsama help:
planned-and-actual-times, timeboxing, focus-mode, daily-planning,
roadmap.sunsama.com (compare-actual-time-vs-planned-time, daily-shutdown);
Motion: usemotion.com/help (display-options, troubleshooting scheduling);
Reclaim: help.reclaim.ai articles 6206998, 6937489; Akiflow: akiflow.com/
features, featurebase help "rituals"; Google Calendar: support.google.com/
calendar/answer/37115 and 37113; Apple Calendar: macrumors.com (iOS 18
calendar), macstories.net iOS 18 review; Fantastical: flexibits.com help
calendar-views, adding-events-and-tasks; Timely: timely.com/feature/
time-planning, help handbook timeline; Rize: rize.io changelog (vertical
timeline, pinned calendars), docs.rize.io; Toggl: support.toggl.com
(calendar view, iOS app, macOS app); Clockify: clockify.me/help calendar-view,
idle-detection; Notion Calendar: notion.com/help settings and shortcuts;
Amie: amie.so, techcrunch.com 2022-03-17.

**Tasks, capture, settings.** Things: culturedcode.com support 2249437,
2803582, 2803579, 9780167; Todoist: todoist.com help quick-add, swipe
actions, upcoming, karma, experimental features, todoist-assist; TickTick:
blog.ticktick.com (smart recognition, swipe options, custom tab bar);
Microsoft To Do: support.microsoft.com smart recognition, my-day; Apple
Reminders: support.apple.com/102484; Amazing Marvin: help.amazingmarvin.com
1951470 (strategies), 2541356 (workflow), 1951485 (sounds); Any.do:
support.any.do my-day; Obsidian: obsidian.md/help/plugins; Bear:
community.bear.app settings thread; Arc: techcrunch.com 2023-10-03.

**Timers and assistants.** forestapp.cc; Focus To-Do App Store listing
966057213; stayinsession.com; flow.app; pomofocus.io; Llama Life intercom
help; help.sunsama.com focus-bar; help.structured.app 3320002 (AI);
support.any.do 8637385; Todoist Assist; notion.com/help notion-ai-faqs;
akiflow.com ai-calendar-copilot; Google Workspace updates 2024-11 (Gemini in
Calendar); support.microsoft.com (Copilot reschedule); help.superhuman.com
551, 519.

**Platform and design guidance.** Apple HIG: gestures, accessibility,
drag-and-drop, toolbars, sheets, settings, feedback, live activities; WWDC21
session 10091; developer.apple.com/forums/thread/133640 (background
timers). Material / Android: spacing methods, settings pattern,
predictive-back, gesture navigation, notifications design, navigation
principles. Nielsen Norman Group: progressive disclosure, toggle switches,
customization, empty states, interaction cost, AI user value, scope of AI
features; jakobnielsenphd.substack.com progressive-disclosure; UIE "Do users
change their settings?". Microsoft HAX toolkit guidelines G1–G18; Horvitz,
"Learning and reasoning about interruption"; arXiv 2003.02097 (snooze-less
proactive agents); arXiv 2603.17258 (ADHD planning study); Silverman &
Barasch 2023 (streaks); Lally et al. 2010 via UCL news; Mobbin streaks
study; Airship 2026 push benchmarks.

**WebAssembly and iOS.** doc.qt.io/qt-6/wasm.html and qt-6.11/wasm.html;
Qt source: qwasmbackingstore.cpp, qwasmdom.cpp, qwasmwindow.cpp,
qwasmcompositor.cpp, qtloader.js, wasm_shell.html (code.qt.io); Qt release
notes 6.8–6.11; QTBUG-141505, 143428, 143294, 139991, 132119, 111787;
emscripten.org asyncify, optimizing-code, html5.h; WebKit bugs 248303
(pushState activation), 294338 (60 fps), 170511 (streaming compile), 166481,
275947, 259568, 198673; webkit.org blog posts 7367, 7929, 10218, 12140,
12445, 13878, 14112, 16535; caniuse (sharedarraybuffer, longtasks, paint
timing, resource timing); web.dev (fcp, core web vitals thresholds, viewport
units); v8.dev wasm-code-caching; developer.chrome.com workbox precaching;
meta.discourse.org "Back button in iOS PWA"; github.com/HimbeersaftLP/
ios-safari-remote-debug-kit; github.com/liriliri/eruda.

---

## 9. Reserved time, and tasks linked to a stretch of time (added 2026-12-14)

*Asked by the owner for `design-addendum-reserved-time.md`: how do calendar
apps let a person mark work hours, and attach tasks to them? Read from vendor
help pages, release notes and store listings. **No app was run.** The shift
apps' tap-by-tap steps come from store listings only.*

| App | Where you add the hours | How they are drawn | Do they stop other planning? | Tasks attached to them |
|---|---|---|---|---|
| Google Calendar: working hours | Settings, one weekly table | not an event | no: the person booking is warned, nothing is declined | none |
| Google Calendar: Focus time, Out of office | the empty-slot pop-up, by a type switch (Event, Task, Focus time, Out of office) | an event of its own kind | yes for meetings: declined automatically | since 2025-11, time can be blocked for ONE task |
| Outlook | Settings, work hours and location | shading on the grid: hours outside work are darker | no | none |
| Reclaim | Settings: Working, Personal and Meeting hours, several ranges a day | not drawn as an event | only for the app's own scheduler | the scheduler places tasks inside the matching hours |
| Motion | Settings: named schedules, one assigned per task | not drawn as an event | only for the scheduler, and it goes outside them for a hard deadline | as Reclaim |
| Akiflow: Time Slots | click the calendar, choose Slot | a container block | no | several: drag tasks in; hover shows done against pending. Users ask for a total, since a 2-hour slot can hold 4 hours of tasks with no warning |
| Morgen: Frames | drag on the calendar, choose Frame; name, colour, recurrence | a background frame | only for its planner | the planner fills a frame with matching tasks |
| Sunsama | no container | each task is its own calendar block | no | one task per block; a multi-task slot is an open user request |
| Shift apps (Supershift, MyShift, Shifter) | define a shift once ("Early 06:15 to 13:30"), then tap days to stamp it, or apply a rotation | a coloured label on the day | not planners | notes on a day, no tasks |

**What the category agrees on.**

1. **Regular hours are entered once as a weekly rule; a one-off is made where
   the day is drawn.** Settings holds the weekly table in four of the apps.
   The apps that draw the hours on the calendar (Google's event kinds,
   Akiflow, Morgen) all start from the empty-slot gesture and a type switch.
2. **A shift is a named, reusable thing.** Every shift app has a template
   with a name and hours, applied by one tap. None makes the person type
   06:15 and 13:30 a second time.
3. **Hours are drawn behind the day, not as one more block.** Outlook shades,
   Morgen frames. Akiflow is the exception, and its slot is meant to be worked
   in, not kept clear.
4. **The hours bind the app, and the person may overrule them.** Working
   hours warn; schedulers stay inside them and Motion leaves them for a
   deadline. Only Google's Out of office and Focus time refuse, and what they
   refuse is other people's meetings, never the owner's own entry.
5. **A container shows a count, and should show a total.** Akiflow shows done
   against pending. The missing total is its users' standing complaint.

**What this says about the addendum.** Points 1, 3 and 5 match RT-5 and RT-8.
Point 2 is new: a reuse chip (UI_SPEC C22). Point 4 argued against the first draft of RT-3, which refused the
person's hand. The owner ruled for point 4 on 2026-12-14: the hand is let
through and only the app's own suggestions are kept out (RT-3, UI_SPEC C28).

**Sources.** support.google.com/calendar/answer/7638168 (working hours and
location); support.google.com/a/users/answer/9282964 (focus time);
developers.google.com/workspace/calendar/api/guides/calendar-status;
workspaceupdates.googleblog.com 2025-11 "block time for tasks";
techrepublic.com "Google Calendar update built-in task scheduling";
learn.microsoft.com "Outlook calendar displays working hours as grey";
jmu.edu 2023-08-16 "Microsoft 365 Work Location and Hours";
help.reclaim.ai 3600766 (scheduling hours); updates.reclaim.ai "flexible
working hours, personal hours"; usemotion.com help "auto-scheduling how-to
guide"; product.akiflow.com help 3089241 (Time Slots); akiflow.canny.io
"Time Slots: show total tasks time in slots"; morgen.so/guides/
how-to-use-frames; help.sunsama.com/docs/timeboxing;
roadmap.sunsama.com "Time slots"; supershift.app; App Store listings
1104165041 (Supershift), 1591563448 (MyShift), 1523513035 (Shifter),
6759132263 (Shift Work Planner).
