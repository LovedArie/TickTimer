#include "ChoiceList.h"

#include "AppData.h"
#include "TapGuard.h"
#include "Theme.h"
#include "Widgets.h"
#include "ResponsiveWatcher.h"

#include <QApplication>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace
{
// What a row carries besides its text. Two ids from two id spaces must
// never be told apart by string-sniffing, so the KIND rides in its own role.
constexpr int kIdRole   = Qt::UserRole;
constexpr int kKindRole = Qt::UserRole + 1; // "activity" or "task"

constexpr int kCardInset   = 12; // C42: the text, in from the card's edge
constexpr int kPhoneRow    = 56; // C42
constexpr int kPhoneHeader = 40; // C42: a life area's name
constexpr int kCardPad     = 6;  // inside the card, above and below

// C42: a task row says "task" and its due date in grey at the right. It
// said so with a box glyph (U+2610) before, which Android does not have.
//
// A delegate is the object a view asks to PAINT each row; the item only
// holds data. Overriding paint() is how one row gets two alignments without
// a widget per row.
class ChoiceDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& given,
               const QModelIndex& index) const override
    {
        // C42, phone: the text sits 12 in from the card's edge, and a thin
        // line parts two rows. The option is a COPY, so shrinking its rect
        // moves what the base class draws without touching the view.
        QStyleOptionViewItem option = given;
        if (shell::onPhone()) {
            option.rect.adjust(kCardInset, 0, -kCardInset, 0);
            if (index.row() < index.model()->rowCount() - 1) {
                painter->save();
                painter->setPen(theme::line());
                painter->drawLine(option.rect.bottomLeft(),
                                  option.rect.bottomRight());
                painter->restore();
            }
        }
        const QString tail = index.data(ChoiceList::kTailRole).toString();
        if (tail.isEmpty()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        // The row is painted over two rectangles: the name by the base
        // class in what is left, the tail by hand in what it needs.
        const int tailWidth =
            option.fontMetrics.horizontalAdvance(tail) + 12;
        QStyleOptionViewItem left = option;
        left.rect.setRight(option.rect.right() - tailWidth);
        QStyledItemDelegate::paint(painter, left, index);

        painter->save();
        painter->setPen(theme::inkSoft());
        painter->setFont(option.font);
        painter->drawText(option.rect.adjusted(0, 0, -6, 0),
                          Qt::AlignRight | Qt::AlignVCenter, tail);
        painter->restore();
    }
};
} // namespace

void choices::forEach(const AppData& data, const QString& needle,
                      const ActivityFn& onActivity, const TaskFn& onTask)
{
    const auto keeps = [&needle](const QString& name) {
        return needle.isEmpty() || name.contains(needle, Qt::CaseInsensitive);
    };
    const auto walk = [&](const Category& c) {
        for (const Activity& a : data.activities()) {
            if (a.archived)
                continue; // retired types never appear in the picker
            if (a.categoryId == c.id && keeps(a.name))
                onActivity(a, c);
        }
        // Open tasks of this life area, after its activities. tasksIn() is
        // already sorted by urgency; done tasks are skipped (you don't PLAN
        // finished work).
        for (const Task* t : data.tasksIn(c.id))
            if (!t->done && keeps(t->title))
                onTask(*t, c);
    };

    // Folders first, each folder's life areas: exactly the rail's order.
    // Raw creation order once sank a user's own categories to the bottom,
    // below the visible area, where they looked "missing".
    for (const Folder& f : data.folders()) {
        if (f.archived)
            continue; // v31: a retired semester is not plannable either
        for (const Category& c : data.categories())
            if (c.folderId == f.id && !data.categoryHidden(c))
                walk(c); // retired life areas: not plannable
    }
    // Then the top-level (folder-less) ones.
    for (const Category& c : data.categories())
        if (c.folderId.isEmpty() && !data.categoryHidden(c))
            walk(c);
}

QDialog* choices::openScreen(
    QWidget* owner, const AppData* data, const QString& title, Kinds kinds,
    const std::function<void(const QString&, bool)>& picked)
{
    // No compactFit is declared, so the phone's fitter gives it the whole
    // screen, and it registers with the way back like every other dialog.
    // open(), never exec() (UX-3); it deletes itself.
    // It may be waiting for the keyboard (A40): a second tap adds no second one.
    if (auto* waiting = !owner ? nullptr : owner->findChild<QDialog*>(
            QStringLiteral("pickAllScreen"), Qt::FindDirectChildrenOnly))
        return waiting;
    auto* screen = new QDialog(owner);
    screen->setObjectName(QStringLiteral("pickAllScreen"));
    screen->setAttribute(Qt::WA_DeleteOnClose);
    screen->setWindowTitle(title);

    auto* layout = new QVBoxLayout(screen);
    layout->setContentsMargins(16, 14, 16, 14); // C34
    layout->setSpacing(12);

    QPushButton* closeBtn = closeMark(screen); // first: it takes the focus
    auto* heading = new QLabel(title, screen);
    heading->setObjectName("h2");
    auto* titleRow = new QHBoxLayout;
    titleRow->addWidget(heading, 1);
    titleRow->addWidget(closeBtn, 0, Qt::AlignTop);
    layout->addLayout(titleRow);

    auto* search = new QLineEdit(screen);
    search->setObjectName(QStringLiteral("pickAllSearch"));
    search->setPlaceholderText(QObject::tr("Search"));
    search->setClearButtonEnabled(true);
    layout->addWidget(search);

    auto* list = new ChoiceList(data, screen, kinds);
    list->setObjectName(QStringLiteral("pickAllList"));
    layout->addWidget(list, 1);
    QObject::connect(search, &QLineEdit::textChanged,
                     list, &ChoiceList::setFilter);
    QObject::connect(list, &ChoiceList::chosen, screen,
                     [screen, picked](const QString& id, bool isTask) {
                         picked(id, isTask);
                         screen->close();
                     });
    responsive::openAfterKeyboard(screen);
    return screen;
}

ChoiceList::ChoiceList(const AppData* data, QWidget* parent,
                       choices::Kinds kinds)
    : QListWidget(parent)
    , m_data(data)
    , m_kinds(kinds)
{
    setItemDelegate(new ChoiceDelegate(this));
    setSelectionMode(QAbstractItemView::SingleSelection);
    makeTouchScrollable(this);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    if (shell::onPhone()) {
        setFrameShape(QFrame::NoFrame);
        // C42: one white card with rounded corners, like an hour tile. The
        // selector is the class, so it holds whatever the list is named.
        setStyleSheet(QStringLiteral(
            "ChoiceList { background:#FFFFFF; border:1px solid %1;"
            "  border-radius:12px; padding:%2px 0px; }")
            .arg(theme::line().name()).arg(kCardPad));
        // C50: the list is watched, not changed. The filter only measures.
        viewport()->installEventFilter(this);
    }
    connect(this, &QListWidget::itemClicked,
            this, &ChoiceList::onItemClicked);
    rebuild();
}

void ChoiceList::setFilter(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed == m_filter)
        return;
    m_filter = trimmed;
    rebuild();
}

void ChoiceList::rebuild()
{
    clear();
    const bool phone  = shell::onPhone();
    const bool search = !m_filter.isEmpty();

    // A life area's name is a row of its own, added before its first row.
    // Search results are one flat list, with no names.
    QString headed;
    const auto header = [&](const Category& c) {
        if (search || c.id == headed)
            return;
        headed = c.id;
        auto* item = new QListWidgetItem(c.name.toUpper(), this);
        item->setFlags(Qt::NoItemFlags); // not selectable, not clickable
        item->setFont(scaledFont(font(), -2, /*bold=*/true));
        item->setForeground(theme::inkSoft());
        if (phone)
            item->setSizeHint(QSize(0, kPhoneHeader));
    };

    choices::forEach(
        *m_data, m_filter,
        [&](const Activity& a, const Category& c) {
            if (m_kinds == choices::Kinds::TasksOnly)
                return;
            header(c);
            auto* item = new QListWidgetItem(QIcon(colorDot(c.color)),
                                             a.name, this);
            // The id rides along INSIDE the item: no parallel array to keep
            // in sync with the visible list.
            item->setData(kIdRole, a.id);
            item->setData(kKindRole, QStringLiteral("activity"));
            if (phone)
                item->setSizeHint(QSize(0, kPhoneRow));
        },
        [&](const Task& t, const Category& c) {
            header(c);
            auto* item = new QListWidgetItem(QIcon(colorDot(c.color)),
                                             t.title, this);
            item->setData(kIdRole, t.id);
            item->setData(kKindRole, QStringLiteral("task"));
            // C42: the word and the date, in grey at the right. No glyph.
            item->setData(kTailRole,
                          t.dueDate.isValid()
                              ? tr("task, due %1").arg(
                                    t.dueDate.toString(QStringLiteral("MMM d")))
                              : tr("task"));
            if (phone)
                item->setSizeHint(QSize(0, kPhoneRow));
        });

    if (count() == 0) {
        auto* empty = new QListWidgetItem(
            search ? tr("Nothing by that name.")
            : m_kinds == choices::Kinds::TasksOnly
                   ? tr("No open tasks.")
                   : tr("No activities yet — add some in the Life areas "
                        "tab first."),
            this);
        empty->setFlags(Qt::NoItemFlags);
        empty->setForeground(theme::inkSoft());
    }
}

// C50. An event filter is an object that is shown another object's events
// BEFORE that object handles them. Returning false means "I only looked":
// the list still gets every event and behaves as it always did. What this
// keeps is the measurement, which onItemClicked() asks about a moment later.
bool ChoiceList::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == viewport()) {
        const int scrollNow = verticalScrollBar()->value();
        if (event->type() == QEvent::MouseButtonPress) {
            m_pressAt = static_cast<QMouseEvent*>(event)
                            ->globalPosition().toPoint();
            m_pressScroll = scrollNow;
            m_touchWasTap = false; // until the finger lifts and proves it
        } else if (event->type() == QEvent::MouseButtonRelease) {
            const QPoint liftAt = static_cast<QMouseEvent*>(event)
                                      ->globalPosition().toPoint();
            m_touchWasTap = tapguard::isTap(
                (liftAt - m_pressAt).manhattanLength(),
                qAbs(scrollNow - m_pressScroll),
                QApplication::startDragDistance());
            if (!m_touchWasTap) {
                // The press marked a row. Unmark it once this release has
                // been delivered: not now, the list is still inside it.
                QMetaObject::invokeMethod(this, [this]() {
                    clearSelection();
                    setCurrentItem(nullptr);
                }, Qt::QueuedConnection);
            }
        }
    }
    return QListWidget::eventFilter(watched, event);
}

void ChoiceList::onItemClicked(QListWidgetItem* item)
{
    if (!m_touchWasTap)
        return; // C50: that touch scrolled or travelled; it chose nothing

    const QString id = item->data(kIdRole).toString();
    if (id.isEmpty())
        return; // a life area's name, or the empty-state row
    emit chosen(id, item->data(kKindRole).toString() == QLatin1String("task"));
}
