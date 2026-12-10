# Design addendum — Three shells, one core, one contract

**Status: slices S1 to S8 shipped 2026-12-10. S8's Android and web builds are still to be run by the owner.** Written 2026-12-10 against
`3c4019d` (31.2.0 plus UX slices 1–4), before any code. The owner's rule for
this arc: *"We do not write code without documentation."* Continues the
decision log in `design-doc.md` §3; the overview is `docs/ARCHITECTURE.md`.

**The request, in the owner's words:**

> *"I don't like how the desktop and mobile UI feel meshed together. I want a
> separate service for the mobile UI and the desktop UI."*
>
> *"Start with three shells: desktop, iOS mobile and Android mobile."*
>
> *"What if the shell talks to the core through an adaptor? So when the core
> changes, it won't negatively affect the shells."*
>
> *"The desktop will have the most feature, the mobile don't need all the
> feature due to limited screen size."*

This file also fills a hole. `MainWindow.h` has cited a
`design-addendum-mobile-shell.md` since v30; that file never existed
(`BACKLOG.md` H2, row 9 of `UX_RESEARCH.md` §7). This is that document.

---

## 0. Diagnosis — one class is doing three jobs

Measured at `3c4019d`:

| Fact | Number |
|---|---|
| `src/MainWindow.cpp` | 2,001 lines |
| Members of `MainWindow` commented "phone only" | 4 |
| Reads of `m_phoneShell` in `MainWindow.cpp` | 18 |
| Calls to `isCompactScreen()` across the app | 71, in 31 files |
| Core objects `MainWindow` owns | `AppData`, `JsonStore`, `TrackerService` |
| Core objects it creates and wires | 8 more (Pomodoro engine and link, alarms, affordability, check-in, sync client and service, share client) |

`MainWindow` is the desktop window, the phone window, and the composition root
(the one place parts are created and wired). Every change to one job is made
inside a file that holds the other two.

The shell idea is **already in the code**. `m_phoneShell` is "decided ONCE, at
construction, from the device". It is a `bool` where a type should be. This
arc turns the `bool` into classes.

**The governing principle: separate by ownership, not by copying.** A thing
that only one shell uses moves into that shell. A thing all shells use stays
in one place. Nothing is duplicated to make the split look clean.

Two house rules still bound everything: **glass decides nothing**, and **put
new rules in `AppData`, never in a page**. No decision below touches
`JsonStore::kFormatVersion` or the server.

---

## SH-1 · Three shells, chosen once, by platform

| Build target | Screen | Shell |
|---|---|---|
| Android | any | `AndroidShell` |
| WebAssembly | compact | `IosShell` |
| WebAssembly | not compact | `DesktopShell` |
| Windows / Linux / macOS | any | `DesktopShell` |

*Choice.* A pure function `shell::kindFor(Platform, bool compactScreen)`
returns `Kind::Desktop`, `Kind::Ios` or `Kind::Android`. `main()` calls it
once, before any window exists, and builds that shell. The answer never
changes while the app runs.

*Why.* The iPhone app is the web build, so "iOS" means "the web build on a
small screen". A laptop browser opening the same URL keeps the desktop shell,
as it does today. A pure function means a table of microsecond tests pins
every row above, the same shape as `SyncPlan::decide`.

*Alternative rejected.* **One adaptive window that changes shape with width**
(today's design, `design-addendum-responsive.md` §3.41). It is what produced
the 18 branches. It also made a desktop user who narrows a window risk losing
desktop features, which `MainWindow.h` already calls wrong.

*What this reverses, named.* `Widgets.h` chose "by geometry, not by
platform": the old rule asked only whether the screen was small. Two devices
get a different answer now.

| Device | Before | After |
|---|---|---|
| Android tablet (large screen) | desktop window | `AndroidShell` |
| Desktop build on a very small screen | phone layout | `DesktopShell` |

The first follows from SH-7: the APK will not contain a desktop shell. The
second follows from SH-6: a desktop app narrows by width, it does not become
another product. Phones, laptops and browsers are unchanged.

*Test hook.* `TICKTIMER_SHELL=desktop|ios|android` forces the kind. It
replaces `TICKTIMER_COMPACT`, which stays as an alias for `android` until the
last test stops using it.

*Limit, named.* An Android phone that opens the **web** app gets `IosShell`.
The shell is named for the device it was designed for, not checked against it.

---

## SH-2 · The class shape

![The shell classes](../diagrams/shells_class.svg)

*Source: `diagrams/shells_class.puml`.*

*Choice.* `MainWindow` becomes the base class `Shell`. Each difference between
shells is a **virtual function** (a function a subclass may replace) on
`Shell`, with a do-nothing body in the base:

```cpp
class Shell : public QMainWindow {
protected:
    virtual void buildChrome() {}                 // rail, or tab bar
    virtual void say(const QString&, int msecs);  // status bar, or toast
    virtual void pageChanged(int index) {}        // highlight, header action
};
```

A new capability arrives as a new virtual with an empty body. A shell that
wants it overrides it. A shell that does not is not edited.

*Why two phone shells share a parent.* The tab bar, the + button and the
header are identical on both phones. Without `PhoneShell`, every phone fix is
typed twice and one copy is eventually forgotten. iOS and Android differ in
Back, notifications and scheduled alarms only.

*Alternative rejected.* **Three unrelated window classes.** It is the most
separate and the most duplicated: the page wiring all shells share would exist
three times.

*Alternative rejected.* **Keep one class and pass a `Kind` enum around.** That
is today's `bool` with a third value. The branches stay.

*The name.* `MainWindow` retires. Tests that build a bare `MainWindow` build a
`DesktopShell`; tests that set `TICKTIMER_COMPACT` build an `AndroidShell`.

---

## SH-3 · The core leaves the window

![Who owns the core, before and after](../diagrams/shells_ownership.svg)

*Source: `diagrams/shells_ownership.puml`.*

*Choice.* A new class `AppCore` (`include/AppCore.h`) is the composition root.
It has no Qt Widgets include. It owns `AppData`, `JsonStore`,
`TrackerService`, the Pomodoro engine and link, the alarm, affordability and
check-in services, and sync. The `Notifier` (how this device speaks) is
glass and stays with the shell. `main()` creates it first and hands it to the
shell.

*Why.* A window that owns the data cannot be one of three. It also means a
test can build the whole core with no window at all. The declaration-order
lesson in `MainWindow.h` (data first, tracker second) moves to `AppCore.h`
unchanged.

*Kept.* `connect(data.changed → store.save)` stays one line, in `AppCore`.
The format-floor check (`plannerRefused()`) moves there too, so `main()` can
ask it **before** building any shell.

*Alternative rejected.* **Leave ownership in `Shell`.** It works, because only
one shell exists per run. But then SH-4's adapter would live inside the thing
it is meant to shield.

---

## SH-4 · The contract: `CorePort`, and its adapter

![One contract between shells and core](../diagrams/shells_contract.svg)

*Source: `diagrams/shells_contract.puml`.*

*Choice.* Shell code reaches the core only through `CorePort`, an interface (a
class of promised functions with no bodies). `CoreAdapter` implements it by
calling `AppCore`. Sketch:

```cpp
class CorePort : public QObject {
    Q_OBJECT
public:
    virtual QString signedInAs() const = 0;
    virtual bool    isTracking() const = 0;
    virtual void    stopTracking() = 0;
    virtual void    syncNow() = 0;
signals:
    void changed();          // re-read what you show
};
```

Its first version is exactly what `MainWindow.cpp` asks of the core today:
34 distinct calls on 9 objects (counted by grep at `3c4019d`), grouped by
intent, not by object.

**Three rules.**

| Rule | Why |
|---|---|
| **Add only.** A function in `CorePort` is never renamed, re-typed or removed. | A shell written last year still compiles. |
| **The first list is pure (`= 0`); every function added later has a do-nothing body.** (Owner's ruling, 2026-12-10.) | Pure for the S4 list: `CoreAdapter` cannot forget one, the compiler stops the build. A default body for later ones: adding a function then breaks **no** existing adapter, fake or shell. The cost is named: a later function the adapter forgets does nothing, silently. So each later function gets one test that calls it through `CoreAdapter`. |
| **A shell file never includes the header of a class the core owns.** | The contract is real only if nothing can go around it. A ctest reads the shell sources and fails on such an include. Value headers (`Task.h`, `Alarms.h`) are allowed: a value has no behaviour to go around. |

*What a core change costs.* Rename `TrackerService::stop()`: edit one line in
`CoreAdapter.cpp`. Shell lines changed: 0.

*What a new capability costs.* Add one function to `CorePort`, implement it in
`CoreAdapter`. The shell that wants it calls it. The others change by 0 lines,
because shells are **callers** of the contract, not implementers.

*Why not a do-nothing default on `CorePort`.* A default body would let
`CoreAdapter` silently skip a function, and the button that calls it would do
nothing with no error. The do-nothing defaults live on the **shell** side
(SH-2), where "this shell chose not to" is a real answer.

*Alternative rejected.* **Shells keep calling `AppData` directly.** `AppData`
is already a careful facade, and for the *pages* that stays true (see the
limit). For the shell it means nine headers and no written list of what a shell
may do.

*Limit, named.* **Pages are not behind the contract in this arc.** Planner,
Activities and the other pages still receive `AppData*`, as today. The shell
passes them through from `CorePort::pageContext()` without looking inside.
Moving a page behind the contract is a later, per-page decision.

---

## SH-5 · Each shell lists what it offers

| Shell offers it | User has it on | Shown on this device |
|---|---|---|
| yes | yes | **yes** |
| yes | no | no |
| no | either | no |

The first column is this addendum. The second is UX-1 (`FeatureRegistry.h`).

*Choice.* A second `constexpr` table beside the registry,
`shell::offers(Kind, Feature)`, holds one yes/no per shell per feature.
`features::enabled()` gains the shell's answer: a feature the shell does not
offer reads as **off**, through the same door.

*Why one door.* Slice 3 already built and tested "off means gone": the surface
hides, the service declines at the first line. "Not offered here" is the same
state with a different cause. A second path would need its own tests and
would drift.

*The Features page* shows only the rows this shell offers. A phone user never
sees a switch for something their phone cannot show.

*The first table changes nothing.* Every cell is filled from what each shell
shows at `3c4019d`. The desktop offers everything. Removing a feature from a
phone is then a one-cell edit, made by the owner, one feature at a time.

*Alternative rejected.* **Each shell hides things in its own constructor.**
That is 18 branches again, spread across three files.

*Limit, named.* The table is per shell, not per screen size. A tablet running
the Android build gets the phone list.

---

## SH-6 · What happens to the responsive design

*Choice.* Two questions that were one become two.

| Question | Asked by | Answered by | Changes while running? |
|---|---|---|---|
| Which shell am I? | shells, dialogs | `shell::kind()` | never |
| How wide is my container? | pages | `ResponsiveWatcher` | yes |

`design-addendum-responsive.md` §3.41 (the layout mode comes from the
container) **stays** for pages: a page inside any shell still rearranges
itself by width. What is **superseded** is `isCompactScreen()`: its 71 calls
ask "is this a phone?", and that is now `shell::kind()`.

*Why keep the watcher.* A desktop window at half width and a landscape phone
both exist. Width is still the right question for a page.

---

## SH-7 · Each build compiles only its own shells

![What each build compiles](../diagrams/shells_build.svg)

*Source: `diagrams/shells_build.puml`.*

| Build | `Shell` | `DesktopShell` | `PhoneShell` | `IosShell` | `AndroidShell` |
|---|---|---|---|---|---|
| Android APK | yes | no | yes | no | yes |
| Web app (WebAssembly) | yes | yes | yes | yes | no |
| Desktop app | yes | yes | no | no | no |
| Test suites, `screenshot-tool` | yes | yes | yes | yes | yes |

*Choice.* `CMakeLists.txt` splits `UI_SOURCES` into one list per shell. Each
platform adds only the lists in its row, behind the checks the file already
has (`if(ANDROID)`, `if(EMSCRIPTEN)`, and neither). A shell that is not in the
row is never compiled, so it is not in the binary.

*Why.* The APK should not carry desktop code it can never run. It also makes
the separation physical: `AndroidShell.cpp` cannot call into
`DesktopShell.cpp`, because on Android that file does not exist.

*Two choices, at two times.* The build decides which shells **exist**. Then
`shell::kindFor` (SH-1) decides which one **runs**. On Android and the desktop
app only one exists, so the second choice has one answer. The web app has two,
and picks by screen.

*Why the web app keeps `DesktopShell`.* A laptop browser opens the same web
app as the iPhone (SH-1). Dropping it there would give laptops the phone UI.

*Why tests compile everything.* `test_ui` builds every shell offscreen on the
desktop. Without that, the phone shells would only ever be compiled by a
phone build, and a break would be found late.

*Alternative rejected.* **Compile all shells everywhere and pick at startup.**
It is simpler, and it is what S1 to S7 do while the split is in progress. It
is rejected as the end state for the reasons above.

*Limit, named.* `TICKTIMER_SHELL` can only force a shell the binary contains.
Forcing a missing one prints a sentence naming the shells that are present,
and falls back to the platform's own.

---

## The change plan — slices, in order

Each slice ends with all six suites green and no visible change, except where
it says so. The full write-up of each slice is in
"The slices in detail" below.

| Slice | What | New tests |
|---|---|---|
| **S1** | `MainWindow` → `Shell`; add `DesktopShell`, `PhoneShell`, `IosShell`, `AndroidShell` as empty subclasses; `shell::kindFor`; `main()` picks one | `test_nlp`: the `kindFor` table. `test_ui`: each shell constructs offscreen |
| **S2** | Move chrome members down to the shell that uses them. `m_phoneShell` is deleted | existing phone and desktop tests, re-aimed at the right shell |
| **S3** | `AppCore` takes ownership from `Shell` (SH-3) | `test_domain`: `AppCore` builds and saves with no window |
| **S4** | `CorePort` + `CoreAdapter`; the include check (SH-4) | `test_ui`: a shell runs against a fake `CorePort`. ctest: the include check |
| **S5** | `shell::offers` table; Features page filters by it (SH-5) | `test_domain`: not-offered reads as off. `test_ui`: the row is absent |
| **S6** | `isCompactScreen()` → `shell::kind()`, one file family per commit (SH-6) | none new; the suites are the guard |
| **S7** | Platform leaves: Back key and `AndroidNotifier` into `AndroidShell`; `WebNav` into `IosShell` | `test_ui`: Back on each phone shell |
| **S8** | `CMakeLists.txt`: one source list per shell; each platform compiles only its row (SH-7) | the Android, web and desktop builds each succeed; the APK is checked for the absence of `DesktopShell` symbols |

S1 and S2 are pure moves. S3 and S4 are where a mistake can change behaviour,
so each lands alone.

---

## The slices in detail

Written 2026-12-10, before any of S2 to S8 is coded. Each slice has the same
seven rows. "Done when" is the check that closes it.

![The slices in order](../diagrams/shells_slices.svg)

*Source: `diagrams/shells_slices.puml`.*

**One rule holds in every slice.** `CorePort` only grows. Its first list (S4)
is pure; a function added after S4 has a do-nothing body (SH-4). The shell's
virtual hooks have do-nothing bodies from the start (SH-2). So "what changes in the contract" below is always a list of
additions.

### S2 · The chrome moves to the shell that uses it

*Amended 2026-12-10, before the code, after reading every line of
`Shell.cpp`. Three points of the first write-up were wrong on the facts; each
is marked "corrected".*

| | |
|---|---|
| **Goal** | `Shell.cpp` holds no phone-or-desktop branch. `m_phoneShell` is deleted |
| **Moves to `PhoneShell`** | `m_mobileNav`, `m_profileBtn`, `m_captureFab`, `m_backBtn`, `placeCaptureFab()`, `updateCaptureFabVisibility()`, the two FAB flags, `refitToScreen()` and the event filter that feeds it, no status bar, the born-at-screen-size rule |
| **Moves to `DesktopShell`** | the rail and its toggle (`m_nav`, `m_navLayout`, `m_navButtons`, `m_railWanted`), `m_tray`, the status bar, the window memory (`restoreWindowState()`, `saveWindowState()`, the debounce timer, its gate and its three events), `m_tagline`, `m_welcome`, the header's "+ Capture" button, the "Data file" startup note |
| **Stays in `Shell`** | the page stack and pages, `showPage()`, `pushPage()`, `applyFeatures()`, the tracking pill, the Undo bar, sync and offline wiring, the profile menu's contents, and **`m_headerAction`** (corrected: the desktop shows it too, on Upcoming and on Special days) |
| **Hooks on `Shell`** | below |
| **Contract / features / CMake** | none / none / none (the files exist since S1) |
| **Tests** | the six suites. One assertion changes: a phone shell now has **no** rail and **no** rail toggle, where the old test asked for a hidden one |
| **Done when** | `grep -c m_phoneShell src/Shell.cpp include/Shell.h` prints 0 for both, and all suites are green (corrected: three pages have a member of the same name, which is slice S6's) |

**The hooks.** All are `protected virtual` on `Shell`.

| Hook | Base does | Desktop | Phone |
|---|---|---|---|
| `prepareWindow()` | nothing | default size 1150 x 780 | no status bar; born at screen size |
| `buildChrome(ChromeSlot)` | nothing | toggle, tagline, capture button, welcome, rail, tray, window memory | chevron, avatar, big +, tab bar |
| `say(text, ms)` | a toast (corrected: not "nothing", a lost message is a bug) | the status bar | inherits the toast |
| `pageChanged(index)` | nothing | rail highlight | tab highlight, chevron or avatar, whether the + shows |
| `featuresChanged()` | nothing | rail buttons | tabs |
| `chromeModeChanged(mode)` | nothing | tagline and welcome yield | give width back to the screen |
| `placeAccountButton(button)` | hides it | adds it to the rail | inherits (the profile menu is its door) |
| `headerNamesTheWayBack()` | `false` | `true` | inherits (the chevron is the way back) |
| `bottomRightClearance()` | `0` | inherits | the + button's height + 24 |
| `startupDiagnostic()` | empty | "Data file: ..." | inherits |

`ChromeSlot` exists because the header is **one flat row** and its order is
the design: the leaf must add its widgets at exact places, not at the end.

| Slot | Where | Desktop adds | Phone adds |
|---|---|---|---|
| `HeaderLeading` | before the brand | rail toggle | chevron, avatar |
| `HeaderTitle` | after the brand | tagline | |
| `HeaderTrailing` | after the per-page action | "+ Capture" | |
| `HeaderEnd` | last in the row | welcome | |
| `BesideThePages` | left of the page stack | the rail's frame | |
| `OverThePages` | floating over the body | the rail's buttons | the big + |
| `BelowThePages` | under the tracking pill | | the tab bar |
| `Finished` | everything exists | tray, window memory | |

*The C++ trap this slice must step around.* A constructor cannot call a
subclass's virtual function: while `Shell`'s constructor runs, the object is
still only a `Shell`, so `buildChrome()` would run the empty base version. The
fix is **two-phase construction**: `Shell`'s constructor loads the data and
builds no widget; a non-virtual `Shell::build()` builds the window and calls
the hooks.

*Who calls `build()`* (corrected). The first write-up said `shell::make()`.
That would leave every test that builds a leaf directly with an empty window
unless it remembered a second call. Instead **each leaf's constructor ends
with `build()`**, and the three leaves are `final`. In the constructor body
of a `final` class the object already is its full type, so the hooks dispatch
correctly, and nobody can forget the call.

*One visible change, on Android tablets only.* The tagline and the welcome
label are desktop chrome now. A phone never showed them (they yield below
840 and 600); an Android tablet at 840 or wider did, and no longer does. The
avatar's initial still says whose planner it is.

*Order inside the slice.* (1) the hooks and `build()`, with nothing moved;
(2) the phone group; (3) the desktop group; (4) delete `m_phoneShell`.

**Shipped 2026-12-10.** What was measured:

| | Before S2 | After S2 |
|---|---|---|
| `Shell.cpp` | 2,061 lines | 1,461 lines |
| `DesktopShell.cpp` | 6 | 533 |
| `PhoneShell.cpp` | 6 | 337 |
| `m_phoneShell` in `Shell.h` / `Shell.cpp` | 13 | 0 |
| Suites on Linux, Qt 6.4 | 5 green, `ui` 171 of 173 | the same (the 2 are the wheel tests Qt 6.4 cannot run) |

One test changed its assertion, `theMobileShellReplacesTheRail`: a phone shell
has no rail and no toggle, and the same test now also checks the mirror (the
desktop shell has both and no phone chrome). It was done as one commit, not
the four listed above: the hooks have nothing to call until the code they
call has moved. Three `isCompactScreen()` calls moved with their code, unchanged; S6
retires them. **Verified on Windows 2026-12-10** by the owner on
`d63fb3b`: all six suites pass. **On a phone, 2026-12-10:** the APK built from S3 runs on a
Galaxy S21, with the tab bar at the bottom and Back closing the top pop-up
first. Not verified: the web build (iPhone and laptop browser).

### S3 · The core leaves the window (SH-3)

*Amended 2026-12-10, before the code. One point of the first write-up could
not be built as written; it is marked "corrected".*

| | |
|---|---|
| **Goal** | `main()` builds an `AppCore` first; a shell borrows it and owns no data |
| **Adds** | `include/AppCore.h`, `src/AppCore.cpp`, in a new CMake list `CORE_SOURCES` |
| **Moves to `AppCore`** | `AppData`, `JsonStore`, `TrackerService` (in that declaration order), `PomodoroEngine`, `PomodoroLink`, `AlarmService` and its two providers, `AffordabilityService`, `CheckInService`, `SyncClient`, `SyncService`, `ShareClient`, the autosave `connect`, the load and `recoverInterruptedTracking()`, the midnight roll, `plannerRefused()` and `plannerError()`, the username |
| **Stays in the shell** | the `Notifier` and every connection that speaks through it, the offline retry timer, every widget |
| **How the core speaks** | it cannot call `say()`. It emits `saveFailed(text)` and exposes the startup facts (migrated, adopted, recovery message); the shell says them |
| **Changes** | every leaf constructor takes `AppCore&`. `shell::make(kind, core)`. `main()` checks the format floor on the core, **before** building a shell |
| **Contract / features** | none yet / none |
| **Tests** | `ui`: every site builds a core, then a shell. New: a core loads, mutates and autosaves with no window; a shell built over a core shows that core's data |
| **Done when** | `Shell.h` includes neither `AppData.h`, `JsonStore.h` nor `TrackerService.h`, and the target `core_without_widgets` compiles |

*Corrected: where `AppCore` is compiled.* The first write-up put it in
`DOMAIN_SOURCES` and had `test_domain` link it. That cannot work:
`test_domain` links Qt Core, Gui and Test only, and three things the core
owns need Qt **Network** (`SyncClient`, `ShareClient`, and the nudge client
inside `AffordabilityService`). So `AppCore` gets its own list,
`CORE_SOURCES`: no Widgets, Network allowed.

*The proof that it has no widgets* is a build target, not a seventh test
suite: `core_without_widgets` compiles `AppCore.cpp` with Qt Core, Gui and
Network on the include path and **not** Widgets. The day `AppCore` or a header
it includes reaches for a widget, that target stops compiling. Same idea as
`test_domain` linking without Widgets, one layer up.

*Risk.* Destruction order. The shell must die before the core it borrows.
`main()` declares the core first, so it is destroyed last; every test site
does the same.

**Shipped 2026-12-10.** What was measured:

| | Before S3 | After S3 |
|---|---|---|
| Core members owned by `Shell` | 11 | 0 (one `AppCore&`) |
| `Shell.h` includes of `AppData.h`, `JsonStore.h`, `TrackerService.h` | 3 | 0 |
| `core_without_widgets` | did not exist | compiles |
| Suites on Linux, Qt 6.4 | 5 green, `ui` 171 of 173 | 5 green, `ui` 173 of 175 (the same 2 wheel tests) |

Two tests are new: `theCoreLoadsMutatesAndAutosavesWithNoWindow` and
`twoShellsInARowShowTheSameCore`. 24 test sites now build a core, then a
shell. `main()` no longer builds a window at all over a refused planner.

Three things this slice did **not** move, on purpose: the offline retry
timer, the persona the nudge speaks in, and the policy around the first sync
after an offline session. Each touches `say()` or a dialog, so each stays in
the shell until `CorePort` (S4) gives the core a way to ask.

One ordering fact changed. The core now rolls the schedules **before** any
page exists, where the window used to do it after. The alarm schedule it
derived then had no listener, so the shell asks for one `republish()` after it
connects its notifier. **Verified on Windows 2026-12-10** by the owner on
`b5c0b04`: all six suites pass. **On a phone, 2026-12-10:** the APK built from S3 runs on a
Galaxy S21, with the tab bar at the bottom and Back closing the top pop-up
first. Not verified: the web build (iPhone and laptop browser).

### S4 · The contract (SH-4)

*Amended 2026-12-10, before the code: the owner's ruling on default bodies,
and a recount. The first write-up said "34 calls"; that was counted before
S3 and is replaced by the table below.*

| | |
|---|---|
| **Goal** | no shell file names a class the core owns. Shells call `CorePort` only |
| **Adds** | `include/CorePort.h`, `include/CoreAdapter.h`, `src/CoreAdapter.cpp` (all in `CORE_SOURCES`), `tests/FakeCore.h` |
| **Who owns the adapter** | `AppCore` builds its own `CoreAdapter` and hands it out as `core.port()`. A shell is built as `DesktopShell w(core.port());` |
| **Changes** | shell constructors take `CorePort&` instead of `AppCore&` |
| **Features** | none |
| **CMake** | three files added; a new ctest, `shell_includes` |
| **Tests** | `ui`: a shell built over `FakeCore` shows what the fake says and calls what a tap should call. `shell_includes` |
| **Done when** | `shell_includes` passes, and renaming one `TrackerService` function changes no shell file (tried once, then reverted) |

**The recount.** `Shell.cpp` reached into the core at 68 places after S3.
They become this list. Every row is pure (`= 0`).

| Group | Functions | Signals |
|---|---|---|
| **Session** | `username()`, `dataFilePath()` | |
| **Startup facts** | `migrated()`, `adopted()`, `recoveryMessage()`, `earlySaveError()` | `saveFailed(text)` |
| **Lifetime** | `shutdown()` (commit the live interval, final save), `backupBeforeApply()` | `dataChanged()` |
| **Pomodoro** | `pomodoroTimeText()`, `pomodoroRound()` | `pomodoroPhaseEnded(toBreak)` |
| **Alarms** | `schedule()`, `alarmHorizonHours()`, `republishSchedule()` | `alarmsDue(list)`, `scheduleChanged(list)` |
| **Nudge and check-in** | `setPersonaProvider(fn)`, `setNowProvider(fn)` | `nudge(title, body, taskId)`, `checkInOffered(title, body)` |
| **Sync** | `enableSync(url, token)`, `syncEnabled()`, `shareEnabled()`, `hasPendingConflict()`, `markDirty()`, `syncNow()`, `setAutoSync(on)` | `syncStateChanged()`, `syncFinished(ok)` |
| **Reading** | `tasks()` (values, for the debug panel's sample proposal) | |
| **Pages** | `pageContext()`: the pointers pages and dialogs still take | |

That is 24 functions and 9 signals.

**The check, exactly.** `shell_includes` fails if `Shell.h`, `Shell.cpp` or
any `*Shell.h` / `*Shell.cpp` includes one of: `AppCore.h`, `AppData.h`,
`JsonStore.h`, `TrackerService.h`, `PomodoroEngine.h`, `PomodoroLink.h`,
`AlarmService.h`, `AffordabilityService.h`, `CheckInService.h`,
`SyncService.h`, `SyncClient.h`, `ShareClient.h`.

**Two clients stay in the shell, on purpose.** `AuthClient` (the offline
retry) and `UpdateClient` (the update banner) are built by the shell today and
the core does not own them. Moving them is a later addition to the contract;
by the ruling above, those functions arrive with do-nothing bodies.

*Limit, repeated.* `pageContext()` hands pages and dialogs the pointers they
take today (`AppData*`, `TrackerService*`, the Pomodoro pair, the three
services, sync and share). `Shell.cpp` passes them on **without knowing what
they are**: it only forward-declares the types. It is the one door through the
contract, named so it can be found and closed page by page later.

**Shipped 2026-12-10** (branch `shells-s4`). Measured on Linux, Qt 6.4:

| What | Result |
|---|---|
| `CorePort.h` | 24 pure functions, 9 signals, the `PageContext` struct |
| Calls from `Shell.cpp` through the port | 57 (`m_port.`); core-owned headers included by a shell file: 0 |
| `shell_includes` | passes over 10 shell files. With `#include "TrackerService.h"` added to `PhoneShell.cpp` it **fails and names the file**; removed again |
| The rename trial | `TrackerService::startDistracted` renamed: 6 files changed (`TrackerService`, `PomodoroLink`, `EventDialog`, `test_ui`), **no shell file**; it built; reverted |
| New `ui` tests | `aShellShowsWhatAFakeCoreSays`, `closingAShellAsksTheCoreToShutDownOnce`, `turningSyncOnGoesThroughThePortAndTheButtonFollowsIt` |
| Suites | `domain`, `taskmodel`, `nlp`, `auth`, `login_live`, `shell_includes` pass. `ui`: 176 pass, 2 fail (the two wheel tests Qt 6.4 cannot run; they pass on the project's Qt) |

*Corrected while building.* The "done when" row first said the rename
"changes only core files". A page (`EventDialog`) calls the tracker too, and
pages are not behind the contract yet (`pageContext()`, above). The row now
says what was measured: no **shell** file changes.

**Verified on Windows, 2026-12-10.** The owner ran `tools\run-tests.bat` on
`shells-s4`: all seven green.

*One more ctest name.* `shell_includes` is a seventh ctest entry. It is a
CMake script, not a QTest binary, so `tools\run-tests.bat` runs it with the
rest and needs no change.

### S5 · Each shell lists what it offers (SH-5)

*Amended 2026-12-10, before the code: four facts the first write-up did not
have.*

![the feature door](../diagrams/shells_offers.png)

| | |
|---|---|
| **Goal** | one table says which feature each shell shows |
| **Adds** | `shell::offers(Kind, Feature)` in `include/ShellFeatures.h`: a `constexpr` table with a `static_assert` that every `Feature` has a row, in order |
| **Changes** | `features::enabled()` also asks the table; `FeaturesSettingsPage` lists only offered rows, and a group with no offered row gets no heading |
| **The first table** | every cell is "yes". Checked 2026-12-10: no shell hides a feature today (the phone has no Special days *tab*, but it reaches the page from Upcoming and the menu) |
| **Contract / CMake** | none / one header added to `DOMAIN_SOURCES`; `LlmProvider` moves there too (see "Shipped") |
| **Tests** | `domain`: a row per feature, and every shell offers all of them today. `domain`: a withheld feature reads as off, and its stored choice is kept. `ui`: the Features page has no row and no orphan heading for a withheld feature |
| **Done when** | flipping one cell to "no" removes that feature's tab, settings row and service sweep on that shell only, with no other edit (tried once, then reverted) |

**The four facts.**

| Fact | What it decides |
|---|---|
| **No shell chosen means offered.** `shell::chosen()` is empty in a suite that never builds a window (`domain`, `nlp`) | the table is asked only when a shell was chosen. The services' tests are untouched |
| **Two headers need each other.** The table needs the `Feature` list; `enabled()` needs the table | `FeatureRegistry.h` declares `offers` early and includes `ShellFeatures.h` on its last line. Either header can be included first |
| **A `constexpr` table cannot be changed by a test**, and the first table has no "no" | one hook: `TICKTIMER_WITHHOLD=pomodoro,assistant` (registry keys). A named feature reads as not offered. It follows `TICKTIMER_SHELL`: a switch for tests and for trying a cell on a device without a rebuild |
| **"Not offered" must not erase the user's choice.** | `enabled()` answers off; `QSettings` is not written. Offer it again and the old choice is back |

*Alternative rejected.* **A table a test can write to** (`shell::withhold()`
at run time). A table that code can change is no longer the one place that
says what a shell shows.

**Shipped 2026-12-10** (branch `shells-s5`). Measured on Linux, Qt 6.4:

| What | Result |
|---|---|
| `ShellFeatures.h` | 9 rows x 3 shells, all "yes"; two `static_assert`s |
| New tests | `domain`: `theOffersTableHasARowPerFeatureAndRemovesNothingYet`, `aFeatureTheShellWithholdsReadsAsOffAndKeepsItsStoredChoice`. `ui`: `aWithheldFeatureHasNoRowNoHeadingAndNoTab` |
| The flip trial | Android's Pomodoro cell set to "no", nothing else edited: both `domain` tests failed and named `pomodoro`; reverted |
| Suites | `domain` (268), `taskmodel`, `nlp`, `auth`, `login_live`, `shell_includes` pass. `ui`: 177 pass, 2 fail (the two Qt 6.4 wheel tests) |

*Corrected while building, two things.*

| Written first | What is true |
|---|---|
| the table test goes in `nlp` | it is in `domain`, beside the registry's own test. `nlp` does not include the registry |
| CMake: "one header added" | also `LlmProvider.h/.cpp` moved from `UI_SOURCES` to `DOMAIN_SOURCES`. `enabled()` reaches `ai::configured()` through the assistant's default, and `test_domain` now calls `enabled()`. This was backlog B15 (hidden by Release builds); it is closed. The provider file is Core-only, so the "domain has no widgets" rule holds |

**First Windows run, 2026-12-10: one `domain` failure, in the new test, and
the test was wrong.** `test_domain` never named a settings store, and a
`QSettings()` with no organisation name cannot write on Windows (the registry
needs a key). The write was dropped in silence. Linux writes a file anyway, so
it passed there. The test now names a throwaway store for itself (the names
`test_ui` uses) and restores the old names. The app was never affected:
`main()` names its store.

**Verified on Windows, 2026-12-10.** After the fix above (`04df491`) the owner
ran `tools\run-tests.bat` on `shells-s5`: all seven green.

*The flip trial tests the table and the door, not a real tab on a phone.* The
tab, the settings row and the missing heading are tested through the hook
(`TICKTIMER_WITHHOLD`), which takes the same path as a "no" cell.

### S6 · `isCompactScreen()` retires (SH-6)

*Amended 2026-12-10, before the code: a recount, the new name, and what the
tests must do instead.*

| | |
|---|---|
| **Goal** | "is this a phone?" is asked of the shell kind, never of the screen |
| **Adds** | `shell::onPhone()` in `ShellKind.h`: `isPhone()` of the chosen shell. No Qt, no environment, no screen. No shell chosen reads as desktop |
| **Changes** | the 62 calls in 28 files become `shell::onPhone()` |
| **Removes** | `isCompactScreen()`. `screenIsCompact()` stays, used only by `shell::pick()` |
| **Tests** | a test hook now also **chooses** the shell (see below). `TICKTIMER_COMPACT` stays as an alias in `pick()` |
| **Contract / features / CMake** | none |
| **Done when** | `grep -rc "isCompactScreen" src include tests` prints 0 everywhere, comments included |

**What the running app sees: nothing.** Since S1, `isCompactScreen()` already
returned the chosen shell whenever `main()` had chosen one, and `main()`
always has. S6 deletes the three older answers underneath it:

| Old answer, in order | Who still reached it | After S6 |
|---|---|---|
| `TICKTIMER_SHELL` read at the call | tests | read once, by `shell::pick()` |
| `TICKTIMER_COMPACT` read at the call | tests, the screenshot tool | read once, by `shell::pick()` |
| the chosen shell | the app | **the only answer** |
| the screen (`< 600`) | tests that set no hook | gone; no shell chosen reads as desktop |

**What the tests must do.** A test used to set an environment word and every
call site read it. Now nothing reads it at the call, so the hook has to do
what `main()` does: `shell::choose(shell::pick())`, and forget the choice
when it ends. Two helpers in `test_ui.cpp` (`forceShell`, `releaseShell`) do
both, and every existing hook (`CompactMode`, `ShellHook`) goes through them.
*The first write-up said `CompactMode` becomes `ShellHook("android")`. The
structs keep their names: 30 of them changing name would hide the one change
that matters, which is inside them.*

**The layout probe** printed the line `isCompactScreen()`. It now prints
`phone shell`, and its warning says the shell was not chosen by the screen
(an Android build on a tablet, or a hook), instead of naming one variable.

**One commit, not one per file family.** The first write-up asked for five.
The rename is the same edit 62 times and its completeness is checked by
`grep`, not by review; five commits would each need the old function kept
alive beside the new one.

*Why a rename and not a re-point.* The project's own rule: a predicate whose
meaning changes gets a new name, so the compiler lists every call site and
each one is looked at.

**Shipped 2026-12-10** (branch `shells-s6`). Measured on Linux, Qt 6.4:

| What | Result |
|---|---|
| `grep -rc "isCompactScreen" src include tests tools` | 0 in every file |
| Files changed by the rename | 32 in `src/`, `include/`, plus `test_ui.cpp` |
| Test hooks routed through `forceShell` / `releaseShell` | 53 places |
| New test | `nlp`: `onPhoneIsTheChosenShellAndNothingElse` |
| Suites | `domain`, `taskmodel`, `nlp`, `auth`, `login_live`, `shell_includes` pass. `ui`: 177 pass, 2 fail (the two Qt 6.4 wheel tests), the same as before the rename |

**Verified on Windows, 2026-12-10.** The owner ran `tools\run-tests.bat` on
`shells-s6`: all seven green.

*Left on purpose.* `DesktopShell` and `PhoneShell` still ask `onPhone()` in
five places, although each knows its own answer. A test builds a
`DesktopShell` under a phone hook to check the mirror case, so those calls
are not dead yet. They can go when that test is rewritten.

### S7 · Platform code moves into the leaves

*Amended 2026-12-10, before the code. The first write-up listed five moves.
Read against the code, one is right, one is already done, and three would
break the login screen. This slice is smaller than planned, on purpose.*

| First write-up | What the code says | S7 does |
|---|---|---|
| The choice of `AndroidNotifier` moves to `AndroidShell` | `notify::make()` in `Notifier.cpp` holds the app's one `#ifdef Q_OS_ANDROID` choice | **moves it**: a hook, `makeNotifier()` |
| Handing the alarm schedule to the OS moves to `AndroidShell`; `CorePort` gains `alarmSchedule()` | already platform-free since S4: `CorePort::scheduleChanged` feeds `Notifier::publish()`, and only `AndroidNotifier` does anything with it. `CorePort::schedule()` exists | **nothing**. No new contract function |
| The hardware Back key moves to `AndroidShell` | it is answered in the app-wide filter that `main()` installs **before the login screen** | **stays** |
| Installing `WebNav` moves to `IosShell` | `main()` installs it **before the login screen** | **stays** |
| The `?probe` paint counter moves to `IosShell` | `main()` installs it **before the login screen**, and says why in a comment | **stays** |

**Why three stay.** A shell is built *after* login. The login screen is a
dialog with no shell behind it. On the Android phone, Back must close it; on
the iPhone, an edge swipe must; the probe must be readable by someone with no
account. Moved into a shell, all three would stop working exactly there.
They are the process's, not the window's. None of them is an `#ifdef` at the
call: each is a function that is empty on the other platforms.

| | |
|---|---|
| **Goal** | which platform am I? is asked in a leaf shell, in `shell::currentPlatform()`, or inside a platform's own implementation file. Nowhere else |
| **New hook** | `virtual std::unique_ptr<Notifier> makeNotifier()` on `Shell`. Default: `DesktopNotifier` (the desktop app, and the web, where a toast draws inside the page). `AndroidShell` overrides it |
| **Removes** | `notify::make()` and `src/Notifier.cpp` (it held nothing else) |
| **Contract / features** | none / none |
| **CMake** | one file removed; a new ctest, `platform_ifdefs` |
| **Tests** | `ui`: a shell speaks through the notifier its leaf made (a test shell hands in a recording one, over `FakeCore`). `platform_ifdefs`. The Back tests already exist (`UX-3`) and are untouched |
| **Done when** | `platform_ifdefs` passes |

**The check, exactly.** `platform_ifdefs` fails if `Q_OS_ANDROID`, `Q_OS_WASM`
or `__EMSCRIPTEN__` appears in a preprocessor line of any file under `src/`
or `include/` except:

| Allowed file | Why |
|---|---|
| `Shell.cpp` | `shell::currentPlatform()`, the one question |
| `AndroidShell.cpp`, `IosShell.cpp` | the leaves |
| `AndroidNotifier.cpp`, `WebNav.cpp`, `WebPerf.cpp` | each is one platform's implementation, empty elsewhere |

`Q_OS_WIN` in `DesktopNotifier.cpp` is not in the check: it picks a sound
API inside the desktop's own file, not a shell.

*On a desktop build, `AndroidShell` (built by tests) gets the default
notifier.* `AndroidNotifier` exists only in an Android build; the override's
body is inside `#ifdef Q_OS_ANDROID`, in the leaf, which is what the goal
allows.

**Shipped 2026-12-10** (branch `shells-s7`). Measured on Linux, Qt 6.4:

| What | Result |
|---|---|
| `platform_ifdefs` | passes over 227 files. With `#ifdef Q_OS_ANDROID` added to `UndoBar.cpp` it **fails and names the file**; removed again |
| New `ui` tests | `aShellSpeaksThroughTheNotifierItsLeafMade`, `everyLeafHasANotifierOnThisBuild` |
| Suites | `domain`, `taskmodel`, `nlp`, `auth`, `login_live`, `shell_includes`, `platform_ifdefs` pass. `ui`: 179 pass, 2 fail (the two Qt 6.4 wheel tests) |

**Verified by the owner, 2026-12-10.** The owner reported "all good" for
`shells-s7`. As relayed with that report: the tests on Windows, the APK
build, and an alarm arriving with the app closed. The owner also accepted
keeping Back, `WebNav` and the paint counter in `main()`.

*Why that mattered.* The Android half of
`AndroidShell::makeNotifier()` is inside `#ifdef Q_OS_ANDROID`. No Linux or
Windows build compiles it, so no test above ran it. It is three lines moved
from `Notifier.cpp`, but it is proven only by building the APK and seeing an
alarm arrive with the app closed (`QA_CHECKLIST.md`, slice S7).

*One more ctest name.* `platform_ifdefs` is the eighth ctest entry and the
second CMake script.

### S8 · Each build compiles only its own shells (SH-7)

*Amended 2026-12-10, before the code: one setting instead of five lists, what
the owner loses on the desktop app and how to get it back, and what cannot be
proven in the cloud.*

| Build | Shells compiled in | Why |
|---|---|---|
| Desktop app (Windows, Linux) | `desktop` | |
| Android APK | `android` (with `PhoneShell`) | |
| Web app | `desktop`, `ios` (with `PhoneShell`) | a laptop browser and an iPhone open the same URL |
| `test_ui`, `screenshot-tool` | all three | they build every leaf by name |

| | |
|---|---|
| **Goal** | the APK has no desktop shell; the desktop app has no phone shell |
| **CMake** | the four leaf pairs and `MobileNavBar` leave `UI_SOURCES`. One cache setting, `TICKTIMER_SHELLS`, lists the leaves of the **app** target. Its default is the table above. `PhoneShell` and `MobileNavBar` come in when `ios` or `android` is listed |
| **How the code knows** | each listed shell becomes a compile definition on the target: `TICKTIMER_HAS_DESKTOP_SHELL`, `TICKTIMER_HAS_IOS_SHELL`, `TICKTIMER_HAS_ANDROID_SHELL`. Only `shell::make()` and the new `shell::available()` read them, both in `Shell.cpp` |
| **Changes** | `shell::make()` names only the shells that exist. `shell::pick()` never returns a shell that is not compiled in: for a forced one (`TICKTIMER_SHELL`, `TICKTIMER_COMPACT`) it prints which shells this build has and falls back to the platform's own |
| **Contract / features** | none |
| **Tests** | `ui`: every kind is available in the test build and `make()` builds it. All eight ctest entries |
| **Done when** | all three platform builds succeed; the desktop app's symbols contain no `PhoneShell`; the APK's contain no `DesktopShell` |

**What the first write-up had differently.** It asked for five lists
(`SHELL_COMMON`, `SHELL_DESKTOP`, `SHELL_PHONE`, `SHELL_IOS`,
`SHELL_ANDROID`). The lists exist, but a build is chosen by naming shells in
one setting, so trying a different mix is a configure flag and not an edit.
`SHELL_COMMON` is not a new list: it is what remains in `UI_SOURCES`.

**What the owner loses, and the way back.** Today `TICKTIMER_COMPACT=1` (or
`TICKTIMER_SHELL=android`) on the *desktop app* shows the phone layout. After
S8 the desktop app has no phone shell, so it prints one line and opens the
desktop layout.

| To see the phone layout on a desktop | Do |
|---|---|
| as pictures | `screenshot-tool` (it has every shell; unchanged) |
| in the running app | configure with `-DTICKTIMER_SHELLS=all` |

**The definitions are not platform checks.** `TICKTIMER_HAS_*_SHELL` says
what this build contains, not what machine it runs on, so `platform_ifdefs`
(S7) does not list them and does not need to.

**What the cloud cannot prove.** Only the desktop build runs there. Two
stand-ins are built on Linux to catch a missing file or a stray reference:
the app configured as `-DTICKTIMER_SHELLS=android` and as
`-DTICKTIMER_SHELLS="desktop;ios"`. They prove the lists are complete. They
do not prove the Android or web toolchains accept them: that is the owner's
build of the APK and of `/app/`.

**Shipped 2026-12-10** (branch `shells-s8`). Measured on Linux, Qt 6.4, by
counting symbols in the app binary (`nm -C ticktimer | grep -c <name>`):

| App configured as | `DesktopShell` | `PhoneShell` | `IosShell` | `AndroidShell` |
|---|---|---|---|---|
| default (`desktop`) | 64 | 0 | 0 | 0 |
| `-DTICKTIMER_SHELLS=android` (stand-in for the APK) | 0 | 42 | 0 | 23 |
| `-DTICKTIMER_SHELLS="desktop;ios"` (stand-in for the web) | 64 | 42 | 22 | 0 |

| What | Result |
|---|---|
| `TICKTIMER_COMPACT=1` on the default desktop app | prints "the 'android' shell is not in this build (it has: desktop). Opening 'desktop'." and opens the desktop layout |
| `-DTICKTIMER_SHELLS=andriod` (a typo) | the configure stops and lists the valid words |
| New `ui` test | `theTestBuildHasEveryShellAndTheFactoryBuildsEach` |
| Suites | all seven other ctest entries pass. `ui`: 180 pass, 2 fail (the two Qt 6.4 wheel tests) |

**Verified on Windows, 2026-12-10.** The owner ran `tools\run-tests.bat` on
`shells-s8`: 8 of 8 pass.

**Merged with the iPhone work, 2026-12-10** (branch `merge/shells-s8-ios`:
`shells-s8` + `claude/cool-lovelace-q8ezku`). Two conflicts, both where each
side had added to the same place:

| File | Resolution |
|---|---|
| `CMakeLists.txt` | the leaves stay out of `UI_SOURCES` (S8). `IosTabBar` joins `SHELL_IOS_SOURCES`; `RoundTile` stays in `UI_SOURCES` because the calendar uses it on every shell |
| `tests/test_ui.cpp` | both sides' helpers kept. The iPhone tests' `IosHook` now goes through `forceShell` / `releaseShell` (S6), or its tests would have run on the desktop layout |

Measured on Linux after the merge: all seven other ctest entries pass; `ui`
188 pass, 2 fail (the two Qt 6.4 wheel tests). The `android` mix has no
`DesktopShell` and no `IosTabBar` symbol; the `desktop;ios` mix has both.

**Still to prove, on the owner's machine.** The real Android build and the
real web build (`QA_CHECKLIST.md`, slice S8). Each will re-configure by
itself: `TICKTIMER_SHELLS` is a new cache entry and takes the platform's
default the first time CMake runs.

### After S8

| Work | Where it is written |
|---|---|
| The look and behaviour of each shell | `UI_SPEC.md` and its three shell files. Each phase there gets its own slice list when it is picked up |
| CI/CD | `BACKLOG.md` F30. Needs its own design doc first |

---

## Slice S1 — shipped 2026-12-10: the classes exist, and `main()` picks one

**What changed.**

| File | Change |
|---|---|
| `include/Shell.h`, `src/Shell.cpp` | `MainWindow` renamed. The constructor is protected and takes a `shell::Kind` |
| `include/ShellKind.h` | new, no Qt: `Kind`, `Platform`, `kindFor`, `isPhone`, `parseKind`, `choose` / `chosen` |
| `DesktopShell`, `PhoneShell`, `IosShell`, `AndroidShell` | new, empty: a constructor each |
| `src/main.cpp` | `shell::pick()` once, before the dialog fitter; `shell::make()` builds the leaf |
| `include/Widgets.h` | `isCompactScreen()` follows the chosen shell; `screenIsCompact()` is the raw screen reading |
| `tools/screenshot.cpp` | uses the same `pick()` and `make()` |
| `tests/` | 20 sites build `DesktopShell` or `AndroidShell`; 6 new tests |

**What did not change.** Every phone-or-desktop branch is still in
`Shell.cpp`, reading the same `bool`. Only where the `bool` comes from moved:
from the screen, to the class being constructed.

**A decision made while building.** A page asks `isCompactScreen()` and the
window asks its `Kind`. Left alone, an Android tablet would have got a phone
shell around desktop pages. So `isCompactScreen()` now answers from the chosen
shell first. That is SH-6 arriving early for one function; the 71 call sites
are untouched until S6.

**What was tested.**

| Suite | Test | Pins |
|---|---|---|
| `nlp` | `theShellIsChosenByPlatformAndTheWebAlsoAsksTheScreen` | all six cells of the SH-1 table |
| `nlp` | `aPhoneShellIsEitherOfTheTwoThatAreNotTheDesktop` | `isPhone` |
| `nlp` | `theShellHookKnowsThreeWordsAndRefusesTheRest` | a typo in `TICKTIMER_SHELL` is no answer |
| `ui` | `eachShellBuildsAndKnowsWhichOneItIs` | all three leaves construct offscreen |
| `ui` | `theFactoryBuildsTheLeafTheKindNames` | `pick()` and `make()` agree |
| `ui` | `theOlderCompactHookMeansTheAndroidShell` | the `TICKTIMER_COMPACT` alias |

**Verified on Windows, 2026-12-10.** The owner ran `tools\run-tests.bat` on
`shells-s1` (`80a2e8a`) with the project's Qt: all six suites green. That
includes the two wheel tests the Linux Qt 6.4 machine could not run (it has no
`QTest::wheelEvent`).

**What is still not verified.** The Android and WebAssembly builds were not
built. Both are QA rows: build the APK, and open `/app/` on the iPhone and on
a laptop browser.

---

## Explicitly NOT done

- **No second copy of any page.** One `PlannerPage`, used by all three shells.
- **No QML and no native iOS app.** `IosShell` is Qt Widgets in the web build.
- **No new executables.** Each platform already builds its own binary. SH-7
  changes what goes into each one, not how many there are.
- **No feature removed from any device** by this arc. SH-5 builds the switch;
  using it is a separate decision.
- **No format bump, no server change.**

## What could go wrong

| Risk | Guard |
|---|---|
| A move in S2 changes construction order, and a widget is used before it exists | S2 moves one member group per commit; `test_ui` builds every shell |
| `CorePort` grows into a copy of `AppData`'s whole API | It holds only what a **shell** calls. Pages stay on `AppData` (SH-4 limit) |
| A platform build breaks because a shared file names a shell it does not compile | S8 lands alone; all three platform builds are run before it is called done |
| The web build cannot be tested by the suites | QA rows: open `/app/` on the iPhone and on a laptop browser, confirm the shell |
| Two phone shells drift apart | Anything both need lives in `PhoneShell`; a leaf holds only platform code |
