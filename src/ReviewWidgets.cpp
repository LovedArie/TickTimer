#include "ReviewWidgets.h"

#include "Theme.h"
#include "Widgets.h"
#include "AppData.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

// ---- WeekBarsChart -----------------------------------------------------------

WeekBarsChart::WeekBarsChart(QWidget* parent)
    : QWidget(parent)
{
    setMinimumHeight(190);
}

void WeekBarsChart::setDays(QVector<QPair<QDate, stats::Totals>> days)
{
    m_days = std::move(days);
    update();
}

void WeekBarsChart::paintEvent(QPaintEvent*)
{
    if (m_days.isEmpty())
        return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setFont(scaledFont(font(), -1));

    // Scale every bar to the busiest day, so the chart reads relatively.
    qint64 maxTotal = 1;
    for (const auto& d : m_days)
        maxTotal = qMax(maxTotal, d.second.total());

    const int labelBand = 20;
    const int chartH = height() - labelBand;
    const int colW = width() / m_days.size();
    const int barW = qMin(46, colW * 6 / 10);

    for (int i = 0; i < m_days.size(); ++i) {
        const stats::Totals& t = m_days[i].second;
        const int x = i * colW + (colW - barW) / 2;

        const int totalH = int(qint64(chartH - 8) * t.total() / maxTotal);
        const int focusH = t.total() > 0
                               ? int(qint64(totalH) * t.focusSeconds / t.total())
                               : 0;

        // Stacked: focus (green) grows from the floor, break (amber) on top.
        p.setPen(Qt::NoPen);
        if (focusH > 0) {
            p.setBrush(theme::focus());
            p.drawRoundedRect(QRect(x, chartH - focusH, barW, focusH), 4, 4);
        }
        if (totalH - focusH > 0) {
            p.setBrush(theme::brk());
            p.drawRoundedRect(
                QRect(x, chartH - totalH, barW, totalH - focusH), 4, 4);
        }

        p.setPen(theme::inkSoft());
        p.drawText(QRect(i * colW, chartH + 2, colW, labelBand),
                   Qt::AlignHCenter | Qt::AlignTop,
                   m_days[i].first.toString("ddd"));
    }
}

// ---- CategoryPie -------------------------------------------------------------

CategoryPie::CategoryPie(QWidget* parent)
    : QWidget(parent)
{
    setFixedSize(sizeHint());
}

void CategoryPie::setSlices(QVector<Slice> slices)
{
    m_slices = std::move(slices);
    update();
}

void CategoryPie::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);

    qint64 total = 0;
    for (const Slice& s : m_slices)
        total += s.seconds;

    const QRect r = rect().adjusted(2, 2, -2, -2);
    if (total == 0) { // nothing tracked yet — an honest empty ring
        p.setBrush(theme::track());
        p.drawEllipse(r);
        return;
    }

    // QPainter::drawPie counts angles in 1/16th of a degree, starting at
    // 3 o'clock, counter-clockwise. We start at 12 o'clock (90°) like the
    // prototype's conic-gradient and walk clockwise (negative spans).
    int startAngle = 90 * 16;
    for (const Slice& s : m_slices) {
        if (s.seconds <= 0)
            continue;
        const int span = int(-360.0 * 16.0 * double(s.seconds) / double(total));
        p.setBrush(s.color);
        p.drawPie(r, startAngle, span);
        startAngle += span;
    }
}

// ---- MonthGrid ----------------------------------------------------------------

namespace
{
constexpr int kGap  = 6;
constexpr int kDesktopCell = 44;
// PS-3 (design-addendum-phone-sideways.md). A phone's cell is DERIVED from
// the width it is given. It was a fixed 44 (350px of grid: wider than a
// 360px phone, so the month panned sideways), then a fixed 40 (fits 360,
// and leaves a 62px empty strip on a 402px phone). A fixed number fits one
// phone. The two bounds:
//   kMinCell  the grid's MINIMUM width is 7 of these and 6 gaps = 260px,
//             so it can never ask for more than a phone has;
//   kMaxCell  a phone held sideways does not get a grid taller than its
//             screen.
constexpr int kMinCell = 32;
constexpr int kMaxCell = 64;
constexpr int kPhoneHintCell = 40; // only a first guess, before a width exists

// The cell that seven columns and six gaps leave room for, unclamped.
int rawCellFor(int width) { return (width + kGap) / 7 - kGap; }

int cellFor(int width)
{
    if (!shell::onPhone())
        return kDesktopCell;
    return qBound(kMinCell, rawCellFor(width), kMaxCell);
}
constexpr int kHeaderBand = 18;

// Focus level thresholds — same idea as the prototype's four dot levels.
int levelFor(qint64 focusSeconds)
{
    if (focusSeconds <= 0)            return 0;
    if (focusSeconds < 1 * 3600)      return 1; // under an hour
    if (focusSeconds < 3 * 3600)      return 2; // 1–3 h
    return 3;                                    // 3 h+ — a deep day
}
} // namespace

MonthGrid::MonthGrid(QWidget* parent)
    : QWidget(parent)
{
    // PS-3: on a phone the grid takes the width it is offered; its height
    // is then fixed by syncHeight().
    if (shell::onPhone())
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void MonthGrid::setMonth(QDate anyDayInMonth,
                         QVector<QPair<QDate, stats::Totals>> days)
{
    m_month = anyDayInMonth;
    m_days = std::move(days);
    syncHeight(); // a month can have 4, 5 or 6 rows
    updateGeometry();
    update();
}

void MonthGrid::setFirstDayOfWeek(Qt::DayOfWeek day)
{
    if (m_firstDay == day)
        return;
    m_firstDay = day;
    syncHeight();
    updateGeometry(); // the row count can change, not just the pixels
    update();
}

int MonthGrid::rowCount() const
{
    if (!m_month.isValid())
        return 6;
    const QDate first(m_month.year(), m_month.month(), 1);
    // Column of the 1st under the chosen week start — the same modular
    // snap as stats::weekStart, expressed as a column index.
    const int startColumn = (first.dayOfWeek() - int(m_firstDay) + 7) % 7;
    return (startColumn + first.daysInMonth() + 6) / 7;
}

int MonthGrid::heightFor(int width) const
{
    return rowCount() * (cellFor(width) + kGap) + kHeaderBand;
}

QSize MonthGrid::sizeHint() const
{
    if (!shell::onPhone()) // the desktop: 7 fixed cells, each with its gap
        return {7 * (kDesktopCell + kGap), heightFor(0)};
    const int w = width() > 0 ? width() : 7 * kPhoneHintCell + 6 * kGap;
    return {w, heightFor(w)};
}

QSize MonthGrid::minimumSizeHint() const
{
    if (!shell::onPhone())
        return QWidget::minimumSizeHint(); // as before: none of its own
    // What keeps the no-sideways-pan gate true: the least this grid can be
    // asked to fit in, which is less than any phone is wide.
    const int w = 7 * kMinCell + 6 * kGap;
    return {w, heightFor(w)};
}

void MonthGrid::syncHeight()
{
    if (!shell::onPhone())
        return;
    // Square cells: the height is a function of the width. Set as a fixed
    // height from the resize, rather than through heightForWidth, because
    // this widget sits in a page inside a QScrollArea, and a scroll area
    // asks its page for height-for-width only through a size-policy flag
    // the page's layout does not set.
    const int h = heightFor(width());
    if (minimumHeight() != h || maximumHeight() != h)
        setFixedHeight(h);
}

void MonthGrid::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    syncHeight();
}

void MonthGrid::columnSpan(int column, int* left, int* width) const
{
    const int raw = rawCellFor(this->width());
    if (shell::onPhone() && raw >= kMinCell && raw <= kMaxCell) {
        // Each edge from its own exact seventh of the width, not from a
        // rounded cell: seven rounded cells would leave up to 6px over on
        // the right, and the last column must end on the last pixel.
        const int span = this->width() + kGap;
        *left  = column * span / 7;
        *width = (column + 1) * span / 7 - kGap - *left;
        return;
    }
    // The desktop, and a phone past either bound: fixed cells from the left.
    const int cell = cellFor(this->width());
    *left  = column * (cell + kGap);
    *width = cell;
}

QRect MonthGrid::cellRect(int day) const
{
    if (!m_month.isValid() || day < 1)
        return {};
    const QDate first(m_month.year(), m_month.month(), 1);
    const int startColumn = (first.dayOfWeek() - int(m_firstDay) + 7) % 7;
    const int index = startColumn + day - 1;
    const int cell = cellFor(width());
    int left = 0, w = 0;
    columnSpan(index % 7, &left, &w);
    return QRect(left, kHeaderBand + (index / 7) * (cell + kGap), w, cell);
}

void MonthGrid::paintEvent(QPaintEvent*)
{
    if (!m_month.isValid())
        return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setFont(scaledFont(font(), -1.5));

    // Header names rotate with the week-start preference: column c shows
    // the day (firstDay + c). The array stays Monday-anchored (Qt's
    // DayOfWeek numbering) and the index does the rotating.
    static const char* dows[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    p.setPen(theme::inkSoft());
    for (int c = 0; c < 7; ++c) {
        int left = 0, w = 0;
        columnSpan(c, &left, &w); // the header sits over its column
        p.drawText(QRect(left, 0, w, kHeaderBand), Qt::AlignCenter,
                   dows[(int(m_firstDay) - 1 + c) % 7]);
    }

    const QColor levelColors[] = {QColor("#DFE3DD"), theme::brk(),
                                  QColor("#7FC3B4"), theme::focus()};
    const int levelSizes[] = {7, 10, 13, 17};

    const QDate first(m_month.year(), m_month.month(), 1);

    for (int day = 1; day <= first.daysInMonth(); ++day) {
        const QRect cell = cellRect(day);

        p.setPen(theme::line());
        p.setBrush(theme::surface());
        p.drawRoundedRect(cell, 8, 8);

        p.setPen(theme::inkSoft());
        p.drawText(cell.adjusted(6, 4, -4, -4),
                   Qt::AlignLeft | Qt::AlignTop, QString::number(day));

        // byDay from summarizeMonth is indexed from the 1st — day N is
        // simply entry N-1. Positional agreement like this deserves the
        // comment it just got; silent index math is where bugs hide.
        const qint64 focus = (day - 1) < m_days.size()
                                 ? m_days[day - 1].second.focusSeconds
                                 : 0;
        const int lvl = levelFor(focus);
        const int d = levelSizes[lvl];
        p.setPen(Qt::NoPen);
        p.setBrush(levelColors[lvl]);
        p.drawEllipse(cell.center() + QPoint(0, 6), d / 2, d / 2);
    }
}

namespace {
// PS-1b: the review pages' side margin. 26px each side is a desktop's
// breathing room; on a 360px phone it is a seventh of the screen.
int reviewSideMargin() { return shell::onPhone() ? 12 : 26; }
} // namespace

// ---- WeekReviewPage -------------------------------------------------------------

WeekReviewPage::WeekReviewPage(const AppData* data, QWidget* parent)
    : QWidget(parent)
    , m_data(data)
    , m_date(QDate::currentDate())
{
    // PS-1 (design-addendum-phone-sideways.md). This page lives inside a
    // QScrollArea, and a scroll area does not refuse content wider than
    // itself: it pans. Laid out for a desktop, the page asked for 420px on
    // a 360px phone. Three things differ on a phone, all decided here once.
    const bool phone = shell::onPhone();
    const int side = reviewSideMargin();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(side, 18, side, 22);
    layout->setSpacing(14);

    m_focusBox = new StatBox(tr("Focused this week"), theme::focus(), this);
    m_breakBox = new StatBox(tr("Break"), theme::brk(), this);
    m_distractedBox = new StatBox(tr("Distracted"), theme::danger(), this);
    // Three boxes in a row need about 385px. On a phone: Focused on top,
    // the two smaller numbers under it.
    QLayout* statRow = nullptr;
    if (phone) {
        auto* grid = new QGridLayout;
        grid->addWidget(m_focusBox, 0, 0, 1, 2);
        grid->addWidget(m_breakBox, 1, 0);
        grid->addWidget(m_distractedBox, 1, 1);
        statRow = grid;
    } else {
        auto* row = new QHBoxLayout;
        row->addWidget(m_focusBox);
        row->addWidget(m_breakBox);
        row->addWidget(m_distractedBox);
        row->addStretch(1);
        statRow = row;
    }

    m_bars = new WeekBarsChart(this);

    m_pie = new CategoryPie(this);
    m_legend = new QVBoxLayout;
    m_legend->setSpacing(5);
    // Beside the pie on a desktop, UNDER it on a phone: the pie is 140px
    // and a legend row is a life area's whole name. The legend takes the
    // stretch (it used to be followed by one) so that a row gets all the
    // width there is and wraps only when that is not enough.
    auto* pieRow = new QBoxLayout(phone ? QBoxLayout::TopToBottom
                                        : QBoxLayout::LeftToRight);
    pieRow->setSpacing(phone ? 12 : 22);
    pieRow->addWidget(m_pie, 0, Qt::AlignLeft | Qt::AlignTop);
    pieRow->addLayout(m_legend, 1);

    layout->addLayout(statRow);
    layout->addWidget(m_bars);
    layout->addLayout(pieRow);
    layout->addStretch(1);

    connect(m_data, &AppData::changed, this, &WeekReviewPage::refresh);
    refresh();
}

void WeekReviewPage::setDate(QDate anyDayInWeek)
{
    m_date = anyDayInWeek;
    refresh();
}

void WeekReviewPage::setFirstDayOfWeek(Qt::DayOfWeek day)
{
    if (m_firstDay == day)
        return;
    m_firstDay = day;
    refresh(); // the same date now names a different set of seven days
}

void WeekReviewPage::refresh()
{
    const stats::PeriodSummary s =
        stats::summarizeWeek(*m_data, m_date, m_firstDay);

    m_focusBox->setValue(stats::formatSeconds(s.totals.focusSeconds));
    m_breakBox->setValue(stats::formatSeconds(s.totals.breakSeconds));
    m_distractedBox->setValue(
        stats::formatSeconds(s.totals.distractedSeconds));
    m_bars->setDays(s.byDay);

    QVector<CategoryPie::Slice> slices;
    // Clear and rebuild the legend (small enough to rebuild wholesale).
    // Subtlety worth knowing: deleting a QLayout does NOT delete the
    // widgets it managed — they are children of the page, not the layout.
    // So teardown must walk nested items and delete widgets explicitly.
    std::function<void(QLayout*)> clearLayout = [&](QLayout* layout) {
        while (QLayoutItem* item = layout->takeAt(0)) {
            delete item->widget();               // null-safe: delete nullptr is a no-op
            if (QLayout* child = item->layout())
                clearLayout(child);
            delete item;
        }
    };
    clearLayout(m_legend);
    for (const Category& c : m_data->categories()) {
        const qint64 secs = s.byCategory.value(c.id, 0);
        if (secs <= 0)
            continue;
        slices.append({c.color, secs});
        const int pct = s.totals.total() > 0
                            ? int(secs * 100 / s.totals.total())
                            : 0;
        auto* row = new QLabel(
            QStringLiteral("%1  —  %2 (%3%)")
                .arg(c.name, stats::formatSeconds(secs))
                .arg(pct),
            this);
        row->setStyleSheet("font-size:12px;");
        // An unwrapped QLabel's MINIMUM width is its whole text, and this
        // text is the user's own: one long life-area name made the page
        // 400px wider than the phone. Wrapped, and given the row's stretch
        // (in place of a trailing spacer) so it wraps only when it must.
        row->setWordWrap(true);
        auto* icon = new QLabel(this);
        icon->setPixmap(colorDot(c.color, 9));
        auto* line = new QHBoxLayout;
        line->setSpacing(7);
        line->addWidget(icon, 0, Qt::AlignTop);
        line->addWidget(row, 1);
        m_legend->addLayout(line);
    }

    // The week's books must balance: categories now hold FOCUS time only
    // (§3.37), so break and drift join the pie as their own slices — the
    // whole week accounted for, nothing hiding inside a life area. Same
    // helper-lambda shape as the category rows, same amber/danger hues as
    // everywhere else.
    const auto addSink = [&](const QString& name, const QColor& color,
                             qint64 secs) {
        if (secs <= 0)
            return;
        slices.append({color, secs});
        const int pct = s.totals.total() > 0
                            ? int(secs * 100 / s.totals.total())
                            : 0;
        auto* row = new QLabel(QStringLiteral("%1  —  %2 (%3%)")
                                   .arg(name, stats::formatSeconds(secs))
                                   .arg(pct),
                               this);
        row->setStyleSheet("font-size:12px;");
        row->setWordWrap(true); // as the category rows above
        auto* icon = new QLabel(this);
        icon->setPixmap(colorDot(color, 9));
        auto* line = new QHBoxLayout;
        line->setSpacing(7);
        line->addWidget(icon, 0, Qt::AlignTop);
        line->addWidget(row, 1);
        m_legend->addLayout(line);
    };
    addSink(tr("Break"), theme::brk(), s.totals.breakSeconds);
    addSink(tr("Distracted"), theme::danger(), s.totals.distractedSeconds);

    m_pie->setSlices(std::move(slices));
}

// ---- MonthReviewPage ---------------------------------------------------------------

MonthReviewPage::MonthReviewPage(const AppData* data, QWidget* parent)
    : QWidget(parent)
    , m_data(data)
    , m_date(QDate::currentDate())
{
    const int side = reviewSideMargin(); // PS-1b
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(side, 18, side, 22);
    layout->setSpacing(14);

    m_focusBox = new StatBox(tr("Focused this month"), theme::focus(), this);
    // Focus next to distraction at month scale — the app's thesis in one
    // row. (Break is deliberately absent here: at a month's distance, rest
    // is fine and needs no audit; drift is the number worth watching.)
    m_distractedBox = new StatBox(tr("Distracted"), theme::danger(), this);
    auto* statRow = new QHBoxLayout;
    if (shell::onPhone()) {
        // PS-4 (design-addendum-phone-sideways.md): equal halves of the
        // row. With a trailing stretch each card stayed at its text's
        // width and the row stopped at two thirds of the screen, over a
        // grid that runs margin to margin. Same layout and margins as the
        // grid, so the cards' outer edges ARE the grid's edges.
        statRow->addWidget(m_focusBox, 1);
        statRow->addWidget(m_distractedBox, 1);
    } else {
        // A desktop row is 1000px wide: two cards stretched across it
        // would be two long empty boxes. Text width, then the spare room.
        statRow->addWidget(m_focusBox);
        statRow->addWidget(m_distractedBox);
        statRow->addStretch(2);
    }

    m_grid = new MonthGrid(this);

    auto* hint = new QLabel(
        tr("Each dot is a day's focus level — bigger and greener means "
           "deeper focus."),
        this);
    hint->setObjectName("sub");
    // PS-1a: unwrapped, this one sentence was 446px of minimum width and
    // the whole month page panned sideways under it on every phone.
    hint->setWordWrap(true);

    layout->addLayout(statRow);
    // A desktop's grid is 7 fixed cells at the left. A phone's fills the
    // row (PS-3): an alignment here would pin it to its size hint.
    if (shell::onPhone())
        layout->addWidget(m_grid);
    else
        layout->addWidget(m_grid, 0, Qt::AlignLeft);
    layout->addWidget(hint);
    layout->addStretch(1);

    connect(m_data, &AppData::changed, this, &MonthReviewPage::refresh);
    refresh();
}

void MonthReviewPage::setFirstDayOfWeek(Qt::DayOfWeek day)
{
    m_grid->setFirstDayOfWeek(day); // pure forwarding — the grid owns the how
}

void MonthReviewPage::setDate(QDate anyDayInMonth)
{
    m_date = anyDayInMonth;
    refresh();
}

void MonthReviewPage::refresh()
{
    const stats::PeriodSummary s = stats::summarizeMonth(*m_data, m_date);
    m_focusBox->setValue(stats::formatSeconds(s.totals.focusSeconds));
    m_distractedBox->setValue(
        stats::formatSeconds(s.totals.distractedSeconds));
    m_grid->setMonth(m_date, s.byDay);
}
