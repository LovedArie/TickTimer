# Manual QA — TickTimer

*The living checklist. **Part 1 is permanent** and is re-ticked before every
release. **Part 2 is rewritten each release** and deleted once that release
ships — it covers only the surface that is new, because that is the only part
where the automated suites have nothing to say.*

*This replaces `QA_CHECKLIST_v28.3.md`, `_v29.2.md` and `_v30.0.md`, which were
three single-use scripts for three particular slices. Everything in Part 1 was
mined out of them; their release-specific halves are in git history.*

**Ticking:** copy the file, or just tick in place and `git checkout` it
afterwards. Tick as you go, top to bottom — each step sets up the next.

When something is off, note **where + what you expected + what you saw** (a
screenshot if it is a looks thing), and put a one-line entry in
`docs/BACKLOG.md` under Bugs. The checklist is not the bug list.

---

# Part 1 — The standing pass *(every release)*

## A. Launch the build you just made

- [ ] **Build it.** `tools\deploy-windows.bat` — or Qt Creator, server first,
      then the app.
      - **Neither of those touches the installed copy.** If you normally open
        TickTimer from the Start Menu, that is
        `%LOCALAPPDATA%\Programs\TickTimer\ticktimer.exe`, and it is still
        whatever you last installed. Run `installer\ticktimer.iss` through Inno
        Setup, or launch `dist\TickTimer\ticktimer.exe` directly.
- [ ] **Read the stamp before you believe anything.** *Settings → About* must show
      the version you just built.
      - **The tests do not save you here.** On 2026-08-21 all six suites were
        green against a `build-release` whose two exes still stamped **30.4.4**:
        the bump was committed without a re-configure, so the binaries lagged
        their own sources by one release — and the release they lagged by was
        the data-loss fix. `test_domain::installerVersionMatchesTheHeader`
        guards that seam, and a *stale* `test_domain.exe` disarms it silently,
        because it compares a version compiled INTO itself against
        `ticktimer.iss` read off disk: two old numbers agree. **Build, then read
        the stamp. Never read a green run as proof of which exe ran.**
- [ ] **Run the suites once.** `tools\run-tests.bat`, **from PowerShell or the
      Qt prompt — not Git Bash**, where the output vanishes.
      - Expect all six green. If not, stop and keep `test-results.txt`.

## B. Protect the real data first

- [ ] Close the app and copy `data-<you>.json` somewhere safe, from
      `%APPDATA%\TickTimer\TickTimer\`.
- [ ] **Mind the double folder, and check the file before you trust it.** The
      live planner is nested one level deeper than looks right —
      `TickTimer\TickTimer\`, not `TickTimer\`. v22.7 gave the app an
      organization name, which silently moved `QStandardPaths::AppDataLocation`
      down a level, and `JsonStore::migrateLegacyData` **copies** rather than
      moves. So the parent folder still holds a same-named `data-<you>.json`
      frozen at the moment of that migration.
      - The only way to tell them apart is the `"version"` line near the end of
        the file. **If it is not the current format number, you have the decoy**
        and every read you do will lie to you. (A QA pass has already been lost
        to this once — `SESSION_NOTES.md`, "the checklist pointed at a decoy
        planner".)

## C. First launch after an upgrade

- [ ] App starts, no errors, About shows the new version.
- [ ] Every category, task, event, activity and history entry is present and
      unchanged — an older file is upgraded silently, never migrated by hand.
- [ ] Close and reopen: still all there (the upgraded file re-loads).

## D. Persistence, sync and the installer

- [ ] Full restart — everything the release touched is still there.
- [ ] Sync between two devices: the new fields travel intact.
- [ ] **Sync merges before it asks.** Edit the same row on both sides, sync, and
      confirm you are asked exactly once about exactly that row — not about
      everything, and with no deletion resurrected.
- [ ] Build the installer, install it, run the installed copy: right version,
      your data present, spot-check the release's new surface *there* too.

## E. Two accounts

- [ ] Log out, log in as a different account (register a throwaway if needed).
      - ✅ Per-user files appear side by side in `%APPDATA%\TickTimer\TickTimer\`
        — `data-<other>.json`, `memory-<other>.md`, `base-data-<other>.json`.
      - ✅ Settings → Memory is empty for the new account.
      - ✅ Log back in as yourself: your entries are exactly as you left them.
      - ❌ If the second account can see the first one's data or memory, stop
        and report — every per-user path is derived from the username the same
        way, so one leaking means all of them do.

## F. The phones *(whenever the release touches shared UI)*

- [ ] The Android APK's stamp matches, checked **before** signing:
      `aapt2 dump badging <apk> | grep versionName`.
- [ ] No page pans sideways on a phone: `horizontalScrollBar()->maximum() == 0`,
      not a size hint — a `QScrollArea` voids its page's width budget.
- [ ] Every glyph the release added actually draws on the device. U+27F3 (⟳)
      drew as tofu on Android for twelve versions across six surfaces because
      nobody had looked at a phone. Reuse a codepoint the app already draws.
- [ ] `/app/` (the WebAssembly build) has been redeployed, not just
      `server/version.json`. Nothing hard-fails on this seam.
- [ ] **Features: off means gone** (UX-1). In Settings → Features switch off
      Pomodoro, the AI assistant and Special days, OK: no tab, no rail
      button, no door from Upcoming or the menu; the capture hint no longer
      offers Ask AI. Switch off the Needs-a-block card: the glance numbers
      show at once with no review gate. Switch everything back on: all of
      it returns, data intact.
- [ ] **Sign out** (Settings → About): TickTimer closes; the next launch
      shows the login form, not the remembered device.
- [ ] **One tap to track** (UX-4): with a block planned for right now, the
      Now card above the day says "Now" and Start; one tap and the block
      is Focusing; the card says Stop. Leave the calendar: the green pill
      below the pages shows the state, the block and the clock on every
      page; tapping it returns to the block. Stop from the pill ends it.
- [ ] **The Pomodoro survives a suspension** (phones): start a 25-minute
      focus, lock the phone for five minutes, unlock: the clock reads about
      20:00, not 25:00.
- [ ] **Back closes exactly the top thing, on both phones** (UX-3): open a
      block, Sync, Share, Compare, the Glance drawer, and Special days from
      Upcoming. Android's Back gesture and the header's ‹ each close one
      level; on the iPhone the edge swipe does the same and never leaves the
      app. Every dialog has its own Done/Close too.
- [ ] On the iPhone, after each open and close the probe HUD's stack depth
      and `history.length` agree (once slice 2 lands); until then, note any
      swipe that skips a level — that is a `pushState` made outside a tap.

## G. Leave no debug state behind

- [ ] `Ctrl+Shift+D` → **Back to real time**, and untick **All providers down
      this run**.
      - A debug state that survives a restart is a support ticket.

## H. The judgment pass *(nothing but your taste)*

The whole reason a manual pass exists — no test can answer these.

- [ ] Does the new thing feel *cheap* to use? (Can you do it without thinking?)
- [ ] Is the new state obviously distinguishable from the old one at a glance?
- [ ] Does it help you triage, or add noise?
- [ ] **Anything you kept reaching for that isn't there?** Write those down —
      one line each in `docs/BACKLOG.md`. This question has produced more of
      this app's good features than any other line in any document here.

---

# Part 2 — This release *(31.2.0 — move & swap, the now-line, the Undo bar, the wheel guard; and the v31 arcs it shipped on: schedules, overlaps, archiving, ordering)*

*Four addenda shipped in this arc and none of them has had a real-data pass.
Rewrite this whole part for the next release.*

## 1. Schedules — the Activity grew up *(`design-addendum-schedules.md`)*

- [ ] Rename an activity; add a description. Both survive a restart.
- [ ] Give an activity a date and a reminder; it appears where the addendum
      says it should and nowhere else.
- [ ] A schedule that repeats stops repeating when it should — check the day
      *after* the last occurrence, which is where off-by-one lives.
- [ ] The repeat chip reads correctly and carries **no glyph** — its text comes
      from `repeatChip()` in `Task.h`, the single place it is allowed to live.

## 2. Up to three blocks in one slot *(`design-addendum-overlapping-blocks.md`)*

- [ ] Two rules naming the same day and time both land, and both are **visible
      and distinguishable** in the agenda — the original report was that one
      silently won.
- [ ] A fourth block in the same slot is refused, with a reason you can read.
- [ ] **Free time is not double-counted.** With three concurrent blocks, the
      affordability verdict must not report less free time than one block
      alone would. This is the v31.3 regression the addendum was written
      about: `Affordability` summed block durations on the strength of a
      no-overlap invariant that this feature removed, and it under-reported
      with no error.
- [ ] The four `AgendaWidget` call sites that want "nothing is there" still ask
      `isFree`, and only the capacity question asks `hasRoomFor`.

## 2b. The format floor *(`design-addendum-format-floor.md`)*

The unit tests pin the mechanism; these two are the wiring, which they cannot
reach.

- [ ] Copy your planner aside, edit the copy's final `"version"` to one above
      what this build writes, put it back, and launch. The app must refuse with
      a message naming **both** version numbers and must not open. Restore your
      real file afterwards.
- [ ] Check the file's timestamp after that refusal: it must be **unchanged**.
      A refusal that still rewrites the file is the whole bug, surviving.
- [ ] Then launch normally and confirm the app opens as usual — the floor must
      not fire on an equal or older format.

## 3. Retiring a whole semester *(`design-addendum-folder-archiving.md`)*

- [ ] Archive a folder: its tasks go with it, and the rail no longer shows it.
- [ ] Un-archive it: everything comes back in the state it left in.
- [ ] The delete button on a folder that cannot be deleted now **says why**
      instead of doing nothing. That was the whole second half of the request.

## 4. Ordering by hand *(`design-addendum-manual-ordering.md`)*

- [ ] Click-hold-drag a task into a new position; it stays there after a
      restart **and** after a sync (the order is stored data, not a preference).
- [ ] On the phone: a **hold** starts the drag, and the page does not scroll
      underneath the row while it moves.
- [ ] After a drag ends, the page can still be flicked — an unbalanced
      `ungrabGesture` leaves a page that can never scroll again.
- [ ] Dragging from the grip does not open the row when you let go. The view
      must swallow the release as well as the press; the band is
      `reorder::gripWidth()` and it is 0 on a phone.
- [ ] Two drops in a row land in two different places. `dropIndicatorPosition()`
      is state, not a query — a stale one sends every drop to the last spot.

---

## 5. Move and swap a block, the now-line, the Undo bar, the wheel guard *(31.2.0 — `design-addendum-move-and-swap.md`)*

*The automated suites cover the rules and the signals. What they cannot cover
is a finger on glass and a wheel under a hand, so those are the steps here.*

**Desktop — the drag**

- [ ] Day view: drag a block to a free slot. It lands where you dropped it,
      keeping its length, and the block does not jump its top edge to the
      pointer.
- [ ] Week view: drag a block onto another day. It lands on the day under the
      pointer, not on the day it started from.
- [ ] Drop a block ON another block: they trade start times, each keeping its
      own length.
- [ ] A click that does not move still OPENS the block.
- [ ] Refusals show a red outline and a sentence under the pointer, and nothing
      moves: into the past; onto a slot that already holds three; a block that
      has tracked time; a block being timed right now.

**Desktop — a block whose time has passed (§M.11)**

- [ ] Drag it to a later free time. A copy lands there, and the ORIGINAL stays
      at its old time, faded, with "moved" on its time line.
- [ ] The catch-up card still knows it was missed — it is not silently tidied
      away.
- [ ] The old time's alarm does NOT chime; the new one does.

**Undo (§M.12)**

- [ ] After every move, swap and reschedule, a dark bar appears in the
      bottom-right of the TickTimer WINDOW (not the screen's corner, and not
      the reminders' white card).
- [ ] Undo puts it back. Resize the window: the bar stays in the corner.
- [ ] Left alone it fades after about ten seconds.
- [ ] Two drags in a row: the first bar's Undo does nothing, the second works.
- [ ] An undo that can no longer happen says why in the same bar.

**The red now-line (F19)**

- [ ] Today shows a red line at the current time, in day AND week view; other
      days show none.
- [ ] `Ctrl+Shift+D` → move the fake clock: the line moves with it.

**The wheel guard (B8)**

- [ ] Open a repeating block. Hover the **Repeats** dropdown WITHOUT clicking
      and scroll: the dropdown does not change, the recurrence survives, and
      the dialog scrolls instead. *This is the bug that lost five schedules.*
- [ ] Click the dropdown OPEN and scroll inside the list: still works.
- [ ] Settings, Activity editor, task details: hover dropdowns, number boxes
      and time boxes and scroll. The page scrolls; no value changes.
- [ ] Click INTO a time or number box, then scroll over it: it nudges the
      value, because you asked for it by clicking in.

**The phone — with a real finger (§M.8, as revised in §M.8a)**

*`adb` gestures are not evidence here: a synthesized swipe is not a thumb.
Every line below is a hand on the device.*

- [ ] **FIRST: scroll the calendar**, day view and week view, up and down,
      starting the swipe ON a block and on empty time. The calendar reads
      fingers directly on a phone since §M.8a, so scrolling is the thing most
      at risk. A fling then a tap to stop it must not open a block.
- [ ] **Hold a block half a second**: a faded picture of it lifts under your
      finger. Drag it onto a free slot and let go — it moves there. Drag it
      onto another block — they swap.
- [ ] While you drag, the day does NOT scroll under the block; after you let
      go, the day scrolls normally again. *Check this one twice — a page that
      stops scrolling is the failure this design is most afraid of.*
- [ ] Hold, then let go without moving: nothing happens.
- [ ] A finger that starts moving BEFORE the second is up scrolls the day and
      lifts nothing.
- [ ] Drop somewhere refused (into the past, onto a full slot): the block goes
      back, and the reason appears in the corner bar.
- [ ] **Single tap**: the block opens, a moment later than before (~0.3 s).
- [ ] **Double-tap**: the **Open / Move or swap…** menu — and the block does
      NOT also open.
- [ ] **Two-finger tap**: the same menu. *Best-effort: if it misses, note how
      the two fingers landed. The double-tap is the door that always works.*
- [ ] **Move or swap…** from the menu: banner, outline; ONE tap on a free slot
      places it, a tap on another block swaps, a tap on the outlined block
      cancels, ‹ › reaches another day.
- [ ] The Undo bar appears inside the app, clear of the capture **+** button
      and the bottom bar, and Undo works.

**Recurrence, overnight**

- [ ] Move ONE occurrence of a weekly rule to another day. Next morning (or
      with the debug panel's clock), the date it left is still empty — the rule
      has not re-made it — and the moved one is still where you put it.
- [ ] Edit the rule's time afterwards: the moved occurrence stays put; the
      untouched ones follow the rule.

## 6. Three shells, slice S1 *(`design-addendum-shells.md`)*

*Slice S1 was built and tested on Linux with Qt 6.4. These are the checks
that machine could not make.*

- [x] `tools\run-tests.bat` on Windows with the project's Qt: all six suites
      green, including the two wheel tests Qt 6.4 could not run.
      *Run by the owner 2026-12-10 on `shells-s1` (`80a2e8a`): all green.*
- [ ] Desktop app: starts as before - rail, tray, status bar, the window
      remembers its size.
- [x] Android phone (APK): bottom bar, the big +, no rail. Back closes the top
      surface.
      *Owner, 2026-12-10, Galaxy S21, TickTimer 31.2.0 built from
      `docs/android-install` (contains S3 `b5c0b04`): the bar is at the bottom;
      Back closes the top pop-up first and leaves the app only when nothing
      is open.*
- [ ] iPhone, `/app/`: the phone shell. With `?probe`, the HUD still draws.
- [ ] iPhone, `/app/`: four tabs with words (Today, Calendar, Focus, Tasks);
      the top bar names the page; + is in the top bar and nothing floats.
- [ ] iPhone, added to the Home Screen: the tab labels sit ABOVE the Home
      bar, and the bar's white runs to the bottom edge (safe area, IS-5).
- [ ] iPhone: a long press on the calendar shows no "Copy / Look Up" bubble
      and no selection handles; a double tap does not zoom; typing in the
      quick-add field still works.
- [ ] iPhone, Home Screen mode: push Life areas from the avatar menu, then
      swipe from the left edge. Does it go back? (No own swipe is built.)
- [ ] iPhone AND Android, Calendar in week view and in month view: drag
      sideways. Nothing moves; the first day column and the left edge of
      the stat cards are fully visible; no bar along the bottom.
- [ ] Phone, month view: the two cards above the grid ("Focused this
      month", "Distracted") are equal halves; their outer edges line up
      with the grid's first and last column.
- [ ] iPhone AND Android, Calendar in week view: put two fingers on the
      grid and spread them. The rows get taller, the hour labels stay on
      their lines, and the time under the fingers does not slide away.
      Bring them together: more of the day shows. It stops at both ends.
      Then try the day view; it has the same zoom
      (`design-addendum-week-touch.md`).
- [ ] Phone, day view, a one-hour block on a task that has a long
      description, "Task notes" on: at the normal zoom the block shows its
      name and time. Spread two fingers: the description appears, and more
      of it the further you zoom. Pinch back: it goes again. Look at the
      same block in the week view and judge whether it is readable there.
- [ ] Phone, week view: put two fingers on two BLOCKS in two different
      day columns, keep them still for a full second, then spread them.
      It zooms; no block lifts; no "plan a block" window opens. Same again
      with the fingers on two free slots (PZ-5).
- [ ] Phone, week view, zoomed in as far as it goes: block names that were
      cut ("S...") now run over two or three lines (PZ-6).
- [ ] After a pinch: one finger still scrolls the calendar; a tap on a free
      slot still arms it; a two-finger TAP on a block still opens its menu;
      hold a block and it still lifts. Close and reopen the app: the zoom
      is the one you left.
- [ ] iPhone AND Android: step two weeks ahead, then hold the date label
      ("Week of ...") for half a second. The calendar is on today, in the
      same view. Lift the finger: the view does not change. A short tap on
      the label still changes the view.
- [ ] Phone, month view: the seven day columns run from the left margin
      to the right margin, with no empty strip on the right; cells are
      square. Turn the phone sideways: the grid stops growing and stays left.
- [ ] Same two views with a life area whose name is longer than the
      screen and some tracked time this week: the legend row wraps.
- [ ] iPhone, Calendar tab: flick the week up and down. Blocks keep their
      rounded corners, border and colour stripe; no seams or gaps at the
      corners. With `?probe`, note the `tap` and `upload` numbers.
- [ ] Desktop at 100 % and at 125 %: calendar blocks look the same at both
      (100 % draws from tiles, 125 % draws the old way).
- [ ] iPhone, `/app/?probe`: the `ratio` line reads `2 (device 3)` and
      `upload` reads about 1.3 Mpx each. Flick the day and the task list;
      write down `frames` p95, max and the over-50 count. Then the same with
      `?probe&dpr=3` (about 3 Mpx each). Is the text at ratio 2 sharp enough?
- [ ] Laptop browser, the same `/app/` URL: the **desktop** shell, not the
      phone one.
- [ ] `TICKTIMER_SHELL=android` on the desktop app shows the phone shell;
      `TICKTIMER_SHELL=nonsense` is ignored and the desktop shell appears.

### Slice S2 — the chrome lives in its shell

*Built and tested on Linux with Qt 6.4. No pixel should have moved, except
the last row.*

- [x] `tools\run-tests.bat` on Windows: all six suites green.
      *Run by the owner 2026-12-10 on `shells-s2` (`d63fb3b`): all pass.*
- [ ] Desktop: Ctrl+B folds the rail and the choice survives a restart. The
      window reopens at the size and place it was closed. The status bar
      shows "Data file: ..." at start. The tray icon raises the window.
- [ ] Desktop: Sync and Share appear at the bottom of the rail after login.
- [ ] Android phone: tab bar, avatar menu (Settings, Sync, Share, Archive),
      the big + on Calendar and Upcoming only, the chevron on Special days.
- [ ] iPhone `/app/`: the same four checks.
- [ ] Android **tablet**, 840dp or wider: the tagline and "Welcome, x" are
      gone from the header. This is the one intended change.

### Slice S3 — the core is not the window

*Built and tested on Linux with Qt 6.4. Nothing on screen should differ.*

- [x] `tools\run-tests.bat` on Windows: all six suites green.
      *Run by the owner 2026-12-10 on `shells-s3` (`b5c0b04`): all pass.*
- [ ] Start, add a task, close, start again: the task is there (autosave).
- [ ] Kill the app while a block is tracking, start again: the "recovered"
      note shows and the segment exists.
- [ ] A block alarm fires on the desktop, and on the Android phone with the
      app closed (the schedule reached the OS).
- [ ] Log in: Sync and Share appear, and a sync completes.
- [ ] Start offline, then bring the server back: "Back online" and a sync.

### Slice S4 — the contract (`CorePort`)

*Built and tested on Linux with Qt 6.4. Nothing on screen should differ.*

- [x] `tools\run-tests.bat` on Windows: all seven green (the six suites and
      the new `shell_includes`).
      *Run by the owner 2026-12-10 on `shells-s4`: all seven green.*
- [ ] Sign in: the Sync button appears in the rail, and one edit reaches the
      server a few seconds later (auto-sync goes through the port now).
- [ ] Close the app while a block is tracking, start again: the segment was
      saved (the shell asks the core to shut down through the port).

### Slice S5 — each shell lists what it offers

*Built and tested on Linux with Qt 6.4. Nothing on screen should differ: the
first table offers everything.*

- [x] `tools\run-tests.bat` on Windows: all seven green.
      *Run by the owner 2026-12-10 on `shells-s5` (`04df491`): all seven
      green. The first run had one `domain` failure; the test was wrong
      (no settings store on Windows), not the app.*
- [ ] Settings, Features: the same nine switches as before, on the desktop
      and on the phone.
- [ ] Optional trial: start the desktop app with `TICKTIMER_WITHHOLD=pomodoro`
      set. The Pomodoro rail button and its Features switch are gone. Start
      without it: both are back, and the switch is where you left it.

### Slice S6 — "is this a phone?" asks the shell

*Built and tested on Linux with Qt 6.4. Nothing on screen should differ.*

- [x] `tools\run-tests.bat` on Windows: all seven green.
      *Run by the owner 2026-12-10 on `shells-s6`: all seven green.*
- [ ] Desktop app: rail, wide dialogs, small rows (the desktop layout).
- [ ] Android phone: tab bar, full-screen dialogs, tall rows, lists scroll
      by finger.
- [ ] `/app/` in a laptop browser: desktop layout. On the iPhone: phone
      layout.

### Slice S7 — the notifier is the leaf's choice

*Built and tested on Linux with Qt 6.4. The Android half was NOT compiled
there: the first row and the phone rows are the proof.*

- [x] `tools\run-tests.bat` on Windows: all eight green (the six suites,
      `shell_includes` and the new `platform_ifdefs`).
- [x] `tools\install-android.bat`: the APK **builds** (this compiles
      `AndroidShell::makeNotifier()` for the first time).
- [x] Android phone: plan a block two minutes ahead, close the app. The
      alarm arrives as an OS notification.
      *Owner, 2026-12-10, on `shells-s7`: "all good". The three ticks above
      are as relayed with that report.*
- [ ] Android phone, app open: the same alarm arrives once, not twice.
- [ ] Desktop: a block alarm shows the toast and plays the chime.

### Slice S8 — each build compiles only its own shells

*Built and tested on Linux with Qt 6.4. The Android and web builds were NOT
run there; two Linux stand-ins were. The APK and `/app/` rows are the proof.*

- [x] `tools\run-tests.bat` on Windows: all eight green.
      *Run by the owner 2026-12-10 on `shells-s8`: 8 of 8 pass.*
- [ ] Desktop app starts and looks as before.
- [ ] `tools\install-android.bat`: the APK builds, installs and opens with
      the tab bar at the bottom.
- [ ] `tools\build-wasm.bat`: the web build succeeds. `/app/` in a laptop
      browser shows the desktop layout; on the iPhone, the phone layout.
- [ ] Known change: `TICKTIMER_COMPACT=1` on the desktop app now prints one
      line and opens the desktop layout. `-DTICKTIMER_SHELLS=all` brings the
      phone layout back.

## Known and expected — not bugs

- **Memory does not sync.** It stays on this machine. That is the trade the
  sidecar made in exchange for being a file you can open and fix by hand.
- **Memory is not private to your machine either.** It goes to your AI provider
  inside the prompt on every Assistant turn, exactly like the briefing
  (`docs/AI.md` §6). If that matters, use Ollama — or do not write it down.
- **The assistant cannot write memory.** Asking it to remember something will
  not change the file; you write it.
- **Nudges and the morning check-in never see memory.** Chat only.
- **A split cannot be undone from the UI** — only a move can.

## If you send a report

Three things, and the third is the one people skip because it is the one that
usually contains the answer:

1. The exact question you asked.
2. The full reply.
3. The **"What can it see?"** text from that same moment.

Plus `test-results.txt`, and — for anything touching stored data — the actual
`data-<you>.json` or `memory-<you>.md`. **The files are the evidence; a
description of them is not.**

## 7. `tools\install-android.bat` *(`design-addendum-android-install.md`)*

*Written on Linux. The full run passed on the owner's PC on 2026-12-10; the
failure-path rows below have not been tried.*

- [ ] No `secrets\signing.env`: the script stops and says to copy the
      template. Nothing else happens.
- [ ] A value left empty: it names the **variable**, and no password is
      printed anywhere in the window.
- [ ] Phone unplugged: it stops at "No phone found", **before** building.
- [ ] Phone plugged in, "Allow USB debugging?" not answered: it says so.
- [x] Full run: `[1/5]` to `[5/5]`, then `[OK]`, and the app opens on the
      phone at the version in `Version.h` with the planner still there.
      *Owner, 2026-12-10: first real run on Windows built, signed and
      installed TickTimer 31.2.0 on a Galaxy S21.*
- [ ] `git status` after creating `secrets\`: nothing under it is listed.
- [ ] Wrong `KEY_PASS`: "Signing failed", and the password is not shown.

## 8. Exact times and reserved time *(`design-addendum-reserved-time.md`)*

Do this on the desktop, the Android phone and the iPhone. None of it has
been seen on a device yet.

- [ ] Plan a block, type 06:15 and 13:30 in its time fields: it is drawn a quarter hour below the 06:00 line and ends on the 13:30 line.
- [ ] Type an end 10 minutes after the start: a sentence says a block is at least 15 minutes, and the fields go back.
- [ ] Open the picker on an empty slot, choose **Reserved**, name it Work, 06:15 to 13:30, Weekly, Monday to Friday, Save: the weekdays are shaded, the weekend is not.
- [ ] The shading shows no "+ plan" hint; the slot after 13:30 does.
- [ ] Tap the shading: the sheet opens. **Plan a block here** makes a block on the shading, and the picker said "Inside Work, 06:15 to 13:30".
- [ ] Drag (desktop) or hold-and-move (phone) a block onto the shading: it lands, and the corner bar names the reserved time.
- [ ] In a task's details, tap **Add a piece**: the field is seen above the keyboard while typing, and the form is back at the top when the keyboard closes (A42).
- [ ] In a task's details, tap the title so the keyboard opens, then tap **Priority**, then a date's arrow: each list opens and the app does not close (A41).
- [ ] **Link a task** in the sheet: on the phone it is a button, and it opens the list of tasks (A41). Pick one: the task's name appears in the shading; tick it in the sheet and it is struck through.
- [ ] In a task's details, open **Repeat**, then press Back: only the list closes. Press Back again: the details close, and the app is still open (A43).
- [ ] "Find time" on a task, then tap the shading: the task is linked, no block is made, and the task leaves the needs-a-block strip.
- [ ] **Free this day**, then Undo in the corner bar: the day and its linked task come back. The same for **Delete**.
- [ ] Phone week view: the columns show the tint and the count, no clipped name.
- [ ] Close and reopen the app: the reserved time and its links are still there. Sync to a second device: they arrive.
- [ ] A catch-up offer and the assistant never propose a time inside the shading.

## 9. The plan pop-up, redrawn *(`UI_SPEC.md` section 9)*

On the phone. A test cannot judge any of these.

- [ ] Hold an empty slot: a sheet rises from the bottom, only as tall as its content, with rounded top corners. The top of the calendar is still visible above it.
- [ ] The corners are not black and the sheet has no stray frame around it.
- [ ] The hours are the largest text in the sheet. Tap **To**, then **+15** and **-1 h**: the hour changes and the length under the tiles follows.
- [ ] Tap a tile once: a number pad opens inside the sheet, in place of the four step buttons. The phone's keyboard does not open.
- [ ] On the pad: 0, 6, 1, 5 shows 06:15 in the tile. 7, 3, 0 shows 07:30. Erase takes the last digit back. Done closes the pad and the step buttons return.
- [ ] With the pad open, tap the other tile: the pad stays and now types into that tile.
- [ ] The length pills read 30m, 1h, 1h 30m, 2h.
- [ ] Under the field there are chips on at most two lines: the most recently planned first, and "All" last. No empty box in any chip. A task chip ends in "(task)". A long name is cut short and stays on one line.
- [ ] Tap a chip: it fills, **Plan it** lights, and nothing is planned. Tap it again: it empties. Tap one chip, then another: only the second is filled (C41).
- [ ] With a chip filled, tap **Plan it**: the block appears on the calendar with that activity.
- [ ] Tap **All**: the full list opens as its own screen, with a search field, and the keyboard does not open by itself. Scroll it with the finger starting on a row, slowly and fast, ten times: no row is chosen and the screen stays open (C50).
- [ ] On that screen tap a row: the sheet returns, and that row is the first chip, filled. Nothing is planned until **Plan it** (C42).
- [ ] On that screen, Back, the chevron and the close mark each return to the sheet with nothing new filled.
- [ ] Type a few letters: the chips become the matches. A filled chip stays first. Clear the field: the recent ones return.
- [ ] Tap "What are you doing?": the keyboard comes, and the field **and its chips** are above it without scrolling. Type three letters, then clear them: the matches stay in view the whole time (C47, A38). The same on the full list's screen: rows are seen above the keyboard.
- [ ] With the keyboard open, tap **All** with a quick tap: the list opens and the app does not close (A40).
- [ ] Does the sheet still scroll before the keyboard is open? It should not need to (the reason the card was removed).
- [ ] Tap **Reserved**: the content changes in place, the sheet stays on the bottom edge, and the hours are the ones chosen on the Block side.
- [ ] Tap **Weekly**: seven day buttons appear and the sheet grows. Tap **Once**: they go and the sheet shrinks.
- [ ] Tap the date row: a calendar opens; pick a day, OK: the row shows it. Back closes the calendar only.
- [ ] With two or more reserved times known, the reuse chips scroll sideways and a tap fills name and hours.
- [ ] Tap the name field: the keyboard comes, the sheet stays above it, and Save is still reachable.
- [ ] Save with no name: one line says why, and the sheet stays open.
- [ ] Back, the chevron and the close mark each close the sheet and plan nothing.
- [ ] Tap the shading: the same sheet shape, **Plan a block here** full width, three quiet buttons on one row.
- [ ] Desktop: the pop-up is a dialog of its natural size, with the full list, and Cancel beside Save on the Reserved side.

## 10. Every pop-up in the sheet style *(`UI_SPEC.md` section 10)*

On the phone. A test cannot judge any of these.

**Every sheet**

- [ ] The plan sheet, the reserved sheet and the Planned block each have a small grey handle at the top centre, and nothing else moved.

- [ ] Open each of them, and quick capture: the page behind is slightly shaded, with its header and its tab bar, and can still be read. Close it: the shade is gone at once (C75, A37).
- [ ] On the Planned block tap **Delete**: the sheet under the question is shaded too. **Keep**: it is bright again.
- [ ] Tap the shaded page with a sheet open: nothing happens. Then press Back: the sheet closes.
- [ ] With a sheet open, go to the phone's home screen and come back: the sheet and the shade are both there.

**The block's menu** (C68)

- [ ] Tap a block twice, quickly: the page dims and a sheet rises with the block's name, **Open**, **Move or swap**, **Duplicate**, **Delete** in red, and **Cancel**.
- [ ] Tap a block with two fingers: the same sheet.
- [ ] Tap the dimmed page: the sheet closes and nothing changed. Open it again and press Back: the same.
- [ ] **Open**: the Planned block's sheet. **Move or swap**: the move banner.
- [ ] **Duplicate**: a second block of the same thing and length appears in the first free time after the block, and the corner bar says where. **Undo** on the bar removes it. On a day that is full after the block, nothing is added and the bar says so.
- [ ] **Delete**: a second sheet asks "Delete this block?". **Keep** is the big button and changes nothing. **Delete** removes the block, and the corner bar says so with **Undo**.
- [ ] **Two quick taps on Delete** in the menu: the question stays on the screen and the block is still there (A36).
- [ ] **Undo** after a delete: the block is back with its note and its tracked time. On a block that repeats, the weeks after it are unchanged.
- [ ] A single tap still opens the Planned block, after its short wait. A hold of one second still lifts the block.

**The Planned block** (tap a block)

- [ ] A sheet rises from the bottom, as tall as its content. It does not scroll. The calendar is visible above it.
- [ ] Opening it does not raise the keyboard.
- [ ] Top to bottom: the dot and the name, Description, the two hour tiles, the four step buttons, the big button, More, Rename / Move / Delete. With the keyboard up for Description, the middle scrolls and the big button can be reached.
- [ ] Tap Description: the keyboard comes and the sheet stays above it. Type three words, close the sheet, open the block again: the words are there.
- [ ] Type six lines in Description: the field stays two lines tall and the sheet does not grow. **Drag a finger up and down on the note: the note scrolls and the sheet stays still** (A34). If the sheet moves and the note does not, report it: the spec names this risk.
- [ ] Tap **To**, then **+15**: the block on the calendar behind grows at once.
- [ ] Tap a tile, type an hour on the pad, **Done**: the block changes at Done, not at each digit.
- [ ] Step **From** past **To**: the tiles go back and one red line says why.
- [ ] **Rename**: a small sheet with one field and the keyboard. Save: the block's text changes; the activity keeps its name.
- [ ] **Move**: the sheet closes and the planner's move banner appears.
- [ ] **Delete**: the sheet "Delete this block?" rises over this one. Keep returns to the Planned block. Delete removes the block, closes both, and the corner bar offers **Undo**. Two quick taps on Delete leave the question on the screen.
- [ ] **More**: a full screen with the block's name and a close mark at the top, which stay while the rest scrolls, then three white cards. Back returns to the sheet.
- [ ] More, **Repeats**: a sheet with five choices. Weekly, then Daily: the screen stays open and the row says so. **Does not repeat** asks; after **Stop repeating** this block is still on the calendar and the later ones are gone.
- [ ] More, **Linked task**: the list shows tasks only. Choose one; the row shows its name, cut with dots when it is long. Tap the row again: Choose another task, Unlink.
- [ ] More, **Add tracked time**: a sheet with three chips (Focus is filled green, and the fill follows your tap), the hour tiles and Add. The new row appears, and its mark removes it.
- [ ] On a block whose time is now: the big button says **Focus**. Tap it: it says **Stop**, with **Break** beside it. Tap Break: the small button says **Focus**. Tap Stop: one button again.
- [ ] On a block later today: the big button is grey and a line says when tracking opens.
