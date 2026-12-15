#include "TimeRangeEdit.h"

#include "Theme.h"
#include "TimePad.h"
#include "Widgets.h" // shell::onPhone

#include <QEvent>
#include <QFrame>
#include <QGridLayout>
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

        // C38: on a phone a tile NEVER takes the focus. Focus is what raises
        // the phone's keyboard, and an hour is typed on the pad below.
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
    m_stepRow = new QWidget(this);
    auto* steps = new QHBoxLayout(m_stepRow);
    steps->setContentsMargins(0, 0, 0, 0);
    steps->setSpacing(8);
    const struct { int minutes; QString text; } kSteps[] = {
        {-60, tr("-1 h")}, {-15, tr("-15")}, {15, tr("+15")}, {60, tr("+1 h")},
    };
    for (const auto& step : kSteps) {
        auto* b = new QPushButton(step.text, m_stepRow);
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
    column->addWidget(m_stepRow);

    buildPad();
    column->addWidget(m_pad);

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
        "QPushButton#hourStep:pressed { background:#DDE2DB; }"
        "QPushButton#padKey { background:#FFFFFF; border:1px solid %1;"
        "  border-radius:9px; padding:4px 2px; font-size:18px;"
        "  font-weight:700; color:%4; }"
        "QPushButton#padKey:pressed { background:#EEF0ED; }"
        "QPushButton#padKey[padRole=\"erase\"] { font-size:13px; color:%3; }"
        "QPushButton#padKey[padRole=\"done\"] { font-size:13px;"
        "  background:%2; border-color:%2; color:white; }")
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
    } else if (shell::onPhone()
               && (event->type() == QEvent::MouseButtonRelease
                   || event->type() == QEvent::MouseButtonDblClick)) {
        // The rest of the tap goes where its press went: nowhere. A quick
        // second tap arrives as a double click, and a field that received
        // one would select its text.
        return true;
    } else if (event->type() == QEvent::MouseButtonPress) {
        if (!shell::onPhone()) {
            if (watched == m_tiles[which])
                edit->setFocus(Qt::MouseFocusReason); // a click beside the digits
            return QWidget::eventFilter(watched, event);
        }
        // Phone (C38). The FIRST tap selects the tile and opens the pad.
        // The press is swallowed: nothing may take the focus, because a
        // focused field is what asks the phone for its keyboard.
        selectTile(which);
        openPad();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void TimeRangeEdit::selectTile(int which)
{
    if (m_look != Look::Tiles || which < 0 || which > 1)
        return;
    if (which != m_selected) {
        // The pad now types into the other tile, from nothing.
        m_selected = which;
        m_digits.clear();
        m_before = selectedMinutes();
    }
    paintSelection();
}

// ---- the number pad (C38) ---------------------------------------------------

void TimeRangeEdit::buildPad()
{
    const bool phone = shell::onPhone();
    m_pad = new QWidget(this);
    m_pad->setObjectName(QStringLiteral("hourPad"));
    auto* grid = new QGridLayout(m_pad);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(8);
    for (int column = 0; column < 3; ++column)
        grid->setColumnStretch(column, 1); // three equal columns

    const auto key = [this, grid, phone](const QString& text, int row,
                                         int column, const char* role) {
        auto* b = new QPushButton(text, m_pad);
        b->setObjectName(QStringLiteral("padKey"));
        b->setProperty("padRole", QLatin1String(role));
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus); // a key never takes the focus either
        b->setMinimumHeight(phone ? 48 : 34);
        shareRowWidth(b);
        grid->addWidget(b, row, column);
        return b;
    };
    // 1 to 9 in three rows, the way a phone's own pad reads.
    for (int digit = 1; digit <= 9; ++digit) {
        QPushButton* b = key(QString::number(digit), (digit - 1) / 3,
                             (digit - 1) % 3, "digit");
        b->setProperty("padDigit", digit);
        connect(b, &QPushButton::clicked, this,
                [this, digit]() { padDigit(digit); }); // by value
    }
    // Words, not glyphs: the erase arrow is not a mark this app has been
    // seen to draw on the phone.
    QPushButton* erase = key(tr("Erase"), 3, 0, "erase");
    connect(erase, &QPushButton::clicked, this, &TimeRangeEdit::padErase);
    QPushButton* zero = key(QStringLiteral("0"), 3, 1, "digit");
    zero->setProperty("padDigit", 0);
    connect(zero, &QPushButton::clicked, this, [this]() { padDigit(0); });
    QPushButton* done = key(tr("Done"), 3, 2, "done");
    connect(done, &QPushButton::clicked, this, &TimeRangeEdit::closePad);

    m_pad->hide();
}

bool TimeRangeEdit::padOpen() const
{
    // isHidden(), not isVisible(): "was it asked to show" is the question,
    // and isVisible() is false for everything inside a window not yet shown.
    return m_pad && !m_pad->isHidden();
}

void TimeRangeEdit::openPad()
{
    if (m_look != Look::Tiles || padOpen())
        return;
    m_digits.clear();
    m_before = selectedMinutes();
    m_stepRow->hide();
    m_pad->show();
}

void TimeRangeEdit::closePad()
{
    if (!padOpen())
        return;
    m_pad->hide();
    m_stepRow->show();
    m_digits.clear();
    emit editingFinished();
}

void TimeRangeEdit::padDigit(int digit)
{
    if (!padOpen())
        return;
    // A full time is on the tile already: the next digit starts again.
    if (timepad::complete(m_digits))
        m_digits.clear();
    if (!timepad::accepts(m_digits, digit))
        return; // it cannot make a time: the key does nothing
    m_digits += QString::number(digit);
    if (const std::optional<int> minutes = timepad::minutesFor(m_digits))
        setSelectedMinutes(*minutes);
}

void TimeRangeEdit::padErase()
{
    if (!padOpen() || m_digits.isEmpty())
        return;
    m_digits.chop(1);
    // Nothing left: back to what the tile showed before the pad opened.
    const std::optional<int> minutes = timepad::minutesFor(m_digits);
    setSelectedMinutes(minutes ? *minutes : m_before);
}

int TimeRangeEdit::selectedMinutes() const
{
    return m_selected == 0 ? startMinutes() : endMinutes();
}

void TimeRangeEdit::setSelectedMinutes(int minutes)
{
    // Through the field, so timeChanged announces it exactly as a typed
    // edit would. 00:00 on the To tile reads back as the end of the day.
    (m_selected == 0 ? m_start : m_end)->setTime(toClock(minutes));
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
    m_digits.clear();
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
    // The caller changed the hours under the pad (a length pill, the
    // switch): what was half typed no longer describes the tile.
    m_digits.clear();
    m_before = selectedMinutes();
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
