#pragma once
// ---------------------------------------------------------------------------
// ChoiceList - every activity and every open task, by life area.
//
// The one list of "things a block can be". Two surfaces show it and neither
// draws it twice (UI_SPEC C42):
//   * the desktop's plan dialog, in the dialog itself;
//   * the phone's full list, which is a screen of its own behind the "All"
//     chip of the plan sheet.
//
// The list only REPORTS: chosen(id, isTask). What a choice means is the
// surface's business. On the desktop it plans the block; on the phone it
// selects, and Plan it plans.
//
// choices::forEach is the walk itself, without a widget: the sheet's chips
// search with it too, so a chip and a row can never disagree about what is
// plannable or in which order.
// ---------------------------------------------------------------------------

#include <QListWidget>
#include <QPoint>
#include <QString>

#include <functional>

class AppData;
class QDialog;
struct Activity;
struct Category;
struct Task;

namespace choices
{
using ActivityFn = std::function<void(const Activity&, const Category&)>;
using TaskFn     = std::function<void(const Task&, const Category&)>;

// Everything plannable, in the SAME order as the Activities panel's rail:
// life areas inside folders first, then the top-level ones; in each, its
// activities, then its open tasks by urgency. Archived activities, done
// tasks and hidden life areas are left out. A needle keeps only the names
// that contain it; an empty needle keeps everything.
void forEach(const AppData& data, const QString& needle,
             const ActivityFn& onActivity, const TaskFn& onTask);

// What a list offers: everything a block can be, or the open tasks alone.
enum class Kinds { All, TasksOnly };

// The full list as a screen of its own (C42), with a search field. A row
// calls `picked` and the screen closes; closing it any other way calls
// nothing. It is a child of `owner`, so it cannot outlive it, and neither
// can the callback. Already open when it is returned.
QDialog* openScreen(QWidget* owner, const AppData* data, const QString& title,
                    Kinds kinds,
                    const std::function<void(const QString& id,
                                             bool isTask)>& picked);
} // namespace choices

class ChoiceList : public QListWidget
{
    Q_OBJECT

public:
    // The grey text at the right of a task row ("task, due Dec 16").
    static constexpr int kTailRole = Qt::UserRole + 2;

    explicit ChoiceList(const AppData* data, QWidget* parent = nullptr,
                        choices::Kinds kinds = choices::Kinds::All);

    // Keep only the rows whose name contains this text. Search results are
    // one flat list; an empty text brings the life areas' names back.
    void setFilter(const QString& text);

signals:
    void chosen(const QString& id, bool isTask);

protected:
    // C50: measures each touch, so a scroll is not a choice.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuild();
    void onItemClicked(QListWidgetItem* item);

    const AppData* m_data;
    const choices::Kinds m_kinds;
    QString m_filter;
    // C50. What the last touch on the list was. It starts true so a click
    // that no touch produced (a test, a keyboard) is believed.
    QPoint m_pressAt;             // global, where the finger landed
    int    m_pressScroll = 0;     // the list's scroll value then
    bool   m_touchWasTap = true;
};
