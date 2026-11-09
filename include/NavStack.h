#pragma once
// ---------------------------------------------------------------------------
// NavStack — ONE answer to "what does Back close?" (UX-3, slice 1).
//
// The phone had three different backs and a hole. Android's Back key reached
// a QDialog through the dialog fitter (reject()) and a SlidePanel through its
// own keyPressEvent; a page reached from another page had no back at all;
// and the iPhone web app, which has no Back key, had nothing — a full-screen
// dialog with no Close button was a dead end (BACKLOG B10).
//
// This class is the pure brain under all of them: a stack of CLOSERS. Every
// surface that opens on top of something — a dialog, a drawer, a pushed page
// — pushes a closer when it opens and removes it when it closes by its own
// means. back() pops the top one and runs it. Three doors call back(): the
// phone header's chevron, Android's Key_Back (an application-wide filter),
// and the web build's popstate bridge (WebNav.cpp). None of them knows what
// is open; the stack does.
//
// WHY A STACK OF std::function AND NOT A LIST OF WIDGETS. A closer is the
// surface's OWN idea of closing: reject() for a dialog, closePanel() for a
// drawer, "show the page I came from" for a pushed page. The stack does not
// need to know the type, only how to say "go away" — type erasure is exactly
// the tool for a container of unlike things with one verb in common. The
// price is lifetime: a closer that captures a raw widget pointer outlives
// the widget. Capture a QPointer, and remove() the entry when the surface
// closes itself. (LEARNING.md: "std::function closers and the lifetime they
// capture".)
//
// WHY back() POPS BEFORE IT CLOSES. The closer hides its surface, and hiding
// is what makes the surface call remove(token) — which would find the entry
// already gone and do nothing. Popping first makes that path idempotent and
// lets a closer push something new (a "save your changes?" box) without the
// stack misreading it as the thing it just closed.
//
// WHY ONE PROCESS-WIDE INSTANCE (app()). The Back key arrives before any
// widget is asked and the web's popstate arrives as a bare C call with no
// handle in it; both need a door that exists without being passed around.
// A function-local static is the smallest honest singleton: constructed on
// first use, destroyed after main() returns, no header-order fragility.
// Tests build their own NavStack; nothing here reads app() but the doors.
//
// Core-only on purpose: no QWidget, no QObject. A table of microsecond tests
// in test_domain pins the whole contract.
// ---------------------------------------------------------------------------

#include <QString>

#include <functional>
#include <vector>

class NavStack
{
public:
    using Closer   = std::function<void()>;
    using Observer = std::function<void(int depth)>;

    // Register a surface that is now on top. Returns a token the surface
    // hands back to remove() when it closes by its own means (OK, Cancel,
    // scrim tap, ✕). The label is for diagnostics and tests, nothing else.
    int push(const QString& label, Closer closer);

    // The surface closed itself. Anywhere in the stack, not only the top: a
    // dialog underneath can be closed programmatically. Returns false if the
    // token was not there — which is the normal case right after back().
    bool remove(int token);

    // Pop the top surface and run its closer. False when there was nothing
    // to close, which is the caller's cue to let the platform have the key.
    bool back();

    int     depth() const { return int(m_entries.size()); }
    QString topLabel() const;

    // Called after every change of depth, with the new depth. The web bridge
    // mirrors it into the browser's history; nothing else subscribes.
    void setObserver(Observer observer);

    // The one instance the three doors share. See the header comment.
    static NavStack& app();

private:
    struct Entry
    {
        int     token;
        QString label;
        Closer  closer;
    };

    void notify();

    std::vector<Entry> m_entries;
    int                m_nextToken = 1;
    Observer           m_observer;
};
