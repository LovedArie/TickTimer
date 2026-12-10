# Design addendum: why the iPhone build lags, measured

**Status: IP-1 to IP-5 BUILT 2026-12-10 (sections 9 and 11). Nothing has been seen on a real iPhone.**
Answers requirement **I1** of `UI_SPEC_IOS.md` and backlog item **B11**.
Scope: `IosShell` and the web build's own files (`web/`, `tools/build-wasm.bat`,
`tools/webperf/`, `deploy/`). Fixes outside that scope are listed, not planned.

---

## 0. What was measured, and on what

| | |
|---|---|
| Build | this branch (shells S3), Qt 6.11.1 **stock** `wasm_singlethread` kit, Emscripten 4.0.7, Release |
| Browser | headless Chromium, emulating 390 x 844 CSS px at device pixel ratio 3, touch input |
| Data | one account: 735 blocks over 105 days, 472 tracked segments, 70 tasks |
| Machine | a 2.3 GHz Xeon cloud core. "CPU/4" is Chromium's own 4x CPU throttle |
| Tools | `tools/webperf/` (frame gaps, canvas uploads, tap-to-paint, CPU profile by function) |

**This is not an iPhone.** Safari's WebAssembly engine and its canvas upload
are different code. The *shares* below (what part of a frame goes where) are
properties of Qt and of our painting, so they carry over. The *milliseconds*
do not. CPU/4 stands in for "a slower device"; it is not a calibration.
Section 6 lists what only a phone can answer.

## 1. The frame, as it is built today

![What one scroll frame costs](../diagrams/ios_frame_cost.svg)

*Source: `diagrams/ios_frame_cost.puml`.*

A phone screen of 390 x 844 points at ratio 3 is 1170 x 2532 = **2.96 million
pixels**. Qt paints them in software, on the one main thread, then copies the
**whole window** to the canvas. Every frame, whatever changed.

Evidence, from Qt's own source (`qwasmwindow.cpp`, 6.11.1):
`QWasmWindow::paint()` calls `putImageData(image, 0, 0)` with no dirty
rectangle. The harness saw the same: every upload was 2.96 Mpx, including the
one after a single tap.

## 2. The numbers

**Scrolling (8 flicks, momentum included).**

| Page | Ratio 3: CPU per frame | CPU/4: p95 gap | CPU/4: gaps over 50 ms | CPU/4: worst gap |
|---|---|---|---|---|
| Day (calendar) | 14.8 ms | 50 ms | 24 to 34 | 100 ms |
| Tasks (list) | 27.0 ms | 83 to 100 ms | 60 to 66 | 183 to 217 ms |
| **Target (I1)** | under 16.7 | 20 ms | 0 | under 50 ms |

The task list misses the frame budget even at full speed (p95 gap 33 ms).

**Taps, CPU/4.** Tap to next upload: tab switch 81 to 156 ms (target 150),
next day 98 ms, open a block 63 ms. At CPU/6 a tab switch is 127 to 247 ms.

**Start.** Warm, signed in: one main-thread task of **432 ms** (1585 ms at
CPU/4) after login resumes. Nothing is drawn or read during it.

**Size.** `ticktimer.wasm` without asyncify: **16.0 MB** raw (23.3 MB with,
per `WEB.md`). gzip 9: 6.0 MB. brotli 11: **4.3 MB**. Today's server sends
8.1 to 8.5 MB. *(MB here is 1,048,576 bytes, the unit `WEB.md` has always
used. The first draft of this file said 16.7 and 4.5: the same bytes counted
in millions, set beside 23.3 counted the other way. Corrected.)*

**Idle.** The app does nothing while idle: 5 ms of work in 5 s. Not a cause.

## 3. Where a scroll frame goes

CPU profile by function, day view and task list, ratio 3:

| Share of frame | What | Whose |
|---|---|---|
| **50%** | filling plain rectangles (`qt_rectfill_nonpremul_rgba` 30%, `spanfill_from_first` 20%) | the pixel count, times the number of layers |
| 7 to 14% | `putImageData`: the whole-window copy | Qt, fixed per frame |
| 9% (tasks) | `__emscripten_throw_longjmp`: FreeType's smooth-edge rasteriser restarting, slow in WebAssembly | every rounded corner we draw |
| 26% (tasks) | `TaskCardDelegate::paint` rounded cards, plus 26% stylesheet backgrounds | shared page code |
| under 5% | everything that is not painting: data, layout, signals | not the problem |

Three facts explain the 50%:

1. **The same pixel is filled three times.** Qt clears the dirty area to
   transparent (`QWasmBackingStore::beginPaint`), the scroll area auto-fills
   it, then `AgendaWidget::paintEvent` fills `rect()` again.
2. **The slow format.** The canvas wants RGBA8888, not Qt's fast
   premultiplied format, so fills and text take Qt's generic paths.
3. **Nine times the pixels.** Ratio 3 means 9 device pixels per CSS pixel.

**The start task.** 71% of the 432 ms is `QApplication::setStyleSheet`,
called **twice**: once in `Shell::build()` ("pull at birth"), once more when
`ResponsiveWatcher` delivers the same mode. Each call re-polishes every
widget.

## 4. The one experiment that was run

Rendering at a lower ratio, by overriding `devicePixelRatio` before Qt loads.
Same script, same data:

| Ratio | Pixels per frame | Day: CPU per frame | Tasks: CPU per frame | Tasks, CPU/4: gaps over 50 ms |
|---|---|---|---|---|
| 3 (today) | 2.96 Mpx | 14.8 ms | 27.0 ms | 60 to 66 |
| **2** | 1.32 Mpx | **8.2 ms** | **13.3 ms** | **1** |
| 1.5 | 0.74 Mpx | 5.9 ms | 8.9 ms | 0 |

At ratio 2 the day view at CPU/4 had **no** gap over 50 ms (was 24 to 34).
Text at ratio 2 is slightly softer; a side-by-side crop was reviewed and is
readable. The owner judges it on a phone (`?dpr=` switch, below).

## IP-1 · Cap the render ratio at 2 on phones

*Choice.* `web/index.html` overrides `window.devicePixelRatio` to
`min(real, 2)` before `qtLoad`, only when the pointer is coarse and the short
side is under 600 CSS px. `?dpr=3` (or any number) overrides it for A/B on the
phone, like `?probe` and `?nostore`.

*Why.* Every paint cost is per pixel. One line removes 55% of the pixels and
measured 45 to 50% of the frame cost. It is the only change that moved a
target from "missed" to "met".

*Alternative rejected.* UX-11 put the ratio experiment **last** ("only if
step 5 shows the frame is pixel-bound"). The profile shows it is, so it goes
first. Ratio 1.5 is faster still but visibly soft; not proposed as default.

## IP-2 · Build against the stock kit

*Choice.* `tools/build-wasm.bat` targets `wasm_singlethread` and stops
refusing it. The asyncify kit recipe in `WEB.md` retires.

*Why.* Verified here: the stock-kit build starts, signs in, switches pages,
opens a block dialog and closes it with browser Back. That is UX-3's promise
(no `exec()`) holding. The file shrinks 31%.

*Not measured.* The speed gain. There is no asyncify kit in this container to
compare against, so "half again" stays Emscripten's figure, not ours.

## IP-3 · Send less, once

*Choice.* Pre-compress with brotli 11 at build time; serve `.wasm` and `.js`
with a content hash in the name and `Cache-Control: immutable`
(`deploy/Caddyfile.example`). A service worker stays out (UX-11's reason).

*Why.* 8.1 MB on the wire becomes 4.3 MB. A warm start stops asking the
server whether the file changed.

## IP-4 · Fix the instrument

*Choice.* The HUD's `paint` line counts canvas uploads in the page, and adds
"tap to next upload". The C++ paint counter stays for dirty area only.

*Why.* The C++ counter listens for `QEvent::Paint` on the top-level window. A
scrolling child never sends one. It reported 28 paints of 0.13 Mpx while the
canvas received 116 uploads of 2.96 Mpx: it would have told the owner the
scroll was cheap.

## IP-5 · Keep the harness

*Choice.* `tools/webperf/` holds the scripts that produced this file. A fix
is accepted when the same script shows the number move.

*Why.* The web build has no test suite. Without this, "faster" is an opinion.

## 5. Found, but outside the iOS shell's files

These are in shared code. They are recorded here so the owner can decide;
this addendum does not plan them.

| Finding | File | Measured cost | Smallest fix |
|---|---|---|---|
| Stylesheet applied twice at start | `Shell.cpp`, `applyChromeMode` | about 170 ms of the 432 ms start task per extra call | skip when the mode did not change |
| Same pixel filled three times | `AgendaWidget.cpp:431`, the scroll area's auto-fill | part of the 50% | `WA_OpaquePaintEvent` on widgets that paint their own floor |
| Rounded, smooth-edged cards per row | `TaskCardDelegate.cpp:182` | 26% of a task-list frame, plus most of the 9% longjmp | cache the card shape as a pixmap, or square corners on a phone |
| `paintEvent` ignores the dirty rectangle | `AgendaWidget.cpp:422` | paints the whole day for any change | draw only what intersects `event->rect()` |
| Hidden pages refresh on every change | `WeekReviewPage`, `MonthReviewPage`, `GlancePanel` | about 3% of a day change | refresh on show |

## 6. What only an iPhone can say

- The real milliseconds: Safari's engine, its `putImageData`, a real A-series
  chip. Record them with `?probe` (`QA_CHECKLIST.md`), before and after IP-1.
- Cold start. Chromium compiled 16 MB in 0.1 s here; Safari will not.
- Whether ratio 2 looks acceptable on the actual screen.
- Whether the stock kit behaves on iOS as it did in Chromium.

## 7. What this does not fix

IP-1 to IP-3 make the canvas faster. They do not make it feel like iOS:
scrolling is still Qt's imitation, text is still Qt's font. That is **I2**,
and `UI_SPEC_IOS.md` section 4 (option B) is still the only road to it
without a Mac.

## 8. Order

| Step | What | Files | Accepted when |
|---|---|---|---|
| 1 | IP-5, IP-4: harness and HUD | `tools/webperf/`, `web/index.html` | the HUD and the harness agree on upload count |
| 2 | IP-1: ratio cap, `?dpr=` | `web/index.html` | harness: task list at CPU/4, worst gap under 70 ms (was 183 to 217) |
| 3 | IP-2: stock kit | `tools/build-wasm.bat`, `docs/WEB.md` | the first-run checklist passes on the phone |
| 4 | IP-3: brotli, hashed names | build script, `deploy/Caddyfile.example` | HUD `wasm` line: 4.3 MB cold, cache warm |
| 5 | Owner reads `?probe` on the phone | `QA_CHECKLIST.md` | B11 closes with numbers |

---

## 9. Steps 1 and 2: built 2026-12-10

**Built**, all in `web/index.html`:

- **IP-1.** `window.devicePixelRatio` is overridden to `min(device, 2)` before
  `qtLoad`, when the pointer is coarse and the short side is under 600 CSS
  px. `?dpr=N` (1 to 4) wins over the cap; anything else is ignored.
- **IP-4.** Behind `?probe`, the HUD wraps `putImageData` and shows `upload`
  (per second, Mpx each, and `tap`: ms from the last finger lift to the next
  upload), `dirty` (the C++ counter, renamed for what it is) and `ratio`
  (rendered, beside the device's own). Off `?probe` nothing is wrapped.

**Measured after**, same harness, default URL (cap active):

| | Before (ratio 3) | After (ratio 2) |
|---|---|---|
| Upload size | 2.96 Mpx | 1.32 Mpx |
| Day: CPU per frame | 14.8 ms | 8.0 ms |
| Tasks: CPU per frame | 27.0 ms | 13.3 ms |
| Day, CPU/4: gaps over 50 ms, worst | 24 to 34, 100 ms | 0 to 3, 50 ms |
| Tasks, CPU/4: p95 gap, worst gap | 83 to 100 ms, 217 ms | 33 to 50 ms, 67 ms |
| Tasks, CPU/4: gaps over 50 ms | 60 to 66 | 1 to 28 (see below) |

`?dpr=3` restores 2.96 Mpx uploads; `?dpr=9` is ignored. The HUD's `upload`
line and the harness agree (23 to 24 uploads per second in a flick; `dirty`
reads 1).

**Deviation.** Step 2's acceptance line said "at most 1 gap over 50 ms".
That count is not stable: three runs gave 1, 4 and 28. At CPU/4 many
task-list frames now take exactly three screen refreshes (50 ms), so a hair
of jitter moves them across the line. The worst gap is stable (67 ms in
every run), so the acceptance line now uses it.

**Not verified.** No iPhone has run this. Whether Safari honours the
override the way Chromium does, and whether ratio 2 looks sharp enough, are
`QA_CHECKLIST.md` rows. The task list at CPU/4 still has a p95 gap of 33 ms
against a 20 ms target: the remaining cost is section 5.

---

## 10. Steps 3 and 4 in detail (written before the code)

![From the build to the phone](../diagrams/ios_delivery.svg)

*Source: `diagrams/ios_delivery.puml`.*

### IP-2 · The stock kit

| | |
|---|---|
| **Changes** | `tools/build-wasm.bat` looks for `wasm_singlethread` first. If only `wasm_asyncify` is installed it still builds with it and says so: that kit runs the app too, only larger |
| **Docs** | `WEB.md` "THE QT KIT" becomes "which kit"; the 40-minute recipe moves to a short "the old way" note |
| **Not changed** | `CMakeLists.txt`: nothing in it names asyncify |
| **Risk** | a hidden `exec()`. Check: `grep -rn "exec()" src/ | grep -v app.exec` matches comments only (UX-3) |

### IP-3 · Send less, once

*Choice.* One new script, `tools/pack-web.js`, turns a build into `serve/`.
`build-wasm.bat` runs it with the Node that the Emscripten SDK already
ships, so no new tool is installed.

| Step | What the script does | Why |
|---|---|---|
| 1 | Empties `serve/` | no file from an older build is left behind |
| 2 | Copies `ticktimer.wasm`, `ticktimer.js`, `qtloader.js` under a name with 12 hex digits of their SHA-256: `ticktimer.3fa9c1d20b77.wasm` | the name changes exactly when the content does |
| 3 | Writes those names into `index.html`: the two `<script src>` and one small table that `locateFile` reads to find the `.wasm` | `index.html` is the only file that knows the names |
| 4 | Writes a `.br` (brotli 11) and a `.gz` (gzip 9) copy beside each text or wasm file | compressed once, at build time, at the slowest and smallest setting |
| 5 | Prints each file's raw, gzip and brotli size | the number in the docs is the number the script printed |

The server side, `deploy/Caddyfile.example`:

| File | `Cache-Control` | Why |
|---|---|---|
| hashed `.wasm` and `.js` | `public, max-age=31536000, immutable` | a hashed name never changes content, so the phone never asks again |
| `index.html`, `/app/`, the manifest | `no-cache` | one small question per launch: "is there a new build?" |
| icons | 30 days, as today | unchanged |

`file_server` gets `precompressed br gzip`, so Caddy sends the `.br` file as
it is. `encode` stays as the fallback for a browser that accepts neither.

*Why.* Caddy's own `encode` compresses on every request at a fast setting
(8.1 to 8.5 MB). Brotli 11 is too slow for that but free at build time
(4.3 MB). And the Caddyfile already says why `immutable` was not used:
"content-addressed filenames would let us use immutable properly". This is
that change.

*A second gain.* Today a deploy copies three fixed names one after another.
A phone that loads in between gets a new `ticktimer.js` with an old
`ticktimer.wasm`. With hashed names `index.html` names a matching pair, and
it is copied last.

*Alternatives rejected.*
- **A version in the name** (`ticktimer.31.2.0.wasm`): two builds of the same
  version would share a name, and `immutable` would then serve the old one
  for a year.
- **A service worker cache**: UX-11 already defers it, because it adds a third
  copy of "the current version".
- **PowerShell for the script**: Windows PowerShell 5.1 has no brotli.
- **Brotli in Caddy**: stock Caddy cannot encode brotli, only serve it.

*Running the unpacked build still works.* If the table in `index.html` is
empty (nobody ran the script), `locateFile` returns the plain name.

*Deploy rule.* Copy `serve/` with the hashed files **first** and
`index.html` **last**. Old hashed files may be deleted after a day.

*Tests.* `pack-web.js` is run here on the real build, served by a real Caddy
with the example config, and checked with `curl`: `Content-Encoding: br`,
the two `Cache-Control` values, and the app starting in the harness.
`build-wasm.bat` itself cannot be run in this Linux container: it is read,
checked for non-ASCII bytes, and marked not verified on Windows.

---

## 11. Steps 3 and 4: built 2026-12-10

**Built.**
- **IP-2.** `tools/build-wasm.bat` uses `wasm_singlethread`, falls back to an
  installed `wasm_asyncify` with a note, and stops if `build-wasm\` was
  configured with a different kit (a build folder remembers its kit; the
  script would otherwise report the stock kit and build the large app).
- **IP-3.** `tools/pack-web.js`; `web/index.html` gains the `assetNames`
  table and `locateFile`; `deploy/Caddyfile.example` gains
  `precompressed br gzip` and `immutable` for hashed names only.

**Measured**, the packed stock-kit build behind a real Caddy 2.6.2 running
the example config:

| | Before | After |
|---|---|---|
| `.wasm` raw | 23.3 MB | 16.0 MB |
| First visit, everything on the wire | 8.1 to 8.5 MB | **4.40 MB** |
| Reload | a request per file | **148 bytes**: one "not modified" for `index.html` |
| `Content-Encoding` on the `.wasm` | zstd or gzip | `br` (gzip copy for a browser without brotli) |
| `Cache-Control` | `no-cache` everywhere | `immutable` on hashed names, `no-cache` on `index.html`, `/app/`, the manifest |
| A plain `ticktimer.wasm` | served | 404: only hashed names exist |

The app started from that server, resumed its sign-in, synced and scrolled
(the harness, `WEBPERF_URL=.../app/`).

**Deviations.** Two additions to section 10: the "different kit" stop in the
script, and the unit correction in section 2.

**Not verified.**
- `build-wasm.bat` has not been run: this container is Linux. Its two new
  parts (kit choice, the call to `pack-web.js`) were read and checked for
  non-ASCII bytes only. `pack-web.js` itself ran here on the real build.
- The speed gain from dropping asyncify (no asyncify kit here to compare).
- iOS Safari: the stock kit, brotli and the cache rules are all unseen there.
- The live server. Its Caddyfile must be changed by hand to match the
  example **before** a packed build is deployed: with the old config the
  hashed files would be served with no `Cache-Control` and compressed per
  request, which works but gains nothing.
