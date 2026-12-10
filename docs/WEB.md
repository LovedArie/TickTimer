# TickTimer in a browser (WebAssembly)

The same app, compiled to WebAssembly and served from your own server. It
exists for **iPhones** — building a native iOS app needs a Mac, Xcode, and
re-signing every seven days on a free Apple ID, and this project deliberately
never goes near an app store.

It is the *same* app. Not a web version, not a companion, not a re-write: the
identical C++ that runs on the desktop, drawing into a canvas. That matters
more than it sounds — see "Why not a normal web app" below.

**This file is the runbook — how to build it, deploy it and check it.** The
*decisions* behind it, in the project's choice → why → alternative-rejected
form, are `docs/design-addendum-web.md`. When the two disagree, the addendum
is the record.

---

## Status

Two different things are verified to two different degrees, and collapsing them
is how a doc starts promising a platform nobody has run.

**The build: green at v30.8.1** (measured 2026-08-31). Everything the phone arc
has shipped since the last WASM build — v30.6's `Notifier` interface, v30.7's
touch targets and phone shell, v30.8's width gate — cross-compiles to
WebAssembly with **no changes**. That is worth stating plainly because it was
the open risk: three feature versions had gone by without anyone pointing
Emscripten at this tree.

**Desktop Chrome/Edge: verified working** (v30.4.2): it loads, logs in, and —
the part that took three separate fixes — **it remembers across a reload**.

**iOS Safari: never run.** Not "probably fine" — *unmeasured*. So is
Add-to-Home-Screen. Both need an iPhone and a real HTTPS origin, i.e. the VPS.
See "What an iPhone still has to tell us" below for the specific questions,
and `docs/ROLLOUT.md` Stage 4 for the one ordered pass that answers them.

**Sizes, measured 2026-12-10** (`design-addendum-ios-performance.md`, the
table `tools\pack-web.js` prints; MB here is 1,048,576 bytes):

| | With asyncify (until 31.2) | Stock kit, packed (now) |
|---|---|---|
| `ticktimer.wasm` raw | 23.3 MB | 16.0 MB |
| What a phone downloads | 8.1 MB (zstd) or 8.5 MB (gzip), compressed by Caddy per request | **4.3 MB** (brotli 11, compressed once at build time) |
| A second visit | one "has it changed?" request per file | one request, for `index.html` |

*An earlier version of this document said 7.6 MB for months, a number that
was never true of the server:* it was `gzip -9` on a desktop, and Caddy
compresses at a faster, looser level. Worse, for ten days the server sent the
file **uncompressed at 24.4 MB**, because `encode` skips `application/wasm`
unless told not to. The lesson stands: quote the number the wire carries.
The brotli number above was read from a real Caddy with the example config.

**None of the six test suites run here.** `CMakeLists.txt` fences them off for
Emscripten as it does for Android — every executable is its own web page, and
`QTcpServer` does not exist in this build at all. The domain they test is
identical on every platform, so desktop-green is the proof for the domain. It
is *not* proof for anything platform-shaped, which is the whole reason the
sections below exist.

---

## Measuring it on the phone — `?probe` (UX-11, slice 2)

Open the app with `?probe` on the end of the URL (`https://…/app/?probe`).
Two things appear: the layout probe (`ProbeOverlay`, screen geometry and the
compact verdict) and a small dark **HUD** in the top-right corner, drawn in the
page above the Qt canvas, because this is the platform with no console.

| Line | What it says | How to use it |
|---|---|---|
| `frames` | gaps between consecutive animation frames: p50, p95, max, and how many were over 50 ms | **tap the HUD to reset**, then do ONE thing — flick-scroll the day, switch pages, open a block — and read it again. The wasm work runs on the main thread, so a gap far above 16.7 ms is a long task; Safari ships no other detector for them |
| `upload` | calls to `putImageData` per second and the pixels in each, counted in the page; then `tap`, the ms from the last finger lift to the next upload | uploads per second is the frame rate Qt really reached. Qt 6.11 always sends the whole window, so "Mpx each" is the window at the render ratio |
| `dirty` | paint events on top-level windows per second and their dirty area (from `WebPerf.cpp`) | **not** a frame count: a scrolling child sends its window no paint event. Read `upload` for frames |
| `ratio` | the ratio Qt renders at, beside the device's own | a phone shows `2 (device 3)`: the cap of `design-addendum-ios-performance.md`, IP-1 |
| `back` | NavStack depth beside `history.length` | they must move together; one step apart means a `pushState` happened outside a tap (iOS drops those — `WebNav.h`) |
| `wasm` | the module's wire size, whether it came from the network or the cache, and how long the fetch took | the cold/warm difference is the download; everything after it is compile + Qt startup |
| `startup` | every mark in order, in seconds from navigation: `script`, `qtLoad`, `download-first`, `download-done`, `onLoaded`, then the C++'s own `main`, `theme`, `login-open`, `first-loop`, and the browser's `first-contentful-paint` (Qt's first `putImageData`, i.e. the first frame) | the gap `download-done → onLoaded` is compile + instantiate; `onLoaded → main` is Qt's runtime init; `main → first-contentful-paint` is ours |

Record the numbers (cold and warm, idle, flick, page switch) in
`QA_CHECKLIST.md` with a date. That is what BACKLOG B11 has been waiting for.
Off `?probe` nothing is constructed: no HUD, no paint counter, no marks.

## Which Qt kit

**The stock kit: "WebAssembly (single-threaded)" for Qt 6.11, from the Qt
Maintenance Tool.** It installs as `C:\Qt\6.11.x\wasm_singlethread`. You also
need the desktop Qt of the **same version** (it provides `moc` and `rcc`).

Nothing has to be built by hand any more.

### The old way, and why it ended

Until 2026-12 this section said the opposite, in capitals: the stock kit
could not run the app, and you had to build Qt yourself with **asyncify**
(one configure line, 40 minutes).

The reason was `QDialog::exec()`. It runs a nested event loop, and a
browser's one thread cannot do that unless Emscripten rewinds the C++ stack
by hand, which is what asyncify is. The app had 15 `exec()` calls, starting
with the login.

UX-3 (2026-11-09) turned every one into `open()` plus signals, for a
different reason: the iPhone had no way back out of a dialog. That removed
the need. `design-addendum-ios-performance.md` IP-2 then checked it: the
stock-kit build starts, signs in, switches pages, opens a block dialog and
closes it with the browser's Back.

| | |
|---|---|
| What asyncify cost | 23.3 MB of `.wasm` against 16.0 MB |
| If an `exec()` ever comes back | the stock build aborts when that dialog opens (`Aborted().` in Release) |
| The check | `grep -rn "exec()" src/ | grep -v app.exec` must match comments only |
| An asyncify kit you already built | still works; `build-wasm.bat` uses it only if no stock kit is installed, and says so |
| A `build-wasm\` folder from the old kit | delete it. The script stops and tells you, because a build folder remembers its kit |

**Verified in desktop Chromium only.** iOS Safari has not run the stock-kit
build yet.

---

## Building the app

```
tools\build-wasm.bat
```

It checks for all three prerequisites before doing anything:

- **Emscripten 4.0.7**, at `C:\emsdk`. Qt pins the version it was built
  against and refuses a mismatch by name, which is the good kind of failure.
- **Ninja** — the Qt kits ship none, and Emscripten cannot use MSVC's
  generator. `C:\msys64\ucrt64\bin\ninja.exe` will do.
- **The stock `wasm_singlethread` Qt kit**, per the section above.

Output lands in `build-wasm\serve\`, made by `tools\pack-web.js` (run for
you, with the Node that the Emscripten SDK ships):

| In `serve\` | What it is |
|---|---|
| `ticktimer.<12 hex digits>.wasm`, `ticktimer.<...>.js`, `qtloader.<...>.js` | the build's files, named by a hash of their content |
| `index.html` | the shell page, with those names written in |
| `*.br`, `*.gz` | each file compressed in advance; Caddy sends these as they are |
| `manifest.webmanifest`, `icons\` | from `web\` |

The folder is emptied first, so it never holds two builds. Packing takes
about a minute: brotli at its smallest setting is slow, and it is paid once
here instead of on every download.

### When something aborts

Release builds strip Emscripten's assertions, so a failure reads `Aborted().`
and nothing else. Rebuild with them on:

```
cmake -B build-wasm -DTICKTIMER_WASM_ASSERTIONS=ON
cmake --build build-wasm
```

That turns the same abort into a sentence naming the cause — it is what turned
a bare `Aborted()` into *"'addRunDependency' was not exported… forcing
filesystem support (-sFORCE_FILESYSTEM) can export this for you"*, which was
the fix, spelled out.

Also useful: **`?nostore`** on the URL skips the storage mount, so "is it the
storage layer or the app?" is answered by editing a URL rather than rebuilding.

## Trying it locally

```
cd build-wasm\serve
python -m http.server 8099
```

(That server ignores the `.br` files and sends the plain ones. Fine for a
local look; it is not what a phone gets.)

Then open <http://localhost:8099/>. A plain file:// open will **not** work —
WebAssembly needs a real HTTP origin.

**Logging in from a local copy does not work, by design (31.2.1).** The page
tells the app its server is the page's own origin, and
`localhost:8099` is a file server with no API. A local copy is for checking
that the app loads, lays out and stores data. Test logging in and sync on the
deployed site.

## Putting it on the server

Copy the *contents* of `build-wasm\serve\` to `/var/www/ticktimer-app/`,
**`index.html` last**. It ends up at `https://your-domain/app/`.

| Why `index.html` last | It is the file that names the others. Copied first, a phone that loads in that minute is told to fetch a `.wasm` that has not arrived |
|---|---|
| Old hashed files | harmless; delete them a day later |
| The Caddyfile | **must be updated too** (`deploy/Caddyfile.example`, the `/app` block): `precompressed br gzip`, and `immutable` for hashed names only |

Then check the live answers, never the config:

```sh
curl -sI -H "Accept-Encoding: br" https://your-domain/app/ | grep -i cache-control
#   Cache-Control: no-cache
curl -sI -H "Accept-Encoding: br" https://your-domain/app/ticktimer.<hash>.wasm \
     | grep -i -e content-encoding -e cache-control
#   Cache-Control: public, max-age=31536000, immutable
#   Content-Encoding: br
```

**Same origin as the API, on purpose.** The app's calls to `/login` and
`/planner` are then not cross-origin at all, so most of the CORS question
evaporates. (The preflight support from v30.2.1 still earns its keep: a browser
preflights on the *headers*, and every call sends JSON or a token.)

**Redeploy on every release, or the app nags about itself.** `/app/` and
`server/version.json` are two independent copies of "what version is current",
and nothing keeps them in step. A release bumps `version.json`; the WASM app
under `/app/` stays whatever was last copied there, asks `/version`, sees a
newer number, and shows an update banner **it has no way to act on** — the
Get-it button sends a browser to a Releases page of Windows installers and
Android APKs. This is not hypothetical: `/app/` sat at v30.4.2 while
`version.json` advertised 30.8.1. Copying the folder is the fix, and it belongs
in the release routine (`docs/GITHUB.md`) rather than in someone's memory.

## Installing it on an iPhone

Safari → open the URL → Share → **Add to Home Screen**.

That is not just a bookmark. An installed web app runs without Safari's
chrome, and — the part that matters later — **Web Push on iOS is only
available to installed web apps**, and only on iOS 16.4 or newer. Phase 5's
notifications depend on this step having been done.

**But it is not an installed app either, and the difference bites.** There is
no service worker in this repo — no `sw.js`, no `navigator.serviceWorker`, and
`manifest.webmanifest` carries no offline story. So the home-screen icon is a
**chrome-less bookmark**: tapping it fetches `start_url` from the origin on
every launch. Server unreachable means Safari's error page, not TickTimer's
honest "didn't start" screen, because `index.html` is what failed to arrive.

The asymmetry is worth holding on to: the desktop app and the Android APK are
installed binaries that own their copy, so v30.2's offline gate covers them.
The web app is downloaded fresh each launch. Her data survives in IndexedDB the
whole time — intact and unreachable, which is arguably worse than losing it.
A cache-first service worker over the app shell closes this, and puts the file
Phase 5's push handler needs there early. It is not built; see "Known limits".

---

## THERE IS NO CONSOLE ON AN IPHONE

Read this before the checklist, because the checklist used to depend on one.

Safari on iOS has **no developer console**. Reaching one needs a Mac, a cable,
and Safari's Web Inspector — which is precisely the dependency this whole
approach exists to avoid. On a desktop browser F12 is free; on the target
device it is not available at all.

That matters more than it sounds, because `web/index.html` reports its three
most important failures — storage not persisting, the IndexedDB mount failing,
and "could not read stored data" — to `console.error` **and nowhere else**. The
one check this document calls *"the one thing most likely to be wrong"* is
therefore the one whose diagnosis an iPhone cannot show you.

**So anything a phone has to report must be on the page.** Two switches carry
that load, both reachable by editing a URL rather than rebuilding:

| URL | What it does |
|---|---|
| `/app/?nostore` | Skips the storage mount. Answers "is it the storage layer or the app?" |
| `/app/?dpr=3` | Renders at that ratio (1 to 4) instead of the phone cap of 2. For comparing sharpness against speed on the phone itself; combine as `?probe&dpr=3` |
| `/app/?safe=34` | Pretends the Home bar area is that many px high (0 to 60), so the tab bar's bottom inset can be seen without an iPhone. Without it the page measures `env(safe-area-inset-bottom)` |
| `/app/?probe` | Draws the layout probe **over the app**: screen geometry, available geometry, device pixel ratio, logical DPI, the `isCompactScreen()` verdict, and the window size |

`?probe` sets `TICKTIMER_PROBE=1` inside the WebAssembly process before
`main()` runs, which is the same switch `tools\screenshot.cpp` has always had —
a browser simply has no environment to set it from, so the URL is where it
lives. It works identically on the desktop and on Android; screenshot the
overlay and you have the numbers, with no cable and no Mac.

---

## What an iPhone still has to tell us

Three open questions, in the order they cost the most. None can be answered
from this machine; all three are `docs/ROLLOUT.md` Stage 4.

**1. Does the phone shell appear at all?** *Mostly answered, and the answer is
encouraging.* `isCompactScreen()` asks
`QGuiApplication::primaryScreen()->availableGeometry()` and compares the short
side against 600. On Android that input turned out to be **physical** pixels on
a 1080x2400 device, so the check said "desktop" on a phone and the app opened
with its content clipped off the right edge.

Measured in a desktop browser on 2026-08-31 with `?probe`: **it tracks the
browser window.** Resize, reload, and the number changes — so it is the
viewport in CSS pixels, not the display in device pixels. An iPhone-sized
viewport should therefore score well under 600 and get the phone shell with no
platform code at all.

What is still open is iOS Safari specifically: whether it reports the visual
viewport the same way, what the URL bar hiding and returning does to it, what
the chrome-less Add-to-Home-Screen mode does to the available height, and
whether a device pixel ratio of 3 changes the mapping. `?probe` on the phone
answers all four in one screengrab, which is why it is step 1 of the device
pass rather than an afterthought.

**2. Does it remember, on iOS specifically?** IndexedDB under Safari has its
own eviction rules, and a home-screen install changes them. Desktop Chrome
passing tells us the mount logic is right, not that iOS honours it.

**3. Is text entry usable?** Qt draws its own controls into a canvas, so the
on-screen keyboard is Qt-for-WebAssembly's weakest area. This is the known
roughest edge and the one most likely to decide whether the app is pleasant.

*Partly answered on 2026-09-15, from the first iPhone screenshots.* The probe
read 390x661 at 3x, `isCompactScreen()` YES, so the phone shell works. Four
problems showed up, and 31.2.1 addresses all four:

- **The main window was wider than the phone** — the day view cut off at the
  right edge after login. Not a wide page: a loop in which the window was
  clamped up to its desktop-laid-out minimum and the layout class was then
  judged on that inflated width. Underneath it, a second Qt trap: a hidden
  page is never re-laid-out, so its stale desktop minimum kept the window
  wide. Both are in `design-addendum-responsive.md` §3.65 and
  `TROUBLESHOOTING.md`. The width gate now also runs in DejaVu Sans, the one
  font this build has.

- **The keyboard covered the field being typed into.** iOS shrinks only the
  visible area, never the page, and Qt measured the page. The page now sizes
  the app to the visible area, open dialogs re-fit, and a focused field in a
  scroll area is scrolled into view. The whole chain was measured in headless
  Chrome with a simulated keyboard (the dialog went 661 → 330 → 661px); it
  has **not yet been seen on an iPhone**. Details in `TROUBLESHOOTING.md`.
- **The login asked for a server address** and showed `http://localhost:8080`.
  The web build now passes its own origin as `TICKTIMER_SERVER`, and the
  field is gone. It is deliberately not settable from the URL: a `?server=`
  link on the real domain could send a password elsewhere, with the field
  that would show where it was going hidden.
- **Qt drew a title bar with ×** on the login, and × ended the app. Full-screen
  dialogs are frameless on a phone now.

The screenshots were taken in **an app's built-in browser**, not Safari: an ×
at the top left and a compass icon at the bottom give it away. That browser
cannot Add to Home Screen, and it keeps saved data apart from Safari. Open
the page in Safari (the compass icon) for anything past a first look.

---

## The first-run checklist

- [ ] **0. Run `?probe` first.** Before logging in, before anything: open
      `/app/?probe` and screenshot the overlay. It costs ten seconds and it is
      the only chance to capture the layout inputs while someone is holding the
      phone.

- [ ] **1. It loads.** A TickTimer boot screen, then the login window. First
      load fetches about 4.4 MB; after that the browser caches it.
      - ❌ A stuck progress bar or a blank page **on a desktop browser**: open
        the console, `web/index.html` reports failures there deliberately.
      - ❌ On an iPhone there is no console — the boot screen itself shows a
        headline and a sentence for hard failures. Photograph it.

- [ ] **2. IT REMEMBERS. Do this before anything else.** Log in, change
      something, then **reload the page**. Is it still there?
      - This is the one thing most likely to be wrong. Qt points
        `QStandardPaths` at `/home/web_user`, but Emscripten mounts *memory*
        there by default — a filesystem that dies with the tab. `web/index.html`
        mounts IndexedDB over it instead and syncs every 5 seconds and whenever
        the tab is hidden.
      - ❌ If it forgets: on a desktop the console will say so, and you should
        check that the build linked `-lidbfs.js`
        (`grep IDBFS build-wasm/ticktimer.js`). On a phone, compare against
        `?nostore` — if both forget identically, the mount never happened.

- [ ] **3. Sync works.** Change something on the desktop, sync, reload the web
      app. The change should arrive.

- [ ] **4. It survives being backgrounded.** Make a change, switch apps for a
      minute, come back, reload. Still there? That is the `visibilitychange`
      sync working — the one that matters on a phone, where "switched apps"
      and "locked the screen" look identical.

- [ ] **5. Add to Home Screen** and confirm it opens without Safari's chrome
      and shows the TickTimer icon.

---

## Known limits, and which are permanent

- **The UI is not iOS's UI, but it is no longer the desktop's either.** This
  bullet used to read "the UI is the desktop UI", and that stopped being true
  at v30.7. `isCompactScreen()` (`include/Widgets.h`) decides the layout mode
  by **geometry, not by platform** — deliberately, so a 10-inch tablet gets the
  desktop layout and a small Windows tablet gets the compact one — so an
  iPhone-sized canvas should get the whole phone shell for free: 48dp touch
  targets, the mobile nav bar, full-screen dialogs, the reclaimed chrome.
  *Should.* Whether it actually does is the first unanswered question below.
  What remains permanently true is that Qt Widgets draws its own controls into
  a canvas, so nothing here imitates iOS's *look*. A genuinely native-feeling
  UI would be a QML front-end over the same domain — a real project, and one
  the domain would not notice.
- **Text input in a canvas** is the roughest part of Qt on a touchscreen.
  One part of it was ours and is fixed: the keyboard covering the field (see
  checklist question 3). The fix depends on the order of the page's viewport
  listener and Qt's, so re-check it after a Qt upgrade. Anything else the
  keyboard does wrong (autocorrect, the suggestion bar, selecting text) is
  Qt-for-WebAssembly's input bridge, not app code.
- **No background anything.** A closed tab runs no timers, so block alarms,
  nudges and the check-in do not fire. This used to be shared with Android
  and is not any more: **v30.6 fixed the Android half** by handing the
  schedule to the OS (`Alarms.h` derives it, `AlarmManager` holds it, and
  the app is not running when it rings — see
  `docs/design-addendum-notifications.md`). The WASM half is still open, and
  the seam it needs already exists: a third `Notifier` implementation over
  the browser's Notification API would cover an *open* tab, and only a
  service worker plus Web Push covers a closed one. That remains its own
  project, and it is the reason `notify::make()` has a branch shape rather
  than an if/else.
- **No service worker, so the app cannot start without the server.** Named
  here rather than discovered on a train: the home-screen icon fetches the
  origin on every launch, so an unreachable server is Safari's error page. Not
  permanent — a cache-first service worker over the app shell closes it — but
  not built, and deliberately not designed before the app has run on an iPhone
  once. Detail in "Installing it on an iPhone" above.
- **iOS can evict browser storage** after roughly seven days without use.
  Installing to the Home Screen makes it much stickier but is not a guarantee,
  which is the real argument for logging in and letting the server hold the
  authoritative copy.
- **No sound.** Qt Multimedia is not in the WASM kit; the build says so at
  configure time and falls back to silence.
- **First load is about 4.4 MB** (16 MB on the wire if compression is
  misconfigured — check `Content-Encoding`). Cached afterwards without asking
  again, and re-fetched only when you deploy a new build.

## Why not a normal web app

The tempting alternative is a JavaScript front-end talking to the existing
HTTP API. It is the wrong answer here, for a specific reason rather than a
stylistic one.

`design-addendum-sync` §D keeps the server storing the planner as an **opaque
blob** — `{revision, data}` — precisely so the format can evolve without the
server ever changing. The server does not know what a block is. A JavaScript
client would therefore have to re-implement `AppData`, every pure brain
(`missed::`, `reschedule::`, `afford::`, `brief::` …) and `JsonStore` in
another language: a second implementation of every rule in the project, which
is the exact failure its architecture exists to prevent.

Compiling the C++ keeps one implementation. That is the whole argument.
