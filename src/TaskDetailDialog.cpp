#include "TaskDetailDialog.h"
#include "Widgets.h" // shell::onPhone

#include "AppData.h"         // the free helpers only
#include <QLocale>
#include "TaskDetailPanel.h" // runTaskDetail's preferred container (v28.6)
#include "ResponsiveWatcher.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

TaskDetailDialog::TaskDetailDialog(const QString& title,
                                   const QString& description, QDate dueDate,
                                   QTime dueTime, Task::Repeat repeat,
                                   Task::Priority priority,
                                   int estimateMinutes, bool chunkable,
                                   QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Task details"));
    setMinimumWidth(shell::onPhone() ? 0 : 380); // v30.7: 380 > a 360px phone

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(8);

    m_form = new TaskDetailForm(title, description, dueDate, dueTime, repeat,
                                priority, estimateMinutes, chunkable, this);
    layout->addWidget(m_form);

    // THE modal navigation policy, in one connect: record + accept. The
    // hop saves the sitting (v28.5's rule) because accept() is what makes
    // the caller apply — reject would silently discard every edit as the
    // price of navigation.
    connect(m_form, &TaskDetailForm::navigateRequested, this,
            [this](const QString& id) {
                m_navigateTo = id;
                accept();
            });

    // ---- buttons — the modality half the form doesn't carry ---------------
    layout->addSpacing(8);
    auto* buttons = new QHBoxLayout;
    auto* cancel = new QPushButton(tr("Cancel"), this);
    auto* save = new QPushButton(tr("Save"), this);
    save->setObjectName("primary");
    save->setDefault(true);
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    layout->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &QDialog::accept);
}

void TaskDetailDialog::seedPieces(const QVector<Piece>& pieces)
{
    m_form->seedPieces(pieces);
}

void TaskDetailDialog::setBreadcrumb(const QString& parentId,
                                     const QString& parentTitle)
{
    m_form->setBreadcrumb(parentId, parentTitle);
    setWindowTitle(tr("Piece details")); // same widget, honest label
}

QString TaskDetailDialog::chosenTitle() const { return m_form->chosenTitle(); }
QString TaskDetailDialog::chosenDescription() const
{
    return m_form->chosenDescription();
}
QDate TaskDetailDialog::chosenDueDate() const
{
    return m_form->chosenDueDate();
}
QTime TaskDetailDialog::chosenDueTime() const
{
    return m_form->chosenDueTime();
}
Task::Repeat TaskDetailDialog::chosenRepeat() const
{
    return m_form->chosenRepeat();
}
Task::Priority TaskDetailDialog::chosenPriority() const
{
    return m_form->chosenPriority();
}
int TaskDetailDialog::chosenEstimateMinutes() const
{
    return m_form->chosenEstimateMinutes();
}
bool TaskDetailDialog::chosenChunkable() const
{
    return m_form->chosenChunkable();
}
QVector<TaskDetailDialog::Piece> TaskDetailDialog::chosenPieces() const
{
    return m_form->chosenPieces();
}

// ---- the free-function family ----------------------------------------------

void seedTaskDetailPieces(TaskDetailForm& form, const AppData& data,
                          const QString& taskId)
{
    const Task* task = data.taskById(taskId);
    if (!task)
        return;

    // RT-8: where this task has reserved time. Formatted here, by the
    // helper that already holds the AppData - the form never sees one.
    QStringList reservedLines;
    for (const AppData::ReservedDay& day : data.reservedDaysOf(taskId))
        reservedLines << QObject::tr("%1, %2, %3 to %4")
                             .arg(day.span.title,
                                  QLocale().toString(
                                      day.date, QStringLiteral("ddd MMM d")),
                                  reserved::clock(day.span.startMinutes),
                                  reserved::clock(day.span.endMinutes));
    form.seedReservedDays(reservedLines);

    if (task->isPiece())
        return; // no section at all for a piece — one level only

    QVector<TaskDetailForm::Piece> pieces;
    for (const Task* piece : data.subtasksOf(taskId)) {
        TaskDetailForm::Piece p;
        p.id    = piece->id;
        p.title = piece->title;
        p.done  = piece->done;
        p.dueDate         = piece->dueDate;         // the row's chip
        p.estimateMinutes = piece->estimateMinutes; // (display hints)
        pieces.append(p);
    }
    form.seedPieces(pieces); // even when empty: the add-row must appear,
                             // or a task could never gain its FIRST piece
}

void seedTaskDetailPieces(TaskDetailDialog& dialog, const AppData& data,
                          const QString& taskId)
{
    seedTaskDetailPieces(dialog.form(), data, taskId);
}

void applyTaskDetailAnswers(AppData& data, const QString& taskId,
                            const TaskDetailForm& form)
{
    AppData::Batch batch(data); // N mutations, ONE changed() at the brace

    data.updateTask(taskId, form.chosenTitle(), form.chosenDescription(),
                    form.chosenDueDate(), form.chosenDueTime(),
                    form.chosenRepeat(), form.chosenPriority());
    // AFTER updateTask, not before: updateTask clears the end whenever the
    // repeat is None, so setting it first would be undone by the very call
    // that saves the rule it belongs to. Ordering is the whole content of
    // this line.
    data.setTaskRepeatUntil(taskId, form.chosenRepeatUntil());
    data.setTaskSize(taskId, form.chosenEstimateMinutes(),
                     form.chosenChunkable());

    for (const TaskDetailForm::Piece& piece : form.chosenPieces()) {
        if (piece.id.isEmpty()) {
            // Born in the form. A line added and then ✕ed in the same
            // sitting was a change of mind, not a task — never create it.
            if (piece.archived)
                continue;
            const QString newId = data.addSubtask(taskId, piece.title);
            if (!newId.isEmpty() && piece.done)
                data.setTaskDone(newId, true);
        } else {
            data.setTaskDone(piece.id, piece.done);
            if (piece.archived)
                data.setTaskArchived(piece.id, true);
        }
    }
}

void applyTaskDetailAnswers(AppData& data, const QString& taskId,
                            const TaskDetailDialog& dialog)
{
    applyTaskDetailAnswers(data, taskId, dialog.form());
}

// The docked panel, IF this device should use one (v30.8).
//
// The panel is a drawer that slides over the page and deliberately never
// covers it all — kKeepClear reserves 220dp of still-visible content behind
// it, because an overlay that covers everything is a modal with extra steps.
// On a 360dp phone that arithmetic leaves the panel its 200dp floor, and a
// task form — title, notes, due date and time, repeat, priority, estimate,
// two buttons — does not belong in 200dp.
//
// So on a compact DEVICE the answer is the modal the panel was built to
// replace. That is not a retreat: the panel's whole justification is
// swap-in-place navigation between tasks WITHOUT losing sight of the list,
// and there is no list left in view at this width. The modal already knows
// how to hop from task to task (the loop below), and installCompactDialogFitter
// gives it the whole screen — which is Material's own answer for a complex
// form on a small screen.
//
// shell::onPhone(), the DEVICE question, not the container's mode: a
// desktop window dragged narrow still has a pointer, a keyboard and a
// resize handle, and taking its drawer away would be a worse answer than
// the one it has.
//
// One function, both entry points, so the two can never disagree about
// which container a phone gets — and declared in the header so a test can
// ask the question without opening the modal that would block it.
TaskDetailPanel* dockedTaskPanelFor(QWidget* windowParent)
{
    if (shell::onPhone())
        return nullptr;
    QWidget* w = windowParent ? windowParent->window() : nullptr;
    return w ? w->findChild<TaskDetailPanel*>() : nullptr;
}

void runTaskDetailNaming(AppData& data, const QString& taskId,
                         QWidget* windowParent)
{
    // Same discovery as runTaskDetail (window() → findChild), then the
    // one extra step the naming flow needs. Falls through to the plain
    // session when no panel exists.
    if (auto* panel = dockedTaskPanelFor(windowParent)) {
        panel->openTask(taskId);
        panel->focusTitleForNaming();
        return;
    }
    runTaskDetail(data, taskId, windowParent);
}

namespace {
// One hop of the modal session: open the dialog for `taskId`, and when it is
// accepted, apply its answers and - if it asked to navigate - open the next
// hop from inside this one's accepted() slot. That slot is the same moment
// the old while-loop used to spin round, so the behaviour is unchanged; what
// changed is that no frame waits on the stack while the dialog is up.
void openTaskDetailModal(AppData& data, const QString& taskId,
                         QWidget* windowParent)
{
    const Task* task = data.taskById(taskId);
    if (!task)
        return; // navigated to a task that vanished — stop quietly
    const Task snapshot = *task; // by value: updateTask may move the vector

    auto* dialog = new TaskDetailDialog(
        snapshot.title, snapshot.description, snapshot.dueDate,
        snapshot.dueTime, snapshot.repeat, snapshot.priority,
        snapshot.estimateMinutes, snapshot.chunkable, windowParent);
    dialog->setAttribute(Qt::WA_DeleteOnClose); // open(), not exec() (UX-3)

    dialog->form().seedRepeatUntil(snapshot.repeatUntil); // v31

    // A piece gets the way back up. Guarded twice on purpose: isPiece()
    // says there SHOULD be a parent, taskById says there IS.
    if (snapshot.isPiece())
        if (const Task* parent = data.taskById(snapshot.parentId))
            dialog->setBreadcrumb(parent->id, parent->title);

    seedTaskDetailPieces(*dialog, data, taskId); // no-op for a piece

    // Cancel means "discard AND stay" — both, always: nothing is connected
    // to rejected(). `data` by reference: the aggregate outlives the window.
    QObject::connect(dialog, &QDialog::accepted, dialog,
                     [&data, dialog, taskId, windowParent]() {
                         applyTaskDetailAnswers(data, taskId, *dialog);
                         const QString next = dialog->navigationTarget();
                         if (!next.isEmpty()) // empty = a plain save = done
                             openTaskDetailModal(data, next, windowParent);
                     });
    responsive::openAfterKeyboard(dialog);
}
} // namespace

void runTaskDetail(AppData& data, QString taskId, QWidget* windowParent)
{
    // v28.6: the docked panel is the preferred container. Found by
    // findChild from the top-level window — which is exactly the handle
    // every call site already passes (the window-not-row ownership rule),
    // so adding the panel changed ZERO call sites. One panel per window by
    // construction (Shell builds it); other windows have none and
    // fall through to the modal loop below.
    if (auto* panel = dockedTaskPanelFor(windowParent)) {
        panel->openTask(taskId);
        return; // the panel owns the session from here — no loop:
                // navigation is swap-in-place, not close-and-reopen
    }

    // ---- the modal fallback: v28.5's loop, now a chain of open() calls ---
    // Each hop re-reads the task FRESH from AppData rather than trusting a
    // snapshot across hops (openTaskDetailModal, above).
    openTaskDetailModal(data, taskId, windowParent);
}
