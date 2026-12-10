# webperf: measuring the WebAssembly (iPhone) build

The scripts behind `docs/design-addendum-ios-performance.md`. The web build
has no test suite, so this is how a performance change is accepted: run the
same script before and after, and compare the numbers.

It drives headless Chromium as a 390 x 844 phone at device pixel ratio 3. It
is **not** an iPhone: use it for shares and before/after, and use `?probe` on
the phone for real milliseconds.

| File | What it does |
|---|---|
| `serve.js` | serves a built `serve/` folder on :8099 and passes API calls to `ticktimer-server` on :8080, so page and API share one origin |
| `gen.cpp` | builds a three-month planner (735 blocks, 70 tasks) and prints it as a `PUT /planner` body |
| `init.js` | injected into the page: frame gaps, long tasks, canvas uploads and their size, tap-to-upload time |
| `lib.js` | opens the app in a persistent browser profile (the sign-in survives between runs) |
| `measure.js [rate]` | idle, flick, day change, tab switch, open a block; `rate` is the CPU slowdown (1, 4, 6) |
| `exp.js <ratio or 0> <probe 0 or 1>` | CPU per frame for a fixed flick script, at a device pixel ratio override |
| `prof.js`, `top.py` | CPU profile by function name; needs a build linked with `--profiling-funcs` |

## Run it

```sh
# 1. build the app for WebAssembly (tools/build-wasm.bat, or qt-cmake + ninja)
#    and lay out serve/ as the script does
# 2. start the two servers
ticktimer-server --data /tmp/tt-data --port 8080 &
node tools/webperf/serve.js /path/to/build-wasm/serve &
# 3. make an account, upload the generated planner
curl -X POST localhost:8099/register -H 'Content-Type: application/json' \
     -d '{"username":"perf","password":"perfperf1"}'
#    ...log in the same way, then PUT the output of gen with the token
# 4. sign in once in the profile (tap the fields, type, tap Log in), then
node tools/webperf/measure.js 1
node tools/webperf/measure.js 4
node tools/webperf/exp.js 2 0      # the same flicks at device pixel ratio 2
```

`WEBPERF_WORK` is where the browser profile, screenshots and result files go
(default: the system temp folder). `WEBPERF_URL` is the app's address.

`gen.cpp` links against the objects of the `test_domain` target (the domain
with no Qt Widgets) in place of `tests/test_domain.cpp`.

## Reading the output

| Field | Meaning |
|---|---|
| `p50`, `p95`, `max` | gaps between animation frames, in ms. 16.7 is one frame at 60 Hz |
| `over50` | gaps longer than 50 ms: each is a visible stall |
| `uploads`, `MpxPerUpload` | calls to `putImageData` and their size. Qt 6.11 always sends the whole window |
| `inputToPaint` | ms from a finger lifting to the next upload |
| `mainThreadBusyPct` | includes the browser's own compositing; compare runs, do not read it alone |
