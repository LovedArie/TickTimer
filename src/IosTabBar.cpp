#include "IosTabBar.h"

#include "MobileNavBar.h" // paintNavIcon: three of the four glyphs are shared
#include "Theme.h"

#include <QAbstractButton>
#include <QHBoxLayout>
#include <QPaintEvent>
#include <QPainter>

// One tab: a glyph over a word. Paints only those two; the bar behind it
// paints the floor, so a tab adds no fill of its own.
class IosTabButton : public QAbstractButton
{
public:
    IosTabButton(IosTabIcon icon, const QString& label, QWidget* parent)
        : QAbstractButton(parent), m_icon(icon)
    {
        setText(label);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(IosTabBar::kBarHeight);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor tint = isChecked() ? theme::focus() : theme::inkSoft();

        // Glyph: 24 pt, 6 pt from the top. Label: 10 pt, under it.
        const QRectF box(width() / 2.0 - 12, 6, 24, 24);
        switch (m_icon) {
        case IosTabIcon::Today:
            // The calendar glyph with today's dot in it. The dot is the
            // whole difference from Calendar, and it is enough: one says
            // "this day", the other "all days".
            paintNavIcon(p, box, NavIcon::Calendar, tint);
            p.setPen(Qt::NoPen);
            p.setBrush(tint);
            p.drawEllipse(QPointF(box.center().x(), box.center().y() + 3.5),
                          2.6, 2.6);
            break;
        case IosTabIcon::Calendar:
            paintNavIcon(p, box, NavIcon::Calendar, tint);
            break;
        case IosTabIcon::Focus:
            paintNavIcon(p, box, NavIcon::Pomodoro, tint);
            break;
        case IosTabIcon::Tasks:
            paintNavIcon(p, box, NavIcon::Upcoming, tint);
            break;
        }

        QFont f = font();
        f.setPixelSize(10);
        f.setWeight(QFont::Medium);
        p.setFont(f);
        p.setPen(tint);
        p.drawText(QRect(0, 32, width(), 14), Qt::AlignHCenter | Qt::AlignTop,
                   text());
    }

    QSize sizeHint() const override { return {64, IosTabBar::kBarHeight}; }
    QSize minimumSizeHint() const override { return {48, IosTabBar::kBarHeight}; }

private:
    IosTabIcon m_icon;
};

IosTabBar::IosTabBar(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("iosTabBar"));
    setAttribute(Qt::WA_OpaquePaintEvent); // paintEvent fills every pixel
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_row = new QHBoxLayout(this);
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setSpacing(0);
    setFixedHeight(kBarHeight);
}

void IosTabBar::addTab(int id, IosTabIcon icon, const QString& label)
{
    auto* b = new IosTabButton(icon, label, this);
    // Reports, never decides: the shell owns what an id opens.
    connect(b, &QAbstractButton::clicked, this, [this, id]() {
        // A click toggles a checkable button. Put the truth back first, so
        // a tab the shell refuses does not stay lit.
        setCurrentTab(m_current);
        emit tabRequested(id);
    });
    m_row->addWidget(b, 1, Qt::AlignTop);
    m_tabs.append({id, b});
}

void IosTabBar::setCurrentTab(int id)
{
    m_current = id;
    for (const Tab& t : m_tabs)
        t.button->setChecked(t.id == id);
}

void IosTabBar::setTabVisible(int id, bool visible)
{
    for (const Tab& t : m_tabs)
        if (t.id == id)
            t.button->setVisible(visible);
}

bool IosTabBar::isTabVisible(int id) const
{
    for (const Tab& t : m_tabs)
        if (t.id == id)
            return !t.button->isHidden();
    return false;
}

QStringList IosTabBar::labels() const
{
    QStringList out;
    for (const Tab& t : m_tabs)
        if (!t.button->isHidden())
            out << t.button->text();
    return out;
}

void IosTabBar::setBottomInset(int px)
{
    px = qBound(0, px, 60);
    m_row->setContentsMargins(0, 0, 0, px);
    setFixedHeight(kBarHeight + px);
}

void IosTabBar::paintEvent(QPaintEvent* event)
{
    QPainter p(this);
    p.fillRect(event->rect(), theme::surface());
    p.fillRect(QRect(0, 0, width(), 1), theme::line()); // the hairline on top
}
