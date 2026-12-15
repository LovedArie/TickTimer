#include "TimeRangeEdit.h"

#include "Theme.h"
#include "Widgets.h" // shell::onPhone

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStyle>
#include <QTimeEdit>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace
{
constexpr int kMidnight = 24 * 60;

QTime toClock(int minutes)
{
    // 1440 has no QTime; it is shown as 00:00, which endMinutes() reads back
    // as 1440. The modulo is that one case and nothing else.
    const int m = ((minutes % kMidnight) + kMidnight) % kMidnight;
    return QTime(m / 60, m % 60);
}

int fromClock(QTime t)
{
    return t.isValid() ? t.hour() * 60 + t.minute() : 0;
}

// The field inside a tile (UI_SPEC_DESKTOP.md D25). A plain QTimeEdit steps
// the SECTION under the cursor by one, so Up on the minutes of 06:15 gives
// 06:16; here Up and Down move the whole time by a quarter hour. And a wheel
// turned over a tile that does not have the focus scrolls the page, as it
// would over a label, instead of quietly changing an hour.
//
// No Q_OBJECT: it adds no signal, slot or property, so there is nothing for
// moc to describe. qobject_cast<QTimeEdit*> and findChild<QTimeEdit*> still
// find it, through the base class's meta-object.
class TileTimeEdit final : public QTimeEdit
{
public:
    using QTimeEdit::QTimeEdit;

    void stepBy(int steps) override
    {
        setTime(time().addSecs(steps * 15 * 60));
    }

protected:
    void wheelEvent(QWheelEvent* event) override
    {
        if (hasFocus())
            QTimeEdit::wheelEvent(event);
        else
            event->ignore();
    }
};
} // namespace

TimeRangeEdit::TimeRangeEdit(QWidget* parent)
    : TimeRangeEdit(Look::Fields, parent)
{
}

TimeRangeEdit::TimeRangeEdit(Look look, QWidget* parent)
    : QWidget(parent)
    , m_look(look)
{
    if (m_look == Look::Tiles)
        buildTiles();
    else
        buildFields();
    wire();
}

void TimeRangeEdit::buildFields()
{
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);

    m_start = new QTimeEdit(this);
    m_start->setDisplayFormat(QStringLiteral("HH:mm"));
    m_end = new QTimeEdit(this);
    m_end->setDisplayFormat(QStringLiteral("HH:mm"));

    row->addWidget(m_start);
    row->addWidget(new QLabel(QStringLiteral("–"), this));
    row->addWidget(m_end);
    row->addStretch(1);
}

void TimeRangeEdit::buildTiles()
{
    const bool phone = shell::onPhone();

    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(8);

    // ---- the two tiles (C37) ------------------------------------------------
    auto* tiles = new QHBoxLayout;
    tiles->setSpacing(8);
    const QString captions[2] = {tr("From"), tr("To")};
    for (int which = 0; which < 2; ++which) {
        auto* tile = new QFrame(this);
        tile->setObjectName(QStringLiteral("hourTile"));
        tile->setProperty("tile", which);
        tile->setMinimumHeight(64);
        tile->setCursor(Qt::PointingHandCursor);

        auto* inner = new QVBoxLayout(tile);
        inner->setContentsMargins(10, 6, 10, 6);
        inner->setSpacing(0);

        auto* caption = new QLabel(captions[which], tile);
        caption->setObjectName(QStringLiteral("hourTileCaption"));
        // Clicks on the caption fall through to the tile.
        caption->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto* edit = new TileTimeEdit(tile);
        edit->setDisplayFormat(QStringLiteral("HH:mm"));
        edit->setButtonSymbols(QAbstractSpinBox::NoButtons);
        edit->setAlignment(Qt::AlignCenter);
        edit->setFrame(false);
        if (QLineEdit* line = edit->findChild<QLineEdit*>())
            line->setInputMethodHints(Qt::ImhTime | Qt::ImhPreferNumbers);

        shareRowWidth(edit);
        shareRowWidth(tile);
        inner->addWidget(caption);
        inner->addWidget(edit);
        tiles->addWidget(tile, 1);

        m_tiles[which] = tile;
        (which == 0 ? m_start : m_end) = edit;

        // The tile, the field and the field's inner line edit are three
        // widgets the same tap can land on; all three report here.
        tile->installEventFilter(this);
        edit->installEventFilter(this);
        if (QLineEdit* line = edit->findChild<QLineEdit*>())
            line->installEventFilter(this);

        // C38, C47: on a phone a tile does not take the focus until it is
        // tapped a second time, because focus is what raises the keyboard.
        if (phone) {
            edit->setFocusPolicy(Qt::NoFocus);
            if (QLineEdit* line = edit->findChild<QLineEdit*>())
                line->setFocusPolicy(Qt::NoFocus);
        }
    }
    column->addLayout(tiles);

    m_length = new QLabel(this);
    m_length->setObjectName(QStringLiteral("hourLength"));
    m_length->setStyleSheet(
        QStringLiteral("color:%1;").arg(theme::inkSoft().name()));
    column->addWidget(m_length);

    // ---- the step buttons (C38) ---------------------------------------------
    // Four taps and no drag. A wheel would be a drag inside a surface that
    // scrolls, and the scroller takes those moves before a child sees them.
    auto* steps = new QHBoxLayout;
    steps->setSpacing(8);
    const struct { int minutes; QString text; } kSteps[] = {
        {-60, tr("-1 h")}, {-15, tr("-15")}, {15, tr("+15")}, {60, tr("+1 h")},
    };
    for (const auto& step : kSteps) {
        auto* b = new QPushButton(step.text, this);
        b->setObjectName(QStringLiteral("hourStep"));
        b->setProperty("stepMinutes", step.minutes);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus); // a step never steals a tile's focus
        b->setMinimumHeight(phone ? 48 : 30);
        const int minutes = step.minutes; // by value: the loop variable dies
        connect(b, &QPushButton::clicked, this,
                [this, minutes]() { stepSelected(minutes); });
        shareRowWidth(b);
        steps->addWidget(b, 1);
    }
    column->addLayout(steps);

    // The widget's OWN sheet: Qt prefers it to any inherited rule, whatever
    // the specificity, so the app sheet's field and button rules stay out.
    setStyleSheet(QStringLiteral(
        "QFrame#hourTile { background:#FFFFFF; border:1px solid %1;"
        "  border-radius:12px; }"
        "QFrame#hourTile[chosen=\"true\"] { border:2px solid %2; }"
        "QLabel#hourTileCaption { color:%3; font-size:11px; font-weight:700;"
        "  border:none; background:transparent; }"
        "QTimeEdit { border:none; background:transparent; padding:0;"
        "  font-size:28px; font-weight:700; color:%4; }"
        "QPushButton#hourStep { background:#EEF0ED; border:none;"
        "  border-radius:9px; padding:4px 2px; font-weight:700; }"
        "QPushButton#hourStep:pressed { background:#DDE2DB; }")
        .arg(theme::line().name(), theme::focus().name(),
             theme::inkSoft().name(), theme::ink().name()));
    paintSelection();
}

void TimeRangeEdit::wire()
{
    const auto announce = [this]() {
        refreshLength();
        if (!m_updatingUi)
            emit rangeChanged();
    };
    connect(m_start, &QTimeEdit::timeChanged, this, announce);
    connect(m_end, &QTimeEdit::timeChanged, this, announce);
    connect(m_start, &QTimeEdit::editingFinished,
            this, &TimeRangeEdit::editingFinished);
    connect(m_end, &QTimeEdit::editingFinished,
            this, &TimeRangeEdit::editingFinished);
}

bool TimeRangeEdit::eventFilter(QObject* watched, QEvent* event)
{
    if (m_look != Look::Tiles)
        return QWidget::eventFilter(watched, event);

    // Which tile does `watched` belong to? It is the tile itself, or a
    // widget somewhere inside one.
    int which = -1;
    for (QObject* o = watched; o && o != this; o = o->parent()) {
        if (o == m_tiles[0]) { which = 0; break; }
        if (o == m_tiles[1]) { which = 1; break; }
    }
    if (which < 0)
        return QWidget::eventFilter(watched, event);

    QTimeEdit* edit = which == 0 ? m_start : m_end;

    if (event->type() == QEvent::FocusIn && watched == edit) {
        // Desktop: Tab or a click put the cursor here, so this is the tile
        // the step buttons mean.
        if (m_selected != which) {
            m_selected = which;
            paintSelection();
        }
    } else if (event->type() == QEvent::MouseButtonPress) {
        if (!shell::onPhone()) {
            if (watched == m_tiles[which])
                edit->setFocus(Qt::MouseFocusReason); // a click beside the digits
            return QWidget::eventFilter(watched, event);
        }
        // Phone. First tap: select, and swallow the press so nothing takes
        // the focus. Second tap on the same tile: let the field have it.
        // "Selected" alone is not "tapped": To is selected when the sheet
        // opens, and its first tap must still only select.
        if (m_selected != which || !m_tapped) {
            selectTile(which);
            m_tapped = true;
            return true;
        }
        if (!m_typing) {
            m_typing = true;
            edit->setFocusPolicy(Qt::StrongFocus);
            if (QLineEdit* line = edit->findChild<QLineEdit*>())
                line->setFocusPolicy(Qt::StrongFocus);
            edit->setFocus(Qt::MouseFocusReason);
            // Not swallowed: the press that follows a focus is what asks
            // the platform for its keyboard.
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TimeRangeEdit::selectTile(int which)
{
    if (m_look != Look::Tiles || which < 0 || which > 1)
        return;
    if (which != m_selected && m_typing && shell::onPhone()) {
        // Leaving a tile that was being typed in: it goes back to needing
        // two taps, and gives the keyboard up.
        QTimeEdit* old = m_selected == 0 ? m_start : m_end;
        old->clearFocus();
        old->setFocusPolicy(Qt::NoFocus);
        if (QLineEdit* line = old->findChild<QLineEdit*>())
            line->setFocusPolicy(Qt::NoFocus);
        m_typing = false;
    }
    if (which != m_selected)
        m_tapped = false; // the filter sets it again when a finger chose it
    m_selected = which;
    paintSelection();
}

void TimeRangeEdit::paintSelection()
{
    for (int which = 0; which < 2; ++which) {
        if (!m_tiles[which])
            continue;
        m_tiles[which]->setProperty("chosen", which == m_selected);
        // A dynamic property is not watched by the style: re-polish, or the
        // [chosen="true"] rule goes on matching the old value.
        m_tiles[which]->style()->unpolish(m_tiles[which]);
        m_tiles[which]->style()->polish(m_tiles[which]);
    }
}

void TimeRangeEdit::stepSelected(int minutes)
{
    if (m_look != Look::Tiles)
        return;
    // Clamped to the day, never wrapped: 23:45 plus an hour is the end of
    // the day, not a quarter to one the same morning. Whether From may pass
    // To is still the domain's answer, given at Save.
    if (m_selected == 0)
        m_start->setTime(toClock(qBound(0, startMinutes() + minutes,
                                        kMidnight - 1)));
    else
        m_end->setTime(toClock(qBound(1, endMinutes() + minutes, kMidnight)));
    emit editingFinished();
}

void TimeRangeEdit::refreshLength()
{
    if (!m_length)
        return;
    const int length = endMinutes() - startMinutes();
    QString text;
    if (length > 0) {
        const int h = length / 60, m = length % 60;
        if (h > 0 && m > 0)
            text = tr("%1 h %2 min").arg(h).arg(m);
        else if (h > 0)
            text = tr("%1 h").arg(h);
        else
            text = tr("%1 min").arg(m);
    }
    // Never empty: an empty label has no height, and the sheet would jump.
    m_length->setText(text.isEmpty() ? QStringLiteral(" ") : text);
}

void TimeRangeEdit::setRange(int startMinutes, int endMinutes)
{
    m_updatingUi = true;
    m_start->setTime(toClock(startMinutes));
    m_end->setTime(toClock(endMinutes));
    m_updatingUi = false;
    refreshLength();
}

int TimeRangeEdit::startMinutes() const
{
    return fromClock(m_start->time());
}

int TimeRangeEdit::endMinutes() const
{
    const int m = fromClock(m_end->time());
    return m == 0 ? kMidnight : m;
}

void TimeRangeEdit::setFieldNames(const QString& start, const QString& end)
{
    m_start->setObjectName(start);
    m_end->setObjectName(end);
}
