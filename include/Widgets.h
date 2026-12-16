#pragma once
// ---------------------------------------------------------------------------
// Widgets — tiny shared UI pieces used by several pages.
//
// The rule of thumb applied here: the moment two screens hand-build the
// same little cluster of labels, extract a widget. "Don't Repeat Yourself"
// applies to UI code exactly as it does to logic.
// ---------------------------------------------------------------------------

#include "ShellKind.h" // shell::onPhone() follows the chosen shell (S1)
#include "Theme.h" // ToggleSwitch paints itself in the app's palette

#include <QAbstractButton> // ToggleSwitch's base
#include <QColor>
#include <QFrame>
#include <QLabel>
#include <QPainter>
#include <QHBoxLayout>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

// Declared here, DEFINED ~180 lines below next to its siblings. ToggleSwitch
// needs it and is the first thing in this file; a member function body is
// allowed to call members declared later in its own class, but a plain
// namespace-scope name has to be visible at the point of use, so the
// declaration has to come first even though the definition need not.
// One declaration, one definition, no duplicated logic.

// A small stat card: a muted caption over a big coloured value —
// the "FOCUSED / 2h 05m" boxes from the prototype's sidebar.
// ---------------------------------------------------------------------------
// ToggleSwitch — the on/off control Android uses and Qt does not ship (v30.7).
//
// A QCheckBox is a square with a tick, which is what a DESKTOP form uses for
// "include this" — a choice you make before pressing OK. Android reserves the
// tick for exactly that and uses a SWITCH for a setting that takes effect the
// instant you touch it, which is what every toggle on the Pomodoro page is.
// Using the wrong one is not decoration: the shape is what tells you whether
// something has already happened.
//
// Painted rather than styled, because a switch needs a knob that MOVES and QSS
// can only fill a rounded rectangle — there is no way to draw the travelling
// circle without an image, and this project ships no image files (the nav bar
// icons are painted for the same reason). Thirty lines of paintEvent beats a
// .qrc and a designer.
//
// No Q_OBJECT, on the StatBox precedent: everything it needs — checkable,
// toggled(), click handling — it inherits from QAbstractButton.
// ---------------------------------------------------------------------------
class ToggleSwitch : public QAbstractButton
{
public:
    explicit ToggleSwitch(QWidget* parent = nullptr)
        : QAbstractButton(parent)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(preferredSize());
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        const int trackH = 32;
        const QRect track(0, (height() - trackH) / 2, width(), trackH);
        const int r = trackH / 2;

        p.setPen(Qt::NoPen);
        p.setBrush(isChecked() ? theme::focus() : theme::track());
        p.drawRoundedRect(track, r, r);

        // The knob sits at whichever end the state names. No animation: a
        // QPropertyAnimation would need Q_OBJECT and a property, and the
        // instant jump reads as responsive rather than cheap at this size.
        const int pad = 3;
        const int d   = trackH - 2 * pad;
        const int x   = isChecked() ? track.right() - pad - d : track.left() + pad;
        p.setBrush(QColor("#FFFFFF"));
        p.drawEllipse(QRect(x, track.top() + pad, d, d));
    }

    QSize sizeHint() const override { return preferredSize(); }

private:
    // The visible switch is a 52x32 track at BOTH sizes. What changes is the
    // invisible padding around it: on a phone the widget is 52x48 so the
    // TARGET meets Material's 48dp minimum without drawing a control that
    // looks oversized — Touch.h's whole argument, that the visual and the
    // target are different questions.
    //
    // A mouse pointer has no such minimum; it lands where it is aimed. Left
    // ungated (v30.7) the padding shipped to the desktop too, where 16px of
    // dead space above and below reads as a toggle floating in a gap rather
    // than a bigger target. paintEvent centres the track in height(), so both
    // sizes draw the identical switch and only the hit area differs.
    static QSize preferredSize()
    {
        return shell::onPhone() ? QSize(52, 48) : QSize(52, 32);
    }
};

class StatBox : public QFrame
{
    // No Q_OBJECT macro: this class declares no signals, slots, or
    // properties of its own, so it doesn't need Qt's meta-object machinery.
    // Leaving the macro out when unneeded is normal Qt practice.
public:
    explicit StatBox(const QString& caption, const QColor& valueColor,
                     QWidget* parent = nullptr)
        : QFrame(parent)
    {
        setObjectName("panel"); // reuse the card styling from the theme

        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(12, 9, 12, 9);
        layout->setSpacing(2);

        auto* captionLabel = new QLabel(caption.toUpper(), this);
        captionLabel->setStyleSheet(
            "color:#616974; font-size:10px; font-weight:600; "
            "letter-spacing:1px; border:none; background:transparent;");

        m_value = new QLabel("0m", this);
        m_value->setStyleSheet(
            QString("color:%1; font-size:19px; font-weight:800; "
                    "border:none; background:transparent;")
                .arg(valueColor.name()));

        layout->addWidget(captionLabel);
        layout->addWidget(m_value);
    }

    void setValue(const QString& text) { m_value->setText(text); }

private:
    QLabel* m_value = nullptr; // child widget: Qt's parent-child ownership
                               // deletes it with us — no delete needed, ever
};

// A round colour swatch as a QPixmap — used as the icon for category dots
// in lists and legends (the prototype's ubiquitous ".dot").
inline QPixmap colorDot(const QColor& color, int diameter = 10)
{
    QPixmap pm(diameter, diameter);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(color);
    p.setPen(Qt::NoPen);
    p.drawEllipse(0, 0, diameter, diameter);
    return pm;
}

// Font-size tweaks — through a helper, never by raw arithmetic. On some
// platforms the default QFont is PIXEL-sized and pointSizeF() returns -1;
// "pointSizeF() - 1.5" then yields an invalid font and a runtime warning.
// A guard in one place beats the same guard remembered in eight places.
inline QFont scaledFont(const QFont& base, qreal deltaPoints,
                        bool bold = false)
{
    QFont f = base;
    qreal pts = f.pointSizeF();
    if (pts <= 0)
        pts = 10.0; // pixel-sized font: adopt a sane point baseline
    f.setPointSizeF(qMax<qreal>(6.0, pts + deltaPoints));
    f.setBold(bold);
    return f;
}

// "9:00 AM" from minutes-after-midnight (handles 1440 -> 12:00 AM).
inline QString timeLabel(int minutesAfterMidnight)
{
    const int mm = minutesAfterMidnight % (24 * 60);
    int hour = mm / 60;
    const int minute = mm % 60;
    const bool am = hour < 12;
    hour %= 12;
    if (hour == 0)
        hour = 12;
    return QStringLiteral("%1:%2 %3")
        .arg(hour)
        .arg(minute, 2, 10, QChar('0'))
        .arg(am ? "AM" : "PM");
}

// "1h 30m" from a slot count.
// NAMING TRAP (learned the hard way): the parameter must NOT be called
// `slots` — Qt defines `slots` (and `signals`, `emit`) as macros for its
// signal/slot syntax, so the name would be macro-erased and the file
// wouldn't compile. Never use those three words as identifiers in Qt code.
inline QString minutesLabel(int minutes)
{
    // THE minutes-to-text formatter (v28.8). Two near-copies of this
    // logic already existed (durationLabel below, DayBriefing's
    // spanLabel) when the SIZE dropdown became a third caller — three
    // shapes of one idea is how "45m" here and "45 min" there happens.
    // durationLabel now delegates; spanLabel keeps its zero-padded
    // briefing style on purpose (a different display contract), with a
    // pointer here.
    const int h = minutes / 60, m = minutes % 60;
    if (h == 0) return QStringLiteral("%1m").arg(m);
    if (m == 0) return QStringLiteral("%1h").arg(h);
    return QStringLiteral("%1h %2m").arg(h).arg(m);
}

// A block's length, in MINUTES (EM-3). It took a count of half-hour rows
// until a block could be 7h15 long; every caller divided by 30 first and
// lost the quarter hour.
inline QString durationLabel(int minutes)
{
    return minutesLabel(minutes);
}

// Host a max-width panel at the top-left with breathing room to its
// right — the standard framing for single-panel pages (Upcoming,
// Special days). Without the wrapper, a QScrollArea would stretch the
// panel to full width and the max-width would be ignored.
inline QWidget* wrapLeft(QWidget* panel)
{
    auto* host = new QWidget;
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(panel, 0, Qt::AlignTop);
    layout->addStretch(1);
    return host;
}

// ---- mobile / compact-screen support (Android addendum) --------------------

#include <QGuiApplication>
#include <QScreen>

#include <string_view>
#include <QAbstractItemView>
#include <QDialog>
#include <QEvent>
#include <QScrollArea>
#include <QFormLayout>
#include <QScroller>

// "Is the SCREEN small?" - the raw reading, by geometry and not by platform.
// (Threshold: a phone's short side is ~360-450 logical px; small laptops
// start well above 600.)
//
// ONE CALLER: shell::pick(), and only the web build's answer depends on it
// (shell::kindFor). Everything else that wants to know "is this a phone?"
// asks shell::onPhone() (ShellKind.h) - the chosen shell, not the screen.
// Slice S6 retired the function that used to sit here and answer both.
inline bool screenIsCompact()
{
    const QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen)
        return false; // headless/offscreen: behave like desktop
    const QRect g = screen->availableGeometry();
    return qMin(g.width(), g.height()) < 600;
}

// "Would a window at this rectangle be reachable on this screen layout?"
// (v23, window-memory arc.) Sibling of shell::onPhone() above — both answer
// a question about SPACE, and neither knows anything about widgets.
//
// The problem it solves: QWidget::restoreGeometry() validates the saved
// blob's FORMAT, never your monitor layout. Close the app on a second
// monitor, unplug it, reopen — the geometry restores faithfully to
// coordinates that no longer exist on any display, and the app looks like it
// failed to start. This is one of the most-reported bugs in desktop software
// and it is always exactly this.
//
// Deliberately PURE: it takes the screen rectangles instead of asking
// QGuiApplication for them. The caller does the impure part (fetching the
// real screens), which means the policy — what counts as reachable — can be
// tested against any monitor layout you can imagine, including ones nobody
// on the team owns. Same split as the domain/UI line the whole project runs
// on, in miniature.
//
// The test is generous on purpose: ANY overlap counts, not containment. A
// window hanging half off the right edge is a legitimate thing to restore —
// the user dragged it there. A window entirely on a monitor that is gone
// is not.
inline bool overlapsAnyScreen(const QRect& frame,
                              const QList<QRect>& screens)
{
    for (const QRect& s : screens)
        if (s.intersects(frame))
            return true;
    return false;
}

// The impure half: today's real screens, as plain rectangles.
// availableGeometry() rather than geometry() — it excludes taskbars and
// docks, so a window "restored" entirely underneath the Windows taskbar
// counts as unreachable, which is the honest answer.
inline QList<QRect> availableScreenRects()
{
    QList<QRect> rects;
    const auto screens = QGuiApplication::screens();
    rects.reserve(screens.size());
    for (const QScreen* s : screens)
        rects.append(s->availableGeometry());
    return rects;
}

// Make a QScrollArea flick-scrollable by finger. QScroller is Qt's kinetic-
// scrolling engine; grabbing the TouchGesture on the VIEWPORT (the widget
// that actually clips and pans the content) makes touch-drags scroll and
// leaves taps to pass through to children as clicks.
//
// Deliberately TouchGesture, NOT LeftMouseButtonGesture: mouse drags keep
// their existing desktop meanings (the agenda's edge-resize drag would be
// stolen by a mouse-gesture scroller). Tradeoff accepted: on a touchscreen
// the agenda scrolls instead of edge-resizing — blocks are still resized
// through the block dialog. Scrolling is the more common gesture by far.
inline void makeTouchScrollable(QScrollArea* area)
{
    QScroller::grabGesture(area->viewport(), QScroller::TouchGesture);
    // No bar on a phone, for the same reason as the item-view overload below:
    // where the drag IS the scroll, a 4dp stripe nobody can grab is
    // decoration with a width. Doing it here rather than at each call site is
    // what finally caught the last of them — the Pomodoro page's wrapper was
    // missed twice because it is a plain QScrollArea rather than a list, and
    // the owner had to report the same stray stripe three times.
    if (shell::onPhone())
        area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

// "Take the share of the row you are given, whatever your text wants."
//
// A QPushButton's minimum width is its text plus padding, and a row of five
// of them has a minimum of five texts. On a 360 screen that minimum is what
// pushes a sheet's right-hand side off the edge. QSizePolicy::Ignored tells
// the layout this widget's width hint is not a demand: with equal stretch
// the row is then divided evenly, at any font.
inline void shareRowWidth(QWidget* w)
{
    QSizePolicy policy = w->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Ignored);
    w->setSizePolicy(policy);
    w->setMinimumWidth(0);
}

// A scroll area that asks for the size of what it holds (UI_SPEC.md C33).
//
// QScrollArea::sizeHint() is a guess that ignores a tall content, and its
// minimum ignores the content on purpose: that is what lets it scroll. A
// bottom sheet needs the first half undone and the second half kept: "as
// tall as my content when there is room, and scrolling when there is not".
//
// The content's own LayoutRequest is the other half. A scroll area is a
// layout root for its widget, so a row appearing INSIDE it changes the
// widget's hint and tells nobody above. updateGeometry() passes it on, and
// the dialog's layout then asks sizeHint() again.
//
// No Q_OBJECT: nothing for moc to describe (no signal, slot or property).
class FitScrollArea : public QScrollArea
{
public:
    using QScrollArea::QScrollArea;

    QSize sizeHint() const override
    {
        if (!widget())
            return QScrollArea::sizeHint();
        const int f = 2 * frameWidth();
        return widget()->sizeHint() + QSize(f, f);
    }
    QSize minimumSizeHint() const override { return QSize(0, 96); }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == widget() && event->type() == QEvent::LayoutRequest)
            updateGeometry();
        return QScrollArea::eventFilter(watched, event);
    }
};

// The close mark of a pop-up's header line (C52). Make it FIRST: a dialog
// gives the focus to its first focusable child, and a text field there would
// raise the phone's keyboard before anything was asked (C47).
// U+00D7, not the prettier U+2715: that one renders as an empty box on
// Android, which is how SlidePanel's mark was found.
inline QPushButton* closeMark(QDialog* dialog)
{
    auto* mark = new QPushButton(QString(QChar(0x00D7)), dialog);
    mark->setFixedSize(32, 32);
    mark->setCursor(Qt::PointingHandCursor);
    mark->setToolTip(QObject::tr("Close"));
    QObject::connect(mark, &QPushButton::clicked, dialog, &QDialog::reject);
    return mark;
}

// Paints a bottom sheet's rounded background (UI_SPEC.md C33).
//
// WHY AN EVENT FILTER AND NOT A STYLE SHEET. Rounded corners on a WINDOW
// need pixels the window leaves unpainted, so the window is translucent
// (WA_TranslucentBackground). That attribute also switches on
// WA_NoSystemBackground, and Qt paints a style sheet's background only as
// part of the system background: the first build of this drew nothing at
// all on the phone, and the calendar showed through the whole sheet. A
// paintEvent() override would do it, but three different dialogs are
// sheets; a filter gives all three the same painter without a shared base
// class. Painting from the filter is legal because it runs INSIDE the
// delivery of the dialog's own Paint event.
//
// Owned by the dialog (its QObject parent), so it dies with it.
class BottomSheetPainter : public QObject
{
public:
    using QObject::QObject;
    static constexpr qreal kRadius = 18; // read by the shade too (C75)

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Paint) {
            auto* sheet = static_cast<QWidget*>(watched);
            QPainter p(sheet);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(theme::bg());
            const QRectF r = sheet->rect();
            const qreal radius = kRadius;
            // Rounded at the top, square at the bottom: the rounded rect is
            // drawn taller than the window and the window clips it.
            p.drawRoundedRect(r.adjusted(0, 0, 0, radius), radius, radius);
            p.setPen(QPen(theme::line(), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, radius), radius,
                              radius);
            // C52: the handle. A mark and nothing else: no sheet is closed
            // by a drag. It sits in the sheet's top margin, so no child
            // widget is under it.
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#C4CBC5"));
            p.drawRoundedRect(QRectF(r.center().x() - 18, 7, 36, 4), 2, 2);
        }
        return QObject::eventFilter(watched, event); // never swallowed
    }
};

// A dialog that is a BOTTOM SHEET on a phone (UI_SPEC.md C33): full width,
// as tall as its content, fixed to the bottom edge, top corners rounded.
// `compactFit` = "bottom" is read by the phone's dialog fitter
// (ResponsiveWatcher). On a desktop this changes nothing at all.
//
// Frameless because a title bar over a sheet is the web build's close mark
// all over again.
inline void makeBottomSheet(QDialog* dialog)
{
    dialog->setProperty("compactFit", "bottom");
    if (!shell::onPhone())
        return;
    dialog->setWindowFlag(Qt::FramelessWindowHint);
    dialog->setAttribute(Qt::WA_TranslucentBackground);
    dialog->installEventFilter(new BottomSheetPainter(dialog));
}

// The same idea for an ITEM VIEW, which is not a QScrollArea and so could not
// use the overload above. Promoted from the one-off in UpcomingPage the moment
// a second consumer appeared (PickActivityDialog's list, which could only be
// scrolled by dragging its scrollbar — unusable with a thumb).
//
// LeftMouseButtonGesture, not TouchGesture, and the difference matters: an
// item view's own gesture is a CLICK that selects, and QScroller separates the
// two by the drag threshold, so a stationary tap still reaches itemClicked
// while a drag pans. ScrollPerPixel is what makes that drag smooth rather than
// row-by-row.
//
// Not universally safe: NeedsBlockCard deliberately does NOT grab, because its
// content is buttons-first and it sits inside another grabbed scroller, where
// two scrollers fight over one press. Neither applies to a plain list.
inline void makeTouchScrollable(QAbstractItemView* view)
{
    // Pixel-smooth rather than row-by-row. The one line that is right on
    // every device: it steals no gesture and reserves no space, it just
    // makes a wheel or a drag move by pixels instead of jumping a whole row.
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);

    // EVERYTHING BELOW IS FOR A FINGER, and a mouse is actively harmed by it
    // — so it is gated, and the gate is the same question the rest of the
    // file asks: how much room is there?
    //
    // This was ungated until now, which made phone work reach the desktop in
    // two ways nobody chose:
    //
    //   * LeftMouseButtonGesture is not TouchGesture. TouchGesture — what the
    //     QScrollArea overload above grabs — is inert under a mouse, which is
    //     why that one was always safe. This one is the opposite: it exists
    //     precisely BECAUSE an item view's own gesture is a mouse click, and
    //     QScroller tells tap from drag by a threshold. On a phone that is
    //     the only thing that works; on a desktop it silently converts a
    //     left-drag into a pan in the Activities rail, the activity picker
    //     and the Settings nav.
    //   * AlwaysOff on the horizontal bar hides the scrollbar without making
    //     the content narrower, so anything too wide becomes unreachable
    //     rather than scrollable. That is exactly the failure v30.8 spent a
    //     release on, arriving through a different door.
    //
    // A desktop with a touchscreen loses finger-scrolling in these lists as a
    // result. Accepted: this project's devices are two phones and a mouse-
    // driven Windows desktop, and a mouse user losing drag in three lists is
    // a certainty against a hypothetical.
    if (!shell::onPhone())
        return;

    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // ...and the VERTICAL one too on a phone (v30.7). It was left on, so
    // every touch list in the app reserved a 4dp stripe of track down its
    // right edge — visible on the planner, the life areas and the task
    // lists alike, which is why it read as a stray artifact rather than a
    // scrollbar. Where the drag IS the scroll, a bar you cannot grab is
    // decoration with a width.
    //
    // Here rather than at each call site, because every caller of this
    // function has already declared the thing it is asking for: "this list
    // is scrolled by finger."
    view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QScroller::grabGesture(view->viewport(), QScroller::LeftMouseButtonGesture);
}

// A QFormLayout puts its label beside its field, which needs room for the
// longest label PLUS the widest field on one line — "Also flag anything due
// within" plus a combo box is already past 360dp before any margin. Qt's own
// answer is WrapAllRows: the label moves ABOVE its field, and the row's
// minimum width becomes the wider of the two rather than their sum. That is
// the standard phone form and it costs one line per form.
//
// Called at build time rather than from a ResponsiveModeEvent handler for a
// reason the watcher states: a mode handler may only do reversible things,
// and this one is — but a settings dialog on a phone is full-screen for its
// whole life, so there is no second arrangement to swap back to.
inline void makePhoneFriendly(QFormLayout* form)
{
    if (!shell::onPhone())
        return;
    form->setRowWrapPolicy(QFormLayout::WrapAllRows);
    // With labels on their own line the columns no longer need to align
    // across rows, and letting each field span the full width is what
    // actually reclaims the space.
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setLabelAlignment(Qt::AlignLeft);
}
