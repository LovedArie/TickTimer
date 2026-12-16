# Troubleshooting Log

A symptom-indexed log of build/run problems and their fixes. When you hit an
error, **search this file for the error text** — entries are keyed on the
symptom you actually see, not on the order they happened.

> **Using this as a template for a new project?**
> Keep everything from here down to the `── LOGGED ISSUES ──` divider — that part
> is reusable. Delete the project-specific entries *below* the divider and start
> a fresh log for the new project.

---

## How to debug a build/run failure (general method)

Before reaching for a specific fix, find out **which stage failed**. A C++
program passes through three stages, each with its own failure mode and its own
class of fix. Reading the stage first stops you from fixing the wrong thing.

```
compile  →  is this one .cpp valid?        (compiler)   → "error:", "not declared"
link     →  do all the pieces connect?     (linker)     → "undefined reference"
load/run →  can it find its DLLs at start? (OS loader)  → exit 0xC0000135, no window
```

Three habits that resolved every issue in this log:

1. **Read which stage failed.** The error text tells you: a compiler `error:`, a
   linker `undefined reference`, or a launch failure with an exit code. Fix at
   the stage that actually broke.
2. **Verify with artifacts, not theories.** When unsure, look at the real files
   the build produced (generated sources, object files, the exit code) instead
   of guessing. The evidence beats confident reasoning every time.
3. **When targeted fixes keep missing, stop and research.** If two or three
   aimed fixes don't move the error, you have the cause wrong. Search the exact
   error text; read official/community sources; *then* act. One evidence-based
   fix beats six guesses.

---

## Entry format

Every logged issue uses the same four-part shape, because a stuck reader wants
the same things in the same order:

- **SYMPTOM** — the exact error or behavior, copy-pasteable (what you search for).
- **CAUSE** — why it happens (so you understand it, not just paste a fix).
- **FIX** — the precise steps that resolved it.
- **PREVENT** — how to stop it recurring (the part that makes this log compound).

### Blank template (copy this for a new entry)

```markdown
### <short symptom title>

**SYMPTOM**
<exact error text or observed behavior>

**CAUSE**
<why it happens>

**FIX**
<the steps that resolved it>

**PREVENT**
<the habit / setting / check that stops it recurring>
```

---

## ── LOGGED ISSUES (TickTimer) ──

### `'void X::someSignal(...)' is private within this context` — at call sites you never touched

**SYMPTOM**
A build that compiled a minute ago fails at every `connect()` to one signal,
in files the change did not go near:

```
src/WeekAgendaView.cpp:114:37: error: 'void AgendaWidget::eventResized(const QString&, int, int)' is private within this context
src/PlannerPage.cpp:470:38:    error: 'void AgendaWidget::eventResized(...)' is private within this context
src/CompareDialog.cpp:230:40:  error: 'void AgendaWidget::eventResized(...)' is private within this context
```

The signal's own declaration is unchanged, and moc reports nothing at all.

**CAUSE**
An access specifier written INSIDE a `signals:` block ends it. `signals` is
`public` plus moc bookkeeping, so a `protected:` (or `private:`, or `public:`)
spliced into the middle closes the signal section, and every declaration below
it becomes an ordinary member with that access.

In 31.2.0 two new signals were appended to `AgendaWidget.h` and followed by
new `protected:` and `private:` sections — and `eventResized`, which happened
to sit last in the block, fell below them. It stopped being a signal, so its
three `connect()` sites became access violations. The error names the callers,
never the header that caused it.

**FIX**
Move the signal declaration back ABOVE the access specifier — or move the new
sections below every signal. Nothing else changes, and the three call sites
compile again.

**PREVENT**
Append a new signal at the END of the existing `signals:` block, above any
access specifier, and put new protected/private members in their own sections
AFTER the whole block. When a signal "goes private", read the header downwards
from `signals:` and find the specifier that closed it early.

---

### A schedule refuses to save with "Give it something to be called." — but every field IS filled in

**SYMPTOM**
In an activity's editor, WHEN → add a schedule, set repeat / weekday / first
date / end date / times, press **Save**. A warning box appears:

```
That rule cannot work
Give it something to be called.
```

Editing an EXISTING schedule in the same dialog saves fine. Only adding a
new one fails.

**CAUSE**
A `Schedule` is named by *either* `activityId` *or* `title` (Schedule.h), and
`recur::problemWith` refuses one that carries neither. The activity editor
has no title field on purpose — an activity-backed rule is named by its
activity — and it used to attach `activityId` only in the *apply* step,
after the dialog closed. But Save validates **before** apply runs, so the
draft it validated was genuinely nameless. The check was right; the draft
was incomplete.

The general shape, and the reason this is worth logging: **a dialog that
validates a draft which a later step completes will refuse its own valid
input.** Wherever validation moves closer to the user, every field filled in
downstream has to move with it.

**FIX**
Seed the missing field at the moment the draft is created, not at apply time
— `newScheduleSeed(activityId, today)` in `ActivityDetailDialog.cpp`. Do
*not* weaken the validator to accept the incomplete draft: that re-splits
"is this legal?" into two answers, which is the bug §S.11a of
`docs/design-addendum-schedules.md` exists to have closed.

**PREVENT**
When a pure validator is shared between the domain and a dialog, check what
the dialog hands it against every field the *apply* step fills in. Anything
apply supplies must also be in the seed, or the validator sees a document the
user was never given a way to complete.

### Free time / "can I afford this task" reads LOW, and nothing errors

**SYMPTOM**
The affordability answer for a task says there is less free time before the
deadline than the calendar visibly has. No error, no warning — just a number
that is too small, and a verdict that may flip to "not affordable".

**CAUSE**
Two or more blocks covering the same hour, with busy time computed as a
**sum** of block durations instead of a union. Two stacked one-hour blocks
subtract two hours from a one-hour window.

This was correct code until v31.3. `Affordability` summed on purpose and its
comment said why: *"because AppData's isFree gate guarantees blocks never
overlap — the domain invariant is what makes this loop exact rather than an
estimate."* Allowing up to three concurrent blocks retired that guarantee and
left the sum behind.

**FIX**
Use `daylay::busyMinutes` (`include/DayLayout.h`), which merges the spans
before totalling them, so a minute is counted once however many blocks cover
it. `Reschedule.h` uses the same function — one definition of "spoken for".

**PREVENT**
**A comment that justifies code by citing an invariant is a dependency on
that invariant, and prose is the only place it is recorded.** No compiler,
type or test flags it when the rule changes underneath. Before relaxing any
invariant, grep the codebase for the rule stated in words — `no-overlap`,
`cannot overlap`, `never overlap`, `at most one` — and treat every hit as a
call site to be visited.

### "No account with that name — check the spelling" in Share & compare, but the account definitely exists

**SYMPTOM**
Share & compare rejects a username with *"No account with that name —
check the spelling"* — while that exact account can log in, sync, and
even share in the OTHER direction (A→B works, B→A fails).

**CAUSE**
The same trailing-slash poison as the login entry below, one layer
deeper — and armed BY v29.0.1's fix. `LoginDialog::serverUrl()` returned
the raw field text; AuthClient normalized only its own internal copy, so
login now SUCCEEDED with a slash-bearing URL and quietly saved the raw
value to settings. ShareClient (the consumer the v29.0.1 patch missed)
concatenated `base + "/share"` → `//share` → route-level 404 — and its
classifier collapsed BOTH 404s ("no such route", "no such user") into
NotFound, so the app's own URL bug was printed as the owner's spelling
mistake. The asymmetry decodes as: whichever machine's saved URL carries
the slash is the one that can't share out.

**FIX**
Immediate, any version: restart the app, remove the trailing slash from
the Server field at login, log back in (this re-saves the clean value).
Since v29.0.2: unnecessary — `LoginDialog::serverUrl()` normalizes at
the BIRTH of the value (every save and every consumer inherits it),
ShareClient normalizes defensively too, and its 404s are split:
`no_such_user` → the spelling message; anything else →
`UnexpectedReply`, "The server answered unexpectedly — check the server
address…".

**PREVENT**
The v29.0.1 postmortem line, upgraded by same-evening evidence: fixing
per-consumer misses consumers — normalize where the value is BORN, and
keep consumer-side normalization only as defense in depth. And the
taxonomy rule again, second conviction in one night: when a classifier
knowingly collapses "their typo" and "our bug" into one message (the old
code's comment did it with a straight face), the debugging bill lands on
whoever trusts the message. Tests pin the slash-bearing share, the
genuine-typo NotFound, and the wrong-path UnexpectedReply.

### "Please check your details and try again" when creating an account from another machine

**SYMPTOM**
On a second machine, the login dialog rejects Create account with
*"Please check your details and try again"* — while the same server address
opened in a browser DOES answer (with `{"error":"not_found","ok":false}`,
which proves the network path is fine).

**CAUSE**
The Server field ended with a slash (`http://10.61.241.202:8080/` — the
natural paste). The client appended `/register`, producing `//register`;
the server's route match is exact, so it answered 404 `not_found`; and the
client's error mapping collapsed every unrecognized token into
"InvalidInput" — a message that blames the credentials when the problem
was the URL. Two distinct causes, one misleading sentence: that collapse
cost the live debugging session.

**FIX**
Immediate: remove the trailing slash from the Server field.
Since v29.0.1: unnecessary — `AuthClient::normalizeServerUrl` strips
trailing slashes (and whitespace) at every entry point, SyncClient shares
the same rule (same landmine, same base URL), and an unrecognized server
error now shows its own message ("The server answered, but not in a way
this app understands…") instead of impersonating a typo.

**PREVENT**
Three tests pin it: the normalization table, register-with-trailing-slash
end-to-end (the exact failing call), and wrong-path →
UnknownServerReply. The doctrine line: when a user can paste it, the
program normalizes it — vigilance is not a mechanism. And error
taxonomies earn their keep at the CATCH-ALL: the unknown case must name
itself, because it is precisely the case you didn't foresee.


### Program exits instantly with code -1073741515 (0xC0000135) — prints nothing, terminal returns straight away

**SYMPTOM**
Running `ticktimer.exe` or `ticktimer-server.exe` from a plain terminal
(PowerShell/cmd) returns the prompt immediately with no output. Checked via
`.\prog.exe ; echo "exited with code $LASTEXITCODE"`, the code is
**-1073741515** — hex `0xC0000135`, Windows' "a required DLL was not found".
The SAME program runs fine from Qt Creator's ▶.

**CAUSE**
Qt Creator quietly adds Qt's `bin` folder to the DLL search path when it
launches a program. A bare terminal doesn't, so Windows looks only beside
the `.exe`, can't find `Qt6Core.dll` / `Qt6Network.dll` (and, on MinGW,
`libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll`), and aborts
before `main()` produces any output.

**FIX**
Copy the DLLs next to the exe with Qt's deploy tool. From the **Qt command
prompt** (Start menu → "Qt 6.11.0 (MinGW 64-bit)"), in the build folder:
```
windeployqt ticktimer-server.exe
windeployqt ticktimer.exe
```
Then the program runs from any terminal. If it still fails, re-run
windeployqt and confirm the three MinGW runtime DLLs above landed beside the
exe — windeployqt usually copies them, but not always on MinGW builds.

**PREVENT**
- Deploy once with `windeployqt` after the first build of a new machine or a
  new target. It's also the exact step that lets the app run on a computer
  with no Qt installed — i.e. how you ship it.
- Quick test without deploying: run from the Qt command prompt, which
  already has Qt's DLLs on its path.
- Full launch manual: `docs/RUNNING.md`.

### "Could not find the Qt platform plugin 'windows'" / "no Qt platform plugin could be initialized"

**SYMPTOM**
The GUI app (`ticktimer.exe`) starts, then a dialog pops:
*"This application failed to start because no Qt platform plugin could be
initialized."* The console shows
`qt.qpa.plugin: Could not find the Qt platform plugin "windows" in ""`.
The headless server (`ticktimer-server.exe`) does NOT hit this.

**CAUSE**
A GUI Qt app needs a **platform plugin** — on Windows, `qwindows.dll` — to
talk to the windowing system. It isn't a normal DLL beside the exe; Qt looks
for it in a `platforms\\` subfolder. This is the sibling of the missing-DLL
error above, but GUI-specific: a `QApplication` needs the platform plugin
(plus `styles\\`, `imageformats\\`) that a headless `QCoreApplication` does
not. Running `windeployqt` on the SERVER only doesn't help the APP — each
executable must be deployed, because windeployqt inspects each one and copies
what *that* program needs.

**FIX**
Deploy the GUI app specifically, from the **Qt command prompt**, in the build
folder:
```
windeployqt ticktimer.exe
```
Watch for it creating a `platforms\\` folder (with `qwindows.dll`). Then
`.\\ticktimer.exe` opens its window.

**PREVENT**
- Run `windeployqt` on EVERY executable you'll launch outside Qt Creator, not
  just one — GUI apps and headless servers need different plugin sets.
- Symptom-to-cause shortcut: *"missing DLL, exits instantly"* = core/network
  DLLs (the entry above); *"no platform plugin"* = GUI plugin folders (this
  entry). Same tool, different deploy target.
- Full launch manual: `docs/RUNNING.md`.

### QNetworkReply says NetworkError, but the server answered fine (curl works) — often on every SECOND request

**SYMPTOM**
`QNetworkAccessManager` requests intermittently finish with a network error
(e.g. `reply->error()` = 206 or similar), yet the response BODY is present
and correct — and `curl` against the same server works flawlessly every
time. Classic pattern: alternating requests fail (1 ✓ 2 ✗ 3 ✗ 4 ✓),
especially when requests are driven from a modal dialog or a test's nested
event loop.

**CAUSE**
Three independent causes STACKED — fixing any one alone leaves it broken:
1. `reply->error()` is non-zero for perfectly valid HTTP 4xx answers (409
   Conflict, 401 Unauthorized), not just transport failures. Branching on it
   throws away a correct response.
2. The hand-rolled server sent an EMPTY HTTP reason phrase
   (`HTTP/1.0 409 \r\n`) — legal per spec, mishandled by some clients under
   connection reuse.
3. QNAM pools and REUSES connections; a one-request-per-connection server
   closes the socket after each response, and a request fired from inside a
   nested event loop travels down the dead socket.

**FIX**
1. Branch on `reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)`:
   status present → the server ANSWERED, parse the body; status absent →
   real transport failure.
2. Send real reason phrases ("Conflict", "Unauthorized") from the server.
3. `manager.clearConnectionCache()` before every request against a
   one-shot server.

**PREVENT**
- Diagnose client/server splits with `curl` FIRST — if curl is clean, the
  bug is on the client side of the seam.
- Bugs that live in the seam BETWEEN two programs need a live test
  (`test_login_live` spawns the real server); a mock on either side hides
  them by construction.
- New network client code starts with the two lines above (status-attribute
  branch + cache clear) — they're the QB section M lessons, pre-paid.

### CMake Error at target_link_libraries: "Target … links to: Qt6::Network … but the target was not found"

**SYMPTOM**
Configure (not compile) fails the moment a target links a Qt module:
`Target "ticktimer-server" links to: Qt6::Network ... but the target was
not found.` Ninja may also report `rebuilding 'build.ninja': subcommand
failed`.

**CAUSE**
The module was never REQUESTED. `find_package(Qt6 REQUIRED COMPONENTS
Widgets Test)` only creates the `Qt6::Widgets` and `Qt6::Test` targets —
`Qt6::Network` doesn't exist as a name until it's in that COMPONENTS list.

**FIX**
Add the component: `find_package(Qt6 REQUIRED COMPONENTS Widgets Test
Network)`, then reconfigure.

**PREVENT**
Adding a Qt module is ALWAYS two edits: the COMPONENTS list at the top and
the `target_link_libraries` line at the target. One without the other fails
— this direction at configure time, the other direction at link time.

### `undefined reference to vtable for <Class>` / `undefined reference to <Class>::someSignal(...)`

**SYMPTOM**
Everything compiles; the LINK fails with `undefined reference to 'vtable
for AuthClient'` or an undefined reference to one of your own signals.

**CAUSE**
The class has `Q_OBJECT`, but its HEADER isn't listed in the target's
sources — so AUTOMOC never scanned it, and the moc-generated code (which
defines the vtable and every signal's body) was never compiled into this
target. Common when a second target (a test, a tool) reuses a .cpp whose
Q_OBJECT header lives in `include/`.

**FIX**
List the header explicitly in the target's sources:
`qt_add_executable(test_x  include/AuthClient.h  src/AuthClient.cpp …)`.

**PREVENT**
House rule: every new `Q_OBJECT` header goes into the source list of EVERY
target that compiles its .cpp. Signals have no hand-written bodies — if moc
didn't run, they don't exist, and only the linker notices.

### AutoMoc: "contains a Q_OBJECT macro, but does not include <file>.moc"

**SYMPTOM**
`AutoMoc error: "SRC:/tests/test_login_live.cpp" contains a "Q_OBJECT"
macro, but does not include "test_login_live.moc"!`

**CAUSE**
For a Q_OBJECT class defined inside a .cpp, the file must end with
`#include "<own-basename>.moc"` — and the name is derived from the FILE'S
name. This file was written as `logintest.cpp` (with `#include
"logintest.moc"`) and then renamed; the stale include no longer matched.

**FIX**
Make the `.moc` include match the .cpp's actual basename.

**PREVENT**
Renaming or copying a test file = updating its `.moc` include in the same
motion. The error message names the expected include exactly — read it.

### "return-statement with no value" inside a test HELPER using QTRY_*/QVERIFY/QCOMPARE

**SYMPTOM**
`error: return-statement with no value, in function returning
'AuthClient::Outcome' [-fpermissive]` — pointing at a QTest macro line.

**CAUSE**
QTest's assertion macros expand to a bare `return;` on failure. That only
compiles inside a `void` function — i.e. a test slot. A value-returning
helper (like an `await()` that returns the outcome) cannot use them.

**FIX**
In value-returning helpers, use the QEventLoop idiom instead: connect,
fire, `loop.exec()` with a `QTimer::singleShot` timeout guard, return the
captured value. Assert with QCOMPARE back in the (void) test slot.

**PREVENT**
QTest macros live in test slots only; helpers return data and let the slot
judge it.

### A test HANGS (or only its timeout fires) while awaiting a signal

**SYMPTOM**
A QEventLoop-based await never returns — the test sits until its safety
timeout (or forever without one), even though the operation "obviously"
completed.

**CAUSE**
The awaited signal fired SYNCHRONOUSLY, during the call that triggered it —
before `loop.exec()` ever started. The lambda's `loop.quit()` ran against a
loop that wasn't running yet, so the quit was lost. Here:
`SyncService::resolveUseServer()` applies held data and emits `finished()`
with no network hop in between.

**FIX**
Arm the loop FIRST, fire from WITHIN it:
`QTimer::singleShot(0, fire);` then `loop.exec();` — the deferred call runs
as the loop's first event, so the emission (sync or async) lands inside a
running loop.

**PREVENT**
When awaiting a signal that MIGHT be synchronous, never call the trigger
directly before `exec()`. `singleShot(0, …)` costs nothing and is correct
for both cases.

### A test that passed for HOURS goes red — with no code change touching it

**SYMPTOM**
A previously green test fails "spontaneously". The failing value looks like
the OPPOSITE case of what the test set up (e.g. a block pinned to the
future being reported as "passed").

**CAUSE**
Two clocks in one decision. The verdict used an injected test clock
(`nowProvider`, pinned at 11:30), but a related output — the dialog's
explanation text — read `QDateTime::currentDateTime()`. The REAL clock
crossed the test block's 5 PM boundary mid-session, and verdict and
explanation started disagreeing.

**FIX**
Derive the decision AND everything describing it from the SAME `now`
(here: the hint now reads `m_tracker->nowProvider()`).

**PREVENT**
A verdict and its justification must share inputs. If a test can only fail
at certain times of day, some code path is still on the wall clock — grep
for `currentDateTime` in everything the test touches.

### AppData::addEvent (or another domain door) returns an EMPTY id — nothing was created, no error shown

**SYMPTOM**
An event/task/activity you just "created" doesn't exist; the returned id is
`""`. In tests: a later lookup or tracker call fails bewilderingly far from
the real cause.

**CAUSE**
The guarded door REFUSED — by design, silently (UC1 3a: decline and
indicate; the indication is the empty id). For events the usual reasons:
outside the domain day (`plan::kDayStartMinutes` — the day runs
**06:00–24:00**, so an "all-day" 0–1440 block is invalid), overlapping an
existing block, or a missing identity (unknown activity/task id).

**FIX**
Check the window bounds (360–1440), overlaps, and identity. In tests,
assert creation immediately: `QVERIFY(!id.isEmpty());` right after every
door call — it turns a distant mystery into a named failure at the source.

**PREVENT**
Doors refuse silently on purpose; CALLERS assert. Any test fixture that
creates domain objects verifies each id before using it.


### "AutoMoc subprocess error … Not a signal or slot declaration" — and tests failing "impossibly" right after

**SYMPTOM**
Build output contains `AutoMoc subprocess error` and
`<Header>.h:NN: Not a signal or slot declaration`. Often paired with a
test failure that makes no sense against the code you just wrote.

**CAUSE**
Something other than a function declaration sits inside a `signals:` or
`slots:` section — here, a member variable
(`std::function<QDateTime()> nowProvider`) pasted into `public slots:`.
moc parses those sections itself and accepts only functions; the C++
compiler would have been fine with it, which is why the code "looks right".

The "impossible" test failure is the second half: the build DIED at moc, so
`ctest`/the test binary you ran was the STALE previous build — its
failures describe old code, not yours.

**FIX**
Move member variables (and non-slot helper queries) to a plain `public:` /
`private:` section; only functions belong under `signals:` / `slots:`.
Rebuild, confirm zero errors, THEN rerun tests.

**PREVENT**
- House rule: `slots:` sections contain function declarations only —
  data members and seams go in normal access sections.
- Never trust test output without checking the build log first: a failed
  build means the tests you just "ran" are yesterday's binary.

*Second sighting (sync session):* a `struct PullResult` declared inside a
test class's `private slots:` section died the same way — moc rejects TYPE
declarations there too, not just member variables. Diagnosed in minutes
because the error message was already logged here. That's this file working.

### 'makeTouchScrollable' / 'isCompactScreen' was not declared in this scope

**SYMPTOM**
After applying an update, the build fails with
`'makeTouchScrollable' was not declared in this scope` (and/or
`'isCompactScreen'`) across several .cpp files, then
`ninja: build stopped: subcommand failed.`

**CAUSE**
A PARTIAL update: the .cpp files that CALL the helpers landed, but
`include/Widgets.h` — the file that DECLARES them — didn't. Callers and
declarations shipped in the same update; applying half of it splits them.
"Not declared in this scope" is the compiler's way of saying "the caller
arrived, its header didn't" — the error names the missing FILE, not a bug
in the code you can see.

The usual way this happens on Windows: "Extract All" on a zip creates a
WRAPPER folder (`TickTime-android-ready\include\...`), so dragging things
across merges some folders into the project and misses others.

**FIX**
Re-apply the update so that every file in the zip replaces its counterpart —
in this case, restore the up-to-date `include/Widgets.h` (it must contain
`isCompactScreen()` and `makeTouchScrollable()`). A full sync pack of all
changed files is the belt-and-braces version: extract it INTO the project
folder (so `include`, `src`, `docs` merge with the existing ones), say Yes
to all overwrites, then Build → Rebuild.

**PREVENT**
- When extracting an update: open the zip, and drag its CONTENTS onto the
  project folder — don't let "Extract All" park them in a wrapper folder
  next to it. The overwrite prompt is the confirmation it merged; NO prompt
  means nothing was replaced.
- Quick self-check after applying: the compiler is the checksum. Rebuild
  immediately — "was not declared" right after an update almost always
  means a header from that update is missing, not that the code is wrong.

### App crashes when adding a task (or activity) in the Activities panel — but the task IS saved

**SYMPTOM**
Type a task name in the detail panel, press Enter (or click Add) → the whole
app dies instantly. Relaunch: the task is there, correctly created. Same can
happen when ticking a task done, deleting an activity, or any button inside
the Activities detail / Upcoming / Special-days content.

**CAUSE**
Use-after-free by self-destruction during a signal. The chain:

```
returnPressed ──► addTask() ──► emit changed()   [DIRECT connection = runs NOW]
      ──► rebuildDetail() ──► delete m_detail->takeWidget()
      ──► ...that widget CONTAINS the QLineEdit whose returnPressed
          handler is still executing on the call stack
      ──► stack unwinds into freed memory ──► crash
```

The task survives because the storage listener (save) completed before the
stack unwound. Data safe, app dead — which is exactly the diagnostic tell:
*crash-after-successful-mutation means the explosion is in a UI listener.*

Why it crashed on Windows but not the Linux test box: use-after-free is
UNDEFINED BEHAVIOUR — freed memory often still "works" until the allocator
reuses it. It even passed under AddressSanitizer here. Never read "it
doesn't crash for me" as "it's correct."

**FIX**
`deleteLater()` instead of `delete` at every rebuild site that discards
widgets which can emit into the rebuild:

```cpp
if (QWidget* old = m_detail->takeWidget())
    old->deleteLater();   // destruction deferred to the event loop
```

Applied in `ActivitiesPage::rebuildDetail`, `UpcomingPage`, and
`SpecialDaysPage`. (The due strip in PlannerPage already did this — the cure
existed in the codebase; three sites hadn't adopted it.)

**PREVENT**
- Rule of thumb: **a slot must never `delete` a widget that could be the
  sender or contain the sender.** If a rebuild runs off `changed()`, the old
  content dies via `deleteLater()`, always.
- The regression is now pinned by the project's first **UI test**
  (`tests/test_ui.cpp`, target `test_ui`): it replays the exact gesture and
  asserts the lifetime CONTRACT with a `QPointer` — the input must still be
  alive the instant the keystroke returns, and gone after the event loop
  spins. Deterministic red/green, immune to allocator luck.
- Run it like the domain suite: `ctest` (offscreen platform is set by CMake),
  or `QT_QPA_PLATFORM=offscreen ./test_ui` by hand.

*Everything below is specific to this project. Delete it when reusing this file
as a template.*

---

### Nonsense compile errors around a variable named `slots` (or `signals`, `emit`)

**SYMPTOM**
Compile errors that make no sense at the reported line, e.g.:
```
error: expected unqualified-id before '=' token
error: invalid type argument of unary '*' (have 'int')
```
…pointing at perfectly ordinary code like `const int slots = …;`.

**CAUSE**
Qt defines `slots`, `signals`, and `emit` as **preprocessor macros** for its
signal/slot syntax. A variable or parameter named `slots` is macro-erased
before the compiler sees it, so the compiler reports garbage about the line
that remains. The error location is honest; the visible code is not what got
compiled.

**FIX**
Rename the identifier (ours became `slotCount`). Rebuild — code-only change.

**PREVENT**
Never use `slots`, `signals`, or `emit` as identifiers in a Qt project. If a
baffling error points at an innocent-looking line, check it for those three
words first. (War story recorded in `include/Widgets.h`.) See also the
`redefinition of 'sync'` entry below — the same shape one layer down, where
the collision comes from the platform's libc rather than from a Qt macro.

---

### The calendar (or any scroll-area content) renders BLACK on Windows dark mode

**SYMPTOM**
App builds and runs; most of the UI is themed correctly, but the agenda /
scrollable regions have a near-black background. Only on machines with the OS
in dark mode (the window title bar is dark too).

**CAUSE**
Qt themes through **two layers**: the stylesheet AND the `QPalette`. Qt 6.5+
follows the OS colour scheme, handing the app a **dark palette** — and any
widget that paints from the palette shows it. The agenda specifically:
`QScrollArea::setWidget()` silently turns ON the child's
`autoFillBackground`, so a widget that never painted a background starts
filling itself with the palette's (now dark) Window colour. A stylesheet-only
theme leaves this whole layer to the OS.

**FIX**
Pin both layers in one place: `theme::applyTheme(app)` sets the Fusion style,
an explicit light `QPalette`, and the stylesheet (plus, on Qt ≥ 6.8, requests
the light colour scheme so the title bar follows). The agenda also paints its
own background explicitly in `paintEvent`.

**PREVENT**
A theme must pin **both** layers, and `theme::applyTheme()` is the only
sanctioned setup — every new entry point (tools, harnesses) must call it.
Custom-painted widgets own every pixel they show, background included.
Reproduce-then-verify: this fix was proven by simulating a dark OS palette
and pixel-checking before/after (screenshots in `docs/`).

---

### A toolbar button renders EMPTY (its Unicode icon is missing)

**SYMPTOM**
A button that should show a glyph (e.g. the hamburger `☰`, U+2630) renders as
a blank button. No error anywhere. May look fine on one machine and empty on
another.

**CAUSE**
Unicode-as-icon is a **font-coverage lottery**: not every font carries every
codepoint, and what renders depends on the machine's font fallback chain.
U+2630 is missing from many common fonts.

**FIX**
Switch to a glyph virtually every font carries (`≡`, U+2261) — or ship a real
`QIcon`.

**PREVENT**
For icons, prefer `QIcon` resources; if using a text glyph, pick from the
boring well-covered ranges and verify on a second environment (our
screenshot tool + pixel check caught this one headless).

---

### `QFont::setPointSizeF: Point size <= 0` warnings; oddly-sized text

**SYMPTOM**
Runtime stderr warnings:
```
QFont::setPointSizeF: Point size <= 0 (-2.500000), must be greater than 0
```

**CAUSE**
On some platforms the default `QFont` is **pixel-sized**, so
`font().pointSizeF()` returns **-1**. Naive arithmetic like
`pointSizeF() - 1.5` then produces an invalid size. Multiplication is just as
broken (`-1 * 2.6`).

**FIX**
Route every size tweak through one guarded helper — `scaledFont()` in
`include/Widgets.h` — which falls back to a sane point baseline when the font
is pixel-sized.

**PREVENT**
Never do raw arithmetic on `pointSizeF()`; always use the helper. One guard
in one place beats the same guard remembered in eight places.

---

### App data lands in a DOUBLED folder (`TickTimer/TickTimer/`) — or "vanishes" after a rename

**SYMPTOM**
The data file appears at `…/AppData/Roaming/<Name>/<Name>/data.json` (doubled
folder). Related: after renaming the application, the app starts **empty** as
if all data were lost — while the old file sits intact under the old name.

**CAUSE**
`QStandardPaths::AppDataLocation` is built as `<organization>/<application>`.
Setting both names to the same string doubles the folder. And because
`setApplicationName` **decides the data folder**, renaming the app silently
points it at a new, empty location.

**FIX**
Set only the application name (no organization). For the rename, ship a
one-time bridge — `JsonStore::migrateLegacyData()` — that **copies** (never
moves) the legacy file into the new home on first launch.

**PREVENT**
Treat `setApplicationName` as **persisted-state-adjacent**: renaming anything
that decides where data lives requires a data bridge for existing users, and
migrations copy rather than move so the old file remains a free backup.

---

### Auto-sync "stops working": edits never push, the Sync button shows ⚠, the dialog offers no choice

**SYMPTOM**
Edits stop reaching the server. The Sync nav button shows **⚠**, but
opening the Sync dialog shows only "changes waiting" and a Sync-now
button — no conflict-resolution choice anywhere. Auto-sync appears dead.

**CAUSE**
Two layers. (1) *By design*: a sync conflict PAUSES auto-sync — "auto
means auto-WHEN, never auto-WHO-WINS" — so until a human resolves,
nothing pushes. The classic trigger is a device whose sync state says
revision 0 (fresh install, new account key) meeting a server that
already holds data: dirty + rev-0 + server-ahead = conflict, sometimes
seconds after login. **If conflicts RECUR endlessly**, the usual cause is
TWO running copies of the app on the same account (dev build + installed
copy, or a leftover test window) auto-syncing against each other — each
is a "device", and because the sync unit is the whole planner, ANY
concurrent editing is a total conflict, even on different days. One
running copy per account. (2) *A real bug hid the way out*: the
"show the held conflict when the dialog opens" code had been inserted by
an anchored text edit that matched the FIRST `refreshInfo()` in the file
— inside the finished-lambda — instead of the constructor's. It
compiled, tests passed, and the dialog opened blind to the held
conflict. **Position bugs survive compilers.**

**FIX**
The check moved to the constructor (opening the dialog now shows the
resolution box whenever a conflict is held), and the ⚠ became DERIVED
from `hasPendingConflict()` after every event rather than toggled by
events — an event-toggled glyph can strand lit. To unblock: open Sync,
pick a winner (usually "Keep mine" if this device has the newest work).

**AND IF IT RECURS AFTER RESOLVING (fixed in 19.2.4):** the held-conflict
REVISION was never cleared by the resolve paths (only the held data was),
and `hasPendingConflict()` had been bolted onto that exact field — so one
conflict gated auto-sync and lit the ⚠ forever, resolved or not. The fix
is a single `clearHeldConflict()` both resolutions call; a live test now
creates a real conflict, resolves it, and asserts the service returns to
life. Lesson: when old state gains a NEW consumer, audit every write site.

**AND A THIRD TIME, THROUGH A NEW DOOR (fixed in v31.2):** the merge-first
work added a path that resolves a conflict *silently* — when the three-way
merge settles everything, the service adopts the merged document and pushes
without asking. But the held-conflict fields were assigned **above** that
branch, before it was known whether a question would be asked, so a conflict
that resolved itself perfectly still left `m_heldServerRevision` standing —
and `hasPendingConflict()` is that field. Same three symptoms as above, now
after a *successful* sync, and reachable on an ordinary two-device day rather
than only after a real conflict. The fix is the shape of the original lesson
rather than another janitor call: **nothing is held until the path that needs
it is the path being taken.** The second merge (`theirs`) moved down with it,
since nothing above the branch ever needed it.

**PREVENT**
Anchored/string-based edits: after applying, READ THE DIFF IN CONTEXT —
the compiler checks syntax, never placement. And UI that reflects state
should re-derive it (§3.5 for glyphs), never accumulate toggles.

When a function grows an early-return path, check every field assigned
*before* the branch: state written on the way to a decision outlives the
decision. Assign it inside the branch that uses it, or clear it in the one
that does not — the first is harder to get wrong, because there is nothing
to remember.

---

### "This program might not have installed correctly" every time the app closes

**SYMPTOM**
On closing TickTimer (or the server), Windows shows the **Program
Compatibility Assistant**: *"This program might not have installed
correctly"*, offering to reinstall with compatibility settings — for a
program that was never an installer at all.

**CAUSE**
Two ingredients, both required. (1) PCA guesses whether a program is an
installer from **keywords in its version metadata** — "setup", "install",
"patch", **"update"** — and our server's `.rc` FileDescription proudly
said *"…sync, sharing, updates"*. A suspected installer that exits
without registering an installed program looks, to PCA, like a failed
install. (2) The heuristics only apply to programs **without an
application manifest** — and MinGW, unlike MSVC, embeds none by default,
so both exes were fair game for guessing.

**FIX**
(1) An embedded manifest (`installer/ticktimer.manifest`, resource
`1 24` in both `.rc` files): `asInvoker` + the supportedOS list formally
declares "modern app, no elevation, stop guessing" — PCA disables its
heuristics for manifested programs. (2) The trigger word removed from the
description. Users who already saw the dialog can also click *"This
program installed correctly"* once — PCA remembers per exe.

**PREVENT**
Version metadata is machine-read, not just human-read: keep installer
vocabulary ("update", "setup", "patch") OUT of FileDescription /
ProductName for anything that isn't one. And every Windows exe ships with
a manifest — it's the difference between telling Windows what you are and
letting it guess.

---

### "I updated / rebuilt, but the version didn't change" (dist exe, installer, or the banner disagree with you)

**SYMPTOM**
New code was added to the project (or downloaded from GitHub), the deploy
script ran clean — yet `dist\ticktimer.exe` → Properties still shows the
old File version, or the update banner keeps announcing a version you
believe you already installed.

**CAUSE — four flavours, all field-collected:**
(1) **Nobody bumped the number.** The version is a fact hand-written in
`include/Version.h`; the build only REPRINTS it. New code under an
unchanged number is legal — and unverifiable.
(2) **The new files never landed.** Extracting a zip over the project and
choosing *Skip* (or extracting into a nested subfolder) leaves the old
`Version.h` — and everything else — in place.
(3) **The installer wasn't recompiled.** Running an old `Setup.exe`
faithfully reinstalls the old build.
(4) **GitHub's shelf is stale.** `releases/latest` serves whatever was
last *published* — if `version.json` announces 19.1.0 but the newest
published release still holds 19.0.0 assets, "downloading the latest"
reinstalls the old version and the banner rightly returns.

**FIX**
Walk the proof points in `docs/GITHUB.md`'s release routine, in order:
`Version.h` says the new number → dist exe Properties says it → the
freshly-compiled Setup says it → the published release holds those files
→ `version.json` announces it. The first proof that fails is the culprit.

**PREVENT**
Treat the version number as the receipt: every delivery of new code comes
with a bump, so "did the update take?" is always answerable by Properties
→ Details. And bump BOTH files (`Version.h` + `ticktimer.iss`) — the one
manual seam.

---

### `ctest` fails suites that pass when run by hand (aborts, or "waitForStarted returned FALSE")

**SYMPTOM**
Running each test binary directly: all green. Running `ctest`: the auth
suite **aborts** ("could not connect to display… could not load the Qt
platform plugin"), and the live suite fails in `initTestCase` because the
server never starts.

**CAUSE**
Two hidden assumptions about *how* the tests are launched. (1) Any test
linking Qt GUI libraries boots a platform plugin; with no display attached
(CI, ssh, ctest on a server) the default `xcb` aborts before `main()` gets
going — we'd only ever exported `QT_QPA_PLATFORM=offscreen` by hand.
(2) The live test spawned the server via the *relative* path
`./build-linux/ticktimer-server`, which only resolves if the current
directory happens to be the repo root — ctest runs tests from the build
directory, and Qt Creator's build folder isn't even called `build-linux`.

**FIX**
(1) `set_tests_properties(<test> PROPERTIES ENVIRONMENT
"QT_QPA_PLATFORM=offscreen")` in CMake — the launch requirement now travels
*with the test* instead of living in someone's shell history. (2) The test
finds the server **next to itself**: `QCoreApplication::applicationDirPath()
+ "/ticktimer-server"` — true by construction, since both binaries are built
into the same folder (Windows resolves the missing `.exe` itself).

**PREVENT**
A test that needs special launching isn't finished — encode environment and
paths in the test/build system, never in "remember to run it from the root."
Rule of thumb: `cd /tmp && ctest --test-dir <build>` must pass; if it
doesn't, the harness has an undeclared dependency on your habits.

---

### "The mini timer doesn't work any more" - the button does nothing visible

**SYMPTOM**
Pomodoro -> **Mini timer** appears to do nothing. No error, no flicker. The
main window is fine and every other control works. Often first noticed after
a display change - a monitor unplugged, a laptop undocked, a resolution drop.

**CAUSE**
It IS working. The card is created, shown and raised - just off-screen. The
mini card remembers where it was last dropped (`pomodoro/miniPos` in
QSettings) and, before v31.3.1, restored there unconditionally. Park it on a
second monitor, unplug that monitor, and it reopens at coordinates no
attached screen covers.

Confirm it in one line - compare the stored point against the desktop:

```powershell
Get-ItemProperty "HKCU:\Software\TickTimer\TickTimer\pomodoro" |
    Select-Object miniPos
Add-Type -AssemblyName System.Windows.Forms
[System.Windows.Forms.SystemInformation]::VirtualScreen
```

A real reading from the report that produced this entry: `@Point(1937 23)`
against a VirtualScreen of `1920 x 1080` - x was 17 pixels past the right
edge of the only monitor left.

**FIX**
`PomodoroMiniWindow` now checks `overlapsAnyScreen(QRect(saved, sizeHint()),
availableScreenRects())` before honouring the saved point, and otherwise lets
Qt place it - which is already the documented first-run behaviour. The saved
point is deliberately NOT cleared: plug the monitor back in and the card
returns where you left it. To unstick an older build, drag the card once (any
move rewrites the setting) or delete the `miniPos` value.

**PREVENT**
**Every remembered position needs the same reachability check, and a second
window is where you forget it.** `MainWindow` had this guard from the day
window memory shipped (`isReachable` -> `restoreWindowState`), and the pure
policy behind it (`overlapsAnyScreen` in `Widgets.h`) even had its own
"unplug the monitor" test. The card had the memory and not the check. When a
guard exists for one window, grep for every other caller of the thing it
guards - here, every reader of a saved `QPoint` or geometry blob.

And note how it presented: **an off-screen window is indistinguishable from a
dead button.** Before assuming a control is broken, ask the OS where its
window actually is (`GetWindowRect`) rather than trusting the screen.

### Mini timer vanishes when the main window is minimized

**SYMPTOM**
The always-on-top Pomodoro mini card only stays visible while the main
window is up; minimize (or un-maximize) the app and the card disappears
with it — despite `Qt::WindowStaysOnTopHint` being set. (Owner-reported,
v19.5.0.)

**CAUSE**
The card was constructed with the main window as its QWidget parent —
intended as a *memory-only* arrangement ("Qt splits who-deletes-me from
am-I-my-own-window"). But on Windows a parent on a top-level widget is
never only memory: Qt maps it to a **Win32 owner**, and Windows hides all
owned windows while their owner is minimized. A hidden window can't be
on top of anything; the flag never gets a vote.

**FIX**
Construct the card with `nullptr` parent, then pay back the two services
the parent provided silently:
1. memory — `~PomodoroPage()` deletes the card by hand;
2. quit accounting — `setAttribute(Qt::WA_QuitOnClose, false)`, so an
   open card doesn't keep the app alive after the main window closes
   (without it: close the app, and a zombie process keeps running one
   tiny floating card).

**PREVENT**
The regression test `miniTimerSurvivesTheMainWindowMinimizing` pins the
arrangement (parentless + WA_QuitOnClose off + the flags) — offscreen CI
can't observe real Win32 stacking, but it can forbid the setup that
caused it. Rule of thumb: for any window meant to outlive or float over
its opener, treat a widget parent as **platform behaviour**, not
bookkeeping — the window manager reads it as ownership.

---

### Fake-clock tests show 0s of live time (a seam with holes)

**SYMPTOM**
With `tracker.nowProvider` set to a fake clock, anything derived from the
live interval stays frozen: the live badge's clock doesn't tick between
two grabs, `liveSeconds()` returns 0 (or garbage), the glance panel's
live box shows "0s". Meanwhile one old test that SHOULD have caught it
stays green — because it `qWait(1100)`s real time instead of moving the
fake clock. (Found v19.6, while pixel-verifying the new badge.)

**CAUSE**
The `nowProvider` seam was only MOSTLY installed: four methods inside
TrackerService still called `QDateTime::currentDateTime()` directly —
`liveSeconds()`, `beginInterval()`'s start stamp, the heartbeat's
`touchRunning`, and `commitCurrentInterval()`'s end stamp. In production
both clocks are the same, so nothing ever LOOKED wrong; under a fake
clock, live time mixed two different clocks. Worse, the leak had shaped
a test: `liveDistractedTimeIsNotCountedAsBreak` slept real milliseconds
to make the wall clock move — green for the wrong reason, and 1.1 s
slower than it needed to be every run.

**FIX**
`grep -n currentDateTime` over the whole service; route every hit
through `nowProvider()` (the only legitimate `currentDateTime` left is
the default provider's own definition). Rewrite the sleeping test to
advance the fake clock by hand — the UI suite dropped from ~1.3 s to
~0.2 s, the removed sleep being the entire difference.

**PREVENT**
When installing a time seam, audit by GREP, not by symptom — holes come
in families, because the habit that made one made the others. And treat
any `qWait`/sleep inside a test as a smell: it usually means some code
under test is reading a clock the test can't reach.

---

### Notifications: system beep instead of the chime, and no popup at all

**SYMPTOM**
(v19.8 on the owner's machine) Phase/block notifications play the plain
Windows beep instead of the app's chimes, and no popup appears — though
the sound proves the handler ran. (Owner-reported.)

**CAUSE**
Two independent rented pipelines, both failing quietly:
1. *Sound* — Qt Multimedia is an OPTIONAL module in the Qt installer,
   and the owner's kit doesn't have it. The `#ifdef` fell back to
   `QApplication::beep()` exactly as designed — silently, which was the
   design's mistake. A degrade nobody can see is indistinguishable from
   a bug.
2. *Popup* — `QSystemTrayIcon::showMessage` does not show a popup; it
   SUBMITS one to the OS notification pipeline, which Windows may
   decline without error (Focus Assist, per-app notification settings,
   full-screen suppression).

**FIX**
Own both pipelines:
1. Three-tier sound: QSoundEffect → **winmm `PlaySoundW(SND_MEMORY |
   SND_ASYNC)`** (Windows' own API, always present, plays the real WAV
   from the resource with zero extra installs) → beep as the floor. The
   configure step now PRINTS the chosen tier (`TickTimer sound: …`).
2. `NotificationToast` — an app-owned always-on-top card (the mini
   timer's window recipe plus `WA_ShowWithoutActivating` and
   `WA_DeleteOnClose`), stacked top-right, auto-fading. A plain window
   cannot be suppressed by a notification pipeline. The tray icon stays
   for presence and click-to-raise only.

**PREVENT**
Two rules. *Degrade in steps, and never silently*: every fallback tier
must be visible at configure or run time. *Don't rent what must be
guaranteed*: if a feature's whole job is to interrupt (an alarm), it
cannot depend on a pipeline another program can switch off. Bonus Qt
timing scar from the toast's stacking test: `destroyed()` fires while
~QObject runs and QPointers to the dying object may not be null yet —
remove the sender from registries explicitly; trust nothing
mid-destruction.

---

### `undefined reference to __imp_PlaySoundW` — but only in test_ui.exe

**SYMPTOM**
(v19.9 on the owner's Windows/MinGW kit, Qt without Multimedia) The app
target builds; **test_ui.exe** fails at LINK with
`undefined reference to '__imp_PlaySoundW'`. Bonus warning on the same
build: `ignoring return value of QFile::open` (nodiscard in Qt 6.11).

**CAUSE**
`MainWindow.cpp` is compiled into THREE targets (ticktimer, test_ui,
screenshot-tool), but the winmm link requirement — and the
`TICKTIMER_HAS_MULTIMEDIA` definition — were attached to the app target
only. Same source, three .obj files, one of them promised a symbol
nobody offered it. The stage line in the log says it all: the compiler
was satisfied (the declaration exists); the LINKER wasn't (the library
wasn't on test_ui's line). Classic per-target sprinkling: when a
dependency is hung on one target instead of travelling with the source
that needs it, some other consumer of that source is eventually
forgotten.

**FIX**
An INTERFACE library, `ticktimer_sound`: it owns no code, only *usage
requirements* (the tier's link line + compile definition), and every
target that compiles `MainWindow.cpp` links it — app, test_ui,
screenshot-tool. One decision, made once, carried everywhere. The
nodiscard warning: check `open()`'s verdict (failed open → empty bytes
→ the existing beep fallback).

**PREVENT**
When one source file is compiled into several targets, its dependencies
must be expressed as something the targets SHARE — an interface/object
library — never repeated per target. And verify tier drops on purpose:
`cmake -DCMAKE_DISABLE_FIND_PACKAGE_Qt6Multimedia=ON` builds the
fallback configuration on demand, so "works without the module" is a
tested claim, not a hope. Zero-warning policy covers the owner's
compiler too — their Qt may be newer than the CI's (nodiscard arrived
with theirs).

---

### Sidebar state persists across launches, but window position / maximized state doesn't (v23.0)

**Symptom.** Toggle the rail with `Ctrl+B`, restart — remembered. Move or
maximize the window, restart — forgotten. One half of the same feature works,
the other doesn't, on the same machine, every time.

**Why the split is the whole diagnosis.** The two values were written at
different moments: the sidebar on every toggle (write-on-intent), the geometry
only in `closeEvent` (write-on-close). So "one persists and one doesn't" means
exactly one thing — **`closeEvent` never ran.** Qt Creator's Stop button, a
debugger detach, Task Manager, and a crash all kill the process without it.
The symptom isn't noise; it's the design's failure mode wearing a name tag.

**The trap.** It looks like a restore bug ("the app isn't reading the value"),
so the instinct is to debug `restoreGeometry()`. Check the *store* first:
`HKCU\Software\TickTimer\TickTimer` → `window\geometry`. Absent after a
"close" = the save never happened = stop debugging the restore.

**Fix (v23.1).** Geometry now debounce-saves ~1s after the window stops
moving/resizing/changing state (`moveEvent` + `resizeEvent` + `changeEvent`
restart a 1s single-shot `QTimer`; maximize arrives as `WindowStateChange`,
which is why the trio has three members). `closeEvent` keeps a final
belt-and-braces save but is no longer load-bearing. See
`design-addendum-window-memory` §E for the full tradeoff-and-revision story.

**The transferable rule.** `closeEvent` is a fine place for shutdown *work*
and a terrible place for the *only copy* of anything — a normal developer
workflow skips it dozens of times a day. And if your manual-test instructions
need a ⚠️ about how to exit the program, the warning is the design
apologising.

**Related.** If *neither* value persisted, that would be a different fault
entirely (QSettings organization/application name — see the v22 field bug).
And if geometry is skipped but the header's tagline is *also* missing, the
screen is being detected as compact (`isCompactScreen()`, min dimension < 600
logical px — display scaling counts) and the skip is by design.

### A QSettings write under `a/b/c` reads back empty — when `a/b` already exists as a value

**SYMPTOM**
`QSettings().setValue("ai/model/anthropic", …)` appears to succeed, but the
value reads back as an empty string. No error, no warning, nothing in the
debug output. (Found by `legacySettingsMigrateOnceAndOnlyIntoAnEmptySlot` on
its very first run, v24.)

**CAUSE**
QSettings uses `/` as a **group separator**, and a name cannot be both a
value and a group. v21 had stored `ai/model` as a plain value; writing
`ai/model/anthropic` asks for a group called `model` in the same place. The
backend cannot represent both, and the write is silently dropped.

**FIX**
Two changes, both kept: (1) the per-provider keys are **plural** —
`ai/keys/<id>`, `ai/models/<id>` — names nothing in v21 ever used as a value;
(2) `ai::migrateLegacySettings()` **removes the legacy value before writing
the new entry**, so even a future clash resolves in the right order.

**PREVENT**
QSettings' failure mode is *silence* — this is the project's second instance
(the first: the anonymous settings path, v22.7, logged above). Whenever a key
scheme changes shape (new nesting, renamed groups, org/app names), write a
test that round-trips through **real** storage, not just through the map you
think QSettings is. And never design a key hierarchy where a prefix of a new
key was ever a value in an old release.


### Build fails in EVERY file at once: `error: redefinition of 'struct PieceCount'`

**SYMPTOM**
The first build after applying a drop fails in dozens of translation units,
all with the same pair of lines:
```
AppData.h:59:8: error: redefinition of 'struct PieceCount'
Task.h:309:8: note: previous definition of 'struct PieceCount'
```

**CAUSE**
C++'s One Definition Rule: a struct may be defined once. It was defined in
TWO headers — one written by an interrupted session in the tail of `Task.h`,
one written by the re-land session into `AppData.h`, which had surveyed the
half-applied tree by grepping for the symbols it *expected* and never read
`Task.h` past ~line 240. Every file that (transitively) includes both
headers refuses, and widely-included headers reach the whole app — hence
everywhere-at-once.

**FIX**
`grep -rn "struct PieceCount" include/ src/` — keep exactly one definition
(it now lives in `AppData.h`, beside `pieceProgress()`, the query that
fills it), delete the other. v28.3.1.

**PREVENT**
When completing someone else's half-finished work, read every line of what
they left, not just the lines your search terms happened to match. Grep
answers the question you asked; only reading answers the ones you didn't.

### deploy-windows.bat stops immediately: "APPLY CHECK FAILED - the tree disagrees with itself"

**SYMPTOM**
The bat prints the versions from `include\Version.h` and
`installer\ticktimer.iss`, states they differ, and refuses to build.

**CAUSE**
Those two files ship together in every drop and must always agree. A
disagreement is the signature of a **half-applied drop** (unzip interrupted
or aimed at the wrong folder) — or a hand edit that bumped one file and
forgot the other. The check exists because half-applied drops happened
twice in this project and looked finished both times.

**FIX**
Re-unzip the drop over the project root, letting it overwrite everything.
Run the bat again; it re-checks before building.

**PREVENT**
Always apply drops with the full unzip-over-root, and let the bat's step 0
be the judge. The check is self-maintaining (it compares the pair rather
than hardcoding an expected number), but it cannot catch a *fully* stale
tree that agrees with itself — that's what the loud version banner is for:
eyeball it against the drop's filename.

### A test failure quotes a value that is no longer in the source

**SYMPTOM**
A fix was applied, the suite was rerun, and the SAME failure came back —
e.g. `Expected (870)` from a test whose source now says 780, at line
numbers that should have shifted.

**CAUSE**
Stale binaries. A test run proves things about the binaries it executed,
not the sources on disk. The first version of `run-tests.bat` ran ctest
without building, so "unzip the fix, run the tests" silently re-tested
yesterday's code.

**FIX**
Rebuild, rerun. Since v28.3.4 both bats build before testing
(`run-tests.bat` incrementally, `deploy-windows.bat` from scratch).

**PREVENT**
The diagnostic habit that caught it: when a failure message quotes a
literal, check whether that literal still exists in the source. If it
doesn't, you are not looking at a bug — you are looking at old code.

### Fifteen UI tests fail as "wrote a setting (or planted one), read it back empty"

**SYMPTOM**
Many unrelated-looking `test_ui` failures at once: settings dialogs save on
OK but reads return defaults; window geometry never persists; tests that
plant a setting to arrange a scenario (a stale review clock, a custom
endpoint, a chat route) find the widget behaving as if unarranged.

**CAUSE**
One cause behind all fifteen: `QSettings()` is scoped by BOTH application
identity names, and `test_ui` set only `applicationName` — with
`organizationName` empty, nothing persisted on Qt 6.11/Windows. The real
app sets both in `main.cpp`; `test_nlp` sets both and passed. This is the
project's THIRD instance of QSettings failing by *silence* (anonymous
settings path v22.7 and the plural-keys clash, both logged above).

**FIX**
A real `initTestCase()` in `test_ui.cpp` sets both names once,
process-wide. v28.3.2 — it turned 15 failures into 2.

**PREVENT**
Two habits. Any test binary that touches QSettings sets BOTH names in
`initTestCase`. And when several failures arrive together, read them for a
shared *signature* before treating them as separate bugs — failures that
share a signature share a cause.

### `moodUpsertsByDateAndRoundTripsThroughV12` fails: version is N, expected N-1

**SYMPTOM**
```
FAIL! : TestDomain::moodUpsertsByDateAndRoundTripsThroughV12()
   Actual   (root["version"].toInt()): 13
   Expected (12)                     : 12
```

**CAUSE**
That QCOMPARE is the **format-version tripwire**: it pins the storage
format's current number on purpose. v28.3.0 bumped JsonStore's literal to
13 (subtasks) and missed the pin. The failure is the tripwire working —
one drop late.

**FIX**
Bump the pin to match JsonStore's literal, in the same drop, every time.

**PREVENT**
A format bump greps the tests for the OLD number before shipping:
`grep -rn '"version"' tests/`. Two lines move together, always.

### Geometry/size assertions keep failing on the offscreen platform — differently each time

**SYMPTOM**
A window-size QCOMPARE fails; each "fix" of the expected number fails a
new way. Observed sequence here: expected 870 → got 798; expected 780 →
got 798; expected the *measured* 1166 → got 798.

**CAUSE**
The offscreen platform has a real (fake) screen — **800×600** — and no
fonts, so Qt's fallback metrics balloon layout minimums (this MainWindow
computes ~1166 minimum width, wider than the whole fake screen). A
window's width is then decided by three parties in sequence: the layout
minimum (pushes any smaller resize back up), the screen fit
(`restoreGeometry()` clamps blobs that don't fit), and WHEN each acts
relative to the first layout pass. None of them is the code under test —
the save/restore wiring was faithful in every run.

**FIX**
Stop asserting the number. The test now asserts exactly what its name
claims: restore *acted* (size differs from the untouched default) and
startup did not overwrite the stored blob. v28.3.6.

**PREVENT**
Pin invariants you own; never pin numbers the platform or layout owns.
And when an assertion keeps losing to the environment, stop refining the
number — ask what the test's NAME claims, and assert exactly that.

### A widget's `isVisible()` is false even though its show/hide wiring is correct

**SYMPTOM**
`QVERIFY(baseUrl->isVisible())` fails after programmatically switching the
provider combo to "custom" — while the matching negative check
(`!isVisible()` for a known vendor) always "passed".

**CAUSE**
Qt's `isVisible()` is *effective* visibility: a widget is visible only if
every ancestor is. The AI section lives on the Assistant page of a
QStackedWidget and the dialog opens on page 0 — so everything there
reports invisible regardless of its own flag. The positive assertion was
impossible; the negative one passed **vacuously**, proving nothing.

**FIX**
Navigate to the page first — the test finds the nav row by its title
("Assistant"), not by index, so reordering pages can't silently
re-vacuum it. v28.3.3. The app needed no change.

**PREVENT**
For any passing negative assertion, ask: *what would make this fail?* If
nothing reachable from the setup can, it isn't testing what it claims.

### `login_live` fails: "the requested timeout (3000 ms) was too short"

**SYMPTOM**
```
QTestLib: This test case check ... failed because the requested timeout
(3000 ms) was too short, 3600 ms would have been sufficient this time.
```

**CAUSE**
A `QTRY_*_WITH_TIMEOUT` ceiling was a bet on how fast this OS reports a
dead port; the machine took 3.6 s and the 3 s bet lost. OS network-stack
timing is not the code under test.

**FIX**
Raise the ceiling generously (15 s). v28.3.2.

**PREVENT**
QTRY ceilings are free: the macro returns the moment the condition holds,
so green runs stay fast. Make every ceiling generous enough that only a
genuine hang can hit it.

### ctest / a test exe dies with "Qt6Gui.dll was not found" from a plain command prompt

**SYMPTOM**
Running `ctest` (or a test exe) from a bare cmd/PowerShell pops the
Windows "code execution cannot proceed because Qt6Gui.dll was not found"
dialog. The same suite runs fine from `deploy-windows.bat`.

**CAUSE**
Same family as the 0xC0000135 entry near the top of this log: the test
executables link Qt's DLLs and a bare prompt has no Qt on PATH. The deploy
bat sets Qt's `bin` on PATH internally for its own ctest step; a hand-run
prompt doesn't.

**FIX**
Use `tools\run-tests.bat` (it does the same Qt discovery, rebuilds what
changed, runs ctest, and writes `test-results.txt`). One-off alternative:
`set PATH=C:\Qt\6.11.1\mingw_64\bin;%PATH%` first.

**PREVENT**
Hand-testing goes through `run-tests.bat`, full releases through
`deploy-windows.bat`. Neither leaves DLL resolution to the shell you
happen to be standing in.

### `fatal error: test_domain.moc: No such file or directory` — after editing the .cpp, and it survives every rebuild

**SYMPTOM**
A file that has always built suddenly can't find its own generated `.moc`,
on a line (`#include "test_domain.moc"`) you did not touch:
```
tests/test_domain.cpp:4710:10: fatal error: test_domain.moc: No such file
```
`run-tests.bat` shows only this. Rebuilding changes nothing — later runs
even report `Built target test_domain_autogen` as though the work were
done.

**CAUSE**
Two failures stacked, and the visible one is the second.

First: `moc` runs its own *simplified* C++ preprocessor before the compiler
sees anything. It does not lex raw string literals correctly. A
`R"RX( ... )RX"` added to the file left it hunting for a closing paren,
so it aborted with a message the build script never surfaced:
```
AutoMoc: tests/test_domain.cpp:1490:1: error: missing ')' in macro usage
```
No `.moc` was written, and the compiler blamed the include instead of the
cause — the same misdirection as a header missing from `CMakeLists.txt`
reporting "undefined reference to vtable".

Second, and why it looked unfixable: that aborted run still refreshed
`build-release/test_domain_autogen/timestamp`. AUTOMOC compares that stamp
against the sources, decided it was current, and skipped regenerating on
every subsequent build — including after the code was fixed.

**FIX**
See the real error first: `cmake --build build-release --target test_domain`
directly, not through `run-tests.bat`. Then rewrite the literal with
ordinary escapes (`"^#define\\s+AppVersion\\s+\"([^\"]+)\""`), and clear
`build-release/test_domain_autogen/` to break the stale-stamp loop. v29.2.

**A SECOND CAUSE, same symptom (v30.5): a non-slot declaration after
`private slots:`.**

`moc` treats *everything* following `private slots:` as a signal or slot
declaration, to the end of the access section. Adding what looks like an
ordinary member —

```cpp
private slots:
    static constexpr int kPhoneWidthPx = 384;   // <-- moc stops here
    void everyPageFitsAPhoneScreen();
```

— aborts moc with `error: Not a signal or slot declaration`, no `.moc` is
written, and the compiler once again blames the `#include` line. The
constant is perfectly legal C++; it is only illegal *there*.

Fix: move it into the function that uses it, or above the class. Diagnose it
the same way as the raw-string case — run `moc` yourself, which prints the
real line:

```sh
moc.exe -I include tests/test_ui.cpp -o /tmp/out.moc
```

**PREVENT**
Don't use raw string literals in a file that carries `Q_OBJECT`. The
regex in `installerVersionMatchesTheHeader()` carries a comment saying so,
because the escaped version looks strictly worse and invites tidying.

Declare constants, types and helper structs BEFORE `private slots:`, never
inside it. The general rule behind both causes: **when a `.moc` goes missing,
moc failed and something swallowed its message** — never start by suspecting
the build system.

**A THIRD relative, and it links rather than fails to compile (v30.6):
declarations that land in a `signals:` block.** moc GENERATES THE BODY of every
signal it sees. Put an ordinary member function there by accident —

```cpp
signals:
    void somethingHappened();
    bool needsAttention() const;   // <-- not a signal; moc writes a body anyway
```

— and you get a definition in `moc_*.cpp` AND your own in the `.cpp`, which the
linker reports as:

```
multiple definition of `GlancePanel::needsAttention() const';
  mocs_compilation.cpp:(.text+0x1b70): first defined here
```

The pointer at `mocs_compilation.cpp` is the tell: nothing you wrote lives
there. Move the declaration to a `public:` section.

**Its twin: a header with TWO Q_OBJECT classes.** `ActivitiesPage.h` declares
`CategoryTree` and `ActivitiesPage`, each with its own `signals:`. A signal
added to "the signals block" landed in the first class and produced
`'overlayOpenChanged' is not a member of 'ActivitiesPage'` — correct, unhelpful,
and confusing until you notice which class you are actually inside.

### A test's own fixture data silently doesn't exist — a query over it returns the empty/default answer

**SYMPTOM**
A test creates domain objects (events, segments) and a later query
behaves as if they were never made — e.g. `personalMultiplier()`
returning its no-history default (1.0) despite three carefully built
sample tasks. No error anywhere; the failure surfaces at an assert far
from the cause.

**CAUSE**
The domain **refused the fixture** and the test never checked the door.
Here: the fixture planted 05:00–21:00 blocks, and `isFree` guards the
planner's day window (`plan::kDayStartMinutes` = 06:00) — every
`addTaskEvent` returned an empty id, and `appendSegment("")` is a quiet
no-op. The domain's gates apply to test data exactly as they apply to
users; that is them working.

**FIX**
Make the fixture legal (09:00–21:00 blocks) and `QVERIFY` **every**
door's return in fixture loops — `addTaskEvent`, `appendSegment`, all of
them — so a refusal fails AT the refusal. v28.4.1, test-only; the query
under test had been correct the whole time.

**PREVENT**
Two habits. When inventing fixture values, check what the passing tests
use and ask why before deviating (every existing test used 09:00 blocks
for a reason). And a returned id/bool from a domain door is a verdict,
not a formality — a refusal you don't check becomes a mystery three
asserts later.

---

## Sources

- Qt documentation — Signals & Slots (the `signals`/`slots`/`emit` macros and
  the `QT_NO_KEYWORDS` escape hatch).
- Qt documentation — `QPalette`, Qt 6.5+ colour-scheme following, and
  `QScrollArea::setWidget` (`autoFillBackground` behaviour).
- Qt documentation — `QStandardPaths` (organization/application path rules)
  and `QSaveFile` (atomic writes).
- General: font-fallback behaviour for uncovered codepoints is
  platform-dependent (general knowledge, verified empirically here).
- Qt documentation — `QSettings` default constructor (scoped by
  organization AND application names) and `QWidget::isVisible`
  (effective visibility requires visible ancestors).
- Qt documentation — the offscreen platform plugin (default 800×600
  screen; no font directory since Qt stopped shipping fonts), and
  `QWidget::restoreGeometry` (validates/fits restored rectangles
  against the current screen).

### Panel/card shows patchwork colors — white frame, grey middle

**SYMPTOM:** a styled container (white via stylesheet) renders with a
different-colored interior wherever a QScrollArea sits; the seam tracks
the scroll area's bounds exactly. Screenshot-visible only — every
offscreen test green.
**CAUSE:** `QScrollArea::setWidget()` turns ON the child widget's
`autoFillBackground`, so a widget that never painted a background
starts filling itself with the palette's Window color (Theme.h pins the
palette, so: the app grey). Documented in Theme.h since v3 (the
dark-mode agenda incident); re-hit in v28.6.1 by TaskDetailPanel.
**FIX:** `child->setAutoFillBackground(false);` immediately after every
`setWidget(child)` — including rebuilds. TaskDetailPanel does this in
buildFor.
**PREVENT:** the flag is pinned by test
(`theFormNeverFillsItsOwnBackground`), after open AND after a save's
rebuild — a tripwire that fails a patch instead of hoping to be read.

---

### `error: redefinition of 'sync' as different kind of symbol` — Android only, builds fine on Windows

**SYMPTOM**
The Android kit fails to compile a file that has built on Windows for months:

```
C:/.../include/SyncPlan.h:27:11: error: redefinition of 'sync' as different kind of symbol
   27 | namespace sync
C:/.../ndk/27.2.12479018/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include/unistd.h:290:6:
      note: previous definition is here
  290 | void sync(void);
ninja: build stopped: subcommand failed.
```

The same file compiles cleanly with the MinGW desktop kit, and every desktop
suite is green.

**CAUSE**
Android's libc (**bionic**) declares POSIX `sync(2)` — the flush-filesystem-
buffers call — as `void sync(void)` at **global scope** in `<unistd.h>`, which
Qt headers pull in transitively. A file-scope `namespace sync` is then the same
name declared as a different kind of entity, which C++ forbids.

MinGW does not declare `sync()`, so Windows never saw a conflict. **The name
was wrong from the day it was written; only the platform was forgiving.** Note
what this means for diagnosis: nothing changed in `SyncService.cpp` (untouched
since v29.1) — the first Android compile simply reached code no Android
compiler had ever read.

**FIX**
Rename the namespace. Ours became `syncplan`, matching its header `SyncPlan.h`:
13 replacements across `SyncPlan.h`, `SyncService.h`, `Compare.h`, `Version.h`,
`SyncService.cpp` and `test_auth.cpp` — 7 real code lines, the rest comments
citing `sync::decide` as the pattern to copy. No behaviour changes, so no
version bump; the server binary does not include the header at all.

Nesting it as `ticktimer::sync` also works and was rejected: every namespace in
this project is bare (`version::`, `nlp::`, `chat::`, `missed::`, `intake::`,
`ai::`), so an outer namespace for one case costs consistency to buy exactly
what the rename buys.

**PREVENT**
**Check a new namespace name against POSIX before picking it.** The dangerous
set is larger than it looks — all of these are global-scope functions on
Linux/Android and would collide identically: `sync`, `link`, `unlink`, `index`,
`time`, `read`, `write`, `open`, `close`, `remove`, `kill`, `wait`, `select`,
`poll`, `send`, `recv`, `socket`, `stat`, `pipe`, `exec`, `div`, `chdir`.

Same family as the `slots`/`signals`/`emit` trap above, and worth pairing with
it mentally: **a name can be illegal without your compiler saying so.** There
the macro was invisible; here the platform was.

The structural lesson is bigger than the name. A desktop-only CI cannot catch
this class at all, so a platform that has never compiled the code is not
"probably fine" — it is **unmeasured**. v30.3 shipped "Android distribution"
(keystore, version stamping) without an APK ever reaching the compiler. v30.4
had the same gap for WebAssembly and *said so* at the top of `WEB.md` — "nobody
has opened it in a browser". Write that sentence when it is true.

---

### Widths measured headlessly are roughly DOUBLE the real ones

**SYMPTOM**
A layout measurement taken under `QT_QPA_PLATFORM=offscreen` disagrees wildly
with the same measurement on a real desktop run. Measured on this project:
`MainWindow::minimumSizeHint()` reports **1051 px** offscreen and **522 px**
natively — and per page, `PomodoroPage` 1051 vs 522, `ChatPage` 715 vs 415.
Not a constant factor either, so it cannot be scaled away.

Usually accompanied, if anything is printing warnings, by:

```
QFontDatabase: Cannot find font directory C:/Qt/6.11.1/mingw_64/lib/fonts.
Note that Qt no longer ships fonts.
```

**CAUSE**
The offscreen platform plugin brings no fonts and, with no fontconfig, finds
none: `QFontDatabase::families()` is **empty**. Qt falls back to a substitute
whose metrics are far wider than any real UI font. Since a `QLabel`'s minimum
width *is* its text width, every text-derived width in the process inflates.

This is why `tests/test_ui.cpp` spent several versions documenting that widths
were unassertable, and therefore why the phone-width regression above went
unnoticed: **the one platform CI could measure on was the one platform whose
numbers were meaningless.**

**FIX**
Point Qt at the OS fonts. `CMakeLists.txt` now does this for the `ui` suite:

```cmake
set_tests_properties(ui PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_QPA_FONTDIR=${TICKTIMER_TEST_FONTDIR}")
```

With it, offscreen lands within ~1% of native (528 vs 522) and
`QFontDatabase::families()` goes from 0 to 56.

Sharp edge: `QT_QPA_FONTDIR` **replaces** the font source rather than adding
to it, so a wrong path is worse than no path. Never trust that it worked —
`everyPageFitsAPhoneScreen()` checks `QFontDatabase::families().isEmpty()`
before asserting anything, and fails loudly on Windows (where the directory
provably exists, so an empty list means a build-configuration fault) while
skipping elsewhere.

---

### On a real Android phone a third of every page hangs off the right edge

**SYMPTOM**
The release APK on a phone (measured: Galaxy S21 Ultra, `wm size` 1080x2400,
`wm density` 480): the content pane is CLIPPED at the right edge — "6 AM to
midnight · 30-m…", "+ Captu…", "Yest…" — with no horizontal scrollbar, no
error, and no way to reach the missing third. Opening the nav rail makes it
worse: the rail takes ~190 logical px of a 384 px screen.

**CAUSE — and note what the earlier version of this entry got wrong**

This entry used to blame `isCompactScreen()`, reasoning that
`availableGeometry()` must be reporting PHYSICAL pixels because a fresh
install came up with the rail expanded. It said, correctly, that this was an
inference and not a measurement. **The inference was wrong**, and the
measurement is now done:

- the running app printed its own numbers to `logcat`: **dpr 3.00**, screen
  **360 x 800** logical.
- Qt therefore reports **logical** pixels, and `isCompactScreen()`
  (threshold `< 600`) returned **true** all along.

  *A draft of this entry said dpr 2.81 and 384px, measured off a screencap by
  sizing a `setFixedWidth(34)` widget at ~96 physical px — the widget's border
  was inside that measurement. Ask the device, not a picture of it.*

The real cause was a minimum size. `MainWindow`'s `minimumSizeHint()` in
compact mode was **522 x 706** against a 384 x 780 screen, and **Qt honours a
minimum it cannot fit by letting the surplus overflow the screen.** There is
no scrollbar and no diagnostic because, as far as Qt is concerned, nothing
went wrong.

A `QStackedWidget`'s minimum is the **max over all its pages**, so any one
page holds the whole window hostage — including pages nobody is looking at.
The culprit was one `QCheckBox` on `PomodoroPage` labelled *"Drive the tracked
block (focus → focus, break → break, paused → distracted)"*. A `QCheckBox`
cannot word-wrap, so **its label IS its minimum width**: 476 px on its own,
clipping the Planner.

**FIX**
Fixed in v30.5 (`docs/design-addendum-responsive.md`). Three kinds of fix,
because there were three kinds of broken promise: the checkbox label was
shortened (the parenthetical was already in the tooltip and narrated live by
`m_linkStatus`), `PomodoroPage` was wrapped in a `QScrollArea` so no future
long label can pin the window again, `ChatPage`'s header row stacks when
narrow, and `UpcomingPage` tightens 96 px of nested margins, and the header's slogan and
account name yield. Window minimum: **522 → 356**, against a 360px screen.

The layout mode is now **container-driven** (`include/Responsive.h`,
`include/ResponsiveWatcher.h`): a page reacts to the width it was handed,
re-evaluated on every resize, instead of asking once about the screen.

**STILL OPEN, and confirmed on the device:** the nav rail is still *in flow*,
so opening it adds its 190 px to the window's minimum and the clipping returns
— verified by tapping ☰ on the phone and screenshotting the result. The rail
must become an overlay drawer on compact screens; until then, leave it
collapsed on a phone.

**PREVENT**
`everyPageFitsAPhoneScreen()` in `tests/test_ui.cpp` asserts every page's
minimum width against the phone budget and names the offending page in the
failure message. **It could not have existed before**: the offscreen platform
ships no fonts and substitutes a much wider one, so the same window measured
1051 px there against a true 522 — see the `QT_QPA_FONTDIR` entry below.

The deeper lesson is that this had already been fixed once. The Android
addendum §3.32 records driving the same number from 550 down to 318, verified
by hand. It was 522 again four versions later, because `ChatPage` and
`UpcomingPage` arrived afterwards and nothing measured them. **A layout budget
that is checked by hand is a layout budget that regresses**; the hand-check
told you the number was good the day you looked, and nothing told you the day
it stopped being.

---

### A crash at the END of a session, in a handler that is correct while it runs

**SYMPTOM**
The ui suite segfaults, but only when several tests run in sequence — each one
passes alone. Somewhere in the output, a warning nobody wrote:

```
QObject::disconnect: wildcard call disconnects from destroyed signal of
QPushButton::headerAction
```

**CAUSE**
`obj->disconnect()` — the no-argument form — does not mean "undo my wiring". It
severs **every connection the object has, in both directions, including ones Qt
made internally.** `MainWindow` re-aimed one shared header button per page and
called it to clear the previous wiring; it also quietly cut whatever Qt had
connected to that button, and the wreckage surfaced later as a crash somewhere
unrelated.

**FIX**
Keep the handle and undo exactly what you made:

```cpp
QMetaObject::Connection m_headerActionConn;   // member
QObject::disconnect(m_headerActionConn);      // undo only ours
m_headerActionConn = connect(...);            // re-aim
```

**PREVENT**
Treat argument-less `disconnect()` as a code smell on any widget you did not
create every connection for. A second, related habit worth keeping: during
`~QWidget` the children are destroyed one by one and a `QStackedWidget` emits
`currentChanged` as it goes, so a handler wired to it will run while its
siblings are already gone — `MainWindow` sets a `m_tearingDown` flag in its
destructor and the handler returns early.

---

### A widget in a SlidePanel fills exactly half the sheet

**SYMPTOM**
Content put into a `SlidePanel` occupies the top half of the sheet with an
equal expanse of empty grey beneath it, whatever the content is.

**CAUSE**
`SlidePanel`'s content layout ends with `addStretch(1)` (`src/SlidePanel.cpp`)
so that a stack of short rows pools its slack at the bottom — right for the
card-drawer callers it was written for. Insert one widget with stretch 1 and
there are now **two** stretch-1 items, which split the free space evenly.

**FIX**
For a panel whose content *is* the sheet rather than a list of rows, hand the
pooled slack over:

```cpp
QVBoxLayout* sheet = drawer->contentLayout();
sheet->insertWidget(0, panel, 1);
sheet->setStretch(sheet->count() - 1, 0);   // the trailing stretch yields
```

**PREVENT**
Also on this panel: **never call `clearContent()`** if you filled it once at
construction — it *deletes* what it holds, and the established caller idiom
(`NeedsBlockCard`) is clear-then-refill, so the next reader will reach for it.

---

### A dialog is desktop-sized on the phone even though every page fits

**SYMPTOM**
The pages are fine, and then quick capture, the "what are you doing?" block
picker, or the login screen appears at desktop proportions — content off the
right edge, or a small panel adrift in the middle of the screen.

**CAUSE**
**A `QDialog` is its own top-level window with its own minimum**, so none of
the container-driven layout machinery reaches it: `MainWindow`'s watcher governs
`MainWindow`'s page stack and nothing else. `everyPageFitsAPhoneScreen()`
measures exactly that, so three whole surfaces had nothing measuring them.

Two different faults hid behind one symptom, and both had to be answered:
- **too wide** — `QuickCaptureOverlay`'s input had `setMinimumWidth(520)` and
  `PickActivityDialog` had `setMinimumWidth(400)`, plus an unwrapped subtitle
  and a duration-pill row with one pill per free slot. Promises a 360px screen
  cannot keep.
- **fits but adrift** — `LoginDialog`'s minimum was only 234px. It fit, and was
  still wrong, because a dialog that merely fits is a small floating panel on a
  phone rather than a screen.

**FIX**
`responsive::installCompactDialogFitter()` (installed in `main()` before the
login dialog) gives every `QDialog` the screen on a compact device and maps
`Qt::Key_Back` to `reject()`. Per-dialog, the hard width floors are relaxed when
compact, the subtitle wraps, and the pill row moved into a `QScrollArea` — which
severs the width promise instead of removing choices.

Opt out for something that should stay small on a phone:
`setProperty("noCompactFit", true)`.

**PREVENT**
`dialogsFitAPhoneScreen()` in `test_ui.cpp` measures the dialogs the way
`everyPageFitsAPhoneScreen()` measures the pages, and asserts that the fitter
actually resizes one to the screen. **Add new dialogs to it** — the page test
will never notice them.

---

### Trying to SCROLL a touch widget opens whatever was under the finger

**SYMPTOM**
On the phone, dragging the agenda to scroll the day opens the "what are you
doing at…?" dialog instead. Every time. The list still scrolls underneath, so
it reads as the app fighting you.

**CAUSE**
The widget acted on `mousePressEvent`. On a desktop a press is a decision; on a
touchscreen it is the **first frame of an ambiguous gesture** — a tap and a
scroll start identically and can only be told apart by what happens next. Qt
synthesises a mouse press from the first touch, so the press arrives and the
widget commits before the finger has said anything.

**FIX**
Defer the decision (`AgendaWidget`, v30.5.2), and split it by what the gesture
COSTS:
- creating (empty slot → plan a block) needs a **long press**, 450ms;
- opening (an existing block) acts on **release**, if the finger did not move.

Movement past `QApplication::startDragDistance()` cancels both — that is a
scroll. Use `QMouseEvent::source() != Qt::MouseEventNotSynthesized` to keep a
real mouse on the old immediate behaviour; a hold-to-click desktop would be a
regression.

**The non-obvious half:** also cancel on `QEvent::UngrabMouse`. That is how
`QScroller` announces it has taken the gesture over to pan, and it is the only
reliable signal. Without it the long-press timer still fires in the middle of a
flick and plans a block nobody asked for.

**PREVENT**
If a widget lives inside a `makeTouchScrollable()` scroll area, it may not act
on press. And when the gesture changes, **change the words**: the agenda's
caption says "click a free slot" on a desktop and "press and hold a free slot"
on a phone, because an instruction naming the one gesture that no longer works
is worse than no instruction.

---

### A dialog pinned to the top of the screen ends up under the status bar

**SYMPTOM**
Android only. A dialog positioned at `availableGeometry().y()` has its top
strip hidden behind the system status bar — for a short sheet that can mean the
text field is sliced in half.

**CAUSE**
**Qt reports `availableGeometry().y()` as 0 on this device**, and the parent
window's `geometry()` as 0 too, while Android actually draws its status bar
over that strip. Qt Widgets has no safe-area / display-cutout API to ask, so
there is no supported way to find the real inset.

**FIX**
Do not pretend to know where the top is. `installCompactDialogFitter()` takes
the **width** for a `compactTopSheet` and leaves the caller's `y` alone — and
the caller already had a good answer (`QuickCaptureOverlay::popup()` puts it in
the parent's upper third, clear of any system bar). Full-screen dialogs are
unaffected: their content starts far enough down that the overlay is harmless.

**PREVENT**
Treat "where is the top of the usable screen?" as a question this toolkit
cannot answer on Android. Anchor to something the app already owns, or to
nothing at all.

---

### The layout is correct, the minimum is small — and the window STAYS too wide

**SYMPTOM**
Android only. Every page measures under budget, `minimumSizeHint()` reports a
width that fits the screen, the size class is correct — and the window is still
hundreds of pixels too wide with content off the right edge. Measured during
the v30.5 work: `topMin=386` while `topW=571` on a 360px screen.

**CAUSE**
**Qt clamps a top-level window UP to its `minimumSizeHint` and never clamps it
back DOWN.** A desktop hides this, because the window manager and the user keep
offering new sizes; Android offers one, at startup.

The app was born at the 1150px desktop default, so its first layout ran in
Expanded — glance panel showing, minimum ~571. Android then handed it the 360px
screen and Qt refused, clamping to 571. The size class immediately became
Compact and the minimum fell to 386, but nothing re-offered a size, so the
window sat at 571 forever.

**FIX**
Both ends, in `src/MainWindow.cpp`:
- the constructor sizes to `availableGeometry()` on a compact **device**, so
  the first layout is already Compact and the inflation never happens;
- `applyChromeMode()` hands back width beyond the screen after a mode change
  lowers the minimum — **fenced to compact devices**, because unfenced it
  silently shrinks a legitimate 1150px desktop window (the suite caught this
  within one run).

**PREVENT**
A test that resizes a window once and asserts is testing your optimism. In
`test_ui.cpp` the phone-budget test sizes the window BEFORE showing it and then
re-offers that size a few times, which is what Android actually does. If a
layout only converges when the platform keeps asking, say so in the test.

---

### A size class is unreachable — the layout never becomes Compact no matter how narrow

**SYMPTOM**
Every page is under budget, the window's minimum is healthy, and the mode sits
at Medium forever. Narrowing further does nothing: the window settles at some
width above the Compact threshold and stops.

**CAUSE**
**A mode ladder has to be DESCENDABLE.** The layout at one mode must be able to
shrink past the breakpoint that enters the mode below, or that mode can never
be entered.

The v30.5 case: the header's tagline is 236 px of unwrappable `QLabel`, and the
first draft hid it only at Compact. With it showing, Medium's floor was 644 px
— above the 576 px a window must get *under* to become Compact. The window
settled at 644, stayed Medium, and Compact was unreachable. Every page passed
its budget and the app was still broken on the phone.

**FIX**
Make the offending widget yield one mode EARLIER: the slogan now hides at
Medium, not at Compact. `src/MainWindow.cpp` carries a comment saying so,
because `!compact` is the obvious-looking simplification and re-breaks it.

**PREVENT**
Whenever a widget is hidden or shrunk at mode N+1, ask whether mode N can still
get small enough to REACH N+1 without it. A breakpoint is a claim about widths
the layout must actually be able to produce — not just a number to compare
against.

---

### Stuck in the Sync screen on Android, nothing responds, Back does nothing

**SYMPTOM**
Opening Sync on the phone leaves you trapped: `SyncDialog` renders frameless
and background-less over the main window, so it reads as part of the page, and
because it is modal every tap on the visible nav behind it does nothing.
`KEYCODE_BACK` does not dismiss it either. The only way out is
`adb shell am force-stop org.ticktimer.app`.

**CAUSE**
`src/SyncDialog.cpp` sets `setModal(true)` and nothing else — no window flags,
no close button, no `reject()` path. On a desktop the window manager's title
bar supplies the ✕, and `QDialog` maps `Esc` to `reject()` for you. Android
has no title bar, and its Back key arrives as **`Qt::Key_Back`**, which
`QDialog` does not map to anything.

**This is NOT a sizing bug and a layout fix does not clear it.** At a perfect
384 px the dialog still has no way out. It needs a dialog *presentation*
policy: on a compact screen a dialog should fill the screen, carry a visible
close affordance, and treat `Qt::Key_Back` the way it treats `Qt::Key_Escape`.
`SlidePanel` (`include/SlidePanel.h`) is the right vehicle — it is already a
scrim-plus-sheet that is a CHILD of its host rather than a window, so it
cannot render off-screen the way a frameless `QDialog` does.

**FIXED in v30.5.1** — `responsive::installCompactDialogFitter()` maps
`Qt::Key_Back` to `reject()` for every `QDialog` on a compact device, so
Android's Back gesture now dismisses this dialog. Verified on the phone. The
same filter gives dialogs the whole screen, which is why Back had to be part of
it: a full-screen modal with no visible way out is worse than a small one.

**A SECOND, INDEPENDENT DIALOG FAULT: they were also too WIDE.**
`PickActivityDialog` on the phone runs its duration chips and its "What
exactly?" field off the right edge — the same overflow the pages had, on a
surface the page fix does not reach. `everyPageFitsAPhoneScreen()` measures
`MainWindow`; a dialog is its own top-level window with its own minimum, and
**nothing measures it**. Whoever builds the sheet presentation owes a width
budget over the 11 `QDialog` subclasses as well as a way out of them.

**FIX**
v30.5.1, as above. If you are on an older build:
`adb shell am force-stop org.ticktimer.app`; sync runs automatically regardless,
so nothing is lost by never opening the dialog.

**PREVENT**
**A layout or dialog claim about a device is worth nothing until it has run on
that device.** `TICKTIMER_COMPACT=1` renders the compact layout on a desktop
and is genuinely useful — but it verified a code path, not a phone. It proved
`isCompactScreen()`'s CONSEQUENCES were right while the real phone proved its
INPUT was wrong, and a test that supplies its own input can never catch that.

Same family as the OpenSSL entry: both are things only a real Android run
could find, and both were shipped as documentation before anyone had one.



---

### Android: no notification at all — not the chime, not the block alarm, not even in the app

**SYMPTOM**
(v30.5.2 on a Galaxy S21 Ultra, Android 15.) The app runs on the phone, syncs,
plans, tracks — and never notifies. No block-start alarm, no Pomodoro chime, no
block-finished toast, with the app open OR closed. Other apps on the same phone
(TickTick, Daylio) pop heads-up reminders with sound perfectly.

**CAUSE**
Three separate things, stacked. Only the first is a bug; the third is the whole
feature.

1. `MainWindow::setupNotifications()` began with
   `if (!QSystemTrayIcon::isSystemTrayAvailable()) return;`. Android has no
   system tray, so the function returned at its first line and never wired any
   of its clients. The guard was correct in v19.8, when a notification *was* a
   tray balloon delivered through `QSystemTrayIcon::showMessage`. v19.9
   replaced the balloon with `NotificationToast` — a window the app paints —
   and the guard was never revisited.
2. `NotificationToast` is a `Qt::Tool` always-on-top window. An ordinary
   Android app cannot draw a floating window (that needs the
   `SYSTEM_ALERT_WINDOW` overlay permission), so at best it is an in-app card.
3. `BlockAlarmService` armed an in-process `QTimer`. Android freezes a
   backgrounded app, so the timer never fires — and an alarm that only rings
   while you are already looking at the app is not an alarm.

Underneath all three: the APK requested no notification permission and
registered no notification channel, because Qt generates the AndroidManifest
and Qt has no notification API.

**FIX**
v30.6. The tray guard now covers only the tray icon (presence and
click-to-raise); the notifier clients run unconditionally. The schedule became
a value (`Alarms.h`) that gets handed to whatever holds schedules on this
platform — the app's own `QTimer` on desktop, `AlarmManager` on Android via
`android/src/org/ticktimer/app/TickNotifier.java`. The tree gained its own
`android/AndroidManifest.xml` with `POST_NOTIFICATIONS`, `USE_EXACT_ALARM` and
`RECEIVE_BOOT_COMPLETED`, plus a boot receiver, because Android discards
scheduled alarms on reboot without saying so.

Diagnosing this took four `adb` commands and no reading of Qt at all:

```sh
adb shell dumpsys package org.ticktimer.app | grep -E "POST_NOTIFICATIONS|EXACT_ALARM|BOOT_COMPLETED"
adb shell dumpsys package com.ticktick.task | grep -E "POST_NOTIFICATIONS|EXACT_ALARM"
adb shell dumpsys notification --noredact | grep -A2 ticktimer
adb shell dumpsys alarm | grep -i ticktimer
```

The second line is the one that mattered: an app on the *same phone* doing the
*same job* correctly, with its permission list visible. TickTick's channel runs
at `importance=4` — the flag that makes a notification a heads-up banner with
sound instead of a silent line in the shade.

**PREVENT**
Two rules, and the first is the general one.

**A feature check must guard the feature it names.** This guard asked "is there
a tray?" and meant "can we speak at all?", and those stopped being the same
question the moment the app started painting its own window. When you change
what a mechanism IS, re-read every availability test written for the old one.

**When one of your own apps already does the thing, read it before reasoning
about it.** `adb shell dumpsys package <them>` prints a working app's entire
permission list. Comparing against a neighbour that works turned a vague "Qt
probably can't do this" into a concrete four-line diff in minutes.

Family resemblance to the OpenSSL and compact-layout entries above: all three
were only findable on a real phone, and all three had documentation asserting
the feature worked before anyone had run it there.

---

### The alarm fires, the app crashes, and no notification ever appears

**SYMPTOM**
(v30.6, first run on a real phone.) A scheduled block/Pomodoro alarm reaches
its instant. Nothing shows in the notification shade. `adb logcat` carries:

```
ActivityManager: Start proc 9397:org.ticktimer.app for broadcast {…AlarmReceiver}
NotificationManager: org.ticktimer.app: notify(112833260, … channel=ticktimer_alarms …)
E AndroidRuntime: java.lang.IllegalArgumentException:
    Invalid notification (no valid small icon)
      at org.ticktimer.app.TickNotifier.post(TickNotifier.java:270)
```

**CAUSE**
`Notification.Builder.setSmallIcon` is **mandatory**, and it was given `0`.
The code passed `context.getApplicationInfo().icon`, on the reasonable-sounding
theory that an app always has a launcher icon. A Qt app packaged without an
explicit `QT_ANDROID_APP_ICON` does not: androiddeployqt drops the `android:icon`
attribute entirely, so `applicationInfo.icon` is 0.

Everything *around* the failure was working, which is what makes it confusing:
the alarm fired on time with the app dead, Android cold-started a process to
serve the receiver, and `notify()` was reached. The exception then killed that
process, so the only visible symptom was silence.

**FIX**
v30.6 ships `android/res/drawable/ic_stat_ticktimer.xml` (a white silhouette —
Android tints the alpha channel and discards colour) and resolves it by NAME
at runtime via `Resources.getIdentifier`, not through the generated `R` class.
If it is ever missing, `TickNotifier.smallIcon()` falls back to
`android.R.drawable.ic_popup_reminder`. The one thing it may never return is 0.

**PREVENT**
**Read the log, not the symptom.** "No notification appeared" and "the alarm
never fired" look identical from the outside and have completely different
causes. One `adb logcat -d | grep -i ticktimer` separated them in seconds.

And the recurring one, now met a third time: **a claim about a platform is
worth nothing until the platform has executed it.** The design addendum had
this written down as a cosmetic limitation, reasoned from the API docs, before
anything had run. Same family as the OpenSSL entry and the compact-layout
entry — all three were documented as understood before a phone had ever
disagreed.

---

### `adb shell am force-stop` is NOT how you test "the app is closed"

**SYMPTOM**
Testing whether an alarm survives the app not running: force-stop the app,
wait for the instant, and nothing happens. `dumpsys alarm` still lists the
alarm, so it was not cancelled — it simply never fired.

**CAUSE**
`am force-stop` does more than end the process: it puts the package into
Android's **stopped state** (`dumpsys package … | grep stopped=` shows
`stopped=true`). The system will not deliver broadcasts to a stopped package —
`FLAG_EXCLUDE_STOPPED_PACKAGES` is applied to broadcast intents by default —
so no `BroadcastReceiver` of that app can run until a human launches it again.

The test was therefore incapable of passing, whatever the code did.

**FIX**
Use `adb shell am kill <package>` instead. It reclaims the process **without**
setting the stopped flag, which is what Android itself does when it needs
memory — the condition a background alarm actually has to survive. Check with:

```sh
adb shell am kill org.ticktimer.app
adb shell pidof org.ticktimer.app                                  # empty
adb shell dumpsys package org.ticktimer.app | grep -o "stopped=[a-z]*"   # false
```

Swiping the app away from Recents is equivalent and needs no cable.

**PREVENT**
Know what your test harness actually did to the system. "Force stop" reads like
a stronger version of "close", and it is a *different* state with different
rules — one that no ordinary user action produces except tapping Force Stop in
Settings. Worth knowing for real use too: if someone force-stops TickTimer, its
alarms stay silent until they next open it. That is true of every Android app,
including the ones on this phone that work.

---

### Typed a block name in the picker on a phone, and there is no way to confirm it

**SYMPTOM**
(v30.6 on Android.) Long-press an empty slot, the "What are you doing at 9:00
AM?" dialog opens. Picking an activity from the list works. Typing your own
name into the text field does nothing — no button appears, and no keyboard key
completes it. The only way out is the ✕.

**CAUSE**
`PickActivityDialog` deliberately has no OK button: "a click on an activity
confirms — one tap fewer than a select-then-OK dance." That is true of the
LIST and was never true of the text field. The typed path was bound to
`QLineEdit::returnPressed` alone, and the only place that was written down was
the field's **placeholder** — which Qt hides as soon as you type a character.
So the instruction disappeared exactly when it became relevant, and on a phone,
which has no Enter key, an undiscoverable path became a closed one.

**FIX**
v30.7 adds an explicit **Plan it** button beside the field, disabled until
there is something to plan. Enter still works. It is present on every platform,
not just phones — a hint that vanishes when you start typing is broken on a
desktop too, it is merely survivable there.

**PREVENT**
**An affordance documented only in a placeholder is documented nowhere.**
Placeholders are hints for an empty field. If a rule is still true once the
user has typed something, it needs a home that does not disappear — a button, a
caption, a label under the field.

And the narrower one: when a dialog opts out of a convention ("no OK button
here"), write down which paths the opt-out covers. This one covered the list
and silently left the text field with no door at all.

---

### A dialog fills the whole phone screen when it should be a card

**SYMPTOM**
Any dialog on Android occupies the entire screen, including small ones opened
over a page you were reading — the block picker covers the very day it is
asking about.

**CAUSE**
`CompactDialogFitter` gave every dialog `setGeometry(availableGeometry())`
unless it opted out. That default was correct for its original case: a
`LoginDialog` whose minimum is 234px reads as "a small floating panel adrift on
a phone", and filling the screen cured it. The taxonomy that grew from there
sorted dialogs by how much CONTENT they hold — one line versus a list — which
put the block picker in the same bucket as login.

**FIX**
v30.7 adds a third fit. The property is now `compactFit` with named values:

| value | shape | for |
|---|---|---|
| absent / `screen` | the whole screen | dialogs that REPLACE the app: login, settings, sync |
| `card` | natural size, inset, centred | modals over content you are still reading: the block picker, EventDialog |
| `sheet` | full width, natural height | one-line inputs: quick capture |
| `none` | untouched | a deliberately small floater |

Set it on the dialog itself: `setProperty("compactFit", "card");`

**PREVENT**
The tempting fix here is to delete the declaration and compute the size:
"give a dialog the smaller of what it asks for and what fits." It sounds
strictly better and it silently restores the original 234px bug. **No size hint
can answer a question that is not about size** — what separates login from the
picker is whether the app is still behind it, and only the dialog knows that.

Note also what caught it: the test pinning the full-screen fit for LoginDialog
failed the moment the blanket rule was tried. A behaviour worth keeping is
worth a test that argues back.


---

### Text is clipped on the phone ("2 activitie", "GTI35") but every width test is green

**SYMPTOM**
A page renders with its rows cut off at the right edge on the device, and can
be dragged sideways to reveal the rest. `everyPageFitsAPhoneScreen` passes.

**CAUSE — two of them, and both have to be fixed**

1. **The gate was asking the wrong question.** A page inside a `QScrollArea`
   reports the scroll area's minimum width, and that minimum deliberately
   ignores its content — the severing is the whole reason pages use one. So
   the page truthfully answers "I can be as narrow as you like" and the
   content pans sideways underneath. Every page in this app is inside one.

2. **An unwrapped `QLabel` reports its whole text as its MINIMUM width.** Not
   its preferred width. A row that pairs a free-text name with a second
   free-text field, before a countdown and two buttons, is already past 360dp
   and nothing about margins will change that.

**FIX**

Ask the scrollbar, not the size hint:

```cpp
for (QScrollArea* area : page->findChildren<QScrollArea*>()) {
    if (!area->isVisible())
        continue;
    if (area->horizontalScrollBar()->maximum() > 0)
        over << name;  // there IS something to scroll sideways
}
```

Then `setWordWrap(true)` on the row labels.

**DO NOT** compare `area->widget()->sizeHint().width()` against the viewport
instead. With `setWidgetResizable(true)` the content widget is *stretched* to
the viewport, so its size hint reports what it would like rather than what it
needs — the first draft of this check reported `PlannerPage 560px of content
in 360px` for a page that was perfectly fine.

**PREVENT**
`ArchivePage` still passed the corrected gate, because the test account has
nothing archived: the page under test was three "nothing here yet" labels.
**A layout gate measured against an empty fixture certifies nothing.** Seed
content deliberately longer than the budget —
`crowdedPagesStillFitAPhoneScreen` in `tests/test_ui.cpp` does exactly that,
and it found 105dp of overflow the general gate could not.

---

### A test hangs for minutes instead of failing

**SYMPTOM**
One test function never returns. `ctest` eventually reports
`Received a fatal error`, the suite's total time is 300 seconds, and nothing
in the log says which line.

**CAUSE**
The code under test reached a modal dialog. `QDialog::exec()` runs its own
event loop and waits for a human, so the test is not slow — it is blocked
forever, and the harness kills it.

Here the culprit was `runTaskDetail`, which chooses between a docked panel and
a modal. The test wanted to assert *which container a phone gets*; letting the
function choose meant that on the phone branch it opened the modal and stopped.

**FIX**
Expose the decision, not the outcome. `dockedTaskPanelFor()` is declared in
`TaskDetailDialog.h` for exactly this reason, and the test asks it directly.

Assert **both** directions. A one-sided "returns nullptr on a phone" would
also pass if the function simply always returned nullptr and every desktop
quietly lost its drawer.

**PREVENT**
Before writing a test that calls into UI routing, ask what the code does at
the end of each branch. If any branch ends in `exec()`, the branch cannot be
taken from a test — the choice has to be observable before it is acted on.

---

### A string comparison fails against a literal that looks correct in the editor

**SYMPTOM**
`'later->text().endsWith(QStringLiteral("…"))' returned FALSE` — and the
failure output shows something like `â€¦` where the ellipsis should be. The
source file looks right. Nothing about the feature changed.

**CAUSE**
A PowerShell 5.1 round-trip over the source file:

```powershell
(Get-Content $f -Raw) -replace 'a','b' | Set-Content $f -Encoding utf8
```

With no BOM on the file, `Get-Content -Raw` decodes it in the system **ANSI**
codepage (Windows-1252), so each byte of a multi-byte UTF-8 character becomes
its own character. `Set-Content -Encoding utf8` then encodes each of those,
**double-encoding** the file. It also adds a BOM and flattens CRLF to LF.

The damage is silent: the compiler is happy, the editor may even render it,
and the failure surfaces wherever some code compares against the literal.

**FIX**
The double encoding is exactly reversible while the file is still valid UTF-8:

```python
s = open(p, 'rb').read().decode('utf-8')
open(p, 'wb').write(s.encode('cp1252').decode('utf-8').encode('utf-8'))
```

Strip any BOM (`b[:3] == b'\xef\xbb\xbf'`) and restore CRLF in the same pass.

**PREVENT**
Do not edit source files with PowerShell text cmdlets. Use the editor tooling,
or a Python rewrite that reads and writes with an explicit `encoding='utf-8'`
and `newline=''` so the file's own line endings survive. Check afterwards:
BOM absent, `bareLF == 0`, and no `Â`/`Ã`/`â` sequences in the file.

---

### The APK carries the OLD version number after a version bump

**SYMPTOM**
`include/Version.h` says 30.8.0, the app's own About box says 30.8.0, and
`aapt2 dump badging` on the freshly built APK says
`versionCode='300700' versionName='30.7.0'`. Nothing errored. The build was
not stale — the C++ recompiled, the `.so` timestamp is minutes old.

**CAUSE**
`CMakeLists.txt` reads the version with `file(READ include/Version.h ...)`,
which happens at **configure** time and leaves no trace in the build graph.
`cmake --build` re-links whatever changed and never asks CMake again, so the
cached `QT_ANDROID_VERSION_NAME` / `QT_ANDROID_VERSION_CODE` from the previous
configure are what get stamped into the manifest.

Editing `CMakeLists.txt` itself re-triggers a configure; editing a file that
CMakeLists merely *reads* does not.

**WHY IT MATTERS MORE THAN A WRONG LABEL**
Android's `versionCode` is monotonic. Ship 300800 and then a stale 300700, and
the phone refuses the install as a downgrade — with an error that names neither
file.

**FIX**
Declare the dependency, which is now in `CMakeLists.txt` right under the read:

```cmake
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_SOURCE_DIR}/include/Version.h")
```

To recover an already-built tree, force one configure (`cmake build-android`)
or just touch `CMakeLists.txt`.

**PREVENT**
`aapt2 dump badging <apk> | grep versionName` before signing anything. The
desktop path cannot catch this for you — the Windows resource compiler
`#include`s `Version.h` directly, so the .exe is always right, and
`deploy-windows.bat`'s apply check compares `Version.h` against the `.iss`.
Neither looks at the APK.

---

### Gradle: "requires JVM 17 or later ... currently configured to use JVM 8"

**SYMPTOM**
The Android build compiles all the C++ successfully and dies on the last step,
`Creating APK for ticktimer`. It works from Qt Creator and fails from a
terminal.

**CAUSE**
`androiddeployqt` hands the job to Gradle, which uses `JAVA_HOME`, or `java`
on `PATH` when `JAVA_HOME` is unset. On this machine `PATH` starts with
`C:\Program Files (x86)\Common Files\Oracle\Java\java8path` — a Java 8 shim
that some unrelated installer put there. Qt Creator does not care because it
sets `JAVA_HOME` itself, from **Preferences → Devices → Android → JDK
location**.

**FIX**
Set the same JDK Qt Creator uses before building. Its remembered path is in
`%APPDATA%\QtProject\QtCreator.ini` as `OpenJDKLocation`:

```powershell
$env:JAVA_HOME = "C:\Users\<you>\AppData\Local\Programs\Eclipse Adoptium\jdk-21.0.12.101-hotspot"
$env:PATH = "$env:JAVA_HOME\bin;" + $env:PATH
cmake --build build-android --target apk
```

**Ignore the "path length" note printed alongside.** androiddeployqt prints
"The maximum path length that can be processed by Gradle on Windows is 260
characters" and lists the three `android/src/org/ticktimer/app/*.java` files
whenever the Gradle step fails, whatever the reason. Those paths are ~100
characters. It is a hint, not the diagnosis.

### A `.bat` script fails on nearly every line: `'the' is not recognized as an internal or external command`

**SYMPTOM**
`tools\deploy-windows.bat` (or any batch file) dies in a cascade of dozens of
errors, each quoting a *fragment* of a word that appears in the script — with
the first character or two chewed off, and more characters missing the further
down the file you look:

```
'the' is not recognized as an internal or external command,
'onfigures' is not recognized as an internal or external command,   <- "Configures"
'ndstr' is not recognized as an internal or external command,       <- "findstr"
'/f' is not recognized as an internal or external command,          <- "for /f"
  [X] Couldn't read a version out of include\Version.h.
```

The script's own error handling then reports something misleading — here, the
apply check claimed it could not read `Version.h`, when `Version.h` was
perfectly fine and it was `for /f` that had been eaten.

**CAUSE**
**A non-ASCII character anywhere in a `.bat` file, combined with console code
page 65001 (UTF-8).**

`cmd.exe` does not read a batch file into memory. It reads one line, executes
it, then *seeks back* to a remembered position to read the next one — and that
remembered position is a **byte** offset, while the read that produced it
consumed **characters**. Under code page 65001 the two stop agreeing: an em
dash (`—`) is three bytes but one character, so after each one the read head is
2 bytes further along than `cmd` believes. The drift is **cumulative**, which is
the signature: the first mangled line loses one character, a later one loses
two, a later one four. Every wound is at the *start* of a line, because that is
where the bad seek lands.

Six em dashes sat in this script's `REM` comment block. **Comments are not
inert here** — `cmd` still has to read past them, and reading is exactly what
goes wrong. `tools\run-tests.bat` and `tools\sign-apk.bat` were pure ASCII and
had always worked, which is why the failure looked like it belonged to
`deploy-windows.bat` specifically.

**FIX**
Make the batch file pure ASCII. From Git Bash, in the repo root:

```sh
LC_ALL=C sed -i 's/\xe2\x80\x94/-/g' tools/deploy-windows.bat
```

Verify nothing non-ASCII survives and CRLF was preserved (`cmd` needs CRLF):

```sh
LC_ALL=C grep -c $'[\x80-\xff]' tools/*.bat   # every file must print 0
grep -c $'\r' tools/deploy-windows.bat        # must equal its line count
```

This cleaned 6 em dashes out of `deploy-windows.bat` and 7 out of
`build-wasm.bat`, which carried the same latent bug.

**PREVENT**
**`.bat` files are ASCII-only in this repo.** Not "prefer ASCII" — a batch file
is parsed by an interpreter that cannot be trusted with multibyte characters,
so the rule has to be absolute rather than stylistic. Before committing a
change to one:

```sh
LC_ALL=C grep -n $'[\x80-\xff]' tools/*.bat && echo "NON-ASCII FOUND"
```

Two fixes that look reasonable and are not:

- **`chcp 437` at the top of the script** — it narrows the window but does not
  close it. Any non-ASCII character *above* the `chcp` line still corrupts the
  parse, the setting leaks into the user's console for the rest of the session,
  and the file stays a landmine for whoever edits it next.
- **Re-saving the file as Windows-1252** so the em dash becomes one byte — this
  removes the drift, but it makes the file non-UTF-8 in a UTF-8 tree, and the
  next editor or tool that normalises it silently re-arms the bug. It also
  collides head-on with the PowerShell re-encoding trap logged above.

The generalisation is worth keeping: **when an error message quotes a fragment
of a word rather than a whole one, suspect the reader, not the writer.** No
amount of staring at `Version.h` would have found this, because `Version.h` was
never the file being misread.

### The web app misbehaves on an iPhone and there is no way to see why

**SYMPTOM**
The WebAssembly app does something wrong on an iPhone — forgets after a
reload, opens in the desktop layout, shows a stuck progress bar — and the
instruction in `docs/WEB.md` is "open the browser console." There is no way to
do that. The person holding the phone can only describe what they see, and a
description is not evidence.

**CAUSE**
Two facts that are individually fine and jointly blinding.

1. **Safari on iOS has no developer console.** Reaching one needs a Mac, a
   cable and Safari's Web Inspector — precisely the dependency the whole
   WebAssembly approach exists to avoid. There is no F12, no long-press, no
   setting. Chrome and Firefox on iOS do not help: they are Safari's engine in
   a different wrapper.
2. **`web/index.html` reports its three most important failures to
   `console.error` and nowhere else** — storage not persisting
   (`web/index.html`, the `persist` path), the IndexedDB mount failing, and
   "could not read stored data". The boot screen shows a headline and a
   sentence for *hard* failures only, so the app that boots successfully and
   then silently forgets everything says nothing on screen at all.

The result is that the check `WEB.md` itself calls *"the one thing most likely
to be wrong"* is the one an iPhone cannot explain. This is not a bug in either
file; it is a diagnostic written for the platform that has a console, deployed
to the platform that does not.

**FIX**
Use the two URL switches, which need no console and no cable. They are the
WebAssembly form of this codebase's environment-variable hooks, because a
browser tab has no environment to set one in:

| URL | What it answers |
|---|---|
| `https://<your-domain>/app/?nostore` | "Is it the storage layer or the app?" Skips the IndexedDB mount entirely. If behaviour is identical with and without it, the mount never happened. |
| `https://<your-domain>/app/?probe` | "What does the app think the screen is?" Draws the layout probe over the app: `QScreen::geometry()`, `availableGeometry()`, device pixel ratio, logical DPI, the `isCompactScreen()` verdict, and the window size. |

Screenshot the probe. That single image carries every input the layout
decision uses, and it is the thing to send rather than a description.

**PREVENT**
**Anything a phone user has to report must be drawn on the page.** When adding
a diagnostic that a non-developer might ever need, ask which platform will be
holding it — and if the answer includes an iPhone, `console.log` is the same
as no diagnostic at all.

The general shape is one this repo already believes: *a behaviour you cannot
produce on demand is a behaviour you cannot verify* (`TICKTIMER_COMPACT`,
`TICKTIMER_AI_DOWN`, `TICKTIMER_PROBE`, the Ctrl+Shift+D panel). The web adds
one clause — **and a diagnosis you cannot READ on the device is not a
diagnosis.** Detail and the rejected alternative (`EM_ASM` into the DOM) are in
`design-addendum-web.md` §E.

### A WebAssembly build option has no effect, and nothing warns

**SYMPTOM**
`web/index.html` passes `qt: { environment: { TICKTIMER_PROBE: '1' } }`, the
build succeeds with no warning, and the app behaves as if the variable were
never set. Poking at it from the console gives `Module.ENV` as `undefined`, or
qtloader throws:

```
ENV must be exported if environment variables are passed, add it to the
QT_WASM_EXTRA_EXPORTED_METHODS CMake target property
```

...even though `CMakeLists.txt` plainly contains
`target_link_options(ticktimer PRIVATE -sEXPORTED_RUNTIME_METHODS=ENV)`.

**CAUSE**
`-sEXPORTED_RUNTIME_METHODS` takes a **list**, and passing it *replaces* the
list rather than adding to it. Qt appends its own after ours, so the final link
line reads

```
-s EXPORTED_RUNTIME_METHODS=UTF16ToString,stringToUTF16,JSEvents,specialHTMLTargets,FS,callMain
```

and `ENV` is gone. Last flag wins, nothing warns, and the failure is total and
silent — `Module["ENV"]=ENV` simply never appears in the generated
`ticktimer.js`.

The near-miss is worse than the failure: had our flag come *last*, it would
have replaced **Qt's** list, taking `FS` with it — and `FS` is what
`web/index.html` mounts IndexedDB through. The app would then have compiled,
loaded, and forgotten every planner.

**FIX**
Use Qt's append-instead-of-replace seam, which is what the error message above
is telling you to do:

```cmake
set_target_properties(ticktimer PROPERTIES
                      QT_WASM_EXTRA_EXPORTED_METHODS "ENV")
```

Verify in the artefact rather than in the source, because the whole failure
mode is a source line that looks right:

```sh
grep -o 'EXPORTED_RUNTIME_METHODS=[^ ]*' build-wasm/build.ninja   # ...,callMain,ENV
grep -o 'Module\["ENV"\]=ENV'            build-wasm/serve/ticktimer.js
```

**PREVENT**
**A flag whose value is a list is a flag someone else can overwrite.** When a
build option takes a comma-separated list, assume something upstream also sets
it and look for the append seam before reaching for the raw flag — a framework
that offers a *property* for a setting is telling you the flag composes badly.

Also worth keeping: `grep -c` on a generated `.js` is not a count. Emscripten
output is one enormous line, so `grep -c` reports 1 for "present at all" and 1
for "present forty times". Use `grep -o ... | wc -l`; the first pass at
diagnosing this read `getenv: 1` and drew the wrong conclusion from it.

### The deploy "worked" but the server is serving it wrong

**SYMPTOM**
Files copied, `/app/` loads, and yet: app icons 404-ish (actually **403**), the
first load is three times the size the docs promise, and no `Cache-Control`
appears on anything. The Caddyfile plainly contains `encode zstd gzip` and a
list of `header … Cache-Control` lines.

```
$ curl -sI -H "Accept-Encoding: gzip" https://<domain>/app/ticktimer.wasm
HTTP/1.1 200 OK
Content-Length: 24422570        <- not compressed
Content-Type: application/wasm
                                <- no Content-Encoding, no Cache-Control
$ curl -s -o /dev/null -w '%{http_code}\n' https://<domain>/app/icons/ticktimer-192.png
403
```

**CAUSE**
Three unrelated causes wearing one costume. All three were live for ten days
and none is visible from the config file.

1. **403 on the icons — file modes.** `scp -r` reproduces the *sending*
   machine's permissions. `icons/` arrived as `drwx------ root root`, and Caddy
   runs as the `caddy` user, which cannot traverse it. The tell is **403 rather
   than 404**: Caddy cannot even stat the file to decide it is missing.
2. **No compression — Caddy's default content-type filter.** `encode zstd gzip`
   with no `match` block compresses only Caddy's default types, and
   `application/wasm` is not among them in 2.6.x. So `ticktimer.js`
   (`text/javascript`) and `index.html` were compressed and the 23 MB `.wasm`
   was not — a valid 200, just enormous. A spot check of the page looks fine.
3. **No `Cache-Control` — directive order.** Caddy sorts directives into a
   **fixed order that is not the order they are written in**, and `header` runs
   *before* `uri`. Inside `handle /app*` with `uri strip_prefix /app`, a
   matcher written `/ticktimer.wasm` is tested against the still-unstripped
   `/app/ticktimer.wasm` and never matches. Every rule was dead. ETag and
   Last-Modified still forced revalidation, so nothing appeared broken — the
   stated intent simply was not in effect.

**FIX**
After every copy, fix the modes:

```sh
find /var/www/ticktimer-app -type d -exec chmod 755 {} +
find /var/www/ticktimer-app -type f -exec chmod 644 {} +
```

Give `encode` an explicit match list (naming `match` *replaces* the defaults,
so repeat the ones worth keeping), and write the header matchers with the
**pre-strip** path — both as in `deploy/Caddyfile.example`:

```
encode zstd gzip {
    match {
        header Content-Type text/*
        header Content-Type application/json*
        header Content-Type application/javascript*
        header Content-Type application/wasm*
    }
}
header /app/ticktimer.wasm Cache-Control "no-cache"
```

Then validate before reloading — a bad Caddyfile takes the whole site down:

```sh
caddy validate --config /etc/caddy/Caddyfile --adapter caddyfile
systemctl reload caddy
```

**PREVENT**
**Verify against the response, never against the config.** One command settles
all three at once, and belongs in the release routine:

```sh
curl -sI -H "Accept-Encoding: gzip" https://<domain>/app/ticktimer.wasm \
  | grep -i 'content-encoding\|cache-control\|content-length'
curl -s -o /dev/null -w '%{http_code}\n' https://<domain>/app/icons/ticktimer-192.png
```

This is the same shape as the worst bugs elsewhere in this project —
`Version.h` versus `installer/ticktimer.iss`, `-sEXPORTED_RUNTIME_METHODS=ENV`
building cleanly and exporting nothing. In every case **the written intention
was correct and unexecuted**, and only the artefact knew.
`design-addendum-deployment.md` §D.

### The web app shows an update banner for a version it cannot install

**SYMPTOM**
The WebAssembly app at `/app/` displays the "a newer version is available"
banner. Tapping the button opens a GitHub Releases page containing a Windows
installer and an Android APK — nothing a browser can do anything with. The
banner cannot be satisfied, and returns on the next launch.

**CAUSE**
There are **two independent copies of "what version is current"** and nothing
keeps them in step:

- `server/version.json` on the box, which a release bumps (and
  `tools\publish-version.bat` verifies).
- The `.wasm` under `/var/www/ticktimer-app/`, which changes only when someone
  copies `build-wasm\serve\` over it.

The app asks `/version`, compares the answer against its own compiled-in
`TICKTIMER_VERSION_STRING`, and `version::decideBanner` correctly reports that
it is behind — because it *is*. The banner is right; the deployment is stale.
This was live: `/app/` served v30.4.2 for three feature versions while
`version.json` advertised 30.8.1.

**FIX**
Rebuild and redeploy the web app, then confirm from the server side rather
than from the banner:

```sh
tools\build-wasm.bat
scp -r build-wasm/serve/* root@YOUR.SERVER.IP:/var/www/ticktimer-app/
```

```sh
ls -l --time-style=long-iso /var/www/ticktimer-app/ticktimer.wasm
```

The timestamp is the evidence; the banner disappearing is the symptom. Reload
with a hard refresh — the Caddyfile sends `no-cache` for the wasm precisely so
this works.

**PREVENT**
Put the redeploy in the release routine (`docs/GITHUB.md`), not in memory.

This is the same family as `Version.h` versus `installer/ticktimer.iss`: two
places holding one fact, hand-synced. That one was solved by making
`deploy-windows.bat` **hard-fail** on a mismatch, and
`installerVersionMatchesTheHeader()` pins it in the suite. `/app/` has no
equivalent check — the deployed folder is on another machine — so the
protection here is procedural rather than mechanical, and saying so plainly is
better than implying a gate exists. `design-addendum-web.md` §H.

---

### A drag ends by opening the row you just dragged

**SYMPTOM**
Reordering a task or an activity works — the row moves — and then the detail
dialog for that row opens on top of the list.

**CAUSE**
Two things want the same gesture, and both are getting it. A delegate acts on
`QEvent::MouseButtonRelease` in `editorEvent`, with a final "anywhere else on
the row means edit" branch. A view that handles the PRESS itself (to start a
drag from a grip) but then lets the base class handle the release hands that
release straight to the delegate, which cannot tell it apart from a click.

**FIX**
Whichever object claims the press claims the release:

```cpp
void ReorderListView::mouseReleaseEvent(QMouseEvent* event)
{
    if (!m_pressedId.isEmpty()) { m_pressedId.clear(); event->accept(); return; }
    QListView::mouseReleaseEvent(event);
}
```

and, belt and braces, have the delegate return `true` for a hit inside the
grip rect — a delegate is a reusable component and nothing stops it being
handed to a plain `QListView` someday, where no view is guarding it.

**PREVENT**
When a view and its delegate divide one row between them, divide it by RECT
and state the rect in one place. `reorder::kGripWidth` is read by the view
(to decide whether a press started in the handle) and by both delegates (to
draw it and to shift the row right), so the band you see and the band that
works cannot drift apart. This is the same rule a delegate's single
`geometryFor()` already enforces *within* a row.

---

### A hand-rolled drop always lands in the same place

**SYMPTOM**
Dragging a row drops it correctly the first time and then always at that same
position, no matter where the finger or cursor lets go.

**CAUSE**
`dropIndicatorPosition()` looks like a query about the current drag. It is
not — it returns a value that `QAbstractItemView::dragMoveEvent` *stores*. A
`dragMoveEvent` override that does not chain to the base never updates it, so
it holds whatever the last drag left behind.

**FIX**
Compute the insertion point from geometry, which is two lines and cannot go
stale:

```cpp
const QModelIndex index = indexAt(pos);
const QRect r = visualRect(index);
const bool before = pos.y() < r.center().y();
```

**PREVENT**
This is the general Qt hazard of protected accessors on item views: several
of them report state the base class's event handlers maintain, so overriding
a handler quietly disables the accessor. If you are not calling the base,
assume nothing it normally sets is set.

---

### A recurring activity says "in use (13)" and "Not on the calendar yet."

**SYMPTOM**
An activity's row shows the pill **"in use (13)"** while its detail dialog says
**"Not on the calendar yet."** — one inch apart, flatly contradicting each
other. More generally: recurrence rules, or any other recently-added field,
have silently vanished from the planner. No error, no crash, nothing in a log.

**CAUSE**
An OLDER TickTimer opened the file. `data-<user>.json` had been written by v31
at format 16; the v30.8.1 copy still installed in the Start Menu — which
predates Schedules entirely — loaded it, ignored the keys it had never heard
of, and saved it back at format 14. That destroyed all 5 `schedules` and the
`scheduleId` on 73 events. The occurrences survived as ordinary blocks, so
"in use (13)" was true; the rule that made them was gone, so "Not on the
calendar yet." was also true.

The house rule "**JSON persistence grows additively only**" is entirely about
*new code reading old files*, and in that direction it works. Run it backwards
and the same tolerance is lethal: a key the loader does not recognise is not an
error, it is silence — so a new file loads *lossily* and the next autosave
writes the wreckage back. **A tolerant reader must not also be a confident
writer.**

**FIX**
The data is usually recoverable, because `base-data-<user>.json` (the sync
base) is a full planner written at the previous format. Close the app, then
copy the `schedules` array and the per-event `scheduleId` values back out of
the base and into the planner, matching events by `id`. Check both files' final
`"version"` line first — the base is the good one when its number is higher.

Do **not** repair it by re-creating the rule in the UI: `syncSchedules` dedupes
on `scheduleId@date`, and blocks orphaned this way have no `scheduleId`, so the
rule cannot see them. Since v31.3 relaxed the guard from `isFree` to
`hasRoomFor` (three blocks per slot), it will happily stack a second identical
block onto every date instead of adopting the existing ones.

**PREVENT**
Two halves, and both are needed.

*In code (v31, `design-addendum-format-floor.md`):* `JsonStore::kFormatVersion`
is the version this binary writes **and** the highest it will read.
`applyJsonObject` refuses a document above it — one guard covering the file, a
sync pull and a Compare peer — `load()` returns `LoadResult::TooNew` instead of
a `false` the caller would have answered with `seedDefaults()`, and the store
latches read-only so `save()` cannot replace a file it could not understand.

*At release time:* the guard is **forward-only**. It cannot be given to a
binary that has already shipped, so nothing protects you from an older copy
still installed. A format bump is the one change that makes old installed
builds destructive rather than merely stale — replace every copy on every
machine as part of shipping it, not later.

### `drawEllipse` will not compile with a fractional radius

**SYMPTOM**

```
error: call of overloaded 'drawEllipse(QPoint, double, double)' is ambiguous
note: candidate 1: void QPainter::drawEllipse(const QPoint&, int, int)
note: candidate 2: void QPainter::drawEllipse(const QPointF&, qreal, qreal)
```

**CAUSE**
`QPoint` prefers the integer overload; `1.5` prefers the `qreal` one. Neither
conversion sequence is better than the other, so the call is ambiguous —
nothing is wrong with the arguments individually.

**FIX**
`QPointF(x, y)` when the radii are fractional. (Or integer radii, if the mark
is large enough not to need the half-pixel.)

**PREVENT**
Two-overload ambiguity errors in Qt are almost always an int/qreal pair with
the point type pulling one way and a literal pulling the other. Read which
two candidates it names before reading the arguments — the message tells you
the axis of the problem in its first two lines.

---

### A drag works on the desktop and does nothing on the phone

**SYMPTOM**
A drag handle reorders a list perfectly with a mouse. On Android the same
gesture scrolls the page instead — usually. Occasionally it works, which
makes it look flaky rather than absent.

**CAUSE**
`QScroller` is grabbed on the enclosing `QScrollArea`'s viewport, and its
flick gesture is recognised through `QGestureManager`, which filters events
in `QApplication::notify` — *before* the target widget's `event()` or
`viewportEvent()` runs. The child receives the press and the release; every
move in between is consumed as a pan. The occasional success is the case
where the page was already at a scroll limit, so the scroller declined and
the moves fell through.

**WHAT DOES NOT FIX IT**
`viewport()->setAttribute(Qt::WA_AcceptTouchEvents, true)` plus accepting
`TouchBegin`. The rule it relies on — an accepted touch sequence is not
offered to ancestors — is real, and it is still too late: the recogniser
upstream has already seen the event. Verified on a device; the desktop suite
stayed green throughout, because `QTouchEvent` cannot be forged from a test.

**FIX**
Give the capability a second door instead of fighting for the gesture. In
this codebase that means the row's long-press context menu (Move up / Move
down), and the drag handle is not drawn at all on a compact screen —
`reorder::gripWidth()` returns 0 there, which also returns its width to the
content.

**PREVENT**
Treat "press and move" on a touchscreen as already allocated. `CategoryTree`
reached the same conclusion in v30.7 when its drag made the life-areas rail
unscrollable, and responsive §3.31 reached it for the agenda's edge-resize.
One organiser per input device.

---

### A clipped label is stuck to a dialog's top-left corner

**SYMPTOM**
A dialog shows a fragment of text — a truncated sentence from somewhere else
in the same dialog — pinned over its top-left, on top of the real content,
for as long as the dialog is open.

**CAUSE**
Two Qt facts meeting. Taking a widget out of a **layout** does not take it out
of the widget **tree**: it keeps its parent, so it keeps painting, and with
nothing positioning it any more it paints at (0,0). Normally the next trip
through the event loop deletes it — except `deleteLater()` posts a
DeferredDelete that Qt only processes **at the event-loop level that posted
it**. A rebuild that runs before `dialog.exec()` posts at the outer level;
`exec()` opens a nested one; the deletion waits for a loop that will not run
again until the dialog is gone.

**FIX**

```cpp
const auto discard = [](QWidget* w) { w->hide(); w->deleteLater(); };
```

**PREVENT**
`deleteLater()` alone is only safe where the code reliably returns to the
loop that posted it — which is true of a page rebuilding on `changed()` and
false of anything constructing a modal. If a rebuild can run on the way into
`exec()`, hide as you discard.

---

### A small box appears before a word on the phone, and only on the phone

**SYMPTOM**
A chip or label that reads "⟳ Weekly" on the desktop reads "▯ Weekly" on
Android — a hollow rectangle, then the word.

**CAUSE**
The box is Unicode's "no glyph for this codepoint" tofu. Android's default
font covers far less than a desktop font, and the character was chosen by
how it looked in an editor rather than from what the app had already been
seen to draw. U+27F3 (⟳) is one of these; it was drawn on every repeat chip
from v19.10 and rendered as a box on every phone for eleven versions,
because the chip had never been read on a device. U+2610 (☐) is another: it
stood before every task in the block picker until 31.3.0 was read on the
phone, and the row now says "task" in words.

**FIX**
Drop the glyph, or swap it for one this app has been SEEN to render — ▼
U+25BC, ▲ U+25B2, × U+00D7, ≡ U+2261. Put the answer in one function so the
next surface cannot reintroduce it (`repeatChip()` in `Task.h`).

**PREVENT**
Two habits. First, never introduce a codepoint the app does not already draw
somewhere that a phone has rendered. Second, remember that this class of bug
is invisible to every test and to every desktop run — the only instrument is
a screenshot from the device, which is the same conclusion the touch-gesture
work reached from the other direction.

---

### A double-tap or two-finger tap does nothing on the phone, and every test passes

**SYMPTOM**
On the Galaxy S21 a double-tap on a calendar block opened the block instead
of its menu, a two-finger tap did nothing, and a half-second hold did not lift
the block. The desktop suite, including tests that replay the exact event
sequence Qt documents for a double-tap, stayed green.

**CAUSE**
The gestures were built on the mouse events Qt synthesises from a finger. The
phone's own log (temporary `qInfo` lines read with `adb logcat`) showed:
- the second tap's `TouchBegin` arrived ~140 ms after the first, and **no
  synthesised mouse press followed it**;
- every `TouchBegin` had ONE point — the second finger joins in a later
  `TouchUpdate`, which a widget that ignored the begin never receives;
- the hold most likely cancelled itself: lifting releases the page's
  `QScroller`, which gives up the mouse grab, and the widget's
  `UngrabMouse` handler read that as "this became a scroll".

**FIX**
On a phone `AgendaWidget` accepts every touch (`WA_AcceptTouchEvents`,
`TouchBegin` accepted) and drives its gestures from the touch events, through
`touchPressed` / `touchMoved` / `touchReleased` / `touchCancelled` — the same
functions the mouse-route tests call. `UngrabMouse` no longer cancels anything
on a touch-reading widget; a scroll is recognised by travel, `TouchCancel`,
and `QScroller::state()`. Each finger's landing point is recorded by id,
because `pressPosition()` is not reliable for a finger that joins late (the
QTest helper even reports a stationary finger at (0,0)). Scrolling kept
working, because the scroller sees the touches in `QApplication::notify`
before the widget does. Confirmed by hand on the device.

**PREVENT**
When a gesture fails only on the device, log what the device delivers before
choosing a fix — here, three guesses in a row were wrong. And do not build a
multi-touch gesture on synthesised mouse events: the imitation has no second
finger to carry. Tests can send real touch sequences
(`QTest::createTouchDevice`, `QTest::touchEvent`), including a second finger
that joins late.

### The on-screen keyboard covers the field you are typing into, on an iPhone

**SYMPTOM**
In the web app on an iPhone, tapping a text field low on the screen (first
seen on the login's server address) opens the keyboard over the field. You
type blind. The same screen on Android is fine, and every test is green.

**CAUSE**
iOS Safari does not shorten the page when its keyboard opens. It shrinks only
the *visual* viewport and draws the keys over the bottom of a full-height
page. Qt for WebAssembly (6.11) sizes its screen from the container element's
CSS box (`QWasmScreen::updateQScreenSize`), which did not change, so Qt
believed the whole screen was still available. Two things in the app made it
worse. The dialog fitter ran once, at show, so an open dialog never tracked a
smaller room. And the login form was spread down the full height because its
layout had no stretch.

A trap inside the fix: Qt 6.11 does **not** re-measure when the container is
resized. It defines a `ResizeObserver` and never installs it. It re-measures
only from its own `window` resize and `visualViewport` resize listeners.
Setting the box's height from anywhere else changes the DOM and leaves Qt's
screen as it was (measured in headless Chrome: the box shrank to 330px, the
dialog stayed at 661px).

**FIX**
`web/index.html` sizes `#screen` to `visualViewport.height` (and follows
`offsetTop`) in a `visualViewport` resize listener added **before** `qtLoad`.
The DOM calls listeners in the order they were added, so the box is resized
when Qt's listener measures it. The dialog fitter re-fits open dialogs on
`QScreen::availableGeometryChanged`, and `installCompactFocusKeeper` scrolls
the focused widget into view in its `QScrollArea`. Separately, the web build
now passes `TICKTIMER_SERVER=location.origin`, so the login has no address
field at all.

**PREVENT**
To reproduce without a phone, override the viewport height and fire the real
event, so the listener order is the same as on the device:
`Object.defineProperty(visualViewport, 'height', {configurable: true, get: () => 330}); visualViewport.dispatchEvent(new Event('resize'))`.
Setting the height directly proves nothing, because Qt is not listening there.
After a Qt upgrade, check whether Qt still re-measures only from its own
listeners.

### Tapping × on the web app's login screen closes the whole app

**SYMPTOM**
The web build's login window has a grey title bar reading "TickTimer" with
maximise and × buttons. Tapping × replaces the app with "TickTimer closed".

**CAUSE**
Qt for WebAssembly draws its own window frame (title bar, close button) on
every top-level window that is not frameless. Android draws none, so the
phone shell was never designed with one in mind. On the login gate, × rejects
the dialog, `main()` returns, and the tab is left with nothing to run.

**FIX**
A full-screen fitted dialog is frameless: `fitToRoom` in
`ResponsiveWatcher.cpp` sets `Qt::FramelessWindowHint` on the dialog's
**QWindow**. It is not set with `QWidget::setWindowFlags()`, because that call
goes through `setParent()`, which marks an already-created window uncreated
and hidden, and the fit runs after show. On WebAssembly the QWindow change is
a CSS class; on Android it does nothing.

**PREVENT**
When the web build shows a surface for the first time, look for chrome that
Qt draws there but no other platform draws.

### The web app's main window is wider than the phone, and the day view is cut off on the right

**SYMPTOM**
After logging in on an iPhone, the day view's "Nothing planned yet" caption
is cut mid-word at the right edge, the `›` day button is off screen, and
nothing scrolls sideways. The probe (`?probe`) says the layout is compact.

**CAUSE**
A loop. The window is born at screen width, but its pages are laid out in
Expanded before the watcher's first dispatch, so the window is clamped UP to
that layout's 677px minimum (Qt never clamps a top-level window back down).
The watcher then classified the page stack's 677px as Medium, in which the
pages keep a minimum above the screen, so the window could never shrink and
the mode could never fall to Compact. Every input the loop read was one it
had produced. Logged with temporary `qInfo` lines in the web build.

**FIX**
`ResponsiveWatcher::reclassify()` judges the width a person can reach:
`responsive::reachableWidth()` caps the container's width at the screen's on
a compact device. `modeFor(390)` is Compact, the pages shrink, and
`refitToScreen()` grants the screen width.

**PREVENT**
When a phone layout is stuck wide, log the window's `size()`, its
`minimumSizeHint()`, and the mode together. The pair "size above minimum,
mode above Compact" is this loop.

### A page fits when shown and is over budget when it is not — the stale hidden page

**SYMPTOM**
The width gate reports a page over the phone budget (UpcomingPage at 385px)
and names a row whose items add up to far less (four chips at 210px reported
as 339). Showing the page and measuring again gives the smaller number.

**CAUSE**
Qt does not re-lay-out a hidden widget: `QWidget::updateGeometry()` skips a
hidden widget's parent, and `QLayout::widgetEvent()` ignores a
`LayoutRequest` for a widget that is not visible. A page built under the
desktop stylesheet, hidden behind the current page, then told it is Compact
keeps its desktop minimums cached in every nested layout — and
`QStackedWidget::minimumSizeHint()` is the maximum over all pages, hidden or
not. That stale figure is what the window is clamped to. On a 375px iPhone
it is the whole clip.

**FIX**
After each mode delivery, `ResponsiveWatcher::deliver()` walks its subtree
and calls `layout()->invalidate()` then `layout()->activate()` on every
hidden widget with a layout (`relayoutHidden`). `activate()` recomputes
nested layouts and does not check visibility; `invalidate()` first is what
stops it returning early. It runs after the `modeChanged` handlers, because
one of them swaps the stylesheet.

**PREVENT**
Any number read from a hidden widget's layout may be stale. Before trusting
one, invalidate and activate — or show the widget. The gate now names the
widest widgets with both `minimumSizeHint` and `sizeHint`, so a row that is
wider than its parts is visible in the failure text.

### The iPhone web app has no way back — a full-screen dialog with no exit

**SYMPTOM**
On the iPhone (home-screen web app), tapping a planned block, or opening Sync,
Share or Compare, shows a dialog that fills the screen with no title bar and no
button that closes it. There is no Back key. The only way out is to close the
app. BACKLOG B10, found at 31.2.0; it is why testing that build stalled.

**CAUSE**
Three things stacked. (1) On the web, full-screen dialogs are made frameless
on purpose — Qt for WebAssembly draws its own title bar with a × that EXITS
the app (see "Tapping × on the web app's login screen closes the whole app").
(2) Four dialogs had no Close/Done of their own; they relied on Esc, the
window ×, or Android's Back key, none of which an iPhone has. (3) Even a
browser Back could do nothing: every dialog ran under `QDialog::exec()`, a
NESTED event loop with no handle anywhere that could reach the dialog from
outside it.

**FIX**
UX-3, slice 1 (`design-addendum-ux-simplification.md`). ONE Back stack,
`NavStack` (`include/NavStack.h`): a stack of closers. Every dialog registers
from the app-wide dialog fitter on its Show event (`ResponsiveWatcher.cpp`),
every `SlidePanel` registers in `open()`, a page pushed with
`MainWindow::pushPage()` registers a return-to-origin closer. Three doors call
`NavStack::app().back()`: the phone header's ‹ chevron, Android's `Key_Back`
(the same app-wide filter), and the web build's `popstate` through
`WebNav.cpp` + `web/index.html`. `EventDialog` got a Done button, Sync/Share/
Compare a Close. And every `exec()` became `open()` plus signals — dialogs,
input and colour dialogs, message boxes, context menus (`popup()`), and
`main()`'s login gate.

**PREVENT**
- A new dialog gets a visible Close/Cancel (leading) or Done (trailing). It
  registers with NavStack by itself; nothing to call.
- Nothing calls `exec()`. `grep -rn "exec()" src/ | grep -v "app.exec"` must
  match comments only. A dialog is `new`ed, parented to a widget that outlives
  it, marked `Qt::WA_DeleteOnClose`, and `open()`ed; the answer arrives
  through `accepted()` / `finished(int)` / `textValueSelected` /
  `colorSelected`. A lambda stored past the function's return must capture by
  value (a `QPointer`, a `std::shared_ptr`), never `[&]` a local.
- On the web, a history entry must be pushed INSIDE the tap that opened the
  surface — see the next entry.

---

### The iPhone's edge swipe skips the history entry you pushed, and `popstate` never fires

**SYMPTOM**
On an iPhone, `history.pushState()` ran (you can see `history.length` grow),
but an edge swipe jumps past the entry — or out of the app — and the
`popstate` listener is never called for it. Desktop browsers behave.

**CAUSE**
Since iOS/Safari 16, WebKit flags a history entry created WITHOUT user
activation and skips it on Back (WebKit bug 248303; deliberate, matching
Blink). Qt's wasm plugin delivers a pointer event synchronously inside the DOM
handler, so a push made from the slot that opened the surface is inside the
activation; a push deferred to a `QTimer`, to `changed()`, or to a
`deleteLater`-driven rebuild happens outside it and is silently dropped.

**FIX**
`NavStack` notifies its observer synchronously inside `push()`, and
`WebNav.cpp` mirrors that depth into history with `EM_ASM` in the same call
stack. Dialogs push from their Show event (inside `open()`), drawers from
`open()`, pages from `pushPage()` — all called directly from the click or tap.

**PREVENT**
Never push history from a timer or a deferred slot. If a surface must open
later, push the entry when the USER acts and reconcile depth afterwards
(`ticktimer_back_to` returns the depth that is still open so the page can
re-mirror). Watch stack depth beside `history.length` on the probe HUD
(slice 2) when something feels one step off.

### The WebAssembly build fails at configure: `file failed to open for reading … /.emscripten`

**SYMPTOM**
```
CMake Error at C:/Qt/6.11.1/wasm_asyncify/lib/cmake/Qt6/QtPublicWasmToolchainHelpers.cmake:12 (file):
  file failed to open for reading (No such file or directory):
    /.emscripten
```
followed by `ninja: error: rebuilding 'build.ninja': subcommand failed`, from
`tools\build-wasm.bat`.

**CAUSE**
Qt's toolchain helper reads `$ENV{EMSDK}/.emscripten` to learn where
Emscripten lives. `EMSDK` was empty, so it looked at the drive root. The
script does `call C:\emsdk\emsdk_env.bat`, which sets `EMSDK` in a cmd
session that was started from a cmd prompt - but when the script is launched
from another shell (Git Bash's `cmd //c`, a CI step, an editor's terminal) the
variable did not survive into the `cmake --regenerate-during-build` that ninja
spawns. Seen 2026-11-09; the same script had built fine from a plain cmd
prompt in September.

**FIX**
Set it yourself for the call: `EMSDK=C:/emsdk tools\build-wasm.bat` from
Git Bash, or `set EMSDK=C:\emsdk` before running it from cmd. The build
then configures and completes.

**PREVENT**
Treat `EMSDK` as an input of the build, not something the script conjures:
if the first line of the configure output is not "Using Qt kit", check
`echo %EMSDK%` before anything else. (A future `build-wasm.bat` could set it
explicitly from the path it already checks for `emsdk_env.bat`.)

### The Android build fails inside the NDK's libc++ headers: `unknown type name '_LIBCPP_BEGIN_NAMESPACE_STD'`, `no template named 'add_const'`

**SYMPTOM**
Only the Android (NDK clang) build fails, on the first file compiled, deep in
`sysroot/usr/include/c++/v1/__type_traits/add_const.h`:
```
error: unknown type name '_LIBCPP_BEGIN_NAMESPACE_STD'
error: no template named 'add_const'
error: unknown type name '_LIBCPP_END_NAMESPACE_STD'
```
The `In file included from` chain shows `c++/v1/__config:458` including
**`C:/.../TickTimer/include/features.h`** - one of OUR headers, lower-cased.
The desktop build of the same tree is green. (2026-11-09, slice 3.)

**CAUSE**
libc++'s `<__config>` does `#include <features.h>`, bionic's C header. The
project passes `include/` with `-I`, Windows resolves file names without
regard to case, and the project had just gained `include/Features.h`. The
compiler found ours first, bionic's never ran, the `_LIBCPP_*` macros were
never defined, and every standard header after that failed to parse. Nothing
about this is visible on MinGW, whose libstdc++ never includes `features.h`.

**FIX**
Rename the header (`FeatureRegistry.h`) and every include of it. The
namespace (`features::`) is not the problem; the FILE NAME is.

**PREVENT**
Before naming a header, check it against the C library and POSIX header
names the platforms use - `features.h`, `limits.h`, `memory.h`, `time.h`,
`signal.h`, `error.h`, `link.h`, `regex.h`, `string.h`, `thread.h`, `math.h`,
`assert.h` - case-insensitively, because the case-sensitive platform is not
the one you build on. (The sibling rule for namespaces - `sync`, `link`,
`index`, `time` - is already in `CLAUDE.md`; this is the same collision one
level up, at the preprocessor.)

---

### Pinch to zoom does nothing on the phone, and every test passes

**SYMPTOM**
Two fingers on the week view, spread apart: nothing zooms. Sometimes a
block lifts under one finger instead. All suites green; an emulated pinch
in a desktop browser works.

**CAUSE**
The fingers rest before they spread. In the week view each finger lands on
its own column, and Qt gives each column only its own finger, so each
column timed an ordinary one-finger hold (500 ms lifts a block, 450 ms
plans a free slot). The hold fired, and `CalendarPinch` refuses to zoom
while a block is carried. The tests, and the emulated touch, spread the
fingers in the same instant they landed, so no hold ever had time to fire.

**FIX**
`design-addendum-week-touch.md` PZ-5: from the moment the second finger
lands, `CalendarPinch` sets `setTwoFingersOnCalendar(true)` on every grid
(no hold, no tap from a lone finger) and releases the page's flick; both
are undone when fewer than two fingers remain.

**PREVENT**
A gesture test must include the hand's PAUSES, not only its path: land,
rest longer than every timer the widgets run, then move in small steps
(`aPinchStillWorksAfterTheFingersRest`). And when a gesture fails only on
the device, read its log first: `adb logcat -d | findstr ticktimer.pinch`
prints "two fingers down", "pinch begins", "pinch ends" or the reason for
a refusal.

---

### The length pills in the block picker read "1m 2m 3m 4m"

**SYMPTOM**
In 31.3.0 the four shortcut pills under the hours read 1m, 2m, 3m, 4m. They
still set 30 minutes, 1 hour, 1 hour 30 and 2 hours.

**CAUSE**
`durationLabel(int)` took a count of half-hour rows until a block could be
7h15 long; then it took minutes (EM-3). The picker went on passing the
count. Both are `int`, so nothing refused it, and no test read the labels.

**FIX**
`buildDurationPills` passes `slotCount * plan::kSlotMinutes`.

**PREVENT**
When a function's unit changes, rename the function, so every caller stops
compiling and is looked at. `theDesktopPickerNamesItsPillsAndKeepsItsFullList`
reads the four labels.

---

### A bottom sheet on the phone has no background: the page shows through it

**SYMPTOM**
The plan pop-up's buttons and text float over the calendar. The sheet has
the right size and place, and nothing behind its controls.

**CAUSE**
The sheet is a translucent window, for its rounded top corners.
`WA_TranslucentBackground` also sets `WA_NoSystemBackground`. A style
sheet's `background` on a top-level widget is painted in the
system-background pass, so with that attribute it is never painted. A
picture taken with `QWidget::grab()` hides the fault, because `grab()`
fills the picture before it renders.

**FIX**
Paint the background yourself. `BottomSheetPainter` (`Widgets.h`) is an
event filter on the dialog's `Paint` event; `makeBottomSheet()` installs it.

**PREVENT**
A window with `WA_TranslucentBackground` is looked at on a device, or with
the real platform plugin, before it is called done. `QA_CHECKLIST.md`
section 9 has the line.

---

### On the phone, Back does nothing while a pop-up is open

**SYMPTOM**
A bottom sheet is open. The page above it is tapped, and nothing happens, as
it should. After that the Back key does not close the sheet. A tap inside the
sheet makes Back work again.

**CAUSE**
On Android the tap gives the page's *window* the focus, although the sheet is
modal. Qt does not deliver a key to a window that a modal one blocks. The key
is dropped before any widget or event filter sees it, so the one Back door in
`CompactDialogFitter` is never asked.

**FIX**
`returnFocusToPopup()` (`ResponsiveWatcher.cpp`) listens to
`QGuiApplication::focusWindowChanged`. When a window behind the modal pop-up
gets the focus, it activates the pop-up again, queued.

**PREVENT**
`aPopUpShadesThePageBehindItAndTakesTheShadeAway` gives the page's window the
focus, checks that it had it, and checks that the sheet took it back.
`QA_CHECKLIST.md` section 10 has the line for a finger.

---

### On the phone, the app closes when a pop-up is opened from a text field

**SYMPTOM**
Text is typed in the plan sheet, then All is tapped with the keyboard still
open. The app closes and Android offers to clear its cache. `adb logcat -b
crash` says "Failed to acquire deadlock protector for
QAndroidPlatformOpenGLWindow::eglSurface()", and the line before it in the
main log says "while already locked by QAndroidInputContext::runOnQtThread()".

**CAUSE**
The tap closes the keyboard, and Android's main thread asks Qt about the text
and waits. In the same moment Qt opens the new window and needs that thread to
give it a surface. Each waits for the other. Qt detects this and aborts. A
short tap meets it every time, a slow one can miss it.

**FIX**
`responsive::openAfterKeyboard()` hides the keyboard, waits until its signal
says closed and 250 ms more, then opens. It gives up waiting after a second.

**PREVENT**
`allWaitsForTheKeyboardToClose` pins the wait. The abort itself is only seen
on a device. Every dialog uses this function, and a menu uses
`afterKeyboard()`. A drop-down list or a date's calendar opens inside its own
press, so `PressAfterKeyboard` holds that press back and gives it again (A41).

---

### On the phone, the keyboard hides what is under the typing line

**SYMPTOM**
The plan sheet's matches are hidden while typing, although the test that
shrinks the screen passes.

**CAUSE**
The manifest gave no `android:windowSoftInputMode`, and the window ran with
`adjust=pan` (`adb shell dumpsys window`). Android then slides the window up
and keeps its size. The app is told nothing, so it refits nothing.

**FIX**
`android:windowSoftInputMode="adjustResize"` on the activity.

**PREVENT**
No offscreen test can see it: the test gives the app the smaller room that the
phone did not. `QA_CHECKLIST.md` section 9 has the line for the device.
---

### On the phone, Back with a drop-down list open closes the whole app

**SYMPTOM**
A task's details are open, and in them the Repeat list. Back is pressed. The
app is gone. There is no crash: the log says "main() returned 0", and Android
gives the reason EXIT_SELF.

**CAUSE**
Two faults, one after the other. Back's press went to the list, and the filter
in `CompactDialogFitter` asked `NavStack` what to close. Lists are not in that
stack, so it closed the form under the list. Then the release came.
`QGuiApplicationPrivate::processKeyEvent` (Qt 6.11.1) returns early when an
open list took the press, before it sets `backKeyPressAccepted`. So the release
looked like a Back that nobody wanted, and Qt sent a close to the window in
front. That was now the main window.

**FIX**
On a phone the filter closes `QApplication::activePopupWidget()` first and
leaves the form alone. It also takes the release that follows any press it took.

**PREVENT**
`backClosesAnOpenListAndNotTheFormUnderIt` pins both halves. The quit itself is
in code that Qt compiles for Android alone, so `QA_CHECKLIST.md` has a line for
the device (A43).
