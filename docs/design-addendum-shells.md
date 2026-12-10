# Design addendum — Three shells, one core, one contract

**Status: slice S1 shipped 2026-12-10; S2 to S8 are PROPOSED.** Written 2026-12-10 against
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
| **Every `CorePort` function is pure (`= 0`).** | `CoreAdapter` cannot forget one. The compiler stops the build. |
| **A shell file never includes `AppCore.h`, `AppData.h` or a service header.** | The contract is real only if nothing can go around it. A ctest reads the shell sources and fails on such an include. |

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
it says so.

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

**What is not verified here.** The suites were run on Linux with Qt 6.4, not
the project's Qt 6.11 on Windows. Qt 6.4 has no `QTest::wheelEvent`, so two
wheel tests fail there before and after this slice, identically. The Android
and WebAssembly builds were not built. All three are QA rows: run
`tools\run-tests.bat`, build the APK, and open `/app/` on the iPhone and on a
laptop browser.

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
