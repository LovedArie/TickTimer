#pragma once
// ---------------------------------------------------------------------------
// WebNav — the web build's door onto NavStack (UX-3, slice 1).
//
// An iPhone home-screen web app has no Back key. What it has is the browser's
// HISTORY: an edge swipe (or a Back button in a desktop browser) pops one
// history entry and fires `popstate`. So the web build mirrors NavStack's
// depth into history — one pushState per open surface — and turns each
// popstate back into NavStack::back(). The JS half lives in web/index.html
// (window.ttNavSync and the popstate listener); this file is the C++ half:
// the observer that reports depth, and the exported function JS calls.
//
// THE RULE THAT DECIDES THE DESIGN: since iOS 16, WebKit SKIPS a history
// entry that was pushed outside user activation and fires no popstate for it
// (WebKit bug 248303 — deliberate, matching Blink). Qt's wasm plugin delivers
// a pointer event synchronously inside the DOM handler, so a push made from
// the slot that opens a dialog still counts as activated; one made from a
// QTimer, from changed(), or from a deleteLater rebuild is dropped silently.
// NavStack pushes synchronously from the Show event / open() call, which is
// why the mirror works at all. Keep it that way.
//
// Everywhere but the web, install() is an empty function: the desktop has
// Esc and a window ×, Android has Key_Back, and neither has a history.
// ---------------------------------------------------------------------------

namespace webnav {

// Hook NavStack::app() to the page's history. Call once, from main(), after
// the application object exists. No-op off the web.
void install();

} // namespace webnav
