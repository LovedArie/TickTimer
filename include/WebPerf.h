#pragma once
// ---------------------------------------------------------------------------
// WebPerf — the C++ half of the web build's performance HUD (UX-11, slice 2).
//
// "The iPhone web app feels slow" (BACKLOG B11) was unmeasurable: Safari on
// iOS has no console, no long-task observer, and nothing in this app recorded
// when its startup phases happened or how much it paints. The HUD lives in
// web/index.html (`?probe`), drawn in the DOM above the Qt canvas, because
// the house rule for this platform is "anything a phone user must report has
// to be drawn ON THE PAGE". This file is what the C++ contributes to it:
//
//   mark(name)            a named timestamp for a startup phase - main(),
//                         the theme applied, the login shown, the first turn
//                         of the event loop. The page lines them up beside
//                         its own marks (wasm downloaded, compiled, Qt
//                         loaded) and the browser's first-contentful-paint.
//   installPaintCounter() an application-wide event filter that counts
//                         QEvent::Paint and sums the DIRTY AREA of top-level
//                         windows, in device pixels, once a second. On a
//                         DPR-3 phone a full-window frame is ~3 Mpx
//                         rasterised and copied; this is how we learn whether
//                         a scroll frame repaints the viewport or the window.
//
// Both are empty functions off the web, and the counter is installed only
// when TICKTIMER_PROBE is set (which `?probe` sets), so the ordinary app on
// every platform is byte-for-byte unchanged. Nothing here decides anything;
// it reports, which is the probe's whole contract (ProbeOverlay.h).
// ---------------------------------------------------------------------------

namespace webperf {

void mark(const char* name);
void installPaintCounter();

} // namespace webperf
