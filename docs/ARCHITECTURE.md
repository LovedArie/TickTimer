# TickTimer — Architecture (arc42, with the 4+1 views)

*Record · written 2026-11-09 against **31.2.0** · the "Software Architecture
note" that `08_DevelopmentCase.md` §2 declares as "Minimal — a short note" now
has a shape.*

> **What this document is, and is not.** It is the one-stop overview of the
> system: the twelve arc42 sections, with Kruchten's 4+1 views folded into the
> sections where arc42 puts them. It is **not** where decisions are argued.
> This project already has a decision record — every `docs/design-addendum-*.md`
> is an Architecture Decision Record in all but name (choice → why →
> alternative rejected, written *before* the code) — and §9 below is the index
> that says so. It is also not the queue: open problems live in
> `docs/BACKLOG.md` and nowhere else.
>
> **On sources.** None of the project's named references (Larman, Bass /
> Clements / Kazman, Farley, Sites, Stroustrup, the Qt docs, the Core
> Guidelines) define arc42, 4+1 or the ADR form. arc42 is Starke & Hruschka's
> template; 4+1 is Kruchten's 1995 view model; the ADR is Nygard's 2011 note.
> What the named references *do* give is the principle underneath all three:
> Bass / Clements / Kazman's rule that an architecture is documented as a set
> of **views**, each answering one kind of question (module structure,
> runtime components and connectors, allocation to hardware), because no
> single diagram can answer them all. 4+1 is one particular choice of views;
> arc42 is one particular table of contents around them.

## How 4+1 maps onto this document

| Kruchten view | Question it answers | Where it lives here |
|---|---|---|
| **Logical** | what are the concepts and how do they relate | §5.1 (domain) and §5.2 (layers) |
| **Development** | how is the code organised for the people building it | §5.3 (CMake targets, source lists, the suites) |
| **Process** | what runs when, what is concurrent, what drives what | §6 |
| **Physical** (deployment) | what runs where, what talks over what wire | §7 |
| **+1 Scenarios** | the few use cases that exercise all four views at once | §6.1–§6.5 and §10 |

---

## 1. Introduction and goals

### 1.1 What TickTimer is

A **plan-versus-actual time tracker** for one person and a handful of people
they know. You plan a day in 30-minute blocks (6 AM to midnight), each block
belonging to a *life area* through an *activity* or a *task*; a tracker records
what actually happened inside each block as focused / break / distracted time;
the app derives every summary live and never stores an answer it could
compute. `docs/01_Vision.md` is the positioning statement; the sentence that
matters most from it: *it credits every part of a balanced life rather than
labelling non-work time "unproductive"*.

### 1.2 Quality goals (ranked)

These are the goals the architecture is judged against, in order. Where two
collide, the higher one wins. The ranking is a decision, and §9 points at the
records that made it.

| # | Quality | What it means here | Standing evidence |
|---|---|---|---|
| 1 | **Data safety** | a user's planner is never silently lost, truncated or rewritten by an older binary | atomic `QSaveFile` writes; the format floor (`design-addendum-format-floor.md`); the three-way merge with a stored base |
| 2 | **Honesty of the numbers** | a figure on screen is derived from raw facts at the moment it is shown | `Stats` is pure; *derive, don't store* (design-doc §3.5) |
| 3 | **Usability** | the core loop (plan a block, start it, see the day) costs a few taps and reads the same on a 360 px phone and a 1920 px desktop | `design-addendum-responsive.md`; the new UX record, `design-addendum-ux-simplification.md` |
| 4 | **Modifiability** | a new feature is a new page and a new service, not an edit to twelve files | the `AppData::changed()` spine; the `SettingsPage` contract; wire / brain / policy / glass |
| 5 | **Testability** | every judgement is a pure function a table of microsecond tests can pin | `SyncPlan::decide`, `Compare`, `MissedBlocks`, `TaskCoverage`, `ChatSession`, `QuickAddParser`, …; injection seams (`setNowProvider`, public `sweep()`) |
| 6 | **Privacy** | nothing leaves the machine unless the user configured a destination and can read what is sent | own server, opaque blob; `docs/AI.md` lists exactly what a provider receives |

Usability sits third, not first, on purpose: a smooth app that loses a week
of schedules is worse than a clunky one that does not. The UX work this
document was written alongside is bounded by goals 1 and 2 at every step.

### 1.3 Stakeholders

| Who | Cares about |
|---|---|
| the owner (sole developer, primary user) | learning C++/Qt properly; an app they actually use every day |
| the handful of invited users (family, friends) | it works on *their* device (Windows, Android, iPhone-via-web), without an app store, and does not nag |
| a future reader of this repo | finding the reason behind any line in under five minutes (`docs/READING_GUIDE.md`) |

## 2. Constraints

| Constraint | Consequence |
|---|---|
| **C++17, Qt 6 Widgets, nothing else** | no QML, no JS front end, no third-party C++ libraries; every platform runs the *same* Widgets code |
| **No app store on any platform** (`design-addendum-deployment.md` §A) | Windows zip/installer, sideloaded APK, and WebAssembly for iPhones; nothing auto-updates |
| **One developer, learning project** (`CLAUDE.local.md`) | teaching beats shipping speed; every domain-touching change enters through a design addendum first |
| **Private software for known people** | no telemetry, no analytics, no crash reporting that phones home; "what drives engagement" is answered by design, never by measurement of users |
| **The web build is single-threaded with asyncify** (`docs/WEB.md`) | no `SharedArrayBuffer`, no worker threads; `QDialog::exec()` works only because the Qt kit was built with asyncify |
| **`QSettings` is per machine, `data.json` syncs** | a preference can never change the meaning of stored data; features are switched per device |

## 3. Context and scope

### 3.1 Business context

```
            ┌────────────────────────────────────────────┐
  owner ───▶│  TickTimer (desktop · Android · web/iPhone) │◀─── invited users
            └───────┬─────────────────┬───────────────────┘
                    │ JSON over HTTPS │ JSON over HTTPS (optional, per user)
                    ▼                 ▼
          ticktimer-server       an LLM provider the user chose
          (login · sync ·        (Anthropic, OpenAI-compatible,
           share · version)       Groq, Ollama, LM Studio, OpenRouter)
```

- **ticktimer-server** is the only party the app *must* talk to, and only to
  log in; everything else is local-first and the app runs fully offline
  (`design-addendum-offline-and-devices.md`).
- **An LLM provider** is optional, chosen and keyed by the user; what it
  receives is enumerated in `docs/AI.md`. The code decides *when* to speak and
  *what is true*; the model only phrases (`design-addendum-assistant.md`).

### 3.2 Technical context

| Interface | Protocol | Defined in |
|---|---|---|
| app ↔ server | HTTP/1.1 + JSON, `Authorization: Bearer` session token, eleven routes | `docs/SERVER.md` "The API" |
| app ↔ LLM provider | HTTPS + JSON, two dialects (Anthropic, OpenAI-compatible) | `LlmProvider.h`, `docs/AI.md` |
| app ↔ disk | one JSON document per account (`data-<user>.json`), a base copy for merging, `QSettings` for taste | `JsonStore`, `Prefs.h` |
| app ↔ OS | notifications (tray popup / Android `NotificationManager` via JNI / none on web yet), sound via Qt Multimedia where present | `Notifier.h`, `DesktopNotifier`, `AndroidNotifier` |
| web shell ↔ browser | `web/index.html` sizes the canvas to `visualViewport`, shows boot progress, is installable | `docs/WEB.md`, `design-addendum-web.md` |

## 4. Solution strategy

Five sentences carry the whole design; everything else is consequence.

1. **One aggregate root, one signal.** `AppData` owns every container,
   enforces every integrity rule inside its mutation methods, and ends each
   mutation with `emit changed()`. Autosave, every page, every service hangs
   off that signal. The UI cannot corrupt the data because it cannot reach it
   except through a door that validates. (GRASP: Information Expert and
   Controller both point at `AppData`; the signal is the Observer pattern.)
2. **Facts and taste never share a file.** `data.json` holds facts about your
   time and syncs; `QSettings` holds how *this machine* shows them and never
   syncs. A preference therefore can never change what stored data means.
3. **Every judgement is a pure function; every socket is a thin client; policy
   sits between.** The repeating shape is wire → pure brain → policy → glass.
   New networked and AI features follow the family rather than inventing a
   fifth pattern.
4. **Derive, don't store.** Summaries, the Upcoming list, countdowns, the
   "needs a block" list, the missed-block verdict: all computed when asked.
   A stored answer can drift and lie.
5. **The same C++ on every platform.** Android and the iPhone (through
   WebAssembly) run the Widgets code unchanged; the layout adapts by the
   width a container was handed, not by platform `#ifdef`s
   (`design-addendum-responsive.md`).

## 5. Building block view

### 5.1 Logical view — the domain

```
Folder ──< Category (life area) ──< Activity ──< Event (planned block) ──< Segment (tracked time)
                     │                                  ▲
                     └──────────────< Task ─────────────┘  (a block may be a task block)
                                       │
                                       └──< Task (piece, via parentId)
Schedule ──< Event (occurrences by scheduleId)      SpecialDay (yearly dates)
```

- **Reference, don't copy**: every arrow is an id, never an embedded copy and
  never a pointer into a `QVector` (design-doc §3.4; the pointer rule in
  `AppData.h`).
- **Event vs Segment** is the plan-versus-actual split the app exists for
  (§3.2). A block spans 1–4 slots; a segment is a timestamped interval with a
  kind: focus, break, distracted.
- **Task** is its own class, not fields on Activity (§3.9); a piece is a Task
  with a `parentId` (`design-addendum-subtasks.md`).
- **Schedule** is a rule that materialises occurrences; `skipDates` is "the
  one piece of state a purely-derived design would not need"
  (`design-addendum-schedules.md`).

The full model with every attribute: `docs/design-doc.md` §2 and
`diagrams/app_architecture.*`.

### 5.2 Logical view — the layers

The folders are flat (`include/`, `src/`); the layers live in `CMakeLists.txt`
source lists and in what each target is *allowed to link*.

| Layer | Representative files | May include | Enforced by |
|---|---|---|---|
| **domain** | `AppData`, `Task`, `Event`, `Segment`, `Schedule`, `Stats`, `DayBriefing`, `TrackerService`, `PomodoroEngine` | Qt Core/Gui only | `test_domain` links **without** Qt Widgets — the day a domain file includes a widget header, the target stops building |
| **pure brains** | `SyncPlan.h`, `Merge.h`, `Compare.h`, `MissedBlocks.h`, `Reschedule.h`, `BlockMove.h`, `TaskCoverage.h`, `Affordability.h`, `DayLayout.h`, `ChatSession.h`, `LlmProvider.h`, `QuickAddParser`, `Responsive.h`, `version::decideBanner` | domain | header-only or Core-only; each has a table test |
| **storage** | `JsonStore` (client), `PlannerStore` / `AccountStore` / `ShareStore` (server) | domain | all JSON knowledge quarantined here; format v16, additive only, with a floor |
| **wire** | `AuthClient`, `SyncClient`, `ShareClient`, `UpdateClient`, `ChatClient`, `LlmQuickAddClient`, `NudgeClient`, `IntakeClient` | Qt Network | POST + timeout → typed `Outcome` signal; no policy |
| **policy** | `SyncService`, `AffordabilityService`, `CheckInService`, `BlockAlarmService`, `AlarmService` | wire + brains + domain | owns the clock seam (`setNowProvider`) and a public `sweep()` |
| **glass (UI)** | pages, dialogs, custom-painted widgets, `SettingsPages`, `MobileNavBar`, `SlidePanel` | everything above | reports through signals, decides nothing |
| **composition root** | `Shell` (was `MainWindow`; moves to `AppCore` in shells S3), `main.cpp` | all | the one place objects are created and wired |

Two UI sub-strategies coexist on purpose: most pages rebuild on `changed()`;
the two task lists are Qt model/view with a snapshot-and-diff
(`design-addendum-model-view.md`).

### 5.3 Development view — targets, suites, tools

```
CMakeLists.txt
├── ticktimer            DOMAIN_SOURCES + UI_SOURCES         Widgets, Network, (Multimedia)
├── ticktimer-server     server/*  + ticktimer_auth          Network            (desktop only)
├── test_domain          domain + brains                     Core, Gui, Test    ← the architecture test
├── test_taskmodel       the model/view layer                Core, Gui, Test
├── test_nlp             QuickAddParser + nlp::llm           Core, Test
├── test_ui              everything, headless                Widgets, Test, Network
├── test_auth            hashing / account store             Test, Gui
├── test_login_live      spawns the real server over a socket
└── screenshot-tool      (BUILD_TOOLS=ON) the app's own sources + tools/screenshot.cpp
```

- Headers are listed next to their `.cpp` so AUTOMOC sees every `Q_OBJECT`;
  a header missing from the list is the classic "undefined reference to
  vtable".
- All suites run with `QT_QPA_PLATFORM=offscreen`; `tools\run-tests.bat`
  is the Windows path (`build-release/`). Last full run on record:
  `test-results.txt`, six suites green.
- Platform builds: `tools\build-wasm.bat` (Emscripten, asyncify kit),
  `docs/ANDROID.md` (Qt Creator kit + `tools\sign-apk.bat`),
  `tools\deploy-windows.bat` (Release + tests + `windeployqt` + Inno Setup).

## 6. Runtime view (process view)

There is **one thread** in the app. Everything below is cooperative on the Qt
event loop; "concurrent" means interleaved timers and asynchronous replies,
never parallel execution. On the web build this is literal: asyncify unwinds
the stack so a nested `exec()` can yield to the browser.

### 6.1 Scenario: a mutation reaches the disk, the screen and the server

```
user gesture → page → AppData::someDoor(args)
                        │ validates, mutates, emit changed()
                        ├──▶ JsonStore::save()            (atomic write, same tick)
                        ├──▶ every page::refresh()        (rebuild or model diff)
                        ├──▶ AgendaWidget geometry        (window may stretch — data wins)
                        └──▶ SyncService: debounce 5 s ──▶ SyncClient PUT /planner
                                                           └─ 409 → Merge.h three-way → ask only if both edited
```

`AppData::Batch` is an RAII guard that collapses several doors into one
`changed()` (undoing a split is four mutations the listeners see once).

### 6.2 Scenario: tracking time inside a planned block

```
▶ on a block (or Pomodoro start with the link on)
   TrackerService::start(eventId, kind)  → heartbeat every ~30 s writes {event, kind, start, lastSeen}
   … app crashes …
   next launch: orphaned record → a real Segment (≤ ~30 s lost)
   block end time reached → tracker's exit door closes the segment, Pomodoro pauses, toast
```

### 6.3 Scenario: a proactive card (nudge / check-in / catch-up / needs-a-block)

```
QTimer (service-owned) → sweep(now)                 ← also pressed by hand from the debug panel
   pure brain decides WHETHER (gate, high-water mark, ReturnPolicy clocks)
   pure brain computes WHAT IS TRUE (the list, the verdict)
   optional: a *Client asks the model to PHRASE it (never to decide)
   glass shows one card; the user's answer goes back through an AppData door
```

The write boundary (`AssistantVerbs.h`) is the only place a model's output
can become a mutation, and only for the Intake role, additively.

### 6.4 Scenario: startup

```
main() → LoginDialog::exec()  (web: no server field; remembered device → POST /session)
      → shell::pick() → shell::kindFor(platform, compact screen) → Desktop | Ios | Android
      → shell::make(kind, username) → Shell(kind, username) → JsonStore::load() → LoadResult
            Refused (file newer than kFormatVersion) → window never shown, sentence names both versions
            Ok / Seeded / Migrated → pages built eagerly, ResponsiveWatcher classifies width
      → enableSync() if a token exists, else beginOffline() with a quiet retry timer
```

### 6.5 Scenario: the phone shell

```
ResponsiveWatcher: width handed to the container → Compact | Medium | Expanded (600/840)
   Compact: rail hidden, MobileNavBar (5 tabs), FAB for capture, SlidePanel for detail,
            hidden layouts invalidated+activated so stale minimums cannot clip
   Android back / (web: nothing yet — BACKLOG B10) → closes the topmost surface
```

## 7. Deployment view (physical view)

```
 ┌─ Windows PC ───────────────┐   ┌─ Android phone ───────────┐   ┌─ iPhone ──────────────────────┐
 │ ticktimer.exe (+ Qt DLLs)  │   │ ticktimer.apk (sideload)  │   │ Safari / home-screen web app  │
 │ %APPDATA%/TickTimer/       │   │ app-private storage       │   │ ticktimer.wasm (23 MB raw,    │
 │   data-<user>.json         │   │   data-<user>.json        │   │  ~8 MB on the wire) + IndexedDB│
 │   base-data-<user>.json    │   │ QSettings                 │   │ QSettings → browser storage   │
 │ QSettings (registry)       │   │ JNI → NotificationManager │   │ no notifications yet (F1)     │
 └─────────────┬──────────────┘   └─────────────┬─────────────┘   └───────────────┬───────────────┘
               │ HTTPS                          │ HTTPS                          │ HTTPS
               ▼                                ▼                                ▼
 ┌─ VPS ──────────────────────────────────────────────────────────────────────────────────────────┐
 │ Caddy (TLS, static files, compression)                                                        │
 │   /app/        the WebAssembly build        ← release step 7, copied by hand (nothing syncs it)│
 │   /download/   the APK                                                                         │
 │   /version     → ticktimer-server            ← server/version.json, bumped by publish-version  │
 │ ticktimer-server (QTcpServer, systemd unit)                                                    │
 │   accounts.json · devices.json · planners/<user>.json · shares.json                            │
 │   ticktimer-backup.timer → nightly tar  ("the backup is the migration")                        │
 └────────────────────────────────────────────────────────────────────────────────────────────────┘
```

Three artefacts, one origin. `design-addendum-deployment.md` is the record of
which version seams are *checked* (`Version.h` ↔ `.iss`, hard-failed by the
deploy script) and which are only *procedural* (`/app/` ↔ `version.json`,
checked by nothing; the APK stamp, checked by reading it). The format floor
makes replacing older installed copies part of a release, not housekeeping.

## 8. Cross-cutting concepts

| Concept | Rule | Record |
|---|---|---|
| **Persistence format** | grows additively; a missing key reads as a safe default; a document above `kFormatVersion` is refused, never loaded lossily | `design-addendum-format-floor.md` |
| **Sync** | three-way merge against a stored base; only rows edited on both sides become a question | `design-addendum-sync.md` §I, `Merge.h` |
| **Preferences** | `QSettings`, typed accessors in `Prefs.h` that repair on read; defaults are the historical behaviour | `design-addendum-settings.md` |
| **Feature switches** (proposed) | a closed `enum class Feature`, one registry, "off" removes the surface and silences the service; the same per-device lifetime as preferences | `design-addendum-ux-simplification.md` UX-1 |
| **Responsive layout** | classify by the container's width, cap at the screen on compact devices, invalidate hidden layouts | `design-addendum-responsive.md` |
| **Theme** | both stylesheet and `QPalette` through `theme::applyTheme`; painted icons where a glyph would be a font lottery | `Theme.h`, `MobileNavBar.h` |
| **Notifications** | three tiers (chime, app-owned popup card, OS notification); Android via JNI; web none yet | `design-addendum-notifications.md` |
| **AI trust boundary** | Role ≠ routing; Nudge and CheckIn hold empty verb lists; handles, never UUIDs | `design-addendum-write-boundary.md` |
| **Time** | anything that decides what "now" or "the future" means takes it as a parameter | `TrackerService::nowProvider`, `syncSchedules(today)` |
| **Testing seams** | public `sweep()`, `setNowProvider`, `TICKTIMER_AI_DOWN=*`, the `Ctrl+Shift+D` panel as glass over the seams | `design-addendum-debug.md`, `docs/TESTING.md` |
| **Undo** | a destructive action gets the corner Undo bar, even when it was confirmed | `UndoBar`, `design-addendum-undo-verb.md` |

## 9. Architecture decisions (the ADR index)

**The design addenda are this project's ADRs.** Each is written before the
code, in choice → why → alternative-rejected form, numbered by section, and
never rewritten after the fact (a superseded one says so at its top, as
`design-addendum-settings.md` does). `docs/design-doc.md` §3 is the index;
the table there maps section numbers to files. Do not start a second record.

What an ADR here contains, and why each part exists:

| Part | Why it is there |
|---|---|
| **the request, quoted** | so a reader can judge whether the decision answered the real question |
| **choice** | one sentence, present tense |
| **why** | the forces, named — which quality goal from §1.2 won |
| **alternative rejected** | the option that was *nearly* taken; without it the next reader re-derives and re-litigates |
| **limits, named out loud** | what the decision deliberately does not do |
| **what was tested, and why those tests** | the evidence the choice holds |

**Why a record and not just `git log`.** Git records *what* changed, and a good
commit message records *why* — after the fact, for changes that produced code.
It cannot hold the plan before the work, the alternative that was rejected
(no diff exists for the road not taken), or a decision that produced no code
at all ("we will not add tags"). The addendum is written first and the commit
points back at it; `BACKLOG.md` is the queue in between. Three artefacts,
three lifetimes: a plan (before), a queue (until shipped), a record (forever).

**Decisions made for the UX work** are UX-1 … UX-14 in
`design-addendum-ux-simplification.md`, indexed at the end of design-doc §3.

**What each shell should look like and do** (PROPOSED 2026-12-10) is
`UI_SPEC.md` and its three shell files. They are specifications, not ADRs:
a requirement there becomes a decision when its phase is picked up.

**Decisions for the shell split** (PROPOSED 2026-12-10) are SH-1 … SH-7 in
`design-addendum-shells.md`: three shells chosen once by platform, the core
out of the window, and one contract (`CorePort`) between them. Slices S1 to
S4 have shipped (S3: `AppCore` owns the data and the services, and a shell
borrows it; S4: a shell reaches the core through `CorePort` only, and the
ctest `shell_includes` fails the build's tests if one goes around it; S5:
`ShellFeatures.h` lists what each shell offers, asked through
`features::enabled()`; S6: "is this a phone?" is `shell::onPhone()`, the
chosen shell, never the screen; S7: the notifier is a shell hook,
`makeNotifier()`, and the ctest `platform_ifdefs` keeps platform `#ifdef`s
in the leaves and in each platform's own file; S8: each build compiles
only its own leaf shells, chosen by the CMake setting `TICKTIMER_SHELLS`): §5.2 and §6.4 above name `Shell` and the shell choice, and
the chrome §6.5 describes now lives in `PhoneShell` (the phone's) and
`DesktopShell` (the rail, tray, status bar and window memory).

## 10. Quality requirements

Written as Bass / Clements / Kazman quality-attribute scenarios: a stimulus,
the environment, the measured response. A scenario without a measure is a
wish.

| Quality | Stimulus | Environment | Response measure |
|---|---|---|---|
| Data safety | an older installed binary opens a newer planner | any platform | the file is refused and named; nothing is written |
| Data safety | the process dies mid-save | any | the previous file is intact (atomic replace) |
| Honesty | a block is dragged to a new day | desktop | every total on screen reflects it before the next paint |
| Usability | the user wants to start the block happening now | phone, app already open | one tap, no dialog (UX-4) |
| Usability | a first-time user opens the app with no data | any | the empty screen explains life area → activity → block and offers a sample day (UX-10) |
| Usability | the user turns the Assistant off | any | its tab, page, settings pages and cards are gone; nothing else changes (UX-1) |
| Performance | the web app is opened on an iPhone with a warm cache | iOS Safari, home-screen | the first interactive frame is on screen within a measured, *displayed* budget (UX-11 — measure first) |
| Performance | a day with 20 blocks is scrolled with a finger | Android, web | no visible tearing or dropped frames in a recorded clip |
| Modifiability | a new optional feature is added | dev | one `Feature` enum entry, one registry row, one page: no edit to `Shell` navigation code |
| Testability | a proactive card's gate is changed | dev | a table test in `test_domain` pins it without a widget |

## 11. Risks and technical debt

Only standing risks here; live items are **queue entries in `BACKLOG.md`** and
are not duplicated. Reading both is the full picture.

- **Two copies of "the current version"** (`/app/` and `server/version.json`)
  with nothing syncing them (deployment §C/§D). Procedural, not checked.
- **The iPhone path is the least measured platform.** No test suite runs
  there, there is no browser console, and both open UX bugs (B10 back, B11
  slow) are on it. Everything in §10's performance row is currently an
  intention.
- **Feature surface has outgrown the settings model.** Thirteen `QSettings`
  families, five settings pages named after features a new user has not met,
  and no way to switch a feature *off* as opposed to tuning it. UX-1 is the
  answer; until it ships, "simple" is not something the app can be configured
  into.
- **Glyph icons are a font lottery** (CLAUDE.md trap, U+27F3). The mobile bar
  paints its icons; the desktop rail and several buttons still type theirs.
- **One JSON document loaded whole** (F4). Fine today; the format is
  versioned, so the migration muscle exists when load time is felt.

## 12. Glossary

`docs/04_Glossary.md` holds the domain vocabulary. Terms this document adds:

| Term | Meaning here |
|---|---|
| **arc42** | a twelve-section template for an architecture overview (this file) |
| **4+1** | four views (logical, process, development, physical) tied together by scenarios |
| **ADR** | a short, dated, never-edited record of one decision with its alternatives — here, a design addendum |
| **wire / brain / policy / glass** | the four-part shape every networked or AI feature follows |
| **seam** | a place where a test or the debug panel can substitute a collaborator (the clock, the network) without changing the code under test |
| **feature registry** | the proposed closed list of switchable modules (UX-1) |
| **progressive disclosure** | show the common thing; reveal the rare thing on request |
