# Design addendum: option B, a web shell for the iPhone

**Status: PROPOSED 2026-12-10. A decision for the owner. Nothing is built,
and nothing here will be built without a yes.** This is step 4 of
`UI_SPEC_IOS.md` section 8. It can be written now because the contract it
needs (`CorePort`, shells slice S4) exists.

---

## 0. The question

`design-addendum-ios-performance.md` made the canvas about twice as fast.
`design-addendum-ios-shell.md` puts things where an iPhone user looks for
them. Neither changes this table:

| An iPhone user expects | A Qt canvas | Real web elements |
|---|---|---|
| Scroll with momentum and a bounce | imitated | **Safari's own** |
| The system font, at the user's text size | no | **yes** |
| Text selection, autocorrect, the real keyboard | Qt's bridge | **yes** |
| VoiceOver reads the screen | no, one silent picture | **yes** |
| A blurred, translucent tab bar | no | **yes** (`backdrop-filter`) |
| Frames drawn on the graphics chip | no, software | **yes** |

Every "no" has one cause: Qt Widgets paints a picture. The only fix without
a Mac is to let Safari draw the screens.

## IW-1 · Replace the glass in stages, not at once

![The web shell, in three stages](../diagrams/ios_web_shell_stages.svg)

*Source: `diagrams/ios_web_shell_stages.puml`.*

*Choice.* One WebAssembly file throughout. The Qt canvas stays on screen for
every page that has not been redrawn yet, and shrinks as HTML takes over.

| Stage | What becomes HTML | What the user gets | Qt canvas still draws |
|---|---|---|---|
| **W0** | the top bar and the tab bar | real blur, system font in the chrome, taps answered at once | every page |
| **W1** | the Today screen (the spec's wireframe) and the block sheet | native scrolling and text on the screen opened most | Calendar, Tasks, Focus, dialogs |
| **W2** | Tasks, then Focus | the same on two more tabs | Calendar, settings, dialogs |
| **W3** | Calendar day view, capture, login | Qt Widgets can leave the iPhone build | nothing |

*Why stages.* The Qt pages are years of work (drag to move a block, the
reschedule rules, 30 dialogs). Redrawing all of it before shipping any of it
is a rewrite with no user for months. Each stage above ships alone and can
be measured with `tools/webperf`.

*Alternative rejected.* **All at once** (the spec's first wording: "screens
in HTML over the core compiled without Qt Widgets"). Same end, no way to
stop half-way.

## IW-2 · The bridge speaks JSON and has no rules

*Choice.* One C++ file, `WebBridge`, exported to the page. Two directions:

| Direction | Shape | Example |
|---|---|---|
| core to page | a snapshot, as JSON, sent when `dataChanged()` fires | `{"today":[{"id":"…","title":"Gym","start":420,"end":505,"state":"now"}]}` |
| page to core | an intent: a verb and ids | `startFocus("…")`, `setTaskDone("…", true)` |

The page never computes. "Is this block the one under the clock?" is
answered in C++ and arrives as `"state":"now"`.

*Why.* `WEB.md` rejected a JavaScript app because JavaScript would have to
re-implement `AppData`. Here it re-implements nothing: every rule stays in
the core, and the page is glass, the same role a Qt page has today.

*What it asks of `CorePort`.* New read functions, added with do-nothing
defaults (the owner's ruling): today's blocks with their state, the running
timer and time left, today's tasks. These are the rows of `UI_SPEC.md`
section 6. Nothing is removed or re-typed.

*Alternative rejected.* **Exposing `AppData` to JavaScript object by
object.** Hundreds of calls across the boundary, and the page would start
deciding things.

## IW-3 · What it costs, said plainly

| Cost | Size |
|---|---|
| A second kind of glass in the repo: HTML, CSS and plain JavaScript, no framework | new skills to maintain; no build step added |
| Each redrawn screen exists twice (Qt for Android and desktop, HTML for iPhone) | every later change to that screen is made twice |
| Tests | the six suites do not see HTML. The bridge's JSON is testable in `test_ui`; the screens need the harness |
| W0 alone | about the size of the performance work: one bridge file, one HTML bar |
| W1 | larger: the first real screen, the sheet, the bridge's first snapshot |

**Not known.** Whether HTML over the canvas scrolls at 60 frames per second
on a real iPhone while the WebAssembly core is busy. It is expected (Safari
scrolls on its own thread), and W1 is where it gets measured.

## The decision asked

| Answer | Then |
|---|---|
| **Yes to W0** | I write W0's slice in detail (files, tests), you agree, I build it. `IosTabBar`'s table of tabs is reused; only its painting is replaced |
| **Yes, but start at W1** | the Today screen first; the Qt chrome of `design-addendum-ios-shell.md` stays until then |
| **No** | the iPhone stays a Qt canvas: laid out like iOS, drawn like Qt. C and D (a Mac) remain the only road to I2 |

**Recommended: yes to W0, then W1.** W0 is small, shows on the phone the same
day, and proves the two layers can share the screen before a whole screen
depends on it.
