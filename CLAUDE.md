# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

**TickTimer** — a C++17 / Qt 6 Widgets desktop app (plan-vs-actual time tracker)
plus `ticktimer-server`, a small self-hosted HTTP/JSON login + sync backend built
on `QTcpServer`. One CMake project builds both, plus six QTest suites. No
dependencies beyond Qt (Widgets, Network, Test; Multimedia optional).

## Read this first, every session

**`docs/BACKLOG.md` is the one queue** — bugs, feature intents, tests owed, doc
debt. Open it at the start of any working session; it is the answer to "what
next?". Items are one line and are **deleted when they ship** (`git log -p` is
the archive). Anything needing a paragraph is not a queue item: an understood
bug goes to `TROUBLESHOOTING.md`, a feature being designed gets a design
addendum, a pre-release check goes to `docs/QA_CHECKLIST.md`.

The rule behind the split, learned the expensive way from §4 of
`06_IterationPlan.md`: **a record and a queue have opposite lifetimes, so they
never share a file.** Do not start a second tracker — add to the backlog.

## The owner's standing rules

These four come from the owner and apply to every session.

1. **No code is written without documentation first.** The design addendum
   (or the doc change) is written and agreed before the code it describes.
2. **All diagrams are written in PlantUML.** A `.puml` source in `diagrams/`
   that starts with `!include _style.puml`, rendered to `.png` and `.svg`, and
   indexed in `diagrams/README.md`. No ASCII-art diagrams and no new Mermaid.
3. **Never put a Claude signature, `Co-Authored-By` line or `Claude-Session`
   line on any commit or PR.** Commits carry the owner's name only.
4. **Never read, print, copy or commit anything under `secrets/`.** It holds
   the Android release keystore and its passwords, and git ignores it. Do
   not `cat`, `type`, `grep` or list its contents, and do not echo a value
   from it in a command or a log. Work only in `secrets.example/`, which has
   the names and no values (`design-addendum-android-install.md`).

## Build & test

```sh
cmake -B build -G Ninja      # or omit -G for the default generator
cmake --build build
ctest --test-dir build --output-on-failure
```

On Windows the two `tools\` scripts are the intended path, because a bare
prompt has no Qt on `PATH` (a hand-run dies with "Qt6Gui.dll was not found").
They both operate on the **`build-release/`** tree, not `build/`:

```
tools\run-tests.bat            :: rebuilds changed files, then runs all six suites
tools\run-tests.bat ui         :: ctest -R filter — one suite while debugging
tools\deploy-windows.bat       :: apply check + Release build + tests + windeployqt -> dist\TickTimer\
tools\publish-version.bat      :: release step 6 - announce the version, and PROVE the server took it
tools\publish-version.bat -VerifyOnly  :: same checks, publishes nothing
```

`run-tests.bat` writes `test-results.txt` in the repo root. `build/` is the Qt
Creator kit tree (`build/Desktop_Qt_6_11_0_MinGW_64_bit-Debug`); `build-release/`
is what the scripts configure and what already has built exes.

**Run one suite or one test function:**

```sh
ctest --test-dir build-release -R domain --output-on-failure   # one suite
./build-release/test_domain.exe                                # QTest binary directly
./build-release/test_domain.exe someTestFunction               # one QTest slot
```

The six ctest names are `domain`, `taskmodel`, `nlp`, `ui`, `auth`, `login_live`.
Two more entries are CMake scripts, not QTest binaries: `shell_includes`
(the shells' `#include` lines; see "A shell reaches the core" below) and
`platform_ifdefs` (slice S7: `Q_OS_ANDROID` / `Q_OS_WASM` / `__EMSCRIPTEN__`
may appear in a preprocessor line only in `Shell.cpp`, `AndroidShell.cpp`,
`IosShell.cpp`, `AndroidNotifier.cpp`, `WebNav.cpp`, `WebPerf.cpp`).
All are headless — the CMake `set_tests_properties(... QT_QPA_PLATFORM=offscreen)`
lines matter; a Gui-linked suite aborts without them on a display-less machine.
`login_live` spawns the real `ticktimer-server` binary over a real socket.

**Optional dev tool:** `cmake -B build -DBUILD_TOOLS=ON` adds `screenshot-tool`
(reuses the app's own sources; `TICKTIMER_PROBE=1` makes it print layout
minimums and the settings path).

**Running the app** needs two programs, server first, then client — the app
shows a login screen and cannot get past it without a reachable server.

## Architecture

Layers are **not** visible in the folder tree (everything is flat: headers in
`include/`, implementations in `src/`). They live in the CMake source lists and
the include graph, and `CMakeLists.txt` explains why. Read
`docs/READING_GUIDE.md` for the full file-by-file tour; the establishing
diagram is `diagrams/app_architecture.*`.

**The core spine — one signal drives everything.** `AppData` is the aggregate
root: it privately owns every container, exposes read-only accessors, enforces
every integrity rule in its mutation methods, and ends each mutation with
`emit changed()`. `AppCore` connects that one signal to the autosave; pages
connect it to their refresh. AppData never knows the UI exists. **Put new rules
in AppData, never in a page** — otherwise the next screen re-implements them and
one day forgets.

**Layer map:**

| Layer | Files | Rule |
|---|---|---|
| domain | `AppData`, value structs (`Task`, `Event`, `Segment`, `Category`, …), `Stats`, `DayBriefing`, `TrackerService`, `PomodoroEngine` | no Qt Widgets, ever |
| pure "brains" | `SyncPlan.h::decide`, `Compare.h`, `version::decideBanner`, `MissedBlocks.h`, `Reschedule.h`, `BlockMove.h`, `TaskCoverage.h`, `Affordability.h`, `DayLayout.h`, `ChatSession.h`, `LlmProvider.h`, `QuickAddParser` | each feature's one real judgement, extracted as a pure function so a table of microsecond tests can pin it |
| storage | `JsonStore` (atomic `QSaveFile` write-then-replace), `PlannerStore`/`AccountStore`/`ShareStore` server-side | all JSON knowledge quarantined here |
| wire | `AuthClient`, `SyncClient`, `ShareClient`, `UpdateClient`, `ChatClient`, `LlmQuickAddClient`, `NudgeClient`, `IntakeClient` | async `QNetworkAccessManager` → typed `Outcome` signals; POST + timeouts only, no policy |
| policy | `SyncService`, `AffordabilityService`, `CheckInService`, `BlockAlarmService` | decides; owns injection seams (`setNowProvider`, public `sweep()`); **asks `features::enabled()` at the top of `sweep()`** — a switched-off feature is a service that declines, never one that does not exist |
| glass (UI) | pages, dialogs, custom-painted widgets | reports via signals, decides nothing |

The recurring shape across the networked and AI arcs is **wire / pure brain /
policy / glass**. When adding a networked feature, follow the existing family
rather than inventing a fifth pattern.

**Three shells, one base** (`design-addendum-shells.md`, slices S1 to S8 shipped).
The window is `Shell`; nobody builds one directly. `main()` asks the pure
`shell::kindFor(Platform, compactScreen)` (`ShellKind.h`, no Qt) once, records
the answer with `shell::choose()`, and `shell::make()` builds the leaf:
`DesktopShell`, or `IosShell` / `AndroidShell` under `PhoneShell`. Since
slice S2 `Shell.cpp` holds **no** phone-or-desktop branch: the rail, tray,
status bar and window memory are `DesktopShell`'s; the tab bar, avatar,
chevron and big + are `PhoneShell`'s. They reach `Shell` through protected
virtual **hooks** (`buildChrome(ChromeSlot)`, `say`, `pageChanged`,
`featuresChanged`, ...) that have do-nothing bodies. **Construction is two
phases:** `Shell`'s constructor builds no widget; each leaf is
`final` and its constructor ends with `build()`, because a base constructor
cannot reach a subclass's virtual. New shell-only chrome goes in the leaf,
never behind an `if` in `Shell.cpp`. `TICKTIMER_SHELL=desktop|
ios|android` forces the shell; `TICKTIMER_COMPACT` is kept as an alias for
`android`. **"Is this a phone?" is `shell::onPhone()`** (slice S6): the
chosen shell, never the screen and never the environment (`shell::pick()`
reads those once). A page or dialog that needs the phone variant asks it;
width questions still go to `ResponsiveWatcher`. In `test_ui.cpp` a test
forces a shell with `forceShell()` / `releaseShell()` (or the `CompactMode`
/ `ShellHook` structs built on them): setting the variable alone does
nothing now. **Platform code goes in a leaf, through a hook** (slice S7):
`AndroidShell::makeNotifier()` is the model. What must work at the login
screen (Back, `WebNav`, the probe) stays in `main()`, because no shell
exists yet there. **Each build compiles only its own leaves** (slice S8):
the CMake setting `TICKTIMER_SHELLS` (`desktop`, `ios`, `android`, or `all`)
defaults to `desktop` on a desktop, `android` on Android, `desktop;ios` on
the web; `test_ui` and `screenshot-tool` always get all. So the desktop app
has **no** phone shell: `TICKTIMER_SHELL=android` there prints one line and
opens the desktop (`-DTICKTIMER_SHELLS=all` to look at a phone layout in
the app). A new leaf file goes in its `SHELL_*_SOURCES` list, not in
`UI_SOURCES`; `shell::available(kind)` says what this binary has.

**The core is not the window** (slice S3). `AppCore` owns `AppData`,
`JsonStore`, `TrackerService` and the services (Pomodoro, alarms, nudges,
check-in, sync); `main()` builds it **first** and a shell only borrows it
(`DesktopShell w(core.port());`), so the core must be declared before the shell and
dies after it. `AppCore` has no widget and no voice: it emits `saveFailed()`
and the shell says it. It lives in the CMake list `CORE_SOURCES`, and the
target `core_without_widgets` compiles it without Qt Widgets on the include
path — the day it includes a widget header, the build breaks. A test builds a
core, then the leaf it means (`AppCore core; DesktopShell w(core.port());`).

**A shell reaches the core through `CorePort` only** (slice S4). `CorePort.h`
is the contract: 24 functions and 9 signals. `CoreAdapter` (built by
`AppCore`, handed out as `core.port()`) is the one class that implements it
for the real core; `tests/FakeCore.h` implements it for tests. Three rules:
**add only** (never rename, retype or remove a function); the S4 list is pure
(`= 0`); **every function added after S4 gets a do-nothing default body**
(owner's ruling, 2026-12-10), so an old adapter or fake still compiles. The
ctest `shell_includes` fails if a shell file includes a core-owned header
(`AppCore.h`, `AppData.h`, `TrackerService.h`, a service, a sync client).
Do not "fix" it by trimming its list: add a function to `CorePort` instead.

**UI update strategy is mixed on purpose.** Most pages rebuild/derive on
`changed()`. The two task lists are Qt model/view (`TaskSnapshotModel` →
`TaskListModel` / `CategoryTaskModel` + custom delegates) with a snapshot+diff
instead of `beginResetModel`. See `docs/design-addendum-model-view.md`.

**The AI layer** is deliberately split so almost all of it is testable offline:
`ai::Provider` (`LlmProvider.h`) is a *value* — base URL + dialect + model + key
— with free functions and two dialects (Anthropic, OpenAI-compatible: also Groq,
Ollama, LM Studio, OpenRouter). `chat::`, `nlp::llm`, and `intake::llm` are pure
(request bytes in, parsed values out); only the `*Client` classes touch a socket.
Keys/models are per-provider in `QSettings` (`ai/key/<id>`, `ai/model/<id>`).

**The write boundary** (`AssistantVerbs.h`, v29.0) is the security-sensitive
file: a closed `Verb` enum scoped per `Role`, where Nudge and CheckIn hold
**empty** verb lists and only Intake may write, additively. Models see per-turn
handles (`T1`), never UUIDs. A diff of this one header is the whole security
review — treat widening `Verb` or a role's list as a deliberate design act, and
keep `apply()` re-validating at the tap. `Role` (trust) is not `ai::Feature`
(routing); do not fold them.

**Debug panel:** `Ctrl+Shift+D` in the running app presses every injection seam
by hand (fake clock, forced sweeps, `TICKTIMER_AI_DOWN=*`, briefing viewer,
proposal injector). Recipes in `docs/TESTING.md`. The panel is glass over seams
that tests already pin — never a second implementation of them.

## Conventions that bite

- **New source files must be added to `CMakeLists.txt`** — to `DOMAIN_SOURCES`,
  `CORE_SOURCES` or `UI_SOURCES`, and **headers are listed alongside .cpp on purpose** (AUTOMOC
  only mocs what the target lists; a missing header is the classic "undefined
  reference to vtable").
- **`test_domain` / `test_taskmodel` / `test_nlp` link without Qt Widgets.**
  That is the architecture test nobody wrote: the day a domain file includes a
  widget header, those targets stop building. Don't "fix" it by linking Widgets.
- **Sync MERGES before it asks** (v31.2). `Merge.h` is a three-way merge
  against a stored BASE (`base-data-<user>.json` — the document both sides
  last agreed on); only rows edited on both sides become a question. A
  two-way union would resurrect every deletion, which is why the base is
  load-bearing rather than an optimisation. It is generic over any
  id-bearing collection, so a NEW collection merges with no edit there.
- **JSON persistence grows additively only** (format v17, `JsonStore::
  kFormatVersion`). A missing key or an unknown enum string must read as a safe
  default, so old files load with no migration branch. Never repurpose a key.
- **That rule has a second half, and it is the dangerous one: a tolerant
  reader must not be a confident writer.** Additive growth is about NEW code
  reading OLD files. Backwards, the same tolerance is lethal — an unrecognised
  key is silence, not an error, so an OLD binary loads a NEW file *lossily* and
  the next autosave writes the wreckage back. v30.8.1 did exactly this to a
  format-16 planner and destroyed 5 schedules and 73 `Event.scheduleId` links
  with no error at all; the only reason it was recoverable is that
  `base-data-<user>.json` happened to still be at 16. The floor
  (`design-addendum-format-floor.md`) now refuses a document above
  `kFormatVersion` inside `applyJsonObject` — one guard for the file, a sync
  pull and a Compare peer — and `load()` returns a four-state `LoadResult`
  rather than a `bool` whose `false` the caller answered with `seedDefaults()`.
  **It is forward-only.** No change can give the guard to a binary that already
  shipped, so a format bump makes every older installed copy destructive rather
  than stale: replacing them is part of the release (`docs/GITHUB.md`), not
  housekeeping.
- **After a version bump, check the APK's stamp before signing it**
  (`aapt2 dump badging <apk> | grep versionName`). CMake reads `Version.h`
  with `file(READ)` — a *configure*-time read — so `cmake --build` alone
  re-links the new code against the cached old version name. A
  `CMAKE_CONFIGURE_DEPENDS` on `Version.h` now forces the re-configure;
  the same hazard applies to any file CMakeLists merely reads.
- **A command-line WebAssembly build needs `EMSDK` set** (`EMSDK=C:/emsdk
  tools\build-wasm.bat` from Git Bash): Qt's toolchain helper reads
  `$ENV{EMSDK}/.emscripten`, and `emsdk_env.bat` does not export it into the
  cmake re-run ninja spawns when the script is launched from another shell.
- **A command-line Android build needs `JAVA_HOME` set** to the JDK in
  `%APPDATA%\QtProject\QtCreator.ini` (`OpenJDKLocation`). Otherwise Gradle
  takes the Java 8 shim off `PATH` and fails at the last step; Qt Creator
  hides this because it sets `JAVA_HOME` itself.
- **Version lives in `include/Version.h` and must be bumped there *and* in
  `installer/ticktimer.iss`** — Inno Setup can't include a C header, so that
  seam is hand-synced and `deploy-windows.bat` hard-fails on a mismatch (its
  "apply check"). `Version.h` also feeds the Windows resource compiler via
  `RC_INVOKED`, and a `static_assert` pins the string against the three macros.
  Release routine: `docs/GITHUB.md`.
- **A comment that justifies code by citing an invariant IS a dependency on
  it.** `Affordability` summed block durations because "the isFree gate
  guarantees blocks never overlap"; v31.3 allowed three concurrent blocks and
  the sum silently double-counted, under-reporting free time with no error.
  Nothing but the prose recorded that dependency. Before relaxing an
  invariant, grep for it in words (`no-overlap`, `cannot overlap`, `at most
  one`) and treat every hit as a call site.
- **Rename a predicate whose MEANING changes; never re-point it.** `isFree`
  ("nothing is there") kept its name and its behaviour; the new capacity
  question got a new one (`hasRoomFor`). The compiler then found four
  `AgendaWidget` call sites that genuinely wanted the old question —
  re-pointing would have shipped a bug with a green suite.
- **Every domain-touching feature enters through a design addendum first**
  (`docs/design-addendum-*.md`, indexed at the end of `docs/design-doc.md` §3),
  in choice → why → alternative-rejected form. Ship the addendum with the code.
- **User preferences live in `QSettings`, domain data in `data.json`** — different
  lifetimes, deliberately never mixed. Preferences never sync.
- **A switchable feature is a row in `FeatureRegistry.h`, nothing else** (UX-1). A new
  optional feature adds one enumerator and one table row (the `static_assert`
  insists), reads `features::enabled()` at its own tap (the service's
  `sweep()`, the card's `refresh()`), and lets `Shell::applyFeatures()`
  hide its tab. "Off" removes the surface and keeps the data; a feature that
  interrupts or leaves the machine defaults off.
- **Which shell shows a feature is one cell in `ShellFeatures.h`** (SH-5,
  slice S5). `features::enabled()` asks it first: not offered reads as off
  and never writes `QSettings`, so the user's choice returns with the
  feature. A new `Feature` needs a row there too (`static_assert`). The
  table is all `true` today; a `false` is the owner's call, and
  `theOffersTableHasARowPerFeatureAndRemovesNothingYet` is edited with it.
  Never hide a feature per shell with an `if` in a page.
  `TICKTIMER_WITHHOLD=pomodoro,assistant` tries a cell without a rebuild.
- Documentation numbers (test counts, versions, diagram counts) have drifted
  repeatedly in this repo's history; measure before writing one down.

## Qt traps this codebase already paid for

`docs/READING_GUIDE.md` §4 has the full list with the file that tells each war
story; `docs/TROUBLESHOOTING.md` is symptom-indexed. The ones that recur:

- **U+27F3 (⟳) is NOT renderable on Android** — it drew as a tofu box on
  every repeat chip from v19.10 to v31, across six surfaces, because none
  had been read on a device. The repeat chip's text now lives in ONE place,
  `repeatChip()` in `Task.h`, and carries no glyph at all. The general rule
  it re-proves: reuse a codepoint the app already draws (▼ U+25BC, ×
  U+00D7, ≡ U+2261 are proven) rather than the nicest-looking one.
  **U+2610 (☐) is not renderable either**: it stood before every task in
  the block picker until 31.3.0 was read on the device. A task says "task"
  in words now (`PickActivityDialog`, UI_SPEC C42, C49).
- **A count and a length are both `int`, and the compiler cannot tell
  them apart.** `durationLabel()` changed from half-hour rows to minutes
  (EM-3); one caller kept passing rows and 31.3.0 shipped length pills
  that read "1m 2m 3m 4m". When a function's UNIT changes, rename it, as
  with a predicate whose meaning changes, so every caller stops compiling.
- **`WA_TranslucentBackground` silently removes a style sheet's
  background.** It sets `WA_NoSystemBackground`, and QSS paints a
  top-level's `background` only inside the system-background pass, so a
  rounded sheet styled that way is fully see-through on a device.
  Offscreen `grab()` fills first and shows nothing wrong. Paint it
  yourself: `BottomSheetPainter` in `Widgets.h` (UI_SPEC C33).
- Never name an identifier `slots`, `signals`, or `emit`.
- **An access specifier inside `signals:` silently ENDS the signals.** Adding
  `protected:` above an existing signal turned `eventResized` into a private
  member and broke its three `connect()` sites with "is private within this
  context" — while the signal's own line was untouched. moc says nothing,
  because a declaration outside a `signals:` block simply is not a signal. A
  new signal goes at the END of the block, above any access specifier; new
  protected/private members go in their own sections after it
  (`AgendaWidget.h`, 31.2.0).
- **Never name a header after a C library header, either.** `include/Features.h`
  built on MinGW for a day and killed the Android build in the NDK's own
  libc++: `<__config>` includes bionic's `<features.h>`, `include/` is on the
  include path, and Windows matches file names without case, so the compiler
  found ours. It is `FeatureRegistry.h` now. Check a new header's name
  against `features.h`, `limits.h`, `memory.h`, `time.h`, `signal.h`,
  `regex.h`, `string.h` — case-insensitively.
- **Never name a namespace after a POSIX function.** `namespace sync`
  built on Windows for a year and failed the first Android compile:
  bionic's `<unistd.h>` declares `void sync(void)` at global scope, so
  the namespace is a "redefinition as a different kind of symbol". It is
  `syncplan` now. MinGW hides this whole class of bug — check a new
  namespace against POSIX before picking it (`sync`, `link`, `index`,
  `time`, `read`, `write`, `remove`, `kill`, `wait`, `select`, `stat`).
- `QVector` reallocates → store **ids**, never pointers into a container.
- A slot must not `delete` a widget that could be (or contain) the sender —
  rebuilds triggered by `changed()` use `deleteLater()`.
- Guard signal feedback loops (widget edit → `changed()` → widget reset) with an
  `m_updatingUi`-style flag; `SyncService::m_applying` is the same idea.
- Theme through **both** stylesheet and `QPalette` (`theme::applyTheme`).
- QSS silently drops a `border-radius` larger than half the widget height.
- `QScrollArea::sizeHint` is a cached guess — neutralise it on both axes.
- Offscreen platform: `setFocus()` no-ops until `activateWindow()` +
  `qWaitForWindowActive`.
- **A `QScrollArea` voids its page's width budget.** Its minimum ignores its
  content on purpose, so the page passes any minimum-width assertion while
  the content pans sideways. Ask `horizontalScrollBar()->maximum() > 0`, not
  a size hint (`setWidgetResizable(true)` makes the hint an aspiration).
  And an **unwrapped `QLabel` reports its whole text as its MINIMUM width**
  — one free-text row label can push a page past a phone's budget.
- **A HOLD is not a drag, and that is the whole trick on a touchscreen.**
  `QScroller` delays a press only until it can rule the gesture out as a
  pan, so the moves after a half-second hold DO reach the widget where the
  moves after a bare press do not. Reorder-by-drag works on the phone only
  because it starts from a hold (`ReorderListView`). Once it is dragging,
  the page's flick must be UNGRABBED for the duration and re-grabbed after,
  or the screen scrolls under the row — flag-guarded and released in the
  destructor, because an unbalanced ungrab leaves a page that can never
  scroll again.
- **A child widget cannot take a gesture back from `QScroller`.** Its flick
  recogniser runs through `QGestureManager`, which filters at
  `QApplication::notify` — BEFORE the target's `event()`/`viewportEvent()`.
  So accepting `TouchBegin` on the child (`WA_AcceptTouchEvents`) does not
  help, even though "an accepted touch is not offered to ancestors" is a
  real rule. Inside a scrollable page a drag gets its press and its release
  and **nothing in between**: the moves are eaten as a pan. Where a touch
  gesture and a mouse gesture collide, the touchscreen keeps scrolling and
  the rarer action finds another door — a long-press menu
  (`ReorderListView.h` §O.5; `CategoryTree` reached this in v30.7).
- **Qt's mouse imitation of a finger drops what a double-tap and a two-finger
  tap need.** On the Galaxy S21 a quick second tap got no synthesised press,
  and a second finger only ever appears in a later `TouchUpdate`. So the
  calendar accepts every touch on a phone and runs ONE set of gesture
  functions from both touch and mouse routes; the scroller still pans (it sees
  touches upstream, per the trap above). On that route `UngrabMouse` means
  nothing — releasing the scroller for a lift can send one and cancel your own
  gesture — and `pressPosition()` is unreliable for a late finger, so record
  landing points yourself (`AgendaWidget`, §M.8a, verified on the device).
- **When a view and its delegate divide one row, divide it by RECT and
  declare the rect once.** A delegate acts on `MouseButtonRelease`; a view
  that swallows a PRESS (to start a drag from a grip) must swallow the
  matching release too, or every drag ends by opening the row it moved.
  `reorder::gripWidth()` is read by `ReorderListView` and by both delegates
  so the band you see and the band that works cannot drift — and it returns
  0 on a phone, where there is no drag to hold.
- **`deleteLater()` does NOT run inside a nested event loop.** DeferredDelete
  is only processed by the loop level that posted it, so a widget discarded
  before `dialog.exec()` survives the dialog's whole life — and a widget
  taken out of a LAYOUT keeps its parent, so it keeps painting, at (0,0).
  The symptom is a stray clipped label welded to a dialog's top-left corner.
  `hide()` before `deleteLater()` whenever the rebuild can run outside the
  event loop (`ActivityDetailDialog::rebuildScheduleRows`).
- **No `exec()` anywhere but `app.exec()` (UX-3, slice 1).** A nested event
  loop suspends its caller while the whole app runs inside the call, so
  nothing outside can reach the dialog — which is why the iPhone had no way
  back — and it is the one reason the web kit needed asyncify. Dialogs are
  `new` + `WA_DeleteOnClose` + `open()`, answered through signals; menus
  `popup()`; a lambda stored past the return captures by value (`QPointer`,
  `shared_ptr`), never `[&]`. Every surface registers with `NavStack`
  (dialogs automatically, from the fitter's Show event) so the chevron,
  Android's Back key and the web's `popstate` close the right thing. **On the
  web, push history only inside the tap that opened the surface** — iOS skips
  an entry pushed outside user activation (WebKit 248303).
- **A tap on the page behind a modal pop-up takes the keyboard focus with
  it.** On Android the tapped WINDOW gets the focus, and Qt drops every key
  sent to a window a modal one blocks, so Back closed nothing and no event
  filter saw it. `returnFocusToPopup()` in `ResponsiveWatcher.cpp` hands the
  focus back (UI_SPEC C75, A37).
- **Android's keyboard slides the whole window up unless the manifest says
  `windowSoftInputMode="adjustResize"`.** Sliding changes no size, so no
  refit, no `availableGeometryChanged`, and everything under the typing line
  is unreachable. An offscreen test that emits a smaller room passes either
  way; only `dumpsys window` (`adjust=`) and a device show which it is (A39).
- **Opening a window while Android's keyboard closes aborts the app.** A new
  top-level needs Android's main thread for its surface; that thread is
  blocked in the input context, waiting for Qt. Qt logs "Failed to acquire
  deadlock protector" and calls abort. Every dialog opens with
  `responsive::openAfterKeyboard()`, not `open()` (A40); a menu's `popup()`
  goes through `afterKeyboard()`; a QComboBox or QDateEdit is delayed by the
  focus keeper. Never use a `QCompleter` on a phone: its window opens while
  text is typed (A41).
- **Take Back's RELEASE too, not only its press.** With a list or a menu open,
  Qt hands the press to it and returns before it records that the press was
  taken. The release then counts as refused, and Qt closes the window in
  front, which quits the app. The filter in `ResponsiveWatcher.cpp` closes the
  list only, and takes the release that follows (A43). Offscreen tests cannot
  show the quit: that code in Qt is compiled for Android alone.
- **`dropIndicatorPosition()` is state, not a query** — it is set by
  `QAbstractItemView::dragMoveEvent`, so an override that does not chain
  leaves it stale and every drop lands where the last one did. Compute the
  insertion point from `indexAt`/`visualRect` instead.
- **A domain door that reads `QDate::currentDate()` internally cannot be
  tested against a fixed calendar.** Anything that decides what "the future"
  means takes `today` as a parameter (`syncSchedules`, `updateSchedule`,
  `removeSchedule`) — the seam `TrackerService::nowProvider` opened.
- **Never edit a source file with PowerShell text cmdlets.** `Get-Content
  -Raw` decodes a BOM-less file in the ANSI codepage and `Set-Content
  -Encoding utf8` re-encodes it, double-encoding every non-ASCII character,
  adding a BOM and flattening CRLF. It compiles fine and fails much later on
  a string comparison. `docs/TROUBLESHOOTING.md` has the reversal.
- **`.bat` files are ASCII-only.** `cmd.exe` runs a batch file line by line,
  seeking back to a remembered *byte* offset — but under code page 65001 the
  read that produced it consumed *characters*, so each 3-byte em dash slides
  the head 2 bytes ahead, cumulatively, and every later line loses that many
  leading characters (`findstr` → `ndstr`). Comments are not exempt. Six em
  dashes in `deploy-windows.bat` made it fail on nearly every line and then
  blame `Version.h`. **`.ps1` files too**, for a different reason: Windows
  PowerShell 5.1 decodes a BOM-less script in the ANSI codepage, so a stray
  em dash there becomes mojibake in whatever the script prints or matches.
  Check both: ``LC_ALL=C grep -n $'[\x80-\xff]' tools/*.bat tools/*.ps1``.
- **An iPhone has no browser console, so a `console.log` diagnostic is
  invisible on the platform the WebAssembly build exists for.** Safari's Web
  Inspector needs a Mac and a cable — the dependency this whole approach
  avoids. Anything a phone user must report has to be drawn **on the page**;
  the switches are URL-borne (`?nostore`, `?probe`) because a browser tab has
  no environment to set `TICKTIMER_PROBE` in.
- **`/app/` and `server/version.json` are two copies of "the current version"
  and nothing syncs them.** A release bumps the second; the deployed WASM
  folder changes only when someone copies it. The app then shows an update
  banner it cannot act on. Redeploy is **release step 7** (`docs/GITHUB.md`);
  unlike the `Version.h`/`.iss` seam, nothing hard-fails on it.
- **The iPhone keyboard does not shrink the page, and Qt for WebAssembly
  re-measures only from its OWN resize listeners.** iOS shrinks the visual
  viewport and draws the keys over the page, so Qt kept its full-height screen
  and the keyboard covered the fields. `web/index.html` sizes `#screen` to
  `visualViewport` in a listener added before `qtLoad`, which the DOM runs
  before Qt's. Qt 6.11 never installs the `ResizeObserver` it defines, so a
  box resized from anywhere else is invisible to Qt. To test without a phone,
  override `visualViewport.height` and dispatch a real `resize` event.
- **Qt for WebAssembly draws a title bar with × on non-frameless windows**,
  and × on the login gate exits the app. Fitted full-screen dialogs are
  frameless, set on the `QWindow`: `QWidget::setWindowFlags()` goes through
  `setParent()` and hides a window that is already shown.
- **A layout class judged on a width the window was clamped UP to is a
  loop with no exit.** The web build's window was clamped to its Expanded
  pages' 677px minimum, the watcher read 677 and answered Medium, and
  Medium's minimum kept it at 677 on a 390px screen. `responsive::
  reachableWidth()` caps the container at the screen before classifying, on
  compact devices only (`design-addendum-responsive.md` §3.65).
- **A hidden widget is never re-laid-out, and its stale minimum still
  counts.** Qt skips `updateGeometry()` and `LayoutRequest` for invisible
  widgets, so a page behind the current one keeps its desktop-stylesheet
  minimums, and `QStackedWidget`'s minimum is the max over ALL pages. The
  phone-width gate had passed on stale numbers since v30.5.
  `ResponsiveWatcher` calls `invalidate()` then `activate()` on every hidden
  layout after each mode delivery. Any number read from a hidden layout may
  be stale; invalidate and activate before trusting it.
- **The phone draws DejaVu Sans, not Segoe UI.** The width gate runs twice,
  the second time with `tests/fonts/DejaVuSans.ttf` set as the application
  font at runtime (`QT_QPA_FONTDIR` is read once at startup).

## Docs worth opening before changing anything

`docs/BACKLOG.md` (the queue — always) · `docs/QA_CHECKLIST.md` (the manual
pass before a release) · `docs/ARCHITECTURE.md` (the arc42 overview with the 4+1
views and the ADR index — the design addenda ARE the ADRs) · `docs/UX_RESEARCH.md`
(what every page is today and what the category does; decisions in
`design-addendum-ux-simplification.md`) · `docs/READING_GUIDE.md` (reading order + landmarks) ·
`docs/design-doc.md`
(decisions + the addendum index) · `docs/TESTING.md` (manual force recipes) ·
`docs/TROUBLESHOOTING.md` (symptom-indexed) · `docs/AI.md` (providers, keys,
what leaves the machine) · `docs/SERVER.md` · `docs/SETUP.md` ·
`docs/ANDROID.md` and `docs/WEB.md` (the two phone builds — sideloaded APK,
and the WebAssembly app for iPhones) · `docs/ROLLOUT.md` (the ordered path
from a clean checkout to two phones and a friend) ·
`docs/design-addendum-deployment.md` (three artefacts, one origin: which
version seams are checked and which are only procedural, and why a config is
not evidence that anything was served).
