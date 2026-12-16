#pragma once
// ---------------------------------------------------------------------------
// Theme — the prototype's colour palette and the app-wide stylesheet.
//
// WHY one file: the prototype defined its palette once as CSS variables
// (--focus, --break, ...) and every element referenced them. This is the
// C++ twin of that idea. Change "focus green" here and every widget,
// chart, and button follows. Scattered hex literals are how UIs drift
// into inconsistency.
//
// Qt Style Sheets (QSS) are deliberately CSS-like, so most of the
// prototype's styling translates almost line for line.
// ---------------------------------------------------------------------------

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QString>
#include <QStyleHints>

namespace theme
{
inline const QColor bg()      { return QColor("#F1F4F0"); }
inline const QColor surface() { return QColor("#FFFFFF"); }
inline const QColor ink()     { return QColor("#272C33"); }
inline const QColor inkSoft() { return QColor("#616974"); }
inline const QColor line()    { return QColor("#E2E6E0"); }
inline const QColor focus()   { return QColor("#2F7E6E"); } // calm green
inline const QColor brk()     { return QColor("#DD9B4A"); } // warm amber
inline const QColor track()   { return QColor("#EAEDE8"); } // empty bar
inline const QColor danger()  { return QColor("#C25B54"); }
// Over the page behind a pop-up (UI_SPEC C75): ink, a quarter opaque.
inline const QColor shade()   { return QColor(0x27, 0x2C, 0x33, 64); }

// ---- derived colours ---------------------------------------------------
// A category's stored colour is its IDENTITY; how loud it appears on
// screen is PRESENTATION, derived here. Large areas get pastel(), text
// on them gets deep(). Deriving (instead of storing softened colours)
// means any colour the user ever picks renders softly — and existing
// data files need no migration when the look changes.

// Linear blend: t=0 gives a, t=1 gives b. The workhorse of colour math.
inline QColor mix(const QColor& a, const QColor& b, float t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

// Soft surface tint: 80% of the way toward white. For big fills.
inline QColor pastel(const QColor& c) { return mix(c, surface(), 0.80f); }

// The readable companion: same hue, tamed saturation, dark enough for
// text sitting on the pastel. HSL is the natural space for "same colour,
// different loudness" edits — RGB scattering the hue is the classic bug.
inline QColor deep(const QColor& c)
{
    float h = 0, s = 0, l = 0;
    c.getHslF(&h, &s, &l);
    if (h < 0)
        h = 0; // achromatic colours (grays) report hue as -1
    return QColor::fromHslF(h, qMin(s, 0.55f), 0.30f);
}

// A chip of a short choice (UI_SPEC C55): a button with the property
// "choice" set to true, filled green while it is the chosen one. It is not
// in the application's sheet, so a surface that has chips must set this one.
inline QString choiceChips()
{
    return QStringLiteral(
        "QPushButton[choice=\"true\"] { background:#FFFFFF;"
        "  border:1px solid %1; border-radius:9px; padding:4px 2px;"
        "  color:%2; font-weight:600; }"
        "QPushButton[choice=\"true\"]:checked { background:%3;"
        "  border-color:%3; color:white; }")
        .arg(line().name(), inkSoft().name(), focus().name());
}

// The stylesheet, optionally in its NARROW variant.
//
// `compact` used to do one job — take padding OFF the controls whose padding
// is width-critical, so a row of them fits a phone. `UpcomingPage`'s four
// filter chips carried 112px of horizontal padding between them, a third of
// the page's whole minimum width, generous on a desktop and unaffordable at
// 360px.
//
// v30.7 GIVES IT THE OTHER HALF, the one earlier versions kept naming as
// still owed: a MINIMUM HEIGHT, so a thumb can hit what it aims at. The two
// pulls really are opposite — narrower to fit, taller to touch — and the
// reconciliation turns out to be that they act on different axes. Nothing
// here gets wider; things get taller and the width budget is untouched.
// (`everyPageFitsAPhoneScreen` and `everyTouchTargetIsBigEnoughForAThumb`
// are the two gates, and they now hold each other honest.)
//
// WHY EVERY ID IS SPELLED OUT BELOW, which looks like repetition and is not:
// QSS implements CSS specificity, so `QPushButton#primary` in the base sheet
// beats a later, less specific `QPushButton` here. That is exactly why the
// old two-line compact block reached almost nothing — `#primary`, `#quiet`,
// `#danger`, `#segment` and the rest kept their desktop padding no matter
// what the narrow variant said. An ID rule can only be overridden by another
// ID rule.
//
// 48px is 48dp on the phone this is written for (Touch.h explains the
// identity), and 48dp is Material's minimum touch target.
inline QString appStyleSheet(bool compact = false)
{
    // The narrow overrides are appended, not interleaved: later rules win in
    // QSS, so the base sheet stays exactly one readable thing and the diff
    // between desktop and phone is a short list you can read in one go.
    const QString narrow = compact ? QStringLiteral(R"CSS(
        QToolButton#nav { padding: 9px 6px; min-height: 34px; min-width: 36px; }
        QPushButton     { padding: 7px 9px;  min-height: 34px; }

        /* Every ID that overrides padding in the base sheet has to be named
           again here, or specificity leaves it at its desktop height. */
        QPushButton#primary,
        QPushButton#breakBtn,
        QPushButton#quiet,
        QPushButton#segment,
        QPushButton#viewSwitcher,
        QPushButton#attentionStrip,
        QPushButton#pickClose   { min-height: 34px; }

        /* The duration pills of the block picker, and the one control whose
           WIDTH is the problem rather than its height. Up to four sit in a
           single row, and at the desktop's 16px of side padding they came to
           80dp each: 344dp of pills inside a 360dp phone, so the picker
           panned sideways and the last one was off-screen. 6px brings a pill
           to ~60dp — still well past the 48dp minimum, because the target
           here is a wide button, not a square one.
           A separate rule rather than another name in the group above: QSS
           takes the LAST rule of equal specificity, so this overrides the
           padding it inherits and keeps the same min-height. */
        QPushButton#segment { padding: 7px 6px; min-height: 34px; }

        /* Each rule is tuned to its OWN padding, because QSS min-height is
           the CONTENT box: the number that reaches 48 differs per control.
           #headerAction carries 6px top and bottom, so 36 lands on 48.
           Measured by the gate, one run at a time, not calculated.
           min-width too — on the life-areas page this button is a single ≡
           glyph with 4px either side and came to 17dp. Height alone does not
           make a target hittable. */
        QPushButton#headerAction { min-height: 36px; min-width: 40px; }

        /* The delete ✕ of every list row in the app. 4px of padding around a
           12px glyph came to ~22dp — the smallest live target in the app, and
           attached to the most destructive action. */
        QPushButton#danger { padding: 4px 10px; min-height: 40px; }

        /* A checkbox's target is the whole row, label included, so the height
           goes on the control and the indicator only has to be findable — it
           was 13px inside a 20px row.
           Note 48 here, not 34: a QCheckBox has no padding of its own, so
           min-height IS the total. The same property means a different box
           depending on the widget, which is worth knowing before trusting
           any number in this block. */
        QCheckBox { min-height: 48px; }
        QCheckBox::indicator { width: 22px; height: 22px; }

        /* Rows people tap: the life-areas drawer and the settings nav. */
        QTreeWidget#railTree::item      { padding: 12px 6px; }
        QListWidget#settingsNav::item   { padding: 13px 10px; }

        /* NO HOVER WASH ON A TOUCHSCREEN. There is no such thing as hovering
           with a finger: Qt synthesises mouse moves from touch, so a row
           lights up as the finger passes over it during a scroll and then
           STAYS lit, because nothing ever moves the pointer away again.
           Reported as "it hovers over the items instead of actually
           scrolling" — half of which was a real scroll bug and half was this
           afterglow. Selection still shows; only the pointer feedback that a
           phone cannot produce honestly is removed. */
        QTreeWidget#railTree::item:hover    { background: transparent; }
        QListWidget#settingsNav::item:hover { background: transparent; }
    )CSS") : QString();

    return QStringLiteral(R"CSS(
        QMainWindow, QDialog { background: #F1F4F0; }
        QWidget { color: #272C33; font-size: 13px; }

        /* Cards/panels — objectName selector, like a CSS class */
        QFrame#panel {
            background: #FFFFFF;
            border: 1px solid #E2E6E0;
            border-radius: 14px;
        }
        QLabel#h1 { font-size: 19px; font-weight: 800; }
        QLabel#h2 { font-size: 15px; font-weight: 700; }
        QLabel#sub { color: #616974; font-size: 12px; }
        QLabel#stateIdle     { color: #616974; font-weight: 600; }
        QLabel#stateFocusing { color: #2F7E6E; font-weight: 600; }
        QLabel#stateOnBreak  { color: #DD9B4A; font-weight: 600; }
        QLabel#encourage {
            background: rgba(47,126,110,0.08);
            color: #245F53;
            border-radius: 10px;
            padding: 10px 12px;
            font-size: 12px;
        }

        /* Left navigation */
        QToolButton#nav {
            border: none; border-radius: 10px;
            padding: 9px 14px;
            font-weight: 700; font-size: 13px;
            color: #616974; background: transparent;
            text-align: left;
        }
        QToolButton#nav:hover   { background: rgba(47,126,110,0.07); color: #272C33; }
        QToolButton#nav:checked { background: rgba(47,126,110,0.12); color: #2F7E6E; }

        /* Update banner — present but polite: tinted, bordered, no drama. */
        QWidget#updateBanner {
            background: rgba(83,74,183,0.08);
            border: 1px solid rgba(83,74,183,0.25);
            border-radius: 10px;
        }
        QWidget#updateBanner QLabel { color: #3E3A73; font-weight: 600; }
        /* The dismiss must be FINDABLE (owner feedback: the bare ✕ hid).
           A bordered quiet button reads as clickable without shouting. */
        QWidget#updateBanner QPushButton#quiet {
            border: 1px solid rgba(83,74,183,0.35); border-radius: 8px;
            color: #534AB7; font-weight: 700; padding: 4px 0;
        }
        QWidget#updateBanner QPushButton#quiet:hover {
            background: rgba(83,74,183,0.12);
        }

        /* Buttons */
        QPushButton {
            background: #FFFFFF; border: 1px solid #E2E6E0;
            border-radius: 9px; padding: 7px 13px; font-weight: 600;
        }
        QPushButton:hover:enabled { border-color: #2F7E6E; color: #2F7E6E; }
        QPushButton:disabled { color: #AEB4AC; }
        QPushButton#primary {
            background: #2F7E6E; border: none; color: white; padding: 9px 15px;
        }
        QPushButton#primary:hover:enabled { background: #2A7263; color: white; }
        QPushButton#breakBtn {
            background: #DD9B4A; border: none; color: white; padding: 9px 15px;
        }
        QPushButton#breakBtn:hover:enabled { background: #D08F3E; color: white; }
        QPushButton#quiet {
            background: #EEF0ED; border: none; padding: 9px 15px;
        }
        QPushButton#danger {
            background: transparent; border: none; color: #C25B54;
            font-size: 12px; padding: 4px;
        }
        QPushButton#segment {
            border-radius: 0px; border: 1px solid #E2E6E0; padding: 7px 16px;
            background: #FFFFFF; color: #616974; font-size: 12px;
        }
        QPushButton#segment:checked { background: #2F7E6E; color: white; border-color: #2F7E6E; }
        QPushButton#viewSwitcher {
            background: transparent; border: none;
            font-size: 15px; font-weight: 700; color: #272C33;
        }
        QPushButton#viewSwitcher:hover { color: #2F7E6E; }

        QLineEdit, QPlainTextEdit {
            background: #FFFFFF; border: 1px solid #E2E6E0;
            border-radius: 9px; padding: 7px 10px;
        }
        QLineEdit:focus, QPlainTextEdit:focus { border-color: #2F7E6E; }

        QListWidget { border: none; background: transparent; }
        QTreeWidget#railTree { border: none; background: transparent; }
        QTreeWidget#railTree::item {
            padding: 7px 6px; border-radius: 8px; margin: 1px 0;
        }
        QTreeWidget#railTree::item:hover { background: rgba(47,126,110,0.06); }
        QTreeWidget#railTree::item:selected {
            background: rgba(47,126,110,0.12); color: #2F7E6E;
        }

        /* Settings nav (v26.1). Deliberately the SAME selected/hover wash as
           #railTree above: two vertical pickers in one app that highlight
           differently is the kind of small inconsistency that makes a UI feel
           assembled rather than designed. Copied rather than shared because
           QSS has no variables — the duplication is in the stylesheet, not in
           the palette, which still lives in exactly one place. */
        QListWidget#settingsNav { border: none; background: transparent; }
        QListWidget#settingsNav::item {
            padding: 9px 10px; border-radius: 8px; margin: 1px 0;
        }
        QListWidget#settingsNav::item:hover { background: rgba(47,126,110,0.06); }
        QListWidget#settingsNav::item:selected {
            background: rgba(47,126,110,0.12); color: #2F7E6E;
        }
        QScrollArea { border: none; background: transparent; }
        QStatusBar { color: #616974; }

        /* Scrollbars — slim, arrowless, a soft pill. A QScrollBar is made
           of QSS SUB-CONTROLS you style separately: ::handle is the pill
           you drag; ::sub-line/::add-line are the arrow buttons (zero-sized
           here = removed); ::sub-page/::add-page are the track above and
           below the handle (transparent = no boxy groove). */
        QScrollBar:vertical {
            background: transparent; width: 10px; margin: 0;
        }
        QScrollBar::handle:vertical {
            background: #D6DBD4; border-radius: 5px; min-height: 36px;
        }
        QScrollBar::handle:vertical:hover { background: #B9C2B8; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            background: transparent;
        }
        QScrollBar:horizontal {
            background: transparent; height: 10px; margin: 0;
        }
        QScrollBar::handle:horizontal {
            background: #D6DBD4; border-radius: 5px; min-width: 36px;
        }
        QScrollBar::handle:horizontal:hover { background: #B9C2B8; }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
            width: 0px;
        }
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
            background: transparent;
        }
        /* Edge-to-edge on a phone: the day grid runs to the screen edge, so
           the card's frame and rounding come off. Set as a dynamic property
           by PlannerPage::applyLayoutMode, which must unpolish/polish after
           — a property selector never re-evaluates by itself. */
        QFrame#panel[flat="true"] {
            background: #FFFFFF;
            /* The frame goes, but NOT the top edge. That 1px was doing
               separation work between the date bar and the timeline, and
               without it the whole screen reads as one undifferentiated
               sheet of white. The border was load-bearing, not decoration. */
            border: none;
            border-top: 1px solid #E2E6E0;
            border-radius: 0;
        }

        /* The needs-a-block strip: a full-width line that PUSHES the
           timeline down rather than covering it. */
        QPushButton#attentionStrip {
            background: #FBF3E4; color: #8A6314; border: none;
            border-top: 1px solid #EFE2C6; border-bottom: 1px solid #EFE2C6;
            padding: 9px 12px; font-weight: 600; text-align: left;
        }
        QPushButton#attentionStrip:pressed { background: #F6E9CF; }

        /* The Now card (UX-4): the block that is live, and one button. A
           quiet surface until something is tracking, then the focus wash. */
        QFrame#nowCard {
            background: #FFFFFF; border: 1px solid #E2E6E0; border-radius: 10px;
        }
        QFrame#nowCard[tracking="true"] { background: #E3EFEB; border-color: #CBDFD8; }
        QLabel#nowKicker { color: #2F7E6E; font-weight: 700; }
        QLabel#nowTitle  { font-weight: 600; }

        /* The tracking pill (UX-4): the running tracker on every other page.
           Solid focus green - it is the one thing in the app that is
           happening right now. */
        QFrame#trackingPill { background: #2F7E6E; border: none; }
        QLabel#trackingPillText { color: #FFFFFF; font-weight: 600; }
        QPushButton#trackingPillStop {
            background: rgba(255,255,255,0.18); color: #FFFFFF; border: none;
            border-radius: 8px; padding: 5px 12px; font-weight: 600;
        }
        QPushButton#trackingPillStop:pressed { background: rgba(255,255,255,0.30); }

        /* Flat, not a pill. A #EEF2F0 lozenge on a white header is so close
           to the background that only its bottom curve reads — which looks
           like a rendering fault rather than a button. The green word is the
           affordance; it does not need a box. */
        QPushButton#pickClose {
            background: transparent; border: none; color: #616974;
            font-size: 20px; font-weight: 600;
        }
        QPushButton#pickClose:pressed { color: #272C33; }

        QPushButton#headerAction {
            background: transparent; border: none;
            padding: 6px 4px; color: #2F7E6E; font-size: 15px;
            font-weight: 700;
        }
        QPushButton#headerAction:pressed { color: #276B5D; }

        /* v30.7 — the life-area name, dressed as a heading and behaving as a
           button. Same costume trick as #viewSwitcher: it must READ as the
           title of the page, because that is what it is, while being the
           thing you press to change it. No border and no fill; the ▾ is the
           only cue that it does anything, which is the cue every phone
           calendar uses for exactly this. */
        QPushButton#areaSwitcher {
            background: transparent;
            border: none;
            padding: 0px;
            min-height: 48px;
            text-align: left;
            font-size: 15px;
            font-weight: 700;
            color: #272C33;
        }

        QPushButton#areaSwitchBtn {
            background: #EEF2F0; border: none; border-radius: 8px;
            color: #2F7E6E; font-size: 17px; font-weight: 700;
        }

        QPushButton#glanceBtn {
            background: #EEF2F0; border: none; border-radius: 8px;
            padding: 6px 12px; color: #2F7E6E; font-weight: 600;
        }

        /* The phone's bottom navigation (v30.6). A hairline above it is the
           only separation between the bar and the page it sits under. */
        QWidget#mobileNav {
            background: #FFFFFF;
            border-top: 1px solid #E2E6E0;
        }
    )CSS") + narrow;
    // R"CSS(...)CSS" is a C++11 raw string literal: no escaping of quotes
    // or newlines — ideal for embedding a stylesheet.
}

// ---------------------------------------------------------------------------
// THE PALETTE — the second theming layer, and a war story.
//
// Qt themes an app through TWO layers: the stylesheet above (CSS-like rules
// for whatever they mention) and the QPalette (semantic colour roles —
// Window, Base, Text, Highlight… — that the Fusion style uses for
// everything the stylesheet does NOT mention: scroll bars, viewports,
// selections, and any widget with autoFillBackground on).
//
// v3 pinned only the stylesheet and silently INHERITED the palette from
// the operating system. On a dark-mode Windows machine, Qt 6.5+ follows
// the system scheme and hands the app a dark palette — and the calendar's
// agenda turned black. Why the agenda exactly? A sneaky detail:
// QScrollArea::setWidget() turns ON the child widget's autoFillBackground,
// so a widget that never painted a background suddenly fills itself with
// the palette's Window colour. Lesson: a theme must pin BOTH layers, or
// the app's look is decided by whichever machine it runs on.
// ---------------------------------------------------------------------------
inline QPalette appPalette()
{
    QPalette p;
    p.setColor(QPalette::Window,          bg());        // widget backgrounds
    p.setColor(QPalette::WindowText,      ink());       // default text
    p.setColor(QPalette::Base,            surface());   // views, inputs
    p.setColor(QPalette::AlternateBase,   bg());
    p.setColor(QPalette::Text,            ink());       // text in views
    p.setColor(QPalette::Button,          surface());
    p.setColor(QPalette::ButtonText,      ink());
    p.setColor(QPalette::Highlight,       focus());     // selections
    p.setColor(QPalette::HighlightedText, surface());
    p.setColor(QPalette::PlaceholderText, inkSoft());
    p.setColor(QPalette::ToolTipBase,     surface());
    p.setColor(QPalette::ToolTipText,     ink());
    // The Disabled colour group: greyed-out widgets read from these.
    p.setColor(QPalette::Disabled, QPalette::Text,       QColor("#AEB4AC"));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#AEB4AC"));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#AEB4AC"));
    return p;
}

// One entry point that applies the WHOLE theme — style, palette,
// stylesheet — used by main.cpp and the screenshot tool alike, so the two
// can never drift apart (Don't Repeat Yourself applies to setup code too).
inline void applyTheme(QApplication& app)
{
    // Fusion first: Qt's own cross-platform style draws from the palette
    // we set next, giving one identical baseline on every OS.
    QApplication::setStyle(QStringLiteral("Fusion"));
    app.setPalette(appPalette());
    app.setStyleSheet(appStyleSheet());

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Qt 6.8+ can also tell the OS "this app is light" — which flips the
    // WINDOW FRAME (title bar) to light on dark-mode Windows. The API
    // doesn't exist in older Qt, so it's fenced behind a compile-time
    // version check: the preprocessor removes these lines entirely when
    // building against, say, 6.4. This is how one codebase spans Qt
    // versions without #ifdef soup — one guard, at the one spot needed.
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
}
} // namespace theme
