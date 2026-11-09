# Design addendum — UX simplification: a Features registry, one Back, and the daily loop

**Status: PROPOSED — nothing here has shipped.** Written 2026-11-09 against
31.2.0, before any code, as the record the owner asked for: *"a document
listing all the changes and why before you do it."* Continues the decision
log in `design-doc.md` §3; the findings it rests on are `docs/UX_RESEARCH.md`;
the overview is `docs/ARCHITECTURE.md`.

**The request:** *"I want our app to be easy and intuitive to use. Right now,
our app feels a bit clunky. I want the iOS version to be smooth to use as
well… Having a clean setting is very important. Giving the user the ability
to turn off some feature if they feel like it's too heavy or they just want to
use the simple functionality."*

> **"Does git already do this?"** Partly, and after the fact. A commit records
> *what* changed, and a good message records *why* — but only once code
> exists, only for the road taken, and never for a decision that produced no
> diff ("we will not add tags"). This file is the plan *before* the work, with
> the alternatives that were rejected, which is the half git cannot hold. The
> commit that ships a slice points back here; `BACKLOG.md` is the queue in
> between. Three artefacts, three lifetimes: plan (before), queue (until
> shipped), record (forever). The project already works this way for every
> domain change; this is the first time a UX arc gets the same treatment.

---

## 0. Diagnosis, and the one principle that governs every decision below

`UX_RESEARCH.md` §0 lists ten findings. They reduce to one sentence: **the app
has grown surfaces faster than it has grown ways to not see them.** Thirteen
preference families tune features; none removes one. The first desktop screen
asks a question before it shows the day. Starting the block happening now costs
three taps and, on an iPhone, ends in a dialog with no exit.

So the governing principle for this arc is **subtraction before addition**:
every decision below either removes something from the default screen, removes
a step from the daily loop, or gives the user a switch that removes a feature
entirely. New things are added only where they *replace* a longer path
(a *Now* card replaces a dialog; a chip replaces a hidden shortcut).

Two house rules bound everything: **glass decides nothing** (a feature switch
is read by the service that would act, not by the widget that would paint),
and **facts and taste never share a file** (every switch is `QSettings`, per
device, never synced, never a format bump). No decision below touches
`JsonStore::kFormatVersion`.

---

## UX-1 · The Features registry

*Choice.* A new header `include/FeatureRegistry.h` (domain-free, `QSettings`-backed,
in the family of `Prefs.h`) declares a **closed `enum class Feature`** and one
**registry table** — for each feature: its settings key, its user-facing noun
phrase, a one-line "what appears", its default, and its group. Two free
functions, `features::enabled(Feature)` and `features::setEnabled(Feature,
bool)`, are the only readers and writers. A new `FeaturesSettingsPage` is the
**first page** of Settings and renders the table: one row per feature, a
switch, and a cog only when the feature is on and has settings of its own.

The registry, as proposed (defaults are the product — see `UX_RESEARCH.md`
§2.12, the Spool finding that under 5 % of users ever change a setting):

| Group | Feature | Default | "Off" removes |
|---|---|---|---|
| *(core, not switchable)* | Calendar, Life areas & tasks, Upcoming, Quick capture | — | — |
| Planning | **Needs-a-block card** | on | the card in every state, the week card, the phone strip, its settings page, the `TaskCoverage` sweep |
| Planning | **Catch-up card** | on | the chip in every state (no grey ghost), the drawer, its settings page, the `MissedBlocks` sweep |
| Planning | **Special days** | on | the page, its rail button / menu entry / header action, the briefing lines that mention them |
| Focus | **Pomodoro timer** | on | the page, its tab and rail button, the mini window; the *tracker* and the tracking pill stay — they are core |
| Focus | **Block alarms** | on | start/end toasts, chimes, and the Android `AlarmService` schedule (fixing the bug where that service ignores `agenda/notifyBlockStart`) |
| Assistant | **AI assistant** (three tiers, UX-8) | **off** | the page, its tab and rail button, every ✨ affordance, the provider and memory settings pages, LLM quick-add parsing, all proactive output |
| Reminders | **Nudges** (affordability) | **off** | the red toast and the "TIGHT" chip; `AffordabilityService::sweep()` returns at its first line |
| Reminders | **Daily check-in** | **off** | the morning toast and its ledger; `CheckInService::sweep()` returns at its first line |
| Appearance | **Day summary** (the glance column / drawer) | on | the column, the drawer, the "Glance" header action |

Archive is not a feature; it becomes a section under Settings → *Data*
(UX-2). Sync and Share are tied to a session, not a switch.

*Mechanics, and the C++ they use.*
- `enum class Feature : quint8 { NeedsBlock, CatchUp, SpecialDays, Pomodoro,
  BlockAlarms, Assistant, Nudges, CheckIn, Glance, Count };` — a *scoped*
  enumeration: its names do not leak into the surrounding scope and it never
  converts to `int` by accident, so `enabled(3)` does not compile. `Count` as
  the last enumerator sizes the table.
- `constexpr std::array<FeatureInfo, size_t(Feature::Count)> kFeatures = {…};`
  — the registry is **data, not code**, the same reasoning `MobileNavBar.h`
  gives for storing each tab's page index ("the mapping is data, not
  position"). `constexpr` means the table is built by the compiler and lives
  in read-only memory; there is no constructor to run and nothing to own.
  A `static_assert` checks that every enumerator has a row, so adding a
  `Feature` without a row is a compile error, not a runtime surprise.
- `features::` is a namespace of free functions, like `prefs::`, because
  there is no state to own: the state is in `QSettings`, and a class with no
  invariants to protect is ceremony (GRASP: a class earns its existence by
  having responsibilities).
- **How the UI learns of a change.** The same way it learns of agenda hours:
  *pull, not push* (`design-addendum-settings.md` §F). After the Settings
  dialog's `accept()`, `MainWindow::applyFeatures()` re-reads the registry
  and *tells* the rail, the mobile bar, the page stack and each service.
  The rail and the bar are **rebuilt from the registry** — a page whose
  feature is off is simply not offered, and `MainWindow::showPage()` falls
  back to Calendar if asked for it. No `featureChanged` signal; a dialog that
  writes once on OK needs no live subscribers.
- **Services check the switch at the tap, not the widget.** Every policy
  service's `sweep()` opens with `if (!features::enabled(Feature::X))
  return;`. Services are still constructed (tests construct them; the debug
  panel presses them) — a disabled service is a service that declines, not
  one that does not exist. Glass follows: a card whose feature is off is not
  built.
- **Off keeps the data.** Pomodoro history, the AI keys, the needs-a-block
  dismissals all stay where they are; turning a feature back on restores it
  exactly. Switch positions never move (spatial memory).

*Why.* The research's two strongest findings on settings: toggles do not make
an app simple, **defaults and the first screen do** (Amazing Marvin's hundred
strategies produced "overwhelming" reviews and a Workflow Library to undo
them); and Nielsen's "your expert is a regular user having a rare moment" —
split *tasks* by frequency, not *people* by skill. A short list of noun-phrase
switches with honest "off" semantics is the model Obsidian's core plugins and
Todoist's Karma switch both use. The Android settings pattern supplies the
mechanics: a main switch that disables its dependents, no "Advanced" under
three items, labels that start with the noun.

*Alternatives rejected.*
- **A single "Simple mode" switch.** Divides people, not tasks; doubles every
  screen's design and test cost; hides the wrong things for everyone (NN/g;
  Nielsen on expert modes).
- **Compile-time flags.** One binary serves one person's taste; the
  distribution is three artefacts already. Taste is per device, which is
  exactly what `QSettings` is.
- **Removing features outright.** The owner uses the assistant and the
  cards; a friend wants a calendar. Both are the user.
- **Per-page "hide this" checkboxes** (the way task notes work). Scatters
  the switches; the owner's complaint is precisely that there is no one
  place.
- **A live `featureChanged()` signal with subscribers.** Would let a page
  vanish while open; the one-write-on-OK promise of the dialog already
  gives a clean moment to rebuild.

*Limits.* A switch is per device, like every preference. A disabled feature's
*facts* remain visible as ordinary UI where they are true (a missed block is
still drawn as missed; turning off the Catch-up card hides the card, not the
history). The core set is not switchable, by design.

*Tests.* `test_domain`: the registry has a row per enumerator, defaults match
the table above, unknown keys read as the default. `test_ui`: with Assistant
off, `findChild` finds no Assistant rail button and no tab opens page 6;
with Nudges off, `AffordabilityService::sweep()` emits nothing on a day that
would nudge; toggling back on restores the button in the same position.

---

## UX-2 · Settings reshaped around what the user is doing

*Choice.* The nav list becomes: **Features** · **Day & week** (agenda hours,
week start, density — UX-6) · **Alerts** (block alarms, Pomodoro sounds, pre-
warning minutes, quiet hours) · then one page per *enabled* feature that has
settings (Needs a block, Catch-up, Assistant [provider, style, memory,
tiers]) · **Data** (data file path, Archive, export later) · **About**
(version, account, sign out, "what leaves this machine"). On the phone the
dialog is a full-screen page with a chevron Back and the list as its first
screen (two levels, never three — NN/g).

*Why.* Four of five current page names are feature names a new user has not
met. HIG: group by task; show frequently changed things where they apply and
rarely changed things in Settings. Android: 15+ items warrant sub-screens;
below that, one list. The two bugs found on the way (no version shown
anywhere, no sign out) get their home in *About*.

*Alternatives rejected.*
- **Moving the Pomodoro durations into Settings.** They stay on the page —
  "a preference lives closest to where you think about it" still holds. The
  Features cog for Pomodoro opens the page, not a copy of its controls.
- **Remembering the last page.** Still rejected, for the reason
  `design-addendum-settings-nav.md` §D gave: Cancel must write nothing.

*Tests.* Every existing `objectName` the UI suite reaches (`startHourCombo`,
`aiProviderCombo`, …) keeps its name; the refactor is proven by the old suite
passing unchanged, the measure `settings-nav` §E set.

---

## UX-3 · One Back, three doors

*Choice.* A **`NavStack`** pure brain: a stack of *closers* (a closer is a
`std::function<void()>` plus a label). Every surface that *pushes* — a
SlidePanel, a dialog, a mode (placing, moving), a sub-page such as Special
days reached from Upcoming — registers a closer when it opens and removes it
when it closes. One `MainWindow::back()` pops the top closer. Three doors
call it: a **chevron Back in the header** on every pushed surface (phone),
the **Android Back key**, and on the web **`popstate`**, mirrored by JS in
`web/index.html` that calls one exported C++ function.

Two prerequisites that are decisions in their own right:
- **Every full-screen dialog gets a visible exit** — Close/Cancel leading,
  Done trailing (HIG *Sheets*). EventDialog, SyncDialog, SharingDialog and
  CompareDialog have none today; that alone is B10.
- **`exec()` becomes `open()` plus signals, at all fifteen call sites,
  including `main()`'s login.** A nested event loop cannot be a member of a
  stack; and it is the sole reason the web kit needs asyncify (UX-11).

*The web detail that decides the design.* Since iOS 16, WebKit **skips**
history entries pushed *outside user activation* and fires no `popstate` for
them (bug 248303). Qt's wasm plugin dispatches pointer events synchronously
inside the DOM handler, so a `pushState` issued from the slot that opens the
surface counts as activated; one issued from a timer, from `changed()` or
from a `deleteLater` rebuild is dropped silently. The rule: **push in the
opening slot, never later.** On `popstate` with an empty stack, do nothing —
never re-push a trap entry (the pattern QTBUG-141505's reporter used).
Switching bottom tabs never pushes (HIG and Material agree: a tab bar is not
history).

*Why.* Apple: "use the standard Back and Close buttons… don't use a text
label that says Back or Close." The header's text links ("Special days",
"Upcoming") name destinations, not direction; a user on an iPhone has no
hardware key and today no in-content exit. One stack with three doors is the
wire / brain / policy / glass shape applied to navigation: the brain is a
twenty-line class with a table test; the doors are glass.

*Alternatives rejected.*
- **Per-dialog Close buttons only.** Fixes B10's four dialogs and nothing
  else; the next drawer re-creates the bug.
- **A trap `pushState` on load, re-pushed on every `popstate`.** Fights the
  browser, breaks the edge-swipe's expectations, and is exactly what WebKit
  now ignores.
- **The Navigation API** (`navigate`/`intercept`). Shipped in Safari 26.2;
  too new to be the only path; a later enhancement.
- **Keeping `exec()` and bolting a stack beside it.** A modal loop owns the
  thread; `back()` could not reach the dialog underneath it.

*Tests.* `NavStack` table test (push/pop order, pop on empty is a no-op,
closers run once). `test_ui`: opening EventDialog on a compact window
exposes a Done button; Android-style `Key_Back` closes the topmost SlidePanel
and not the page beneath. The web half is manual (`QA_CHECKLIST.md` rows
with the probe HUD showing stack depth beside `history.length`).

---

## UX-4 · The Now card and the tracking pill

*Choice.* Two surfaces, both core (not switchable):
- **Now / Next card** at the top of the Calendar page (phone: above the
  agenda; desktop: the first element of the right column, or above the
  agenda below 840 px): the block happening now (or the next one), its
  planned window, a plan-vs-actual bar, and **one button — Start, or Stop**.
  One tap from the home screen to tracking.
- **Tracking pill** on every page while a tracker runs: title · kind ·
  elapsed · Pause/Stop · "+5" · tap returns to the block. Phone: a strip
  above the bottom bar. Desktop: a header pill plus the existing mini
  window. It appears when tracking starts and vanishes the instant tracking
  stops (HIG Live Activities: a stale persistent surface destroys trust).

The Pomodoro page stays as the *no-plan* entry and gains the name of the block
it is driving. `PomodoroEngine` stores the **phase end instant**, not elapsed
ticks, so a backgrounded or suspended app resumes correctly — the failure every
timer app's bug tracker records.

*Why.* Every planner with a timer starts it from the item (Structured's
"Focus Now", Tiimo's "Start task", Sunsama's Space bar, Reclaim's "Up
Next"); a separate timer page that makes you re-pick the item is the shape
of apps that have no plan. The ADHD study's first failure is *initiation*;
the one-tap Start is the design answer. Today the best path to the same
result is the Pomodoro tab, because the tracker link adopts the live block —
a fact no screen states.

*Alternatives rejected.*
- **Auto-start at the block's time** (Tiimo). Its users file requests to
  turn it off; a tracker that starts itself writes segments nobody chose,
  which `pomodoroDrivesTracker`'s own comment calls "an informed opt-in,
  never a surprise".
- **A full-screen focus mode.** Later, maybe; the pill gives the global
  visibility that users actually miss, at no cost to the page they are on.

*Tests.* `test_domain`: `PomodoroEngine` survives a simulated 10-minute
suspension with the right remaining time. `test_ui`: the Now card shows the
block under the fixed clock; Start writes one `Segment` through
`TrackerService`; the pill is present on every page index while tracking and
absent after Stop.

---

## UX-5 · Planning a block in one gesture; the block sheet

*Choice.*
- **Create**: tap (desktop: click) a free slot → a 30-minute block appears
  *in place* with a search field focused. Typing searches activities first,
  open tasks after; Enter on a match links it; Enter on no match plans an
  ad-hoc block with that title. Duration: drag the handle, or the pills.
  "More…" opens the editor. This absorbs F10 (live search) and settles F9
  halfway: activities lead, tasks still appear.
- **Open**: tap a block → a compact **sheet**: Start/Stop · Edit · Move ·
  Delete, and the three-way *this one / this and following / all* question
  where a schedule is involved (F8, wording from Structured's prompt with a
  consequence subline under each option). **Edit** is today's dialog with a
  Done button and the tracked-time × at a real size.
- **Resize on touch**: handles appear on the *selected* block only (F20);
  the handle rect is declared once and read by both the painter and the hit
  test — the `gripWidth()` lesson.

*Why.* Tap-an-empty-slot-creates-at-the-app's-unit is the category's one
universal (Structured 15 min, Toggl 30, Google per setting); TickTimer's unit
is the slot, so the default is already right. Handles that appear after
selection are the touch-safe form (Fantastical, Google); always-visible edge
grabs on 44 px rows are a trap. A compact sheet before the long form is how
every studied app keeps the common verbs within one tap.

*Alternatives rejected.* Keeping the grouped-list picker as the only path
(F10 asks for exactly this change); drag-to-create on touch (collides with
the pan; the hold is the only reliable touch drag, per `ReorderListView`).

*Tests.* `test_ui`: a slot tap creates a 30-minute block whose title field
has focus; typing a known activity name and Enter links it; the sheet's
Delete offers Undo (UX-13).

---

## UX-6 · Calendar legibility: Today, a view picker, three days on a phone

*Choice.* A visible **Today** button (and `T`), `←`/`→` for the period, and
a **direct view picker** — Day · 3 days · Week · Month — replacing the
cycling label. On a phone the week is **three paged days** with pinned,
tappable headers (vertical pan is time, horizontal is a *page* swipe, never a
free scroll); the seven-column week stays on desktop and medium widths.
The month grid becomes tappable (a day opens the day) or is renamed for
what it is — a review. A **density** setting with two or three steps
(Day & week page) precedes any pinch (F19).

*Why.* Today-by-right-click is unreachable on a touchscreen; cycling views
is one of the "manual fix-up" patterns reviewers call clunky. Google's 3-Day
and Notion Calendar's 1/2/3 are the touch-tested norm; Structured's seven
icon-only columns prove that seven columns on a phone means no text. Toggl,
Clockify and Notion show that density buttons are enough, and they never
collide with the vertical pan — the collision this codebase has already
documented in detail.

*Alternatives rejected.* Seven columns on the phone with abbreviations
(still illegible at ~41 dp); pinch first (gesture collision, and an
iPhone build with no haptics to confirm the grab).

*Tests.* `test_ui`: the picker switches views directly; `T` returns to today
under a fixed clock; the phone week shows exactly three date headers at
390 px; tapping a header opens that day.

---

## UX-7 · Cards: one at a time, per-item triage, never a gate

*Choice.* The needs-a-block **gate defaults off** (`needsBlock/gateEnabled`
→ `false` for new installs; existing choices are respected, because
`QSettings` only falls back when the key is absent — the v22 default-flip
pattern). Both cards become **one card at a time**, each row offering the
same four chips — **Today · Later · Done · Skip** — plus a single "Move all
to today", every action with Undo. The catch-up chip has two states, present
or absent; the "muted grey dashed" ghost goes. On the phone the amber strip
*is* the card surface, not a fourth door to it.

*Why.* This reverses `design-addendum-needs-a-block.md` §E, and the reason
must be said plainly: the research is unambiguous that **gating rituals are
the most complained-about pattern in the category** (Sunsama: "you can't skip
past it without at least acknowledging the ritual", "a twenty-minute
chore"), while the best-liked ritual UI (Structured's *Replan*) is off by
default, one card at a time, swipe to decide, undo arrow. The gate was
designed to make the user *look*; the evidence says it makes them *leave*.
The pure brains (`TaskCoverage`, `MissedBlocks`, `Reschedule`) are untouched;
only the glass and one default change.

*Alternatives rejected.* Removing the cards (they are the app's plan-vs-
actual conscience, and the owner uses them); keeping the gate on and adding
a skip (a skip on a gate is still a gate).

*Tests.* Existing `coverage::` and `missed::` tables unchanged. `test_ui`:
with no `needsBlock/gateEnabled` key the glance numbers are visible at once;
the card shows one item; *Later* removes it and Undo returns it.

---

## UX-8 · Quiet by default: assistant tiers and a manners budget

*Choice.* The **AI assistant** feature has three tiers, one control:
- **Off** (default, and the state when no provider is configured): nothing
  AI-shaped anywhere — no tab, no ✨, no proposal cards, no LLM quick-add, no
  nudges or check-ins. `DayBriefing` text (true regardless of a model) and
  the memory file (a document the user owns) remain.
- **Ask-only** (the default once a key exists): the Assistant page, the
  intake interview when opened, LLM quick-add. *No* proactive output.
- **Proactive**: unlocks the two separate switches **Nudges** and **Daily
  check-in** (UX-1), each with a daily cap (start at 3), quiet hours, never
  during a running tracker or Pomodoro, never two unseen cards (aggregate),
  **"Snooze today"** on every card, and an inline **"Turn this off"** on
  every card. Settings shows today's count ("2 nudges today, cap 3").

Beside the switch, one sentence generated from the live `ai::Provider` value
so it cannot drift: *"When on, the text of your tasks, blocks and your memory
file is sent to <provider> using your key. Nothing is sent when Off. The
TickTimer server stores none of it."*

*Why.* Every complaint cluster around planner AI is "it moved X and told me
later" or "it keeps talking" (Motion, Reclaim, Copilot's "Wrap up your day"
with no toggle). Todoist's rule — invocation-only unless a specific proactive
feature is opted in — is the model closest to TickTimer's size. Microsoft's
HAX guidelines G8 (efficient dismissal), G17 (global controls) and G18
(notify about changes) are the checklist. The write boundary already
guarantees the assistant never *acts*; the UI must make the guarantee
visible. Because code decides *when*, the budget is pure policy in the
services — the model never sees it.

*Alternatives rejected.* One AI on/off only (users want the chat without the
nagging); keeping nudges and check-ins unswitched (they are the only two
features in the app with no setting at all).

*Tests.* `test_domain`: the budget table — fourth nudge of the day is
withheld; a nudge during tracking is withheld; "snooze today" withholds until
midnight under the fixed clock. `test_ui`: tier Off builds no Assistant
button and no ✨ on the capture sheet.

---

## UX-9 · Capture that works without a keyboard

*Choice.* The capture sheet gets **Add** and **Done** buttons; the parse
preview becomes **chips** (date · time · priority · repeat · #area), each
removable with one tap, and Esc or a "keep as text" chip drops all
recognition for that word; recognised words **leave the title by default**;
the AI parse is a visible **"Ask AI"** button, shown only when the assistant
is Ask-only or above; **date chips** (Today · Tomorrow · This weekend · Next
week · Pick…) sit under the field; the FAB is on **every** page. The hint
text grows from 10 px to body size, or goes.

*Why.* The sheet has no buttons today: Enter commits, Esc dismisses,
Ctrl+Enter asks the AI — on a phone two of the three do not exist, and the
third is a keyboard key the user may not find. Todoist's click-to-un-parse,
Apple Reminders' confirm-the-parse suggestion, and Akiflow's visible symbol
row are the conventions; TickTick and Microsoft To Do both *had* to add
"remove the date words" after shipping without it.

*Alternatives rejected.* A separate "advanced" capture dialog (progressive
disclosure says two levels: the chips are the second).

*Tests.* `test_nlp` unchanged (the parser is untouched). `test_ui`: the Add
button commits the same task Enter does; removing the date chip yields a task
with no due date and the date word back in the title.

---

## UX-10 · Empty states that teach one thing, and a sample day

*Choice.* Every page's empty state becomes one sentence and one action, in
user vocabulary, correct for the device ("Add a life area below", never "on
the left" on a phone). The first run offers **"Try a sample day"** — the demo
planner that `tools/screenshot.cpp` already builds through the real `AppData`
doors moves into a shared `SampleData.h/.cpp` (domain layer: no widgets), so
the screenshot tool and the app share one fixture and it cannot drift. The
permanent instruction subtitles ("6 AM to midnight · 30-minute slots · click
a free slot…") and developer prose ("derived live, stored nowhere") are
removed from loaded screens; the one-line gesture hint stays in the *empty*
agenda, where NN/g says a contextual cue belongs.

*Why.* NN/g's three rules for empty states (say the state, one contextual
cue, a direct path — including demo data); Structured's two seeded tasks;
"time to first value" is the activation moment for productivity apps and a
forced tutorial is the trap. Moving the fixture is also a small architecture
lesson: a *tool* that owns domain knowledge is a second implementation waiting
to drift.

*Alternatives rejected.* A wizard or tour (staged disclosure is not
progressive disclosure, and it stands between the user and the first task);
seeding real-looking data silently (a planner that starts full is a planner
the user did not write).

*Tests.* `test_domain`: `sampleday::build(AppData&, today)` produces a
planner that passes every integrity rule and has a block under the now-line.
`test_ui`: each page's empty state contains its action control.

---

## UX-11 · The iPhone build: measure, then remove asyncify, then tune

*Choice, in order.*
1. **Instrument before optimising** (Sites: measure real behaviour). Behind
   the existing `?probe` switch, `web/index.html` draws a HUD over the
   canvas: rAF-gap p50 / p95 / max and the count of gaps > 50 ms (Safari has
   no long-task observer, and a wasm-bound main thread cannot service rAF,
   so a gap *is* a long task), reset per scenario (idle, flick, page switch);
   and a **startup waterfall** — script start, `qtLoad`, first and last
   `onProgress` byte, compile, instantiate, `onLoaded`, first `paintEvent`
   (published from C++ through one exported setter), beside the
   `first-contentful-paint` entry and the wasm Resource Timing entry
   (`transferSize` 0 = cache hit). All drawn on the page; nothing in a
   console an iPhone cannot show.
2. **Remove asyncify** by finishing UX-3's `exec()` → `open()` conversion
   and building against the stock single-threaded kit. Emscripten prices
   asyncify at roughly half again in size and speed; `docs/WEB.md` records
   the wire size rising from 5.8 to 8.1 MB when it arrived.
3. **Startup hygiene**: content-hashed file names with `Cache-Control:
   immutable`, brotli, the splash showing the real `onProgress`, deferring
   font and settings work past the login page's first frame; a
   service-worker precache only after the "two copies of the current
   version" trap (`design-addendum-deployment.md`) is extended to cover the
   third copy it would create.
4. **Shell CSS**: `touch-action: none` on the canvas container,
   `overscroll-behavior: none`, body `position: fixed`,
   `env(safe-area-inset-bottom)` passed to Qt as the bottom bar's margin,
   `-webkit-user-select: none`, `-webkit-touch-callout: none`.
5. **Repaint area**: verify from the HUD's paint counter whether a scroll
   frame repaints the viewport or the window; at DPR 3 a full-window frame is
   roughly 2.96 Mpx rasterised and 11.8 MB copied, so halving the area is
   the single largest lever Widgets has.
6. Confirm the build is on a Qt 6.11.x that carries the iOS touch fixes
   (QTBUG-143428, 143294, 141505) and re-test combo popups inside dialogs.
7. A DPR experiment last, only if step 5 shows the frame is pixel-bound.

*Why.* B11 is unanswerable today: nothing records the phases, and the only
number we have is the wire size. Every step above is cheap to measure and
reversible; the expensive ones (threads, SIMD, a Qt Quick port) have no
benchmark behind them and are **not** proposed.

*Alternatives rejected.* Multithreaded Qt (needs cross-origin isolation
headers, buys nothing for a raster-bound UI); SIMD (Qt has no SIMD code
paths; source build); a Qt Quick front end (a rewrite is not a tuning step;
`design-addendum-web.md` §A's reason for the same C++ stands).

*Tests.* None automated run on the web (the suites are fenced off there);
the HUD *is* the test, and `QA_CHECKLIST.md` gains a row per scenario with
the numbers to record.

---

## UX-12 · One visual language

*Choice.* **One painted icon set**: `paintNavIcon()` generalises to
`icons::paint(QPainter&, QRectF, Icon, QColor)` and the rail, the close
buttons, the chevrons, the check and the avatar use it; every typed glyph on
a phone surface goes (U+2715, U+25BE first — the code already knows they draw
as boxes). Phone tabs get **labels** (HIG and Material both label tab bars).
The eight hex colours outside `Theme.h` move in. Every control on a compact
screen meets the 48 dp floor (SlidePanel ×, PickActivity ×, the colour
swatch, the banner ✕, the tracked-time ×). A **copy pass** replaces developer
vocabulary with the user's ("Upcoming — tasks with a date", not "derived
live, stored nowhere"); status chatter never becomes an Android notification.
The avatar fallback is a person glyph, never "?".

*Why.* `MobileNavBar.h` already made the argument: no resource pipeline,
cannot fail on a device's fonts, scales with the pixel ratio, takes the theme
colour. Two vertical pickers that highlight differently "make a UI feel
assembled rather than designed" (`settings-nav` §E) — the same is true of two
close glyphs and seven rail glyphs. Reviewers' *clean* means little chrome
and one visual focus.

*Alternatives rejected.* An SVG/icon-font resource pipeline (would work; adds
a `.qrc`, a font to ship on three platforms, and a second way to draw an icon
beside the one that exists).

*Tests.* A `test_ui` sweep: no visible label on a compact window contains a
character from the known-bad set; every `QAbstractButton` on a compact
window has `minimumSizeHint()` ≥ 48 in both axes or is in a documented
exception list (the agenda slot, by `responsive` §3.55).

---

## UX-13 · Destructive verbs: undo by default, confirm only the irreversible

*Choice.* Every × that deletes — a task (Upcoming, task rows), a block, a
special day — goes through the **Undo bar** (10 s), the way calendar moves
already do. "Archive area" moves out of the page header into the row menu
and also offers Undo. **"Delete forever"** (Archive) is the one verb that
confirms, because it is the one that cannot be undone. The Repeats combo
stops destroying a schedule on change and asks the F8 scope question.

*Why.* Only calendar drags, moves and swaps have undo today; everything else
is instant and silent. HIG: "prefer letting people undo"; the project's own
rule (recorded in memory after an earlier correction): *confirmation does not
replace undo*. Google's un-restorable "this and following" delete is the
documented regret to avoid.

*Alternatives rejected.* Confirmation dialogs everywhere (they train the
reflex that dismisses them; the house rule already rejected this).

*Tests.* `test_ui`: deleting a task from Upcoming shows the Undo bar and Undo
restores the same task id; "Delete forever" shows a confirmation and Cancel
leaves the archive unchanged.

---

## UX-14 · Desktop keyboard

*Choice.* `T` today · `←`/`→` previous/next period · `1`/`3`/`7`/`M` views ·
`Ctrl+,` Settings · `?` a shortcut sheet. Small, and listed once in the
sheet rather than scattered across tooltips.

*Why.* Three shortcuts exist in the whole app; the category's desktop users
expect `T` and arrows everywhere (Toggl, Notion Calendar, Sunsama).

---

## The change plan — slices, in the order they should be done

Ranked by the backlog's own criteria, **risk → coverage → criticality**
(Larman's iteration-planning order). Each slice ships with its own short
section appended to this file (the detail of what was actually built, and
any deviation), its QA rows, and tests. Nothing in a later slice is blocked
on an earlier one except where stated.

| # | Slice | Decisions | Files most touched | Tests owed | Backlog |
|---|---|---|---|---|---|
| 1 | **Back and exits** — `NavStack`; Close/Done on the four dialogs; `exec()` → `open()` everywhere including `main()`; web `popstate` bridge | UX-3 | `MainWindow`, `main.cpp`, `LoginDialog`, `EventDialog`, `SyncDialog`, `SharingDialog`, `CompareDialog`, `ResponsiveWatcher`, `web/index.html`, new `NavStack.h` | NavStack table; dialog exits; Key_Back pops one level | B10 → F21 |
| 2 | **The web HUD** — rAF-gap and startup waterfall behind `?probe` | UX-11 step 1 | `web/index.html`, one exported setter in `main.cpp` | manual rows in QA | B11 |
| 3 | **Features registry and Settings** — `FeatureRegistry.h`, `FeaturesSettingsPage`, the reshaped nav, services declining when off, About with version and sign out | UX-1, UX-2, UX-8 (tiers) | new `FeatureRegistry.h`, `SettingsPages`, `SettingsDialog`, `MainWindow::applyFeatures`, `MobileNavBar` wiring, every `*Service::sweep()` | registry table; off removes nav; sweep declines | F22 |
| 4 | **Now card and tracking pill** — plus end-instant persistence in `PomodoroEngine` | UX-4 | new `NowCard`, new `TrackingPill`, `PlannerPage`, `MainWindow`, `PomodoroEngine` | suspension test; Start writes one Segment; pill on every page | F23 |
| 5 | **Small-surface pass** — capture buttons and chips; undo on deletes; painted icons, labels, floors, copy; the Pomodoro footnote clip; `AlarmService` reading the alarm switch | UX-9, UX-12, UX-13 | `QuickCaptureOverlay`, `QuickAddPreview`, `UndoBar` call sites, `MobileNavBar` → `icons::`, `Theme.h`, `SlidePanel`, `TaskDetailForm`, `AlarmService` | undo restores; glyph sweep; floor sweep | F24, B12, B13 |
| 6 | **Calendar** — inline create and the block sheet; Today, view picker, three-day phone week, tappable headers and month; density setting | UX-5, UX-6, UX-14 | `AgendaWidget`, `WeekAgendaView`, `PlannerPage`, `PickActivityDialog` (retired or reduced), `ReviewWidgets` | slot-tap creates; picker; three headers at 390 px; `T` | F25 (absorbs F10, settles F9 halfway, opens F20) |
| 7 | **Cards and manners** — gate default off; per-item triage with undo; nudge/check-in budget, snooze, inline off | UX-7, UX-8 | `NeedsBlockCard`, `CatchUpCard`, `GlancePanel`, `AffordabilityService`, `CheckInService`, `Prefs.h` | budget table; gate default; triage undo | F26 |
| 8 | **Empty states and the sample day** — `SampleData` moves out of the tool | UX-10 | new `SampleData.h/.cpp`, `tools/screenshot.cpp`, every page's empty state | sample passes integrity; empty-state actions | F27 |
| 9 | **Web tuning by the numbers** — non-asyncify kit, caching, shell CSS, repaint area | UX-11 steps 2–7 | `tools/build-wasm.bat`, `web/`, `deploy/Caddyfile.example`, `docs/WEB.md` | HUD numbers before/after in QA | B11 closes |

Slice 1 first because it is the highest risk (it restructures startup) and
the one that unblocks testing the iPhone at all; slice 2 second because every
later web decision depends on its numbers; slice 3 third because it is the
owner's stated priority and everything after it can hide behind a switch.

**Fences — what this arc deliberately does not touch.** The domain model,
the JSON format (no bump; `SampleData` uses existing doors), sync and the
merge, the write boundary (`AssistantVerbs.h` is not opened), the 30-minute
grid, and the decision that the same C++ runs on every platform. If a slice
finds it needs any of these, it stops and gets its own addendum.

**What "done" looks like, measured.** The two numbers from
`UX_RESEARCH.md` §0, after the arc: *taps to start the block happening now on
the phone* = 1; *settings that remove a feature from the screen* = 9 of 9
switchable features. Plus the HUD's startup waterfall and p95 frame gap on
the owner's iPhone, recorded in `QA_CHECKLIST.md` with a date.

---

## Slice 1 — shipped 2026-11-09: Back and exits (UX-3)

*The record of what was actually built, and where it deviated from the plan
above.*

**Built.**
- `NavStack` (`include/NavStack.h`, `src/NavStack.cpp`, `DOMAIN_SOURCES`): a
  stack of closers with `push / remove / back / depth / topLabel`, an
  observer for depth changes, and one process-wide instance
  `NavStack::app()`. `back()` pops before it runs the closer.
- Registration without ceremony: every top-level `QDialog` is pushed from the
  app-wide dialog fitter on its Show event and removed on Hide (and on
  `destroyed`); `SlidePanel` pushes in `open()` and removes in
  `closePanel()`; `MainWindow::pushPage()` pushes a return-to-origin closer
  and `reflectCurrentPage()` drops it the moment a tab or rail button moves
  on.
- Three doors: the phone header's ‹ (`backBtn`, shown in the avatar's slot
  while a page is pushed), Android's `Key_Back` (the fitter, application-wide,
  consumed only when something was open), and the web's `popstate`
  (`WebNav.cpp` exports `ticktimer_back_to(depth)`, returns the depth still
  open; `web/index.html` mirrors depth into `history` and suppresses the
  `popstate` it causes itself).
- Exits: `doneButton` in `EventDialog`'s header row; `closeButton` on
  `SyncDialog`, `SharingDialog` (bottom, trailing) and `CompareDialog` (in the
  pinned nav row).
- `exec()` → `open()` at every site: 19 dialogs, 2 `QInputDialog`, 2
  `QColorDialog`, 3 `QMessageBox`, 4 `QMenu` (→ `popup()`), and `main()`
  (window held in a `std::unique_ptr`, `quitOnLastWindowClosed` off during
  the gate). `TaskDetailPanel::resolveUnsavedEdits` became continuation-
  passing; the modal task-detail loop became a chain of `open()` calls.

**Deviations from the plan, and why.**
- The context menus were converted too, although UX-3 named only dialogs:
  `QMenu::exec()` is a nested loop as well, and leaving four would have made
  "no `exec()` left" false and kept asyncify necessary.
- `pushPage()` keeps ONE pushed page, replacing rather than stacking: a trail
  Upcoming → Special days → Archive → Back → Special days is history nobody
  built; Back returns to the origin of the latest push.
- On the phone the header action on Special days ("Upcoming") is gone; the
  chevron is the way back. The desktop keeps the pair, where the rail already
  shows the way.
- Sync and Share dialogs are not exercised by `test_ui` (they need a live
  service); the Close button is asserted on EventDialog and CompareDialog and
  shares the same line in the other two.
- One existing test changed its mind on purpose:
  `theGlanceLivesInADrawerOnThePhone` asserted that Special days shows an
  "Upcoming" link in the header as its way back. It now asserts the chevron
  (visible, avatar hidden, click returns to Upcoming) - the test encoded the
  old design, and the new one is the decision above.
- A drawer destroyed while open left its entry on the stack (found by the
  Key_Back test, which met four stale "drawer" entries from earlier tests).
  `SlidePanel` gained a destructor that removes its token - the same lesson
  as `~MainWindow`: whoever pushed must also remove on death, because a
  `QPointer` makes a stale closer harmless to RUN but it still COUNTS.

**Tests added.** `test_domain`: three NavStack tables (top-only pop,
mid-stack remove + observer order, pop-before-close). `test_ui`: dialog exits;
Back closes the dialog before the drawer; `Key_Back` delivered to an unrelated
widget closes the drawer and is left alone at the root; a pushed page shows
the chevron, Back returns to the origin, a tab drops the entry.

**Not verified.** The web half, which needs an iPhone and the live server:
a QA row now, with the probe HUD (slice 2) as the instrument.

**Backlog.** B10 closed, F21 shipped; both lines deleted.

---

## Slice 2 — shipped 2026-11-09: the web HUD (UX-11, step 1)

**Built.**
- `web/index.html`: behind the existing `?probe` switch, a DOM HUD above the
  Qt canvas. Frame gaps from a `requestAnimationFrame` loop (p50 / p95 / max /
  count over 50 ms; tap to reset per scenario), the C++'s paint count and
  device pixels per second, NavStack depth beside `history.length`, the wasm
  module's wire size and cache status from Resource Timing, and a startup
  waterfall: `script`, `qtLoad`, `download-first`, `download-done`,
  `onLoaded`, the C++ marks, and `first-contentful-paint`.
- `include/WebPerf.h`, `src/WebPerf.cpp` (`UI_SOURCES`): `webperf::mark()`
  (synchronous `EM_ASM` into `window.ttMark`) and `installPaintCounter()`
  (an application filter counting `QEvent::Paint` on top-level windows and
  summing their dirty area × DPR², reported once a second). Both empty off
  the web; the counter is installed only when `TICKTIMER_PROBE` is set.
- `main.cpp` marks `main`, `theme`, `login-open` and `first-loop` (a
  zero-timer after `open()`: the first turn of the event loop).

**Deviations.** None from the plan; the "DPR experiment" and the Qt
calibration run (steps 4–5 of the measurement plan) are deliberately not
built — they are things to DO with the HUD, not more HUD.

**Not verified.** Nothing here runs in the test suites (the web is fenced
off) and the HUD has not been seen on an iPhone: `/app/` must be redeployed
(release step 7) and the owner must open it with `?probe`. The page script is
syntax-checked; the C++ is compiled for WebAssembly in the build that
accompanies this slice. B11 stays open until numbers exist.

---

## Slice 3 — shipped 2026-11-09: the Features registry and the reshaped Settings (UX-1, UX-2, UX-8 in part)

**Built.**
- `include/FeatureRegistry.h` (header-only, `UI_SOURCES` for visibility, Core-only
  includes): `enum class Feature` (NeedsBlock, CatchUp, SpecialDays, Pomodoro,
  BlockAlarms, Assistant, Nudges, CheckIn, Glance), `enum class Group`, a
  `constexpr std::array<Info, Count>` registry with key / title / "what
  appears" / group / default, two `static_assert`s (one row per enumerator,
  in order), and `enabled()` / `setEnabled()` over `features/<key>`.
  Defaults as the plan's table: Nudges, Daily check-in and the AI assistant
  **off**; the assistant's default is computed - an install with a usable
  provider (a key, a developer env var, or a local server) reads as **on**,
  because configuring a key was a choice.
- `FeaturesSettingsPage`, first in Settings: a row per feature under its
  group heading, a checkbox named `feature_<key>`, one line of what appears;
  the core set is written down as not a switch. `toggled()` lets the dialog
  hide a feature's own pages from the nav immediately (Needs a block,
  Catch-up, Assistant + Memory); the phone's section picker became
  data-mapped (items carry their stack index) so it can skip hidden rows.
  Save stays one write on OK; Cancel writes nothing.
- `AboutSettingsPage`, last: the version (shown nowhere before), who is
  signed in, the planner file path, what leaves this machine (generated from
  the live provider and the assistant switch), and **Sign out**, which the
  window answers by forgetting the device token and the last user and
  quitting - the next launch asks who you are. The Agenda page is titled
  **Day & week**.
- "Off means gone", read at the tap: `MainWindow::applyFeatures()` (after
  construction and after Settings) hides rail buttons and phone tabs
  (`MobileNavBar::setTabVisible`), returns to the calendar if the current
  page went off, re-aims the header action, and tells the planner about the
  Day summary (`PlannerPage::setGlanceEnabled`: the desktop column, the
  drawer, the Glance action and the amber strip). `NeedsBlockCard` and
  `CatchUpCard` hide themselves at the top of `refresh()`, and the
  needs-a-block gate reads as open while its card is off. The Special days
  door on Upcoming and in the profile menu follow their switch.
  `AffordabilityService::sweep()` and `CheckInService::sweep()` return at
  their first line when off; the check-in's OS alarm extras are skipped;
  `AlarmService::derive()` drops block alarms when the feature is off **or**
  `agenda/notifyBlockStart` is off (closing B13: Android's OS alarms ignored
  the pref). The TIGHT chip on Upcoming belongs to Nudges. Quick capture's
  hint drops "Ctrl+Enter asks AI" and Ctrl+Enter answers "Ask AI is off
  (Settings → Features)" while the assistant is off.

**Deviations from the plan, and why.**
- UX-8's three tiers are implemented as two switches rather than one
  three-way control: *AI assistant* (on = Ask-only) and the *Reminders* pair
  (Nudges, Daily check-in) as the proactive half. The nudges and the
  check-in run with or without a model (the code decides and computes; the
  model only phrases), so making them depend on the assistant switch would
  have hidden a non-AI feature behind an AI one. The budget, quiet hours and
  "snooze today" stay in slice 7.
- The *Alerts* and *Data* pages from UX-2 were not built: the alarm switch
  is a Features row and the agenda's notify checkbox stays on Day & week;
  Archive stays a page. Below the Android threshold of fifteen items, two
  more pages would have been sprawl of their own.
- One existing test changed its contract on purpose
  (`captureOverlayAiWithoutKeyExplainsItself`): with no key the assistant now
  defaults off, so the first sentence a person meets is where the switch is,
  not a complaint about a key for a feature they never turned on; the old
  "missing key" guidance is asserted with the feature switched on.

**Tests added.** `test_domain`: the registry is closed and self-describing
(unique non-empty keys and strings, one row per enumerator, the documented
defaults). `test_ui`: the Features page lists a checkbox per feature, hides
a feature's nav row on toggle, writes only on OK; a feature that is off has
no rail button and no tab, and standing on its page returns to the calendar;
the needs-a-block card is gone and the gate open while its feature is off,
and both return when it is on; About shows the version and relays Sign out.

**Not verified.** How the Features page reads on the phone (the dialog is
full screen there; the rows wrap). The sign-out flow end to end (quit and
relaunch) is a QA row.

**Backlog.** F22 shipped, H3 answered (About and Sign out exist), B13 closed;
lines deleted.

---

## Slice 4 — shipped 2026-11-09: the Now card and the tracking pill (UX-4)

**Built.**
- `NowCard` (`include/NowCard.h`, `src/NowCard.cpp`): in the planner's banner
  slot above the timeline on every shell. Derived on each refresh from the
  tracker, the data and the tracker's clock: while tracking, the state, the
  block's label, the live clock and **Stop**; while a block is live and
  nothing is tracked, "Now", the block and **Start** (one tap, through
  `TrackerService::startFocus`, which keeps the window guard); otherwise the
  next block today with no button; nothing today, hidden. A tap on the body
  opens the block. Refreshes on the tracker's `stateChanged`/`tick`, on
  `AppData::changed`, and every 30 s for block boundaries.
- `TrackingPill` (`include/TrackingPill.h`, `src/TrackingPill.cpp`): a layout
  child between the pages and the phone's tab bar, shown while the tracker
  is not idle on every page except the calendar (`setPageSuppressed`, set
  from `reflectCurrentPage`). State · label · clock · **Stop**; a tap goes to
  the calendar and opens the block (`PlannerPage::openBlock`).
- `PomodoroEngine` measures elapsed time: each tick subtracts the seconds
  that passed since the last one (never less than one), measured against an
  injectable `nowProvider`; `start()` restamps so paused time never counts.
  A phone that suspended the app resumes with the right number.

**Deviations from the plan, and why.**
- The Now card sits in the agenda's banner slot on the desktop too, not at
  the top of the glance column: the column is hidden below 840 px and when
  the Day summary feature is off, and the one place that is always there
  when the day is on screen is above the day.
- The desktop's existing mini timer stays as it is; the pill is the one new
  global surface on every shell. "+5 / +15 / to block end" and a pause on
  the pill are not built: the tracker has no pause (stop and start again is
  the honest verb), and extending belongs with the Pomodoro's own controls.
- No Live Activity / ongoing notification: Qt cannot reach the former and
  the web has neither; the Android notification can join the pill later.

**Tests added.** `test_domain`: the engine measures elapsed time (a tick
with no time behind it still counts one second; a ten-second gap is caught
up in one tick; paused time never counts). `test_ui`: the Now card offers
Start for the live block and tracking begins with one click, offers Stop
while tracking, shows the next block with no button between blocks, and
hides when nothing is left; the pill is hidden when idle, visible while
tracking with the state and label, steps aside when suppressed, and Stop
ends tracking.

**Not verified.** The card's height on a 360 px phone with a long label
(the width gate test runs on the pages; the card wraps nothing yet).

**Backlog.** F23 shipped; line deleted.
