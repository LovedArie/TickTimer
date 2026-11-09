#include "WebNav.h"

#include "NavStack.h"

#include <QtGlobal>

#ifdef Q_OS_WASM

#include <emscripten.h>

// Called by the page when the browser went BACK: close surfaces until the
// app is no deeper than the history entry the browser landed on. Exported by
// name (EMSCRIPTEN_KEEPALIVE keeps the linker from stripping it); index.html
// reaches it as Module._ticktimer_back_to.
//
// A loop, not a single back(): one swipe can skip several entries (iOS skips
// the ones it decided were not user-activated), and the page tells us where
// it ended up rather than how many steps it took.
extern "C" EMSCRIPTEN_KEEPALIVE int ticktimer_back_to(int depth)
{
    NavStack& stack = NavStack::app();
    while (stack.depth() > depth && stack.back()) {
    }
    return stack.depth(); // what is still open, so the page can re-mirror it
}

void webnav::install()
{
    NavStack::app().setObserver([](int depth) {
        // EM_ASM runs the JS synchronously, in the same call stack as the
        // push — which is what keeps a dialog's pushState inside the user
        // activation the WebKit rule demands. The page may not have defined
        // the hook yet during startup; then there is nothing to mirror.
        EM_ASM({ if (window.ttNavSync) window.ttNavSync($0); }, depth);
    });
}

#else

void webnav::install() {}

#endif
