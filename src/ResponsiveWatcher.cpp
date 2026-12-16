#include "ResponsiveWatcher.h"

#include "Widgets.h"
#include "NavStack.h" // UX-3 - one Back for every surface
#include "Theme.h"    // theme::shade

#include <QApplication> // topLevelWidgets, focusChanged
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTimeEdit>
#include <QDeadlineTimer>
#include <QDialog>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QInputMethod>
#include <QKeyEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle> // alignedRect — centring the "card" fit
#include <QMetaObject>
#include <QStyleOptionComboBox>
#include <QTimer>
#include <QVariant>
#include <QWidget>
#include <QWindow> // the platform window's flags, not the widget's

namespace responsive {
const char* const kModeProperty = "responsiveMode";
const char* const kKeepWithProperty = "keepInViewWith";
} // namespace responsive

// ---- the event --------------------------------------------------------------

QEvent::Type ResponsiveModeEvent::type()
{
    // Registered once, on first use. A function-local static is initialised
    // exactly once and thread-safely, which is what makes this safe to call
    // from anywhere without an init step somewhere else that could be
    // forgotten.
    static const QEvent::Type id =
        static_cast<QEvent::Type>(QEvent::registerEventType());
    return id;
}

ResponsiveModeEvent::ResponsiveModeEvent(responsive::Mode mode, int widthPx)
    : QEvent(type()), m_mode(mode), m_widthPx(widthPx)
{
}

// ---- the pull ---------------------------------------------------------------

responsive::Mode responsive::modeOf(const QWidget* w)
{
    for (const QWidget* p = w; p; p = p->parentWidget()) {
        const QVariant v = p->property(kModeProperty);
        if (v.isValid())
            return static_cast<Mode>(v.toInt());
    }
    return Mode::Expanded;
}

// ---- the watcher ------------------------------------------------------------

ResponsiveWatcher::ResponsiveWatcher(QWidget* container)
    : QObject(container), m_container(container)
{
    container->installEventFilter(this);
    // Do NOT classify here. The container's width is 0 until its first
    // layout pass, and answering now would only mean answering wrong; the
    // first Resize or Show settles it (see m_everClassified).
}

bool ResponsiveWatcher::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_container
        && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
        reclassify();

    return QObject::eventFilter(watched, event); // never consume; only observe
}

void ResponsiveWatcher::reclassify()
{
    int w = m_container->width();

    // On a phone-sized device, judge only the width a person can reach
    // (Responsive.h::reachableWidth). Gated on the DEVICE, deliberately: a
    // desktop window dragged wider than its monitor is a choice its owner
    // made, and this project's rule is that phone work leaves the desktop
    // exactly as it was.
    if (shell::onPhone()) {
        if (const QScreen* screen = QGuiApplication::primaryScreen())
            w = responsive::reachableWidth(
                w, screen->availableGeometry().width());
    }

    // Hysteresis needs a previous answer; the very first call has none, so it
    // asks the memoryless overload. Everything after feeds its own last
    // answer back in, which is what makes a slow drag across a breakpoint
    // settle instead of rattle.
    const responsive::Mode next = m_everClassified
                                      ? responsive::modeFor(w, m_mode)
                                      : responsive::modeFor(w);

    // The coalescer. Resize events arrive in floods during a drag, but mode
    // changes are rare BY CONSTRUCTION, so this one line does the work a
    // debounce timer would — and unlike a timer it costs nothing and delays
    // nothing. (The window-geometry save genuinely needed a timer, because
    // there every event described a decision worth writing. Different
    // problem, different tool.)
    if (m_everClassified && next == m_mode)
        return;

    m_mode = next;
    m_everClassified = true;

    // Stamped before delivery so that anything constructed by a handler —
    // and anything that pulls with modeOf() — sees the new answer, not the
    // old one.
    m_container->setProperty(responsive::kModeProperty, int(m_mode));

    if (m_deliveryQueued)
        return; // already scheduled; it will read the latest m_mode
    m_deliveryQueued = true;

    // QUEUED, NOT DIRECT, and this is the important line in the file.
    //
    // eventFilter runs inside QWidget::setGeometry, inside a layout
    // activation — the layout engine is part-way through arranging children
    // and is walking structures a handler could disturb. Running arbitrary
    // page code there is the same hazard family as the delete-inside-a-signal
    // crash this project already paid for. One hop through the event loop
    // means handlers run when the loop owns the stack and the layout engine
    // has finished.
    //
    // THE COST, so nobody has to rediscover it: a test that resizes and then
    // asserts immediately reads the state BEFORE delivery. Spin the loop
    // first — QCoreApplication::processEvents() or QTest::qWait(0).
    QMetaObject::invokeMethod(this, [this] { deliver(); },
                              Qt::QueuedConnection);
}

namespace {

// Depth-first dispatch, written by hand because Qt does not propagate custom
// events to children the way it does LanguageChange.
//
// The prune is the nesting precondition from the header: a descendant that
// carries the property is itself a watched container, so it owns its subtree
// and this walk stops at its edge. Without it, a widget under two watchers
// would receive two contradictory modes and the last one delivered would win
// at random.
// A HIDDEN WIDGET IS NEVER RE-LAID-OUT, AND ITS MINIMUM STILL COUNTS (31.2.1).
//
// Qt drops a hidden widget's layout work on the floor: updateGeometry()
// skips a hidden widget's parent, and QLayout ignores a LayoutRequest for a
// widget that is not visible. Sensible — until the numbers are read. A
// QStackedWidget's minimum is the largest of ALL its pages, current or not,
// and a top-level window is clamped up to that minimum. So a page built in
// Expanded, then hidden, then told it is Compact keeps the minimum it had
// under the DESKTOP stylesheet: UpcomingPage's four filter chips reported a
// 339px row that was really 210 once recomputed, and the window's minimum
// carried the stale figure. On a 375px iPhone that is the whole clip.
//
// invalidate() then activate(), in that order, on every hidden widget's
// layout in the subtree. activate() alone returns early on a layout that
// still believes it is activated; invalidate() clears that belief, and
// activate() then walks every nested layout (activateRecursiveHelper) and
// recomputes. It does not check visibility — only the event path does. Run
// AFTER the mode signal, because the compact stylesheet is applied by a
// handler of that signal and a recomputation before it would cache the old
// padding a second time.
void relayoutHidden(QWidget* parent)
{
    const QObjectList& children = parent->children();
    for (QObject* child : children) {
        auto* w = qobject_cast<QWidget*>(child);
        if (!w)
            continue;
        if (!w->isVisible() && w->layout()) {
            w->layout()->invalidate();
            w->layout()->activate();
        }
        relayoutHidden(w);
    }
}

void dispatchTo(QWidget* parent, ResponsiveModeEvent& ev)
{
    const QObjectList& children = parent->children();
    for (QObject* child : children) {
        auto* w = qobject_cast<QWidget*>(child);
        if (!w)
            continue;
        if (w->property(responsive::kModeProperty).isValid())
            continue; // governed by its own watcher
        QCoreApplication::sendEvent(w, &ev);
        dispatchTo(w, ev);
    }
}

} // namespace

void ResponsiveWatcher::deliver()
{
    m_deliveryQueued = false;

    ResponsiveModeEvent ev(m_mode, m_container->width());

    // The container hears it too: it is a surface in its own right, and a
    // page stack may well want to know.
    QCoreApplication::sendEvent(m_container, &ev);
    dispatchTo(m_container, ev);

    emit modeChanged(m_mode);

    // Last, once every handler — including the stylesheet swap — has run.
    relayoutHidden(m_container);
}

// ---- dialogs on a phone -----------------------------------------------------

namespace {

// The fit itself: one dialog, one room. Pulled out of the event filter in
// 31.2.1 because it gained a second caller. It used to run once, when a
// dialog was shown, and that was only right while the room could not change
// under an open dialog. The iPhone keyboard changes it: the page now shrinks
// the app to what is visible (web/index.html), and a dialog fitted to the old
// height keeps its bottom half under the keys.
void fitToRoom(QDialog* dialog, const QRect& room)
{
    const QString fit = dialog->property("compactFit").toString();
    if (fit == QLatin1String("none"))
        return;

    // ---- "card": a modal you can see the app BEHIND -----------------------
    // For dialogs that sit OVER content the user is still reading — the block
    // picker over its planner. Filling the screen for those hides the very
    // thing being edited and reads as a page, not a decision.
    //
    // Why this is a declaration and not a size test: the obvious rule is
    // "give a dialog the smaller of what it asks for and what fits", and it
    // is wrong. LoginDialog's minimum is 234px, and shrinking it to that is
    // precisely the "small floating panel adrift on a phone" bug the
    // full-screen fit was introduced to cure. The difference between the two
    // is not how big they are, it is what they ARE: login REPLACES the app
    // for its duration, the picker sits over it. No sizeHint can answer that,
    // so the dialog says.
    if (fit == QLatin1String("card")) {
        if (QLayout* l = dialog->layout())
            l->activate();
        const QSize want =
            dialog->sizeHint().expandedTo(dialog->minimumSizeHint());
        // The inset is what makes it read as a card. It is a nicety, though,
        // and never worth clipping for: a dialog whose hard minimum needs the
        // whole width gets the whole width.
        const int inset = 16;
        const QSize box(qMax(1, room.width() - 2 * inset),
                        qMax(1, room.height() - 2 * inset));
        QSize size = want.boundedTo(box);
        size = size.expandedTo(dialog->minimumSizeHint().boundedTo(room.size()));
        dialog->setGeometry(
            QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, size, room));
        return;
    }

    // ---- "bottom": a sheet fixed to the bottom edge (UI_SPEC.md C33) ------
    // Full width, as tall as its content, never more than nine tenths of
    // the room, so the top of the day it is about stays in view. The dialog
    // declares it through makeBottomSheet() (Widgets.h).
    //
    // Fitted again whenever its content changes height (the LayoutRequest
    // branch in the filter below): the Block / Reserved switch swaps the
    // content in place, and a sheet that kept its first height would either
    // clip the longer side or leave a band of nothing under the shorter.
    if (fit == QLatin1String("bottom")) {
        QLayout* l = dialog->layout();
        if (l)
            l->activate();
        int want = dialog->sizeHint().height();
        // A wrapped label is taller at phone width than its hint admits.
        if (l && l->hasHeightForWidth())
            want = qMax(want, l->totalHeightForWidth(room.width()));
        const int cap = room.height() * 9 / 10;
        int height = qMin(want, cap);
        height = qMax(height, qMin(dialog->minimumSizeHint().height(), cap));
        const QRect box(room.left(), room.bottom() + 1 - height,
                        room.width(), height);
        // Compared first: this also runs from LayoutRequest, and a
        // setGeometry() that changes nothing is the way out of that loop.
        if (dialog->geometry() != box)
            dialog->setGeometry(box);
        return;
    }

    if (fit != QLatin1String("sheet")) {
        // NO TITLE BAR on a dialog that IS the screen (31.2.1). Android never
        // drew one, so nobody noticed that Qt for WebAssembly does: it paints
        // its own frame, with a close button, on every top-level window that
        // is not frameless. On the login screen that × was a trap — closing
        // the gate ends main(), and the tab shows "TickTimer closed".
        //
        // Set on the QWindow, not with QWidget::setWindowFlags(). The widget
        // call goes through setParent(), which on an already-created window
        // marks it uncreated and hidden, and this runs after show. QWindow::
        // setFlags() hands the change straight to the platform window, which
        // on WebAssembly is a CSS class and on Android nothing at all.
        if (QWindow* handle = dialog->windowHandle())
            handle->setFlag(Qt::FramelessWindowHint, true);

        // setGeometry, not showFullScreen(): the dialog stays an ordinary
        // dialog — exec(), reject(), the caller's result handling all
        // unchanged — and only its rectangle differs. A window STATE would
        // have to be undone on a tablet, and "remember to undo the platform
        // tweak" is where these things rot.
        dialog->setGeometry(room);
        return;
    }
    // FULL WIDTH, NATURAL HEIGHT, pinned to the top. Filling the screen is
    // right for a dialog you work inside and wrong for one you type a line
    // into: quick capture became a screenful of white with its hint floating
    // in the middle, spending the whole page on one text field.
    //
    // TAKE THE WIDTH, LEAVE THE VERTICAL POSITION ALONE.
    //
    // Pinning the sheet to the top looked obvious and was wrong twice. Qt
    // reports availableGeometry().y() as 0 on this device — and the parent
    // window's geometry as 0 too — while Android actually draws its status
    // bar over that strip. Anchoring to either put the sheet under the clock
    // and sliced the text field in half. Qt Widgets has no safe-area API to
    // ask, so the honest move is not to pretend we know where the top is.
    //
    // The caller already chose a good y (popup() puts it in the parent's
    // upper third — palette position, clear of any system bar), and that
    // choice needs no help from a phone. Only the WIDTH was ever wrong here.
    dialog->resize(room.width(), dialog->height());
    if (QLayout* l = dialog->layout())
        l->activate();
    const int needed =
        qMax(dialog->sizeHint().height(), dialog->minimumSizeHint().height());
    dialog->setGeometry(room.x(), dialog->y(), room.width(),
                        qMin(needed, room.height()));
}

// ---- every dialog is a surface Back can close (UX-3, slice 1) --------------
// Registered from the SHOW event rather than from each dialog's constructor,
// for the same reason the fitter itself is an application filter: a dialog
// written next year is covered without anyone remembering to call anything.
// The token rides on the dialog as a dynamic property so Hide can find it,
// and destroyed() is connected so a dialog deleted while visible cannot leave
// a stale entry behind. The closer captures a QPointer, never the raw dialog.
namespace {
const char kNavTokenProperty[] = "navStackToken";

void registerWithNavStack(QDialog* dialog)
{
    if (dialog->property(kNavTokenProperty).isValid())
        return; // shown again without a hide in between (a re-fit, a raise)
    QPointer<QDialog> guarded(dialog);
    const int token = NavStack::app().push(dialog->windowTitle(), [guarded]() {
        if (guarded)
            guarded->reject();
    });
    dialog->setProperty(kNavTokenProperty, token);
    QObject::connect(dialog, &QObject::destroyed,
                     [token]() { NavStack::app().remove(token); });
}

void unregisterFromNavStack(QDialog* dialog)
{
    const QVariant token = dialog->property(kNavTokenProperty);
    if (!token.isValid())
        return;
    NavStack::app().remove(token.toInt());
    dialog->setProperty(kNavTokenProperty, QVariant());
}
} // namespace

// ---- the shade behind a pop-up (UI_SPEC C75) --------------------------------
// A layer over the window BEHIND a pop-up, as large as that window. It is a
// child of that window, not of the pop-up: a pop-up can paint only inside its
// own rectangle, and the page is outside it.
//
// Touches pass through it. A modal pop-up takes them from the window behind
// anyway, and quick capture, which is not modal, closes on a tap outside.
//
// It watches two widgets: the window, to keep its size, and the pop-up, to
// leave when that hides. No Q_OBJECT: it declares no signal, slot or property.
class PageShade : public QWidget
{
public:
    PageShade(QWidget* host, QDialog* popup)
        : QWidget(host), m_popup(popup)
    {
        setObjectName(QStringLiteral("pageShade"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        host->installEventFilter(this);
        popup->installEventFilter(this);
        setGeometry(host->rect());
        raise();
        show();
    }
    const QObject* popup() const { return m_popup; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == parent()) {
            if (event->type() == QEvent::Resize)
                setGeometry(parentWidget()->rect());
        } else if (event->type() == QEvent::Hide && !event->spontaneous()) {
            // Spontaneous is the system hiding the app; the pop-up is still
            // open when the app returns, and so is its shade.
            m_popup = nullptr;
            hide(); // before deleteLater(): a discarded child still paints
            deleteLater();
        }
        return QWidget::eventFilter(watched, event);
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        // Over another sheet, follow its round top corners: a square layer
        // would shade the page twice in the two slivers outside them.
        if (parentWidget()->property("compactFit").toString()
            == QLatin1String("bottom")) {
            const qreal r = BottomSheetPainter::kRadius;
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(theme::shade());
            p.drawRoundedRect(QRectF(rect()).adjusted(0, 0, 0, r), r, r);
            return;
        }
        p.fillRect(rect(), theme::shade());
    }

private:
    const QObject* m_popup; // compared, never called through
};

void shadeBehind(QDialog* popup)
{
    QWidget* host = popup->parentWidget() ? popup->parentWidget()->window()
                                          : nullptr;
    if (!host || !host->isVisible())
        return; // nothing is behind it
    for (QWidget* child :
         host->findChildren<QWidget*>(QStringLiteral("pageShade"),
                                      Qt::FindDirectChildrenOnly))
        if (static_cast<PageShade*>(child)->popup() == popup)
            return; // shown again without a hide in between
    new PageShade(host, popup); // owned by the window it covers
}

// A tap on the page behind a modal pop-up gives that page's WINDOW the focus
// on Android, and Qt drops every key sent to a window a modal one blocks. The
// Back key then closed nothing until the pop-up was touched (C75, A37). So
// the focus goes straight back.
void returnFocusToPopup(QWindow* focused)
{
    QWidget* modal = QApplication::activeModalWidget();
    if (!focused || !modal || !shell::onPhone())
        return;
    // Only a window BEHIND it: a list or a menu the pop-up opened is in front
    // and keeps the focus.
    for (QWidget* w = modal->parentWidget(); w; w = w->parentWidget())
        if (w->isWindow() && w->windowHandle() == focused) {
            // Queued: this runs inside the focus change it corrects.
            QMetaObject::invokeMethod(
                modal, [modal]() { modal->activateWindow(); },
                Qt::QueuedConnection);
            return;
        }
}

class CompactDialogFitter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        // ---- ONE Back for everything (UX-3) ----------------------------
        // Android delivers its Back gesture as Qt::Key_Back, to whichever
        // widget has focus. This used to reject() the dialog it landed on
        // and nothing else; SlidePanel caught its own; a pushed page had no
        // back at all. Now the key asks the stack, which knows what is on
        // top. Consumed only when something was open: at the root the key
        // falls through and the platform does what it always did.
        //
        // A list or a menu is above everything in the stack and is not in it,
        // so it is asked first (A43). The release is taken as well: Qt on
        // Android closes the window in front when a Back release is refused,
        // and it forgets the press was taken if a list took it.
        if (event->type() == QEvent::KeyPress
            && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Back) {
            QWidget* list =
                shell::onPhone() ? QApplication::activePopupWidget() : nullptr;
            m_tookBack = list ? list->close() : NavStack::app().back();
            if (m_tookBack)
                return true; // something was open; it is closing
            return QObject::eventFilter(watched, event);
        }
        if (event->type() == QEvent::KeyRelease && m_tookBack
            && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Back) {
            m_tookBack = false;
            return true;
        }

        auto* dialog = qobject_cast<QDialog*>(watched);
        if (!dialog || !dialog->isWindow())
            return QObject::eventFilter(watched, event);

        // Every top-level dialog, on every shell: a QMessageBox, a colour
        // picker, the login gate. On the web this is also what gives the
        // dialog a history entry to swipe back from (WebNav.cpp).
        if (event->type() == QEvent::Show)
            registerWithNavStack(dialog);
        else if (event->type() == QEvent::Hide)
            unregisterFromNavStack(dialog);

        // ONE property, named values, at most one answer (v30.7). This used
        // to be two independent booleans — noCompactFit and compactTopSheet —
        // and adding "card" would have made three mutually-exclusive flags
        // where setting two is legal and means nothing. A closed set of names
        // cannot express the contradiction. Absent reads as "screen", so
        // every dialog that never heard of this property keeps the v30.5
        // behaviour exactly.
        const QString fit = dialog->property("compactFit").toString();
        if (fit == QLatin1String("none"))
            return QObject::eventFilter(watched, event);

        // C75: a pop-up that leaves the page visible shades it. Those are the
        // ones that declare a fit; without one the dialog gets the screen.
        if (event->type() == QEvent::Show && shell::onPhone() && !fit.isEmpty())
            shadeBehind(dialog);

        // (Key_Back used to be answered here with dialog->reject(). It is
        // answered above, for every surface at once, through NavStack.)

        // A bottom sheet follows its content. The same queued fit as Show.
        const bool resized = event->type() == QEvent::LayoutRequest
                             && fit == QLatin1String("bottom")
                             && dialog->isVisible();
        if ((event->type() == QEvent::Show || resized) && shell::onPhone()) {
            // QUEUED — the third time this project has learned the same rule.
            // A Show event arrives BEFORE the widget has been polished and
            // laid out, so sizeHint() still reflects an unstyled widget: the
            // capture field's stylesheet padding had not been applied yet, its
            // hint came back too short, and the sheet squeezed the field until
            // its text was clipped. One hop through the event loop and every
            // size is the real one.
            //
            // QPointer, not a raw pointer: a dialog can be shown and destroyed
            // within one turn of the loop, and this runs after.
            QPointer<QDialog> guarded(dialog);
            QMetaObject::invokeMethod(
                dialog,
                [guarded]() {
                    if (!guarded || !guarded->isVisible())
                        return;
                    if (const QScreen* screen = QGuiApplication::primaryScreen())
                        fitToRoom(guarded, screen->availableGeometry());
                },
                Qt::QueuedConnection);
        }
        return QObject::eventFilter(watched, event);
    }

private:
    bool m_tookBack = false; // the last Back press was ours; so is its release
};

} // namespace

// Scroll the focused widget into view inside every QScrollArea that holds it,
// innermost first. The loop walks the PARENT chain, so an outer area is asked
// to reveal the inner area rather than the field — which is exactly what
// ensureWidgetVisible() needs, since it measures against its own content.
namespace {

// The room as the screen's signal last gave it; a test gives one that no
// offscreen screen will ever report. Null until the first change.
QRect lastRoom;

// A42. A form that fills the screen and does not scroll is cut off by the
// keyboard, and only its window can move. Asked again at every focus and room
// change, and worked out from the window's top each time, so it never drifts.
void slideToShow(QWidget* focused)
{
    auto* dialog = qobject_cast<QDialog*>(focused->window());
    if (!dialog || !shell::onPhone())
        return;
    const QString fit = dialog->property("compactFit").toString();
    if (!fit.isEmpty() && fit != QLatin1String("screen"))
        return; // a sheet or a card has a place of its own
    const QScreen* screen = QGuiApplication::primaryScreen();
    const QRect room = !lastRoom.isNull() || !screen
                           ? lastRoom : screen->availableGeometry();
    const int over = dialog->height() - room.height();
    if (over <= 0)
        return; // it fits, and the fitter put it at the top
    constexpr int kGap = 12; // air between the field and the keys
    const int bottom =
        focused->mapTo(dialog, QPoint(0, focused->height())).y() + kGap;
    const int y = room.top() - qBound(0, bottom - room.height(), over);
    if (dialog->y() != y)
        dialog->move(dialog->x(), y);
}

} // namespace

void responsive::keepInView(QWidget* focused)
{
    if (!focused || !focused->isVisible())
        return;
    QWidget* target = focused;
    auto* with = focused->property(kKeepWithProperty).value<QWidget*>();
    for (QWidget* p = focused->parentWidget(); p; p = p->parentWidget()) {
        auto* area = qobject_cast<QScrollArea*>(p);
        if (area && area->widget() && area->widget()->isAncestorOf(target)) {
            if (with && with->isVisible()
                && area->widget()->isAncestorOf(with)) {
                // Down until the answers' last line shows, but never past
                // the field's own top: where both do not fit, the field and
                // the first answers are what stays.
                const auto yOf = [area](QWidget* w) {
                    return w->mapTo(area->widget(), QPoint(0, 0)).y();
                };
                QScrollBar* bar = area->verticalScrollBar();
                const int top    = yOf(target);
                const int bottom = yOf(with) + with->height();
                const int lowest = bottom - area->viewport()->height();
                bar->setValue(qMin(top, qMax(bar->value(), lowest)));
                with = nullptr; // an outer area is asked for this area
            } else {
                area->ensureWidgetVisible(target);
            }
            target = area;
        }
    }
    slideToShow(focused); // last: the areas above may have moved it
}

void responsive::installCompactDialogFitter(QObject* owner)
{
    // One filter on the application object sees every widget's events, so a
    // dialog written next year is covered without anyone remembering to call
    // anything. The alternative — a line in each of eleven constructors — is
    // eleven chances to forget and no way to notice.
    auto* fitter = new CompactDialogFitter(owner);
    QCoreApplication::instance()->installEventFilter(fitter);
    QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged, fitter,
                     [](QWindow* focused) { returnFocusToPopup(focused); });

    // ...and again whenever the room changes under a dialog that is already
    // up: the iPhone keyboard, a phone turned sideways. The rect comes from
    // the SIGNAL rather than from asking the screen again, so a test can hand
    // it a room no offscreen screen will ever report.
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        QObject::connect(screen, &QScreen::availableGeometryChanged, fitter,
                         [](const QRect& room) {
                             if (!shell::onPhone())
                                 return;
                             const QWidgetList tops =
                                 QApplication::topLevelWidgets();
                             for (QWidget* w : tops) {
                                 auto* dialog = qobject_cast<QDialog*>(w);
                                 if (dialog && dialog->isVisible())
                                     fitToRoom(dialog, room);
                             }
                         });
    }
}

namespace {

// What the keyboard's own signal last said, not what isVisible() says now: the
// system marks it hidden before its last calls into Qt have been answered.
struct KeyboardState {
    bool          open = false;
    QElapsedTimer closed; // invalid until it has closed once
} keyboard;

constexpr int kKeyboardSettleMs = 250;  // its last calls, after "hidden"
constexpr int kKeyboardGiveUpMs = 1000; // "hidden" never came: open anyway

bool keyboardBusy()
{
    return keyboard.open || QGuiApplication::inputMethod()->isVisible()
           || (keyboard.closed.isValid()
               && keyboard.closed.elapsed() < kKeyboardSettleMs);
}

// Is a window that opens now a danger? Not on the web: it has no second thread
// to deadlock with, and a surface must open inside the tap there, or the way
// back is lost (UX-3).
bool mustWaitForKeyboard()
{
    return shell::onPhone() && keyboardBusy()
           && QGuiApplication::platformName() != QLatin1String("wasm");
}

// The arrow of a date field opens its calendar; the rest of it is for typing.
// Asked of the style, as QDateTimeEdit itself asks.
bool opensAWindow(QWidget* w, const QPoint& at)
{
    if (qobject_cast<QComboBox*>(w))
        return true;
    const auto* date = qobject_cast<QDateTimeEdit*>(w);
    if (!date || !date->calendarPopup())
        return false;
    QStyleOptionComboBox option;
    option.initFrom(w);
    option.editable    = true;
    option.subControls = QStyle::SC_All;
    return w->style()->hitTestComplexControl(QStyle::CC_ComboBox, &option, at, w)
           == QStyle::SC_ComboBoxArrow;
}

// A list or a calendar opens inside the control's own press, where no caller
// can wait. So the press waits: it is taken away here and given again, with
// its release, once the keyboard has closed (A41).
class PressAfterKeyboard : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() != QEvent::MouseButtonPress || !watched->isWidgetType()
            || !mustWaitForKeyboard())
            return false;
        auto* w = static_cast<QWidget*>(watched);
        const QPointF at = static_cast<QMouseEvent*>(event)->position();
        if (!w->isEnabled() || !opensAWindow(w, at.toPoint()))
            return false;
        if (m_waiting == w)
            return true; // an impatient second tap
        m_waiting = w;
        responsive::afterKeyboard(w, [this, w, at]() {
            m_waiting = nullptr;
            const QPointF global = w->mapToGlobal(at); // it may have moved
            QMouseEvent press(QEvent::MouseButtonPress, at, global,
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QPointer<QWidget> alive(w);
            QCoreApplication::sendEvent(w, &press);
            if (!alive)
                return;
            QMouseEvent release(QEvent::MouseButtonRelease, at, global,
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(w, &release);
        });
        return true;
    }

private:
    QPointer<QWidget> m_waiting;
};

} // namespace

void responsive::afterKeyboard(QObject* context,
                               const std::function<void()>& then)
{
    if (!mustWaitForKeyboard()) {
        then();
        return;
    }
    QGuiApplication::inputMethod()->hide();
    auto* wait = new QTimer(context); // dies with the context, if that is first
    const QDeadlineTimer giveUp(kKeyboardGiveUpMs);
    QObject::connect(wait, &QTimer::timeout, context, [wait, giveUp, then]() {
        if (keyboardBusy() && !giveUp.hasExpired())
            return;
        wait->stop();
        wait->deleteLater();
        const std::function<void()> run = then; // `then` may end this lambda
        run();
    });
    wait->start(30);
}

void responsive::openAfterKeyboard(QDialog* dialog)
{
    // One tap, one dialog: a second tap during the wait made another of the
    // same kind for the same owner, and it would open over the first.
    static QPointer<QDialog> waiting;
    if (waiting && waiting != dialog && mustWaitForKeyboard()
        && waiting->metaObject() == dialog->metaObject()
        && waiting->parent() == dialog->parent()
        && waiting->objectName() == dialog->objectName()) {
        dialog->deleteLater();
        return;
    }
    waiting = dialog;
    afterKeyboard(dialog, [dialog]() {
        waiting = nullptr;
        dialog->open();
    });
}

void responsive::installCompactFocusKeeper(QObject* owner)
{
    qApp->installEventFilter(new PressAfterKeyboard(owner));
    QInputMethod* input = QGuiApplication::inputMethod();
    QObject::connect(input, &QInputMethod::visibleChanged, owner, [input]() {
        keyboard.open = input->isVisible();
        if (!keyboard.open)
            keyboard.closed.start();
    });

    // Two moments put a focused field out of sight, and they arrive in either
    // order on a phone: the tap that gives it focus, and the keyboard that
    // opens because of that tap and takes the bottom of the screen away.
    //
    // BOTH QUEUED, for the reason the fitter above learned: the keyboard's
    // room change is followed by the refit and the layout pass, and a scroll
    // computed before those finish is computed against the old height.
    // QPointer because focus can leave, and its widget can die, in one turn.
    auto later = [owner](QWidget* w) {
        if (!w || !shell::onPhone())
            return;
        QPointer<QWidget> guarded(w);
        QMetaObject::invokeMethod(
            owner, [guarded]() { responsive::keepInView(guarded); },
            Qt::QueuedConnection);
    };

    QObject::connect(qApp, &QApplication::focusChanged, owner,
                     [later](QWidget*, QWidget* now) { later(now); });

    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        QObject::connect(screen, &QScreen::availableGeometryChanged, owner,
                         [later](const QRect& room) {
                             lastRoom = room;
                             later(QApplication::focusWidget());
                         });
    }
}
