// ---------------------------------------------------------------------------
// test_ui.cpp — the project's first UI regression test.
//
// Born from a real crash: typing a task name in the Activities detail panel
// and pressing Enter killed the app (the task itself survived — it was
// already saved). The domain tests could never catch it, because the bug
// lives entirely in widget lifetime, not in any rule:
//
//     returnPressed  ->  addTask()  ->  changed() [DIRECT connection]
//         ->  rebuildDetail()  ->  delete the old detail panel
//         ->  ...which contains the very QLineEdit whose signal handler
//             is STILL EXECUTING on the call stack
//         ->  control unwinds into freed memory  ->  crash.
//
// This file drives the REAL page, offscreen, exactly like a finger would:
// select the category, type, press Enter. Before the fix it crashes here;
// after the fix (deleteLater instead of delete) it must stay green forever.
//
// Note what makes UI tests different from the domain suite: they need a
// QApplication and real widgets (QTEST_MAIN provides the former because we
// link Qt6::Widgets), and they run on the "offscreen" platform so no screen
// is required — same trick as the screenshot tool. Slower and heavier than
// domain tests, which is why the domain suite carries the bulk of the cases
// and this one is reserved for bugs that only a living widget tree can
// express. (Per-suite counts deliberately not quoted here — they belong in
// tests/README.md, which carries the command that re-derives them; the
// figure that used to sit in this sentence was ~5x stale by v29.1.)
// ---------------------------------------------------------------------------

#include "ActivitiesPage.h"
#include "ReservedTimeDialog.h" // the reserved form and the sheet
#include "TimeRangeEdit.h"      // EM-5: one from-to control
#include <QInputMethod>
#include <QTimeEdit>
#include "ActivityDetailDialog.h" // v31 — the editor an Activity never had
#include "CategoryTaskModel.h"
#include "ActivityListModel.h"     // v31 — the activities became model/view
#include "ReorderListView.h"      // v31 — the reorder-mode rows
#include "AgendaWidget.h"
#include "CalendarPinch.h"
#include "HoldGesture.h"
#include "DayLayout.h" // v31.3 -- the column packing the agenda honours
#include "Theme.h"     // 31.2.0 -- the now-line's colour, pinned by pixel
#include "UndoBar.h"    // 31.2.0 -- the corner Undo after a drag
#include "NavStack.h"   // UX-3 -- the one Back stack
#include "FeatureRegistry.h"   // UX-1 -- the Features registry
#include "NowCard.h"      // UX-4 -- the live block, one button
#include "TrackingPill.h" // UX-4 -- the running tracker on every page
#include "NeedsBlockCard.h"
#include "Version.h"
#include "WheelGuard.h" // 31.2.0 (B8) -- the wheel guard under test
#include "TaskDetailDialog.h" // v28.5 — the piece-panel navigation tests
#include "TaskDetailPanel.h"  // v28.6 — the docked panel tests
#include "TaskDetailForm.h"   // v28.6.2 — the background-fill pin
#include "ArchivePage.h"
#include "SpecialDaysPage.h"
#include "ChatPage.h"
#include "ChatClient.h"
#include "AppData.h"
#include "Schedule.h" // v31 -- the recurring plan behind the combo
#include "Recurrence.h" // recur::problemWith -- the one definition of legal
#include "CompareDialog.h"
#include "EventDialog.h"
#include "GlancePanel.h"
#include "JsonStore.h"
#include "LoginDialog.h"
#include "UpdateBanner.h"
#include "TrackerService.h"
#include "QuickCaptureOverlay.h"
#include "UpcomingPage.h"
#include "TaskListModel.h"
#include "TaskFilterProxy.h"
#include "TaskCardDelegate.h"
#include "EventDialog.h"
#include "NotificationToast.h"
#include "PomodoroEngine.h"
#include "PomodoroLink.h"
#include "PomodoroMiniWindow.h"
#include "NeedsBlockCard.h"
#include "SlidePanel.h"
#include "PickActivityDialog.h"
#include "ChoiceList.h"
#include "BlockSheet.h"
#include <QMenu>
#include <QCalendarWidget>
#include "Sheets.h"
#include "BlockMoreScreen.h"
#include "IosTabBar.h"
#include "RoundTile.h"
#include "ReviewWidgets.h"
#include "MobileNavBar.h"
#include "AppCore.h"
#include "FakeCore.h"
#include "AndroidShell.h"
#include "DesktopShell.h"
#include "IosShell.h"
#include "PhoneShell.h"
#include "Shell.h"
#include "Notifier.h" // slice S7: a test notifier
#include "PlannerPage.h"
#include "PomodoroPage.h"
#include "ProbeOverlay.h" // the layout probe, drawn for platforms with no stdout
#include "Prefs.h"
#include "Widgets.h"
#include "ResponsiveWatcher.h"
#include "Touch.h" // v30.7 — the touch-target gate
#include <QSet>
#include <QJsonObject>
#include <QDialog>
#include "LlmProvider.h"
#include "SettingsDialog.h"
#include "SettingsPages.h"
#include "MemoryStore.h"
#include "AffordabilityService.h" // v28.10 — the debug panel tests
#include "AlarmService.h"         // v30.6 — the alarm group
#include "CheckInService.h"       // v28.10 — forceOffer
#include "ChatPage.h"             // v29.0 — the write boundary
#include "DebugPanel.h"           // v28.10
#include "ProposalCard.h"         // v29.0
#include "CatchUpCard.h"
#include "MissedBlocks.h"
#include "WeekAgendaView.h"

#include <QPointer>
#include <QSignalSpy>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QPushButton>

#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QToolButton>
#include <QDialogButtonBox>
#include <QScrollArea>
#include <QScrollBar>  // the sideways-overflow gate asks its range
#include <QVBoxLayout> // 31.2.0 (B8) -- the wheel tests build their own hosts
#include <QStackedWidget>
#include <QFontDatabase>
#include <QFontInfo>     // 31.2.1 -- proving the web font actually resolved
#include <QScreen>
#include <QWindow>   // 31.2.1 -- a fitted dialog's frame is a QWindow flag
#include <QSettings>
#include <QToolButton>
#include <QListWidget>
#include <QTreeWidget>
#include <QListView>
#include <QStyleOptionViewItem>
#include <QMouseEvent>
#include <QApplication>
#include <QtTest>

// ---------------------------------------------------------------------------
// Forcing a shell in a test (shells slice S6).
//
// Until S6 a test set TICKTIMER_COMPACT or TICKTIMER_SHELL and every call
// site read the word itself. Now "is this a phone?" is shell::onPhone() - the
// CHOSEN shell and nothing else - so a hook must do what main() does: set the
// word, let shell::pick() read it, and record the answer. releaseShell()
// forgets the choice, or a phone test would leak into the desktop test after
// it (the leak the old CompactMode comments already warn about).
// ---------------------------------------------------------------------------
static void forceShell(const char* variable, const QByteArray& word)
{
    qputenv(variable, word);
    shell::choose(shell::pick());
}
// The calendar's zoom is one static number and one stored preference
// (design-addendum-week-touch.md, PZ-1). A test that changes either puts
// both back, or every later test measures a zoomed grid.
struct ZoomReset {
    ZoomReset() { reset(); }
    ~ZoomReset() { reset(); }
    static void reset()
    {
        AgendaWidget::setZoom(1.0);
        QSettings settings;
        settings.remove(QStringLiteral("calendar/zoom"));
    }
};

// "Does a finger still scroll this page?" Qt cannot be asked (hasScroller
// and grabbedGesture both keep their answer after an ungrab), so drag one
// finger and look at the scroll bar.
static bool aFingerScrolls(QWidget* onto, QScrollArea* area)
{
    QScrollBar* bar = area->verticalScrollBar();
    bar->setValue(bar->maximum() / 2);
    QScroller::scroller(area->viewport())->stop();
    const int before = bar->value();
    QPointingDevice* device = QTest::createTouchDevice();
    const QPoint from = onto->mapFromGlobal(
        area->viewport()->mapToGlobal(QPoint(40, 300)));
    QTest::touchEvent(onto, device).press(0, from);
    for (int i = 1; i <= 8; ++i) {
        QTest::qWait(10);
        QTest::touchEvent(onto, device).move(0, from - QPoint(0, 15 * i));
    }
    QTest::qWait(10);
    QTest::touchEvent(onto, device).release(0, from - QPoint(0, 120));
    QTest::qWait(30);
    const bool moved = bar->value() != before;
    QScroller::scroller(area->viewport())->stop();
    return moved;
}

static void releaseShell(const char* variable)
{
    qunsetenv(variable);
    shell::chosenStorage().reset();
}

// ---------------------------------------------------------------------------
// Slice S7: a notifier that only counts, and a shell that hands it in.
// Shell is not final (its leaves are), so a test can BE a leaf: that is how
// "the shell speaks through whatever makeNotifier() returned" is observed
// without a phone and without a toast on the screen.
// ---------------------------------------------------------------------------
struct NotifierCounts
{
    int made      = 0;
    int published = 0;
    int announced = 0;
};
class CountingNotifier final : public Notifier
{
public:
    explicit CountingNotifier(NotifierCounts* counts) : m_counts(counts) {}
    void announce(const ToastSpec&) override { ++m_counts->announced; }
    void publish(const QVector<alarms::Alarm>&) override { ++m_counts->published; }
    bool deliversSchedule() const override { return true; }
    bool canSpeak() const override { return true; }

private:
    NotifierCounts* m_counts;
};
class NotifierProbeShell final : public Shell
{
public:
    NotifierProbeShell(CorePort& port, NotifierCounts* counts)
        : Shell(shell::Kind::Desktop, port), m_counts(counts)
    {
        build();
    }

protected:
    std::unique_ptr<Notifier> makeNotifier() override
    {
        ++m_counts->made;
        return std::make_unique<CountingNotifier>(m_counts);
    }

private:
    NotifierCounts* m_counts;
};

// Forces the iPhone shell for one test, and puts the window prefs back.
// Outside the test class: moc accepts only slots inside "private slots:".
struct IosHook {
    // Through forceShell/releaseShell (shells slice S6): setting the word
    // alone no longer changes what shell::onPhone() answers.
    IosHook() { forceShell("TICKTIMER_SHELL", "ios"); clear(); }
    ~IosHook() { releaseShell("TICKTIMER_SHELL"); clear(); }
    static void clear()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings s;
        s.remove(QStringLiteral("window/geometry"));
        s.remove(QStringLiteral("window/sidebarVisible"));
        s.sync();
    }
};

class TestUi : public QObject
{
    Q_OBJECT

private slots:
    // v28.3.2 — THE settings fix. Every QSettings() in app and test code is
    // scoped by QCoreApplication's organizationName AND applicationName.
    // The real app sets both (main.cpp); test_nlp sets both and its settings
    // tests pass; this suite only ever set the APPLICATION name — the
    // organization stayed empty, and on the owner's Qt 6.11 / Windows setup
    // an empty-organization QSettings simply doesn't persist. The symptom
    // was one signature behind fifteen different failures: "wrote a value
    // (or planted one), read it back empty". One process-wide fix here; the
    // per-test setApplicationName calls scattered below become harmless
    // repetition of the same value.
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("TickTimerTest"));
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
    }

    void addingATaskFromTheDetailPanelDoesNotCrash()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));

        ActivitiesPage page(&data);
        page.resize(900, 600);
        page.show();

        // Select the life area in the rail, the way a click would — this is
        // what makes the detail panel build its "+ Add a task…" input.
        auto* rail = page.findChild<QTreeWidget*>();
        QVERIFY(rail);
        QVERIFY(rail->topLevelItemCount() > 0);
        rail->setCurrentItem(rail->topLevelItem(0));

        // Find the task input by its placeholder — resilient to layout
        // changes, tied only to the text a user actually sees.
        QLineEdit* input = nullptr;
        const auto edits = page.findChildren<QLineEdit*>();
        for (QLineEdit* e : edits)
            if (e->placeholderText().startsWith(QStringLiteral("+ Add a task"))) {
                input = e;
                break;
            }
        QVERIFY(input);

        // The exact gesture that crashed: type, Enter. The QPointer is the
        // key to a DETERMINISTIC test: use-after-free is undefined behaviour
        // and may "pass" by allocator luck (it did here, even under ASAN —
        // while crashing reliably on Windows/MinGW). So instead of hoping
        // for a crash, assert the CONTRACT the crash violated: widgets whose
        // signal is still on the stack must not be destroyed synchronously.
        // QPointer nulls itself the moment its QObject dies — if it's null
        // right after keyClick returns, the panel was deleted mid-signal.
        // The exact gesture that once crashed: type, Enter. Under the old
        // rebuild-the-whole-panel design this could free the input mid-signal
        // (use-after-free). The v20.2 model/view conversion makes the input a
        // PERSISTENT widget — only the task LIST's model updates — so the crash
        // class is gone by construction, not by careful deferral. QPointer nulls
        // itself when its QObject dies; here it must stay valid throughout.
        QPointer<QLineEdit> aliveDuringSignal(input);
        QTest::keyClicks(input, "Lab 4");
        QTest::keyClick(input, Qt::Key_Return);
        QVERIFY2(!aliveDuringSignal.isNull(),
                 "the add-task input was destroyed during its own signal");

        // Drain the event loop and assert the STRONGER invariant the refactor
        // buys: the input is never destroyed at all (persistent), so there is no
        // deferred death to wait for. Previously this asserted the panel died
        // later-but-safely; now it must simply still be here.
        QTest::qWait(50);
        QVERIFY2(!aliveDuringSignal.isNull(),
                 "the persistent input must survive the rebuild entirely");

        // And the feature still works: the task exists, exactly one of it.
        QCOMPARE(data.tasks().size(), 1);
        QCOMPARE(data.tasks()[0].title, QString("Lab 4"));
    }

    // ---- v31.3: stacked blocks get their own columns -----------------------
    //
    // The pure packing is pinned in test_domain (daylay::columns). What can
    // only be checked HERE is that the widget honours it in both directions:
    // the rect you SEE and the rect that RESPONDS to a click have to be the
    // same rect. spanRect is the single conversion both go through, so the
    // way this breaks is silently - blocks drawn in columns, every click
    // still landing on whichever one the loop reached first.
    void clickingAStackedBlockPicksTheOneUnderTheCursor()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Lecture", cat);
        const QDate day(2026, 3, 10);

        const QString left   = data.addEvent(day, 9 * 60, 10 * 60, act);
        const QString middle = data.addEvent(day, 9 * 60, 10 * 60, act);
        const QString right  = data.addEvent(day, 9 * 60, 10 * 60, act);
        QVERIFY(!left.isEmpty() && !middle.isEmpty() && !right.isEmpty());
        QCOMPARE(data.eventsOn(day).size(), 3);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setGutter(60);
        agenda.resize(600, agenda.minimumHeight());

        // The three ids in the order daylay::columns puts them left to right,
        // asked of the same function the widget uses - the test must not
        // re-derive the packing or it would only be testing itself.
        const auto packed = daylay::columns(data.eventsOn(day));
        QMap<int, QString> byColumn;
        for (const Event* e : data.eventsOn(day))
            byColumn.insert(packed.value(e->id).column, e->id);
        QCOMPARE(byColumn.size(), 3);

        // A y inside the 9-10 band, and an x in the middle of each column.
        const int band  = agenda.width() - 60 - 4;
        const int y     = AgendaWidget::kTopPad
                          + 6 * AgendaWidget::slotHeight()
                          + AgendaWidget::slotHeight() / 2; // 09:00 + half slot

        QSignalSpy spy(&agenda, &AgendaWidget::eventClicked);
        for (int col = 0; col < 3; ++col) {
            const int x = 60 + (band * col) / 3 + band / 6; // centre of column
            QTest::mouseClick(&agenda, Qt::LeftButton, Qt::NoModifier,
                              QPoint(x, y));
            QCOMPARE(spy.size(), col + 1);
            QCOMPARE(spy.last().first().toString(), byColumn.value(col));
        }

        // And the invitation to plan something new is NOT offered on a row
        // the three blocks completely cover - isFree, not hasRoomFor, is what
        // that question asks, and this is the difference between them.
        QSignalSpy empties(&agenda, &AgendaWidget::emptySlotClicked);
        QTest::mouseClick(&agenda, Qt::LeftButton, Qt::NoModifier,
                          QPoint(60 + band / 2, y));
        QCOMPARE(empties.size(), 0);
    }

    // ---- v31: the activity editor -------------------------------------------
    //
    // The dialog is tested WITHOUT exec(). exec() runs its own event loop and
    // would hang a headless suite forever, so the test drives the two halves
    // the design deliberately separated: the dialog GATHERS (a pure question,
    // no AppData in sight) and the free helper WRITES. That split is what
    // makes the feature checkable at all — the same reason TaskDetailDialog
    // splits seed/apply/run.
    void activityDetailGathersAnswersAndAppliesThemThroughTheDomain()
    {
        AppData data;
        const QString cat = data.addCategory("Health", QColor("#4CA96A"));
        const QString act = data.addActivity("Gymm", cat);
        // The premise, again: this activity can no longer be deleted, so the
        // editor is the only route to a corrected name.
        QVERIFY(!data.addEvent(QDate(2026, 7, 1), 540, 600, act).isEmpty());

        ActivityDetailDialog dialog(act, data.activityById(act)->name,
                                    data.activityById(act)->description);
        auto* name = dialog.findChild<QLineEdit*>(
            QStringLiteral("activityNameEdit"));
        auto* notes = dialog.findChild<QPlainTextEdit*>(
            QStringLiteral("activityNotesEdit"));
        QVERIFY(name && notes);
        QCOMPARE(name->text(), QStringLiteral("Gymm")); // seeded from the domain

        name->setText(QStringLiteral("Gym"));
        notes->setPlainText(QStringLiteral("Upper body, 45 min"));

        // Gathering changed NOTHING — the dialog holds answers, not authority.
        QCOMPARE(data.activityById(act)->name, QStringLiteral("Gymm"));

        applyActivityDetailAnswers(data, act, dialog, QDate::currentDate());
        QCOMPARE(data.activityById(act)->name, QStringLiteral("Gym"));
        QCOMPARE(data.activityById(act)->description,
                 QStringLiteral("Upper body, 45 min"));

        // An emptied name field is a no-op, not a wipe: renameActivity
        // refuses it and the description still lands. The dialog does no
        // validation of its own precisely so the domain's answer is the only
        // answer.
        name->setText(QString());
        notes->setPlainText(QStringLiteral("Legs"));
        applyActivityDetailAnswers(data, act, dialog, QDate::currentDate());
        QCOMPARE(data.activityById(act)->name, QStringLiteral("Gym"));
        QCOMPARE(data.activityById(act)->description, QStringLiteral("Legs"));
    }

    // ---- v31.0.6: the drop DECISION, driven end to end ----------------------
    //
    // The desktop's grip drag goes through QDrag::exec(), which runs a
    // nested event loop and so cannot be driven from a headless test — the
    // same wall QMenu::exec puts up. What CAN be driven is the hold path,
    // because it is plain mouse events all the way through, and it shares
    // the part that actually decides anything: dropTargetAt(). So this test
    // exercises press -> hold -> move -> release and asserts the INTENT the
    // view emits, which is the same intent the desktop drop emits.
    //
    // What remains uncovered, and is said out loud rather than implied: the
    // QDrag plumbing itself on a desktop. That is Qt's code, not ours, and
    // the decision it carries is pinned here.
    void aHeldDragEmitsTheRightNeighbourAtEveryDropPoint()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString a = data.addTask("A", cat, QDate(2026, 7, 1));
        const QString b = data.addTask("B", cat, QDate(2026, 7, 2));
        const QString c = data.addTask("C", cat, QDate(2026, 7, 3));

        CategoryTaskModel model(&data);
        model.setCategoryId(cat);

        ReorderListView view(cattask::IdRole);
        view.setModel(&model);
        view.resize(480, 400);
        view.show();
        QTest::qWaitForWindowExposed(&view);

        QSignalSpy held(&view, &ReorderListView::gripHeld);
        QSignalSpy moved(&view, &ReorderListView::reordered);

        const auto rowRect = [&](int r) {
            return view.visualRect(model.index(r, 0));
        };
        // Inside the handle band: gripWidth() is 32 on compact.
        const auto gripOf = [&](int r) {
            const QRect g = rowRect(r);
            return QPoint(g.left() + 8, g.center().y());
        };

        // Hold row 0's handle, then carry it below row 1's midpoint.
        QTest::mousePress(view.viewport(), Qt::LeftButton, {}, gripOf(0));
        QTest::qWait(700);                       // past the 500ms hold
        QCOMPARE(held.count(), 1);               // the list is now reordering
        QCOMPARE(held.first().first().toString(), a);

        const QPoint belowRow1(60, rowRect(1).center().y() + 6);
        QTest::mouseMove(view.viewport(), belowRow1);
        QTest::mouseRelease(view.viewport(), Qt::LeftButton, {}, belowRow1);

        QCOMPARE(moved.count(), 1);
        QCOMPARE(moved.first().at(0).toString(), a); // moved A
        QCOMPARE(moved.first().at(1).toString(), c); // to sit before C

        // And dropping past the LAST row means the end, which the view says
        // with an empty neighbour rather than by naming a row that is not
        // there.
        moved.clear();
        QTest::mousePress(view.viewport(), Qt::LeftButton, {}, gripOf(0));
        QTest::qWait(700);
        const QPoint pastTheEnd(60, rowRect(2).bottom() + 40);
        QTest::mouseMove(view.viewport(), pastTheEnd);
        QTest::mouseRelease(view.viewport(), Qt::LeftButton, {}, pastTheEnd);
        QCOMPARE(moved.count(), 1);
        QVERIFY(moved.first().at(1).toString().isEmpty());
        Q_UNUSED(b);
    }

    // ---- v31.0.6: the hold is a TOUCHSCREEN door, and only that -------------
    //
    // The long-press was added for the phone, which has no right-click. On a
    // desktop the same code would give the left button two meanings and take
    // the worse one: a button held past half a second — which people do
    // without meaning anything by it — would pop the row menu AND have its
    // release swallowed, so the row would refuse to open its editor.
    //
    // Caught by reading the code back rather than by running it, which is
    // why it gets a test: the desktop path here has no other guard, and the
    // rest of this suite runs desktop-by-default and would never have
    // noticed the menu appearing.
    void theHoldIsATouchscreenDoorAndDoesNothingOnADesktop()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        data.addTask("A", cat, QDate(2026, 7, 1));
        data.addTask("B", cat, QDate(2026, 7, 2));

        CategoryTaskModel model(&data);
        model.setCategoryId(cat);

        const auto pressAndHold = [&](ReorderListView& view, QPoint at) -> int {
            view.setModel(&model);
            view.resize(480, 200);
            view.show();
            // Not QVERIFY here: it expands to a return, which a lambda that
            // owes an int cannot do. The caller asserts on the count.
            QTest::qWaitForWindowExposed(&view);
            QSignalSpy spy(&view, &ReorderListView::rowLongPressed);
            QTest::mousePress(view.viewport(), Qt::LeftButton, {}, at);
            QTest::qWait(800); // well past the 500ms threshold
            QTest::mouseRelease(view.viewport(), Qt::LeftButton, {}, at);
            return spy.count();
        };

        // The point is mid-row, deliberately clear of the handle band: this
        // is the "menu" hold, not the "move this one" hold.
        const QPoint midRow(300, 20);

        {   // DESKTOP — the suite's default. Nothing should happen.
            ReorderListView view(cattask::IdRole);
            QCOMPARE(pressAndHold(view, midRow), 0);
        }

        {   // PHONE — the same gesture is the only way to the menu.
            struct CompactMode {
                CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
                ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
            } compactMode;

            ReorderListView view(cattask::IdRole);
            QCOMPARE(pressAndHold(view, midRow), 1);
        }
    }

    // ---- v31.0.3: reorder MODE, the door built on taps -----------------------
    //
    // Three gesture designs lost to QScroller on a real phone (the delegates'
    // headers carry the account). Taps never failed, so the reorder is built
    // on taps — and a tap on a painted arrow is only reachable through the
    // MODE that paints it, which is why the mode setters are public.
    //
    // The arrows are painted, not widgets, so this drives the delegate's
    // editorEvent the way a tap does: synthesise the release at the arrow's
    // centre and assert what the domain did. That is the same technique the
    // suite uses for every other delegate affordance.
    void reorderModeMovesRowsByTapAndLeavesTheEndsAlone()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        data.addTask("A", cat, QDate(2026, 7, 1));
        data.addTask("B", cat, QDate(2026, 7, 2));
        data.addTask("C", cat, QDate(2026, 7, 3));

        ActivitiesPage page(&data);
        page.resize(900, 600);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        auto* rail = page.findChild<QTreeWidget*>();
        QVERIFY(rail && rail->topLevelItemCount() > 0);
        rail->setCurrentItem(rail->topLevelItem(0));

        const auto titles = [&] {
            QStringList out;
            for (const Task* t : data.tasksIn(cat))
                out << t->title;
            return out;
        };
        QCOMPARE(titles(), QStringList({"A", "B", "C"}));

        // The toggle exists and is off, so the arrows are not painted yet.
        const auto toggles =
            page.findChildren<QPushButton*>(QStringLiteral("reorderToggle"));
        QCOMPARE(toggles.size(), 2); // one per list
        for (QPushButton* b : toggles)
            QVERIFY(!b->isChecked());

        page.setTaskReorderMode(true);
        for (QPushButton* b : toggles)
            if (b->text() == QStringLiteral("Done"))
                QVERIFY(b->isChecked());

        auto* view = page.findChild<ReorderListView*>();
        QVERIFY(view);
        auto* model = view->model();
        QVERIFY(model && model->rowCount() == 3);

        // Tap ▼ on row 0. The arrows sit at the row's right edge; the exact
        // rect is the delegate's, so aim at the far right of the row and let
        // the two 32dp squares divide it — down is the outermost.
        const auto tapAt = [&](int row, bool down) {
            const QRect r = view->visualRect(model->index(row, 0));
            const int side = 32;
            const int x = down ? r.right() - 4 - side / 2
                               : r.right() - 4 - side - 4 - side / 2;
            const QPoint p(x, r.center().y());
            QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, p);
        };

        tapAt(0, /*down=*/true);
        QCOMPARE(titles(), QStringList({"B", "A", "C"}));
        QCOMPARE(data.categoryById(cat)->sortMode, Category::SortMode::Manual);

        tapAt(1, /*down=*/false); // ▲ on the row A now occupies
        QCOMPARE(titles(), QStringList({"A", "B", "C"}));

        // The ends are walls: ▲ on the first row and ▼ on the last do
        // nothing, which is what the greyed arrows promise.
        tapAt(0, /*down=*/false);
        QCOMPARE(titles(), QStringList({"A", "B", "C"}));
        tapAt(2, /*down=*/true);
        QCOMPARE(titles(), QStringList({"A", "B", "C"}));

        // And a tap on the ROW does not open the editor while rearranging —
        // the mode owns the whole row, or a mis-aimed thumb would open a
        // modal instead of moving a line.
        const QRect r0 = view->visualRect(model->index(0, 0));
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {},
                          QPoint(r0.center().x(), r0.center().y()));
        QVERIFY(!QApplication::activeModalWidget());

        // Switching life area drops the mode rather than carrying it into a
        // list the user has not looked at yet.
        //
        // A real CLICK, not setCurrentItem: the page follows itemClicked,
        // and setCurrentItem does not emit it — so a test that used it would
        // never switch area and would pass this assertion by never asking
        // the question. (It failed honestly first, which is how this was
        // noticed.)
        data.addCategory("Health", QColor("#4CA96A"));
        page.rebuild();
        QTreeWidgetItem* second = rail->topLevelItem(1);
        QVERIFY(second);
        QTest::mouseClick(rail->viewport(), Qt::LeftButton, {},
                          rail->visualItemRect(second).center());
        for (QPushButton* b : page.findChildren<QPushButton*>(
                 QStringLiteral("reorderToggle")))
            QVERIFY(!b->isChecked());
    }

    // ---- v31.0.1: reordering's OTHER door ------------------------------------
    //
    // The grip drag is a mouse gesture and a phone has none — QScroller owns
    // press-and-move there, and two attempts to take it back both lost
    // (ReorderListView.h records why, and the device is what proved it). So
    // the same capability is offered through each row's long-press menu, and
    // THAT is the path a phone actually takes.
    //
    // The menu itself cannot be driven here: QMenu::exec runs a nested event
    // loop and would hang a headless suite, the same reason the rail's
    // context menu has never been tested through its QMenu either. So the
    // test drives what the menu merely triggers — moveRowBy, made
    // reachable for exactly this reason — which is the same doctrine
    // startPieceUnder follows ("PUBLIC because it is the behavior the
    // right-click menu merely triggers").
    void theLongPressDoorReordersBothListsLikeTheDragWould()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString a = data.addTask("A", cat, QDate(2026, 7, 1));
        const QString b = data.addTask("B", cat, QDate(2026, 7, 2));
        const QString c = data.addTask("C", cat, QDate(2026, 7, 3));
        const QString gym  = data.addActivity("Gym", cat);
        const QString walk = data.addActivity("Walk", cat);

        ActivitiesPage page(&data);
        page.resize(900, 600);
        page.show();
        auto* rail = page.findChild<QTreeWidget*>();
        QVERIFY(rail && rail->topLevelItemCount() > 0);
        rail->setCurrentItem(rail->topLevelItem(0));

        const auto titles = [&] {
            QStringList out;
            for (const Task* t : data.tasksIn(cat))
                out << t->title;
            return out;
        };
        const auto names = [&] {
            QStringList out;
            for (const Activity* act : data.activitiesIn(cat))
                out << act->name;
            return out;
        };
        QCOMPARE(titles(), QStringList({"A", "B", "C"}));

        // "Move down" on the first row is the drag one row lower, and it
        // flips the area to Manual exactly as the drag does — the door is
        // different, the domain call behind it is the same.
        page.moveRowBy(page.displayedTaskIds(), a, +1);
        QCOMPARE(titles(), QStringList({"B", "A", "C"}));
        QCOMPARE(data.categoryById(cat)->sortMode, Category::SortMode::Manual);

        page.moveRowBy(page.displayedTaskIds(), a, -1);
        QCOMPARE(titles(), QStringList({"A", "B", "C"}));

        // The ends are walls, not wraps: a row at the top cannot move up.
        // The menu greys these out; the function refuses them anyway, so a
        // caller that forgets cannot teleport a row to the far end.
        page.moveRowBy(page.displayedTaskIds(), a, -1);
        QCOMPARE(titles(), QStringList({"A", "B", "C"}));
        page.moveRowBy(page.displayedTaskIds(), c, +1);
        QCOMPARE(titles(), QStringList({"A", "B", "C"}));

        // The same door, the other list.
        QCOMPARE(names(), QStringList({"Gym", "Walk"}));
        page.moveRowBy(page.displayedActivityIds(), walk, -1);
        QCOMPARE(names(), QStringList({"Walk", "Gym"}));
        Q_UNUSED(b);
    }

    // The whole point of the WHEN section: a rule entered here has to reach
    // the calendar, on every date it names, immediately -- not "next time a
    // date passes", which is the behaviour that produced the complaint.
    void theActivityEditorPutsARuleOnTheCalendarAhead()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("GTI350 Laboratoire", cat);

        ActivityDetailDialog dialog(act, QStringLiteral("GTI350 Laboratoire"),
                                    QString());
        dialog.seedSchedules({}); // nothing on the calendar yet

        // v31.2: a rule the user has just ADDED must be savable. It was not
        // -- the seed left activityId empty, so the dialog's own Save asked
        // for a name the activity editor never offers a field for. The seed
        // is now the whole answer to "is a fresh rule well formed?", which
        // is why it is a function a test can call.
        const Schedule fresh = newScheduleSeed(act, QDate(2026, 8, 1));
        QCOMPARE(fresh.activityId, act);
        QVERIFY2(recur::problemWith(fresh).isEmpty(),
                 qPrintable(recur::problemWith(fresh)));
        // And it survives the round trip the Save button actually makes:
        // seed in, chosen() out, still legal without a single edit.
        QVERIFY(recur::problemWith(ScheduleEditDialog(fresh).chosen())
                    .isEmpty());

        Schedule wanted;                      // what the sub-dialog would hand back
        wanted.startDate       = QDate(2026, 8, 25); // a Tuesday
        wanted.endDate         = QDate(2026, 9, 15);
        wanted.startMinutes    = 13 * 60 + 30;
        wanted.endMinutes      = 17 * 60;
        wanted.repeat          = Task::Repeat::Weekly;
        wanted.reminderMinutes = 15;

        // ScheduleEditDialog is exercised through its own seed/chosen pair
        // rather than by exec()ing it -- exec() runs an event loop and would
        // hang a headless suite. Same reason the parent dialog is driven
        // this way.
        ScheduleEditDialog editor(wanted);
        const Schedule out = editor.chosen();
        QCOMPARE(out.repeat, Task::Repeat::Weekly);
        QCOMPARE(out.startDate, QDate(2026, 8, 25));
        QCOMPARE(out.startMinutes, 13 * 60 + 30);
        QCOMPARE(out.endDate, QDate(2026, 9, 15));
        QCOMPARE(out.reminderMinutes, 15);

        dialog.seedSchedules({out});
        applyActivityDetailAnswers(data, act, dialog, QDate(2026, 8, 1));

        QCOMPARE(data.schedules().size(), 1);
        QCOMPARE(data.schedulesFor(act).size(), 1);
        // Four Tuesdays exist RIGHT NOW, before any day has passed.
        QVector<QDate> dates;
        for (const Event& e : data.events())
            dates.append(e.date);
        std::sort(dates.begin(), dates.end());
        QCOMPARE(dates, QVector<QDate>({QDate(2026, 8, 25), QDate(2026, 9, 1),
                                        QDate(2026, 9, 8), QDate(2026, 9, 15)}));

        // Removing the rule from the dialog stops it, and takes the untouched
        // future blocks with it.
        dialog.seedSchedules({});
        applyActivityDetailAnswers(data, act, dialog, QDate(2026, 8, 1));
        QVERIFY(data.schedules().isEmpty());
        QVERIFY(data.events().isEmpty());
    }

    // The page has to SHOW the activities, in the domain's order, with the
    // facts the delegate paints — otherwise the editor door above, and the
    // reorder door beside it, are both unreachable.
    void theActivityListMirrorsTheDomainOrderAndItsRowFacts()
    {
        AppData data;
        const QString cat = data.addCategory("Health", QColor("#4CA96A"));
        data.addActivity("Walk", cat);
        const QString noted = data.addActivity("Gym", cat);
        data.setActivityDescription(noted, QStringLiteral("Upper body"));
        // In use, so its row must offer Archive rather than × — the one-exit
        // rule, decided from the same count removeActivity consults.
        QVERIFY(!data.addEvent(QDate(2026, 7, 1), 540, 600, noted).isEmpty());

        ActivitiesPage page(&data);
        page.resize(900, 600);
        page.show();
        auto* rail = page.findChild<QTreeWidget*>();
        QVERIFY(rail && rail->topLevelItemCount() > 0);
        rail->setCurrentItem(rail->topLevelItem(0));

        auto* model = page.findChild<ActivityListModel*>();
        QVERIFY(model);
        QCOMPARE(model->rowCount(), 2);
        QCOMPARE(model->index(0, 0).data(actrow::NameRole).toString(),
                 QStringLiteral("Walk"));
        QCOMPARE(model->index(1, 0).data(actrow::NameRole).toString(),
                 QStringLiteral("Gym"));
        QVERIFY(!model->index(0, 0).data(actrow::HasNotesRole).toBool());
        QVERIFY(model->index(1, 0).data(actrow::HasNotesRole).toBool());
        QCOMPARE(model->index(0, 0).data(actrow::UseCountRole).toInt(), 0);
        QCOMPARE(model->index(1, 0).data(actrow::UseCountRole).toInt(), 1);

        // And the list follows a reorder performed in the domain, which is
        // the whole contract between the drag and the screen: the view never
        // moves a row itself, it re-reads one that has already moved.
        QVERIFY(data.moveActivityBefore(noted, model->index(0, 0)
                                                   .data(actrow::IdRole)
                                                   .toString()));
        QCOMPARE(model->index(0, 0).data(actrow::NameRole).toString(),
                 QStringLiteral("Gym"));
    }

    // v21: one natural-language line through the REAL input becomes a fully
    // dressed task — title, date, priority, repeat, all set from one Enter.
    void quickAddParsesOneLineIntoAFullTask()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));

        ActivitiesPage page(&data);
        page.resize(900, 600);
        page.show();
        auto* rail = page.findChild<QTreeWidget*>();
        QVERIFY(rail && rail->topLevelItemCount() > 0);
        rail->setCurrentItem(rail->topLevelItem(0));

        QLineEdit* input = nullptr;
        for (QLineEdit* e : page.findChildren<QLineEdit*>())
            if (e->placeholderText().startsWith(QStringLiteral("+ Add a task")))
                input = e;
        QVERIFY(input);

        QTest::keyClicks(input, "Lab 4 tomorrow urgent weekly");
        QTest::keyClick(input, Qt::Key_Return);

        QCOMPARE(data.tasks().size(), 1);
        const Task& t = data.tasks()[0];
        QCOMPARE(t.title, QStringLiteral("Lab 4")); // facet words consumed
        QCOMPARE(t.dueDate, QDate::currentDate().addDays(1));
        QCOMPARE(t.priority, Task::Priority::Urgent);
        QCOMPARE(t.repeat, Task::Repeat::Weekly);
        QVERIFY(input->text().isEmpty()); // input cleared, ready for the next
    }

    // v21: a '#tag' re-routes the task to the NAMED life area, overriding the
    // rail selection — capture without switching context first.
    void quickAddHashTagRoutesToNamedCategory()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0")); // selected by default
        const QString health = data.addCategory("Health", QColor("#2F7E6E"));

        ActivitiesPage page(&data);
        page.resize(900, 600);
        page.show();
        auto* rail = page.findChild<QTreeWidget*>();
        QVERIFY(rail && rail->topLevelItemCount() > 0);
        rail->setCurrentItem(rail->topLevelItem(0)); // School is selected...

        QLineEdit* input = nullptr;
        for (QLineEdit* e : page.findChildren<QLineEdit*>())
            if (e->placeholderText().startsWith(QStringLiteral("+ Add a task")))
                input = e;
        QVERIFY(input);

        QTest::keyClicks(input, "run 5k #health"); // ...but the tag says Health
        QTest::keyClick(input, Qt::Key_Return);

        QCOMPARE(data.tasks().size(), 1);
        QCOMPARE(data.tasks()[0].title, QStringLiteral("run 5k"));
        QCOMPARE(data.tasks()[0].categoryId, health);
    }

    // v21: the live preview appears while typing, shows the parse, and hides
    // when the input empties — the "see it before you commit it" contract.
    void quickAddPreviewFollowsTyping()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));

        ActivitiesPage page(&data);
        page.resize(900, 600);
        page.show();
        auto* rail = page.findChild<QTreeWidget*>();
        QVERIFY(rail && rail->topLevelItemCount() > 0);
        rail->setCurrentItem(rail->topLevelItem(0));

        QLineEdit* input = nullptr;
        for (QLineEdit* e : page.findChildren<QLineEdit*>())
            if (e->placeholderText().startsWith(QStringLiteral("+ Add a task")))
                input = e;
        QVERIFY(input);

        QTest::keyClicks(input, "Lab 4 friday urgent");

        // The preview is the label whose rich text carries the parsed pieces.
        QLabel* preview = nullptr;
        for (QLabel* l : page.findChildren<QLabel*>())
            if (l->isVisible() && l->text().contains(QStringLiteral("URGENT")))
                preview = l;
        QVERIFY2(preview, "typing must surface a visible parse preview");
        QVERIFY(preview->text().contains(QStringLiteral("Lab 4")));

        input->clear(); // emptying the input must hide the preview again
        QVERIFY(!preview->isVisible());
    }

    void blockLabelIsMultilineAndCommitsOnFocusOut()
    {
        // The label box grew multiline (owner request), which changed its
        // SAVE CONTRACT: Enter now inserts a newline (so no editingFinished
        // exists), and the commit happens on focus-out instead. This test
        // pins both halves: Enter must NOT save-and-close the edit, and
        // clicking away MUST persist exactly what was typed — newline and
        // all.
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev  = data.addEvent(QDate(2026, 7, 6), 540, 630, act);

        TrackerService tracker(&data);
        EventDialog dialog(&data, &tracker, ev);
        dialog.show();
        // Focus events only flow inside the ACTIVE window — and on the
        // offscreen platform nothing activates windows for you. Without
        // this, setFocus() silently does nothing, no focusOut ever fires,
        // and the commit path under test never runs. (Cost an iteration:
        // the test failed with title == "" until the window was activated.)
        dialog.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&dialog));

        // Two QPlainTextEdits live in the dialog now (label + note) —
        // find ours by the placeholder the user actually sees.
        QPlainTextEdit* label = nullptr;
        QPlainTextEdit* other = nullptr;
        const auto edits = dialog.findChildren<QPlainTextEdit*>();
        for (QPlainTextEdit* e : edits)
            (e->placeholderText().startsWith(QStringLiteral("Label")) ? label
                                                                      : other) = e;
        QVERIFY(label);
        QVERIFY(other);

        label->setFocus();
        QTest::keyClicks(label, "QUIZ #2");
        QTest::keyClick(label, Qt::Key_Return);   // newline, not "done"
        QTest::keyClicks(label, "chapters 3-5");

        // Nothing saved yet — Enter no longer means commit.
        QCOMPARE(data.eventById(ev)->title, QString());

        other->setFocus(); // "clicking away" — focus-out fires the commit
        QTest::qWait(20);
        QCOMPARE(data.eventById(ev)->title,
                 QString("QUIZ #2\nchapters 3-5"));
    }

    void liveDistractedTimeIsNotCountedAsBreak()
    {
        // The owner's exact complaint: while a DISTRACTED timer ran, the
        // glance panel's BREAK box ticked up — a stale two-way live split
        // ("not focusing" == "on break") in one display. The domain always
        // kept three buckets; only the panel lied. This pins the truth at
        // the level the user actually sees: the box captions and values.
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        // This test is about ATTRIBUTION, not liveness — the clock is
        // pinned to noon via the seam and the block spans the domain's
        // whole day (06:00–24:00; 0–1440 is refused at the door).
        // HISTORY (v19.6): this test used to qWait(1100) for real seconds,
        // because liveSeconds() secretly bypassed nowProvider and read the
        // wall clock — the one hole in the seam. When the hole was sealed,
        // this test went red: it had been passing FOR THE WRONG REASON.
        // Now the fake clock advances by hand, like every other test —
        // faster (no sleep) and honest.
        const QString ev  = data.addEvent(QDate::currentDate(), 360, 1440, act);

        TrackerService tracker(&data);
        QDateTime now(QDate::currentDate(), QTime(12, 0));
        tracker.nowProvider = [&now] { return now; };
        tracker.startDistracted(ev);

        GlancePanel panel(&data, &tracker);
        panel.show();
        now = now.addSecs(61);               // a minute of LIVE distraction
        panel.setDate(QDate::currentDate()); // public door that re-derives

        // Read a StatBox's value by its caption (captions render UPPERCASE;
        // the value is the box's other label). Searching by what the user
        // sees keeps the test honest and layout-independent.
        const auto valueOf = [&panel](const QString& caption) -> QString {
            const auto labels = panel.findChildren<QLabel*>();
            for (QLabel* l : labels)
                if (l->text() == caption.toUpper())
                    for (QLabel* v : l->parentWidget()->findChildren<QLabel*>())
                        if (v != l)
                            return v->text();
            return QStringLiteral("<no such box>");
        };

        // The live second lands in DISTRACTED…
        QVERIFY2(valueOf("Distracted") != QLatin1String("0s")
                     && valueOf("Distracted") != QLatin1String("<no such box>"),
                 qPrintable("distracted box shows: " + valueOf("Distracted")));
        // …and NOT in BREAK (the old bug), nor in FOCUSED.
        QCOMPARE(valueOf("Break"),   QString("0s"));
        QCOMPARE(valueOf("Focused"), QString("0s"));
    }

    void trackingButtonsAreGatedToTheLiveWindow()
    {
        // §3.38's braces: the dialog must make the illegal click
        // unreachable — start buttons disabled unless the block is live,
        // with the state label saying WHY. The clock is injected (11:30),
        // so the verdicts are the owner's literal example: an 11:00 block
        // is trackable, a 5 PM block is not.
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate today = QDate::currentDate();
        const QString liveEv   = data.addEvent(today,  660,  720, act); // 11–12
        const QString futureEv = data.addEvent(today, 1020, 1080, act); // 17–18

        TrackerService tracker(&data);
        tracker.nowProvider = [today] {
            return QDateTime(today, QTime(11, 30));
        };

        const auto button = [](EventDialog& d, const QString& text) {
            const auto buttons = d.findChildren<QPushButton*>();
            for (QPushButton* b : buttons)
                if (b->text() == text)
                    return b;
            return static_cast<QPushButton*>(nullptr);
        };

        {
            EventDialog live(&data, &tracker, liveEv);
            live.show();
            QVERIFY(button(live, "Start focus")->isEnabled());
            QVERIFY(button(live, "Distracted")->isEnabled());
        }
        {
            EventDialog future(&data, &tracker, futureEv);
            future.show();
            QVERIFY(!button(future, "Start focus")->isEnabled());
            QVERIFY(!button(future, "Take a break")->isEnabled());
            QVERIFY(!button(future, "Distracted")->isEnabled());
            // And the label explains itself instead of just greying out.
            bool hintFound = false;
            const auto labels = future.findChildren<QLabel*>();
            for (QLabel* l : labels)
                if (l->text().contains(QStringLiteral("tracking opens at")))
                    hintFound = true;
            QVERIFY(hintFound);
        }
    }

    void compareDialogShowsBothSidesFromABlob()
    {
        // The compare data path, end to end minus the network: MY live
        // AppData on one side, a peer's planner as a raw JSON blob on the
        // other — exactly the shape ShareClient::peerPlannerReady delivers.
        // If the dialog can turn the blob back into numbers that match the
        // domain suite's arithmetic, the whole client half of the feature
        // holds together.
        const QDate day(2026, 7, 6);
        const QDateTime t0(day, QTime(9, 0));
        const auto seg = [&](SegmentKind kind, int startMin, int minutes) {
            Segment s;
            s.kind  = kind;
            s.start = t0.addSecs(startMin * 60);
            s.end   = s.start.addSecs(minutes * 60);
            return s;
        };

        AppData mine;
        const QString mc = mine.addCategory("Work", QColor("#4C6FE0"));
        const QString ma = mine.addActivity("Study", mc);
        const QString me = mine.addEvent(day, 540, 720, ma);
        mine.appendSegment(me, seg(SegmentKind::Focus, 0, 60));

        AppData peerSource; // stands in for the friend's device
        const QString pc = peerSource.addCategory("Health", QColor("#4CAF50"));
        const QString pa = peerSource.addActivity("Walk", pc);
        const QString pe = peerSource.addEvent(day, 540, 720, pa);
        peerSource.appendSegment(pe, seg(SegmentKind::Focus, 0, 25));
        // Serialize → blob, as if it had crossed the wire.
        const QJsonObject blob = JsonStore::toJsonObject(peerSource);

        AppData* minePtr = &mine;
        TrackerService tracker(minePtr); // real service — the dialog wires
                                         // EventDialog and live paint to it
        CompareDialog dialog(minePtr, &tracker, "me", "mom", blob);
        dialog.showDay(day); // pin the date — never trust "today" in a test
        dialog.show();

        // v2 is a planning screen: two REAL agendas exist, and exactly one
        // of them is deaf to the mouse — the peer's. That attribute IS the
        // read-only design, so it's pinned here by name.
        const auto agendas = dialog.findChildren<AgendaWidget*>();
        QCOMPARE(agendas.size(), 2);
        int untouchable = 0;
        for (AgendaWidget* a : agendas)
            if (a->testAttribute(Qt::WA_TransparentForMouseEvents))
                ++untouchable;
        QCOMPARE(untouchable, 1);

        // Read what a user would read: 1h vs 25m, and a +35m focus delta.
        QStringList texts;
        const auto labels = dialog.findChildren<QLabel*>();
        for (QLabel* l : labels)
            texts << l->text();
        QVERIFY(texts.contains(QStringLiteral("1h 00m")));   // my focus
        QVERIFY(texts.contains(QStringLiteral("25m")));      // their focus
        QVERIFY(texts.contains(QStringLiteral("+35m")));     // the delta
        // 35m clears the 5-minute tolerance, so the headline says Ahead.
        bool headlineFound = false;
        for (const QString& t : texts)
            if (t.contains(QStringLiteral("more than mom")))
                headlineFound = true;
        QVERIFY(headlineFound);
    }

    void compareDialogPinsIdentitiesOutsideTheScroll()
    {
        // The owner-reported confusion: the old headers scrolled away WITH
        // the agendas, so at 9 PM two identical columns had no names. The
        // fix is structural — identity labels must live outside the
        // QScrollArea — so the test asserts STRUCTURE, not pixels: find
        // the header labels, then walk their ancestry and require that no
        // QScrollArea sits above them. (A label inside the scrolled host
        // would pass a "text exists" check and still be the bug.)
        AppData mine;
        const QJsonObject blob = JsonStore::toJsonObject(mine);
        TrackerService tracker(&mine);
        CompareDialog dialog(&mine, &tracker, "alice", "mom", blob);

        int alice = 0, mom = 0;
        const auto labels = dialog.findChildren<QLabel*>();
        for (QLabel* l : labels) {
            if (l->text() != QStringLiteral("alice (you)")
                && l->text() != QStringLiteral("mom"))
                continue;
            bool insideScroll = false;
            for (QWidget* w = l->parentWidget(); w; w = w->parentWidget())
                if (qobject_cast<QScrollArea*>(w))
                    insideScroll = true;
            QVERIFY2(!insideScroll,
                     "identity header must not scroll away with the agendas");
            (l->text().startsWith(QStringLiteral("alice")) ? alice : mom)++;
        }
        QCOMPARE(alice, 1); // the pinned header
        QCOMPARE(mom, 2);   // pinned header + the stats grid's column head —
                            // BOTH live outside the scroll, and the loop
                            // above already proved it for each occurrence
    }

    void agendaWindowShrinksTheWidgetButNeverHidesABlock()
    {
        AppData data;
        const QString c = data.addCategory("Work", QColor("#333388"));
        const QString a = data.addActivity("Study", c);
        const QDate day(2026, 3, 10);
        data.addEvent(day, 9 * 60, 10 * 60, a); // 9–10 AM, inside any window

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);

        // Height is read through minimumHeight (sizeHint is protected, as a
        // QWidget override usually is): the widget pins its minimum to the
        // hint in syncHeight, so the two are one number by construction.
        // Full-day default: 36 slots — the historical widget, pinned so the
        // preference can never change behaviour for people who never set it.
        const int fullH = AgendaWidget::kTopPad
                          + plan::kSlotsPerDay * AgendaWidget::slotHeight() + 12;
        QCOMPARE(agenda.minimumHeight(), fullH);

        // Narrow to 8 AM–12 PM: 8 slots tall — the window moves the
        // viewport, never the meaning of a slot index.
        agenda.setVisibleWindow(8 * 60, 12 * 60);
        QCOMPARE(agenda.minimumHeight(),
                 AgendaWidget::kTopPad + 8 * AgendaWidget::slotHeight() + 12);

        // Data always wins: a 6:00 block outside the window stretches the
        // shown range back to 6 AM (4 extra hours = 8 extra slots) instead
        // of hiding. No call on the widget — the event lands in AppData and
        // the widget notices via changed(); that self-sufficiency IS the
        // assertion.
        data.addEvent(day, 6 * 60, 6 * 60 + 30, a);
        QCOMPARE(agenda.minimumHeight(),
                 AgendaWidget::kTopPad + 12 * AgendaWidget::slotHeight() + 12);
    }

    void weekViewStartsOnTheDayItIsTold()
    {
        AppData data;
        TrackerService tracker(&data);
        WeekAgendaView view(&data, &tracker);

        // 2026-07-08 is a Wednesday. Monday-first (the default) puts
        // column 0 on Jul 6; Sunday-first re-snaps it to Jul 5. Fixed
        // dates, as always — "today" has no place in a test.
        view.setDate(QDate(2026, 7, 8));
        const auto columns = view.findChildren<AgendaWidget*>();
        QCOMPARE(columns.size(), 7);
        QCOMPARE(columns.first()->date(), QDate(2026, 7, 6));

        view.setFirstDayOfWeek(Qt::Sunday);
        QCOMPARE(columns.first()->date(), QDate(2026, 7, 5));
        QCOMPARE(columns.last()->date(), QDate(2026, 7, 11)); // Sat closes it
    }

    // ---- 31.2.0: moving and swapping blocks by drag (move-and-swap addendum) --
    // The widgets only REPORT, so these pin what they report. That the domain
    // then moves the block, or refuses, is test_domain's business.

    void draggingABlockAsksToMoveItKeepingWhereItWasGrabbed()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        tracker.nowProvider = [] {
            return QDateTime(QDate(2026, 7, 1), QTime(9, 30));
        };
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setBlockDragEnabled(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        const auto yAt = [](int minutes) {
            return AgendaWidget::kTopPad
                   + (minutes - plan::kDayStartMinutes) / plan::kSlotMinutes
                         * AgendaWidget::slotHeight();
        };
        QSignalSpy moved(&agenda, &AgendaWidget::eventMoveRequested);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);

        // Picked up 20px into the block and carried four hours down. The top
        // edge must land on 2 PM, not the point the pointer happens to be on.
        const QPoint grab(300, yAt(10 * 60) + 20);
        const QPoint drop(300, yAt(14 * 60) + 20);
        QTest::mousePress(&agenda, Qt::LeftButton, {}, grab);
        QCOMPARE(clicked.count(), 0); // a press on a body is not yet a click
        QTest::mouseMove(&agenda, drop);
        QTest::mouseRelease(&agenda, Qt::LeftButton, {}, drop);

        QCOMPARE(moved.count(), 1);
        QCOMPARE(moved.first().at(0).toString(), ev);
        QCOMPARE(moved.first().at(1).toDate(), day);
        QCOMPARE(moved.first().at(2).toInt(), 14 * 60);
        QCOMPARE(clicked.count(), 0); // a drag is not also a click
    }

    void aClickOnADraggableBlockStillOpensIt()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setBlockDragEnabled(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        const QPoint onBlock(300, AgendaWidget::kTopPad
                                      + 8 * AgendaWidget::slotHeight() + 20);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QSignalSpy moved(&agenda, &AgendaWidget::eventMoveRequested);
        QTest::mouseClick(&agenda, Qt::LeftButton, {}, onBlock);
        QCOMPARE(clicked.count(), 1); // opens on release, since nothing moved
        QCOMPARE(clicked.first().first().toString(), ev);
        QCOMPARE(moved.count(), 0);

        // With dragging off - the Compare dialog's agenda - a press opens at
        // once, exactly as it did before 31.2.0.
        agenda.setBlockDragEnabled(false);
        QTest::mousePress(&agenda, Qt::LeftButton, {}, onBlock);
        QCOMPARE(clicked.count(), 2);
        QTest::mouseRelease(&agenda, Qt::LeftButton, {}, onBlock);
        QCOMPARE(clicked.count(), 2);
    }

    void droppingABlockOnAnotherAsksForASwapAndARefusalAsksNothing()
    {
        AppData data;
        const QDate day(2026, 7, 2);
        const QString a = data.addAdHocEvent(day, 10 * 60, 11 * 60, "Plan A");
        const QString b = data.addAdHocEvent(day, 13 * 60, 15 * 60, "Plan B");

        TrackerService tracker(&data);
        tracker.nowProvider = [] {
            return QDateTime(QDate(2026, 7, 2), QTime(9, 30));
        };
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setBlockDragEnabled(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        const auto yAt = [](int minutes) {
            return AgendaWidget::kTopPad
                   + (minutes - plan::kDayStartMinutes) / plan::kSlotMinutes
                         * AgendaWidget::slotHeight();
        };
        QSignalSpy swapped(&agenda, &AgendaWidget::eventSwapRequested);
        QSignalSpy moved(&agenda, &AgendaWidget::eventMoveRequested);

        // Released over Plan B: trade places (§M.6).
        const QPoint grab(300, yAt(10 * 60) + 20);
        const QPoint onB(300, yAt(13 * 60) + 40);
        QTest::mousePress(&agenda, Qt::LeftButton, {}, grab);
        QTest::mouseMove(&agenda, onB);
        QTest::mouseRelease(&agenda, Qt::LeftButton, {}, onB);
        QCOMPARE(swapped.count(), 1);
        QCOMPARE(swapped.first().at(0).toString(), a);
        QCOMPARE(swapped.first().at(1).toString(), b);
        QCOMPARE(moved.count(), 0);

        // Released at 7 AM, which "now" (9:30) has already passed. The
        // preview quoted the domain's refusal, so nothing is asked for.
        const QPoint past(300, yAt(7 * 60) + 20);
        QTest::mousePress(&agenda, Qt::LeftButton, {}, grab);
        QTest::mouseMove(&agenda, past);
        QTest::mouseRelease(&agenda, Qt::LeftButton, {}, past);
        QCOMPARE(moved.count(), 0);
        QCOMPARE(swapped.count(), 1);
    }

    void aBlockDraggedAcrossTheWeekLandsOnTheDayItWasDroppedOn()
    {
        AppData data;
        const QString ev = data.addAdHocEvent(QDate(2026, 7, 7), 10 * 60,
                                              11 * 60, "Plan A"); // a Tuesday
        TrackerService tracker(&data);
        tracker.nowProvider = [] {
            return QDateTime(QDate(2026, 7, 1), QTime(9, 30));
        };
        WeekAgendaView view(&data, &tracker);
        view.setDate(QDate(2026, 7, 8));
        view.setBlockDragEnabled(true);
        view.resize(1000, 1250);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));

        AgendaWidget* tuesday  = nullptr;
        AgendaWidget* thursday = nullptr;
        for (AgendaWidget* col : view.findChildren<AgendaWidget*>()) {
            if (col->date() == QDate(2026, 7, 7))
                tuesday = col;
            if (col->date() == QDate(2026, 7, 9))
                thursday = col;
        }
        QVERIFY(tuesday && thursday);

        const auto yAt = [](int minutes) {
            return AgendaWidget::kTopPad
                   + (minutes - plan::kDayStartMinutes) / plan::kSlotMinutes
                         * AgendaWidget::slotHeight();
        };
        QSignalSpy moved(&view, &WeekAgendaView::eventMoveRequested);

        // The mouse grab stays with Tuesday for the whole drag, so the drop
        // point arrives in TUESDAY's coordinates even though it lies over
        // Thursday - which is exactly why the view, not the column, resolves it.
        const QPoint grab(tuesday->width() / 2, yAt(10 * 60) + 20);
        const QPoint overThursday = tuesday->mapFromGlobal(thursday->mapToGlobal(
            QPoint(thursday->width() / 2, yAt(14 * 60) + 20)));
        QTest::mousePress(tuesday, Qt::LeftButton, {}, grab);
        QTest::mouseMove(tuesday, overThursday);
        QTest::mouseRelease(tuesday, Qt::LeftButton, {}, overThursday);

        QCOMPARE(moved.count(), 1);
        QCOMPARE(moved.first().at(0).toString(), ev);
        QCOMPARE(moved.first().at(1).toDate(), QDate(2026, 7, 9));
        QCOMPARE(moved.first().at(2).toInt(), 14 * 60);
    }

    void thePlannerTurnsDraggingOnAndMovesWhatADropAsksFor()
    {
        AppData data;
        TrackerService tracker(&data);
        // The planner opens on today, so this one test is anchored to the
        // real calendar - with "now" pinned to this morning, so tomorrow is
        // always in the future.
        const QDate tomorrow = QDate::currentDate().addDays(1);
        tracker.nowProvider = [] {
            return QDateTime(QDate::currentDate(), QTime(6, 0));
        };
        const QString ev =
            data.addAdHocEvent(tomorrow, 10 * 60, 11 * 60, "Plan A");
        PlannerPage page(&data, &tracker);

        // The day view and all seven week columns can drag.
        const auto agendas = page.findChildren<AgendaWidget*>();
        QVERIFY(agendas.size() >= 8);
        for (AgendaWidget* agenda : agendas)
            QVERIFY(agenda->blockDragEnabled());

        // And a drop reaches the domain door.
        QVERIFY(QMetaObject::invokeMethod(&page, "onEventMoveRequested",
                                          Q_ARG(QString, ev),
                                          Q_ARG(QDate, tomorrow.addDays(1)),
                                          Q_ARG(int, 14 * 60)));
        QCOMPARE(data.eventById(ev)->date, tomorrow.addDays(1));
        QCOMPARE(data.eventById(ev)->plannedStartMinutes, 14 * 60);
    }

    // F19: the red now-line. Pinned by the colour of the pixel it must land
    // on - on today's agenda, and on no other day's.
    void theNowLineIsDrawnAcrossTodayAtTheTrackersMinute()
    {
        AppData data;
        TrackerService tracker(&data);
        const QDate today(2026, 7, 1);
        tracker.nowProvider = [today] { return QDateTime(today, QTime(9, 15)); };
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(today);
        agenda.resize(600, agenda.minimumHeight());

        // 9:15 sits mid-slot, clear of every grid line.
        const int y = AgendaWidget::kTopPad
                      + (9 * 60 + 15 - plan::kDayStartMinutes)
                            * AgendaWidget::slotHeight() / plan::kSlotMinutes;
        const QImage onToday = agenda.grab().toImage();
        QCOMPARE(onToday.pixelColor(300, y).rgb(), theme::danger().rgb());

        agenda.setDate(today.addDays(1));
        const QImage onTomorrow = agenda.grab().toImage();
        QVERIFY(onTomorrow.pixelColor(300, y).rgb() != theme::danger().rgb());
    }

    // §M.12: every drag offers an Undo, and Undo puts things back - a move,
    // a swap, and a missed block's reschedule - but only for the latest drag.
    void aDragOffersAnUndoThatPutsTheBlocksBack()
    {
        AppData data;
        TrackerService tracker(&data);
        // The planner opens on today, so this test uses the real calendar,
        // with "now" pinned to noon.
        const QDate today    = QDate::currentDate();
        const QDate tomorrow = today.addDays(1);
        tracker.nowProvider = [] {
            return QDateTime(QDate::currentDate(), QTime(12, 0));
        };
        const QString a = data.addAdHocEvent(tomorrow, 10 * 60, 11 * 60, "Plan A");
        const QString b = data.addAdHocEvent(tomorrow, 13 * 60, 15 * 60, "Plan B");
        const QString missed = data.addAdHocEvent(today, 8 * 60, 9 * 60, "Missed");
        PlannerPage page(&data, &tracker);

        // The offer carries a std::function, which QSignalSpy cannot store,
        // so a lambda keeps the last one.
        struct Offer
        {
            QString    text;
            UndoAction onUndo;
        };
        Offer offered;
        int   offers = 0;
        QObject::connect(&page, &PlannerPage::undoBarRequested, &page,
                         [&](const QString& text, const UndoAction& onUndo) {
                             offered = {text, onUndo};
                             ++offers;
                         });

        // A move, undone.
        QVERIFY(QMetaObject::invokeMethod(&page, "onEventMoveRequested",
                                          Q_ARG(QString, a), Q_ARG(QDate, tomorrow),
                                          Q_ARG(int, 16 * 60)));
        QCOMPARE(offers, 1);
        QVERIFY(offered.text.contains(QStringLiteral("Plan A")));
        QVERIFY(bool(offered.onUndo));
        offered.onUndo();
        QCOMPARE(data.eventById(a)->plannedStartMinutes, 10 * 60);
        QCOMPARE(offers, 1); // an undo that worked has nothing more to say

        // A swap, undone.
        QVERIFY(QMetaObject::invokeMethod(&page, "onEventSwapRequested",
                                          Q_ARG(QString, a), Q_ARG(QString, b)));
        QCOMPARE(data.eventById(a)->plannedStartMinutes, 13 * 60);
        offered.onUndo();
        QCOMPARE(data.eventById(a)->plannedStartMinutes, 10 * 60);
        QCOMPARE(data.eventById(b)->plannedStartMinutes, 13 * 60);

        // A missed block, rescheduled and undone: the replacement goes and
        // the original is unresolved again.
        const int before = data.events().size();
        QVERIFY(QMetaObject::invokeMethod(&page, "onEventMoveRequested",
                                          Q_ARG(QString, missed), Q_ARG(QDate, today),
                                          Q_ARG(int, 15 * 60)));
        QCOMPARE(data.events().size(), before + 1);
        QVERIFY(data.eventById(missed)->outcome == BlockOutcome::Moved);
        offered.onUndo();
        QCOMPARE(data.events().size(), before);
        QVERIFY(data.eventById(missed)->outcome == BlockOutcome::Unset);

        // Only the latest drag can be undone.
        QVERIFY(QMetaObject::invokeMethod(&page, "onEventMoveRequested",
                                          Q_ARG(QString, a), Q_ARG(QDate, tomorrow),
                                          Q_ARG(int, 16 * 60)));
        const Offer first = offered;
        QVERIFY(QMetaObject::invokeMethod(&page, "onEventMoveRequested",
                                          Q_ARG(QString, b), Q_ARG(QDate, tomorrow),
                                          Q_ARG(int, 17 * 60)));
        first.onUndo();
        QCOMPARE(data.eventById(a)->plannedStartMinutes, 16 * 60); // untouched
        offered.onUndo();
        QCOMPARE(data.eventById(b)->plannedStartMinutes, 13 * 60);
    }

    // §M.12, the owner's correction: the Undo is NOT the reminder toast. It
    // is a bar in the bottom-right corner of the WINDOW it belongs to - so it
    // is pinned against its host's corner, never the screen's.
    void theUndoBarSitsInItsWindowsCornerAndUndoesOnce()
    {
        QWidget host;
        host.resize(800, 600);
        UndoBar bar(&host);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        QVERIFY(!bar.isVisible()); // nothing to say until something happens

        int undone = 0;
        bar.offer(QStringLiteral("\"Plan A\" moved"), [&undone]() { ++undone; });
        QVERIFY(bar.isVisible());
        QCOMPARE(bar.text(), QStringLiteral("\"Plan A\" moved"));
        // 16px in from the host's right and bottom edges (right() and
        // bottom() are the last pixel INSIDE the rect, hence the -1).
        QCOMPARE(bar.geometry().right(), host.width() - 16 - 1);
        QCOMPARE(bar.geometry().bottom(), host.height() - 16 - 1);

        // The corner follows the window.
        host.resize(1000, 700);
        QTRY_COMPARE(bar.geometry().bottom(), 700 - 16 - 1);
        QCOMPARE(bar.geometry().right(), 1000 - 16 - 1);

        auto* button = bar.findChild<QPushButton*>(QStringLiteral("undoBarButton"));
        QVERIFY(button);
        QVERIFY(button->isVisible());
        button->click();
        QCOMPARE(undone, 1);        // ran exactly once...
        QVERIFY(!bar.isVisible());  // ...and the bar closed

        // A message with nothing to undo shows no button, and leaves on its own.
        bar.offer(QStringLiteral("Could not undo"), UndoAction(), 50);
        QVERIFY(bar.isVisible());
        QVERIFY(!button->isVisible());
        QVERIFY(!bar.offersUndo());
        QTRY_VERIFY_WITH_TIMEOUT(!bar.isVisible(), 3000);
    }

    // v31.3.1 - the mini card remembered WHERE it was and never asked
    // whether that place still exists.
    //
    // Shell has checked this since the window-memory work; the card was
    // given the same memory and not the same check, so it was the one window
    // in the app that could still restore onto an unplugged monitor. It was
    // reported as "the mini timer doesn't work any more", which is precisely
    // how it presents: the button responds, the window is created and shown,
    // and it is sitting at x=1937 on a desktop that ends at 1919.
    //
    // The pure policy (overlapsAnyScreen) already had tests. What had none
    // was that this window ASKS it - which is the half that was missing.
    void miniTimerIgnoresARememberedPositionOnAVanishedMonitor()
    {
        const QPoint saved = prefs::pomodoroMiniPos(); // restore after

        PomodoroEngine engine;
        {
            // Somewhere no attached screen can possibly reach.
            prefs::setPomodoroMiniPos(QPoint(100000, 100000));
            PomodoroMiniWindow mini(&engine);
            QVERIFY(mini.pos() != QPoint(100000, 100000));
            QVERIFY(overlapsAnyScreen(QRect(mini.pos(), mini.sizeHint()),
                                      availableScreenRects()));
        }
        {
            // ...and a position that IS on a real screen is still honoured,
            // or the guard would have cured the bug by throwing the feature
            // away. Derived from a screen that actually exists rather than
            // hardcoded, so this passes on any machine and on offscreen.
            const QList<QRect> screens = availableScreenRects();
            QVERIFY(!screens.isEmpty());
            const QPoint onScreen = screens.first().topLeft() + QPoint(40, 40);
            prefs::setPomodoroMiniPos(onScreen);
            PomodoroMiniWindow mini(&engine);
            QCOMPARE(mini.pos(), onScreen);
        }

        prefs::setPomodoroMiniPos(saved);
    }

    void miniTimerIsASecondFaceOfTheSameEngine()
    {
        // The claim under test is SHARED STATE: a gesture on the mini card
        // must move the one engine, and an engine tick must repaint the
        // card. If someone ever gives the mini its own QTimer, this fails.
        PomodoroEngine engine;
        engine.setDurations(25, 5, 15);
        PomodoroMiniWindow mini(&engine);

        auto* play = mini.findChild<QPushButton*>();
        QVERIFY(play);
        QCOMPARE(engine.running(), false);
        play->click();
        QCOMPARE(engine.running(), true); // the card drives the engine...

        auto* time = mini.findChild<QLabel*>();
        QVERIFY(time);
        QCOMPARE(time->text(), QStringLiteral("25:00"));
        engine.tickOneSecond();
        QCOMPARE(time->text(), QStringLiteral("24:59")); // ...and back

        // The phase label doubles as Skip — find the "Focus ›" tool button
        // among the ghosts by its text.
        QToolButton* phase = nullptr;
        for (auto* b : mini.findChildren<QToolButton*>())
            if (b->text().startsWith(QStringLiteral("Focus")))
                phase = b;
        QVERIFY(phase);
        phase->click();
        QCOMPARE(engine.phase(), PomodoroEngine::Phase::ShortBreak);
    }

    void miniTimerSurvivesTheMainWindowMinimizing()
    {
        // The v19.5.1 bug, pinned structurally (offscreen CI can't observe
        // real Win32 stacking, but it CAN forbid the arrangement that
        // caused it): a parent would make the card an OWNED window on
        // Windows, and owned windows hide when their owner minimizes. So:
        // no parent, ever. And since parentless windows count toward
        // quit-on-last-window-closed, the card must opt out — or closing
        // the main window would leave a zombie app running one tiny card.
        PomodoroEngine engine;
        PomodoroMiniWindow mini(&engine);
        QVERIFY2(mini.parentWidget() == nullptr,
                 "a parent would re-create the hides-with-owner bug");
        QVERIFY(!mini.testAttribute(Qt::WA_QuitOnClose));
        QVERIFY(mini.windowFlags() & Qt::WindowStaysOnTopHint);
        QVERIFY(mini.windowFlags() & Qt::FramelessWindowHint);
    }

    void pomodoroPageTellsTheEngineItsDurations()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("pomodoro/focusMinutes"));
        QSettings().remove(QStringLiteral("pomodoro/drivesTracker"));

        AppData data;
        TrackerService tracker(&data);
        PomodoroEngine engine;
        PomodoroLink link(&engine, &tracker);
        PomodoroPage page(&engine, &link, &tracker, &data);

        // The page read the (default) settings and TOLD the engine.
        QCOMPARE(engine.phaseTotalSeconds(), 25 * 60);

        // Spinning the focus box re-tells it — the engine never touches
        // QSettings itself, so this hand-off IS the feature.
        auto* focusSpin = page.findChild<QSpinBox*>();
        QVERIFY(focusSpin);
        focusSpin->setValue(26);
        QCOMPARE(engine.phaseTotalSeconds(), 26 * 60);
        QCOMPARE(engine.remaining(), 26 * 60); // idle clock reshapes now

        QSettings().remove(QStringLiteral("pomodoro/focusMinutes"));
    }

    void pomodoroPageNarratesWhatTheLinkIsDoing()
    {
        // v19.6, the owner's report distilled: the link followed every rule
        // and SAID nothing — invisible correctness reads as broken. This
        // walks the status line through its four sentences and, crucially,
        // checks each names the actor: what the machine is doing, or which
        // human act it's waiting for.
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("pomodoro/drivesTracker"));

        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study PHY335", cat);
        const QDateTime t0(QDate(2026, 7, 13), QTime(10, 15));
        const QString ev = data.addEvent(t0.date(), 10 * 60, 12 * 60, act);

        TrackerService tracker(&data);
        tracker.nowProvider = [t0] { return t0; }; // inside the block
        PomodoroEngine engine;
        PomodoroLink link(&engine, &tracker);
        PomodoroPage page(&engine, &link, &tracker, &data);

        auto* status = page.findChild<QLabel*>(QString());
        // The status label is found by content, not position — the page
        // has several labels, and creation order is layout detail.
        const auto statusLabel = [&page]() -> QLabel* {
            for (auto* l : page.findChildren<QLabel*>())
                if (l->text().contains(QStringLiteral("Link "))
                    || l->text().contains(QStringLiteral("Driving"))
                    || l->text().contains(QStringLiteral("Tracking")))
                    return l;
            return nullptr;
        };
        Q_UNUSED(status);

        QVERIFY(statusLabel());
        // v22 flipped the shipped default: the link starts ON (owner
        // request), so a fresh page narrates the link's active state, not
        // "Link off". This assertion breaking was the default flip WORKING —
        // the test now pins the new contract instead of the old one.
        QVERIFY(!statusLabel()->text().contains(QStringLiteral("Link off")));

        // Tick the box: a block IS planned for right now (10:15 sits in
        // 10–12), so the offer must be CONCRETE — name the block, name
        // the one action (v19.7 adoption).
        QCheckBox* linkCheck = nullptr;
        for (auto* c : page.findChildren<QCheckBox*>())
            if (c->text().contains(QStringLiteral("Drive")))
                linkCheck = c;
        QVERIFY(linkCheck);
        QVERIFY(linkCheck->isChecked()); // v22: on by default, per prefs
        linkCheck->setChecked(false);    // walk the OFF narration first…
        QVERIFY(statusLabel()->text().contains(QStringLiteral("Link off")));
        linkCheck->setChecked(true);     // …then the transitions below
        QVERIFY(statusLabel()->text().contains("Study PHY335"));
        QVERIFY(statusLabel()->text().contains("planned for right now"));

        // Track the block (Pomodoro not engaged): the hand-off sentence.
        tracker.startFocus(ev);
        QVERIFY(statusLabel()->text().contains("Study PHY335"));
        QVERIFY(statusLabel()->text().contains("press Start"));

        // Engage: the driving sentence, kind included.
        engine.start();
        QVERIFY(statusLabel()->text().contains("Driving"));
        QVERIFY(statusLabel()->text().contains("recording focus"));

        // Pause: the owner's exact confusion, now written on the page.
        engine.pause();
        QVERIFY(statusLabel()->text().contains("Pomodoro paused"));

        QSettings().remove(QStringLiteral("pomodoro/drivesTracker"));
    }

    void toastIsAWindowNoPipelineCanEat()
    {
        // v19.9: tray showMessage SUBMITS a balloon the OS may silently
        // decline (the owner's 12:00). This card is a plain window — so
        // the test pins the properties that make it (a) unsuppressable,
        // (b) polite, and (c) fire-and-forget. Structure again, not
        // pixels: any parent, or a missing attribute, re-opens a known
        // failure class (v19.5.1's owner-hides-owned-windows for the
        // parent; focus theft for ShowWithoutActivating; zombie app for
        // QuitOnClose).
        QPointer<NotificationToast> first =
            NotificationToast::show("Starting now", "Lunch · 12–2", 60000);
        QVERIFY(first);
        QVERIFY2(first->parentWidget() == nullptr,
                 "a parent would hide the toast with a minimized owner");
        QVERIFY(first->testAttribute(Qt::WA_ShowWithoutActivating));
        QVERIFY(!first->testAttribute(Qt::WA_QuitOnClose));
        QVERIFY(first->windowFlags() & Qt::WindowStaysOnTopHint);
        QVERIFY(first->isVisible());

        // A second toast stacks BELOW the first — simultaneous voices
        // (block finished + lunch starting is a real 12:00) must share
        // the corner, not each other's pixels.
        QPointer<NotificationToast> second =
            NotificationToast::show("Study PHY335 finished",
                                    "Tracking stopped.", 60000);
        QVERIFY(second->y() > first->y());
        QCOMPARE(second->x(), first->x());

        // Click = dismiss, and dismissal is DELETION (fire-and-forget):
        // the QPointer must null out once events run.
        QTest::mouseClick(first, Qt::LeftButton);
        QApplication::processEvents(QEventLoop::AllEvents, 100);
        QVERIFY(!first);

        // The survivor closes ranks to the top slot.
        QCOMPARE(second->y(),
                 QGuiApplication::primaryScreen()->availableGeometry().top()
                     + 16);
        second->close();
        QApplication::processEvents(QEventLoop::AllEvents, 100);
        QVERIFY(!second);
    }

    // ---- B8 (31.2.0): the wheel does not edit what it merely hovers over ----
    // Every one of these turns the wheel through the WINDOW (QTest::wheelEvent),
    // because only a real, spontaneous event propagates from a control to the
    // page behind it - which is the half of this feature that keeps scrolling
    // working. A hand-made event sent straight to a widget would prove nothing.

    void theWheelOverAComboScrollsThePageAndLeavesTheValueAlone()
    {
        QObject owner; // the guard lives exactly as long as this
        wheelguard::install(&owner);

        QScrollArea area;
        auto* content = new QWidget;
        auto* column  = new QVBoxLayout(content);
        // Something else to hold focus, FIRST in the focus chain. A shown
        // window gives focus to the first widget in that chain, so without
        // this the combo would already be focused and "it has focus after a
        // wheel" would prove nothing about the wheel.
        auto* holder = new QLineEdit(content);
        column->addWidget(holder);
        auto* combo = new QComboBox(content);
        combo->addItems({QStringLiteral("one"), QStringLiteral("two"),
                         QStringLiteral("three")});
        column->addWidget(combo);
        auto* filler = new QLabel(QStringLiteral("tall"), content);
        filler->setMinimumHeight(3000); // so the page has somewhere to scroll
        column->addWidget(filler);
        area.setWidget(content);
        area.resize(400, 300);
        area.show();
        QVERIFY(QTest::qWaitForWindowExposed(&area));
        // On the offscreen platform setFocus() does nothing until the window
        // is active (READING_GUIDE §4), so this pair is not ceremony.
        area.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&area));
        holder->setFocus();
        QVERIFY(holder->hasFocus());

        const auto wheelOver = [](QWidget* w) {
            QWidget* top = w->window();
            QTest::wheelEvent(top->windowHandle(),
                              w->mapTo(top, QPoint(w->width() / 2, w->height() / 2)),
                              QPoint(0, -120));
        };

        // Polish took WheelFocus away, which is what makes a focus test mean
        // anything at all: Qt grants WheelFocus BEFORE any filter sees it.
        QVERIFY((combo->focusPolicy() & Qt::WheelFocus) != Qt::WheelFocus);
        QCOMPARE(combo->currentIndex(), 0);
        QCOMPARE(area.verticalScrollBar()->value(), 0);

        wheelOver(combo);
        QCOMPARE(combo->currentIndex(), 0);                // value untouched
        QVERIFY(area.verticalScrollBar()->value() > 0);     // the page scrolled
        QVERIFY(holder->hasFocus());                        // focus did not move
    }

    void aFocusedSpinBoxTakesTheWheelAndAnUnfocusedOneDoesNot()
    {
        QObject owner;
        wheelguard::install(&owner);

        QWidget host;
        auto* column = new QVBoxLayout(&host);
        auto* spin   = new QSpinBox(&host);
        spin->setRange(0, 100);
        spin->setValue(5);
        auto* elsewhere = new QLineEdit(&host); // something else to hold focus
        column->addWidget(spin);
        column->addWidget(elsewhere);
        host.resize(300, 140);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        host.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&host));

        const auto wheelOver = [](QWidget* w) {
            QWidget* top = w->window();
            QTest::wheelEvent(top->windowHandle(),
                              w->mapTo(top, QPoint(w->width() / 2, w->height() / 2)),
                              QPoint(0, -120));
        };

        elsewhere->setFocus();
        wheelOver(spin);
        QCOMPARE(spin->value(), 5); // hovered but not focused: no change

        spin->setFocus();
        QVERIFY(spin->hasFocus());
        wheelOver(spin);
        QCOMPARE(spin->value(), 4); // clicked into: the wheel is a fine nudge
    }

    void scrollingOverTheRepeatsComboKeepsTheSchedule()
    {
        QObject owner;
        wheelguard::install(&owner);

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Lecture", cat);
        Schedule s;
        s.activityId   = act;
        s.startDate    = QDate(2026, 7, 7);
        s.startMinutes = 10 * 60;
        s.endMinutes   = 12 * 60;
        s.repeat       = Task::Repeat::Weekly;
        const QString rule = data.addSchedule(s);
        data.syncSchedules(QDate(2026, 7, 1), 21);
        QString ev;
        for (const Event& e : data.events())
            if (e.date == QDate(2026, 7, 7))
                ev = e.id;
        QVERIFY(!ev.isEmpty());

        TrackerService tracker(&data);
        EventDialog dialog(&data, &tracker, ev);
        dialog.resize(440, 720);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));

        auto* repeat =
            dialog.findChild<QComboBox*>(QStringLiteral("blockRepeatCombo"));
        QVERIFY(repeat);
        QCOMPARE(repeat->currentIndex(), int(Task::Repeat::Weekly));

        // THE BUG: one notch over this combo used to pick "Does not repeat",
        // which calls removeSchedule() - the rule and its future, gone.
        QWidget* top = dialog.window();
        QTest::wheelEvent(top->windowHandle(),
                          repeat->mapTo(top, QPoint(repeat->width() / 2,
                                                    repeat->height() / 2)),
                          QPoint(0, -120));

        QCOMPARE(repeat->currentIndex(), int(Task::Repeat::Weekly));
        QCOMPARE(data.schedules().size(), 1);
        QCOMPARE(data.eventById(ev)->scheduleId, rule);
    }

    void aControlCanOptOutOfTheWheelGuard()
    {
        QObject owner;
        wheelguard::install(&owner);

        QWidget host;
        auto* column = new QVBoxLayout(&host);
        auto* combo  = new QComboBox(&host);
        combo->addItems({QStringLiteral("a"), QStringLiteral("b"),
                         QStringLiteral("c")});
        combo->setProperty("wheelGuard", false); // "I mean it"
        column->addWidget(combo);
        host.resize(240, 90);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));

        QWidget* top = host.window();
        QTest::wheelEvent(top->windowHandle(),
                          combo->mapTo(top, QPoint(combo->width() / 2,
                                                   combo->height() / 2)),
                          QPoint(0, -120));
        QCOMPARE(combo->currentIndex(), 1); // Qt's own behaviour, on request
    }

    // ---- 31.2.0 §M.8: a phone cannot drag, so a block is picked UP ----------

    // ---- §M.8 as the owner revised it on the phone (2026-09-15) -------------
    // Hold ONE second to lift a block and drag it; double-tap or two-finger
    // tap for its menu; a single tap still opens it, once the double-tap
    // window has passed. Every event below is built by hand and sent straight
    // to the widget (the aSecondTapOnAFreeSlotPlansIt technique): QTest's own
    // mouse helpers can fold two quick presses into a double-CLICK event,
    // which would test Qt's timing instead of ours.

    void aTapOnABlockOpensItOnceTheDoubleTapWindowHasPassed()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        // Qt decides touch-vs-mouse from QMouseEvent::source(), which only IT
        // can set, so the seam is the only way to exercise the phone's path.
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());

        const auto send = [&agenda](QEvent::Type type, const QPoint& p) {
            QMouseEvent e(type, p, agenda.mapToGlobal(p),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                          Qt::NoModifier, QPointingDevice::primaryPointingDevice());
            QCoreApplication::sendEvent(&agenda, &e);
        };
        const QPoint onBlock(300, AgendaWidget::kTopPad
                                      + 8 * AgendaWidget::slotHeight() + 20);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QSignalSpy menu(&agenda, &AgendaWidget::eventMenuRequested);

        send(QEvent::MouseButtonPress, onBlock);
        send(QEvent::MouseButtonRelease, onBlock);
        QCOMPARE(clicked.count(), 0);     // not yet: a second tap may follow
        QTRY_COMPARE(clicked.count(), 1); // ...and none did, so it opens
        QCOMPARE(clicked.first().first().toString(), ev);
        QCOMPARE(menu.count(), 0);
    }

    void aDoubleTapOnABlockAsksForItsMenuInsteadOfOpeningIt()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());

        const auto send = [&agenda](QEvent::Type type, const QPoint& p) {
            QMouseEvent e(type, p, agenda.mapToGlobal(p),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                          Qt::NoModifier, QPointingDevice::primaryPointingDevice());
            QCoreApplication::sendEvent(&agenda, &e);
        };
        const QPoint onBlock(300, AgendaWidget::kTopPad
                                      + 8 * AgendaWidget::slotHeight() + 20);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QSignalSpy menu(&agenda, &AgendaWidget::eventMenuRequested);

        send(QEvent::MouseButtonPress, onBlock);
        send(QEvent::MouseButtonRelease, onBlock);
        send(QEvent::MouseButtonPress, onBlock);
        send(QEvent::MouseButtonRelease, onBlock); // the menu, on this release
        QCOMPARE(menu.count(), 1);
        QCOMPARE(menu.first().at(0).toString(), ev);
        QTest::qWait(500);            // well past the single-tap window
        QCOMPARE(clicked.count(), 0); // the menu answered; nothing opened
    }

    void holdingABlockForASecondLiftsItAndADropMovesIt()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        tracker.nowProvider = [] {
            return QDateTime(QDate(2026, 7, 1), QTime(9, 30));
        };
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.setBlockDragEnabled(true); // PlannerPage turns this on
        agenda.resize(600, agenda.minimumHeight());

        const auto send = [&agenda](QEvent::Type type, const QPoint& p) {
            QMouseEvent e(type, p, agenda.mapToGlobal(p),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                          Qt::NoModifier, QPointingDevice::primaryPointingDevice());
            QCoreApplication::sendEvent(&agenda, &e);
        };
        const auto yAt = [](int minutes) {
            return AgendaWidget::kTopPad
                   + (minutes - plan::kDayStartMinutes) / plan::kSlotMinutes
                         * AgendaWidget::slotHeight();
        };
        const auto ghostShowing = [&agenda]() {
            auto* ghost = agenda.findChild<QLabel*>(QStringLiteral("dragGhost"));
            return ghost && !ghost->isHidden();
        };
        QSignalSpy moved(&agenda, &AgendaWidget::eventMoveRequested);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);

        const QPoint grab(300, yAt(10 * 60) + 20);
        const QPoint drop(300, yAt(14 * 60) + 20);
        send(QEvent::MouseButtonPress, grab);
        QTest::qWait(200);
        QVERIFY(!ghostShowing());    // a fifth of a second is not a hold yet
        QTRY_VERIFY(ghostShowing()); // half a second is: the block lifts

        send(QEvent::MouseMove, drop);
        send(QEvent::MouseButtonRelease, drop);
        QCOMPARE(moved.count(), 1);
        QCOMPARE(moved.first().at(0).toString(), ev);
        QCOMPARE(moved.first().at(2).toInt(), 14 * 60); // kept where it was held
        QVERIFY(!ghostShowing());    // put down: the lifted image is gone
        QTest::qWait(500);
        QCOMPARE(clicked.count(), 0); // and a drag was never also a tap
    }

    void liftingAHeldBlockWithoutMovingDoesNothing()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        tracker.nowProvider = [] {
            return QDateTime(QDate(2026, 7, 1), QTime(9, 30));
        };
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.setBlockDragEnabled(true);
        agenda.resize(600, agenda.minimumHeight());

        const auto send = [&agenda](QEvent::Type type, const QPoint& p) {
            QMouseEvent e(type, p, agenda.mapToGlobal(p),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                          Qt::NoModifier, QPointingDevice::primaryPointingDevice());
            QCoreApplication::sendEvent(&agenda, &e);
        };
        const auto ghostShowing = [&agenda]() {
            auto* ghost = agenda.findChild<QLabel*>(QStringLiteral("dragGhost"));
            return ghost && !ghost->isHidden();
        };
        QSignalSpy moved(&agenda, &AgendaWidget::eventMoveRequested);
        QSignalSpy swapped(&agenda, &AgendaWidget::eventSwapRequested);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QSignalSpy menu(&agenda, &AgendaWidget::eventMenuRequested);

        const QPoint onBlock(300, AgendaWidget::kTopPad
                                      + 8 * AgendaWidget::slotHeight() + 20);
        send(QEvent::MouseButtonPress, onBlock);
        QTRY_VERIFY(ghostShowing());
        send(QEvent::MouseButtonRelease, onBlock); // lifted, then set back down
        QTest::qWait(500);
        QVERIFY(!ghostShowing());
        QCOMPARE(moved.count(), 0);
        QCOMPARE(swapped.count(), 0);
        QCOMPARE(clicked.count(), 0); // a hold is not a tap
        QCOMPARE(menu.count(), 0);    // and not a menu, either
    }

    void aTwoFingerTapOnABlockAsksForItsMenu()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        const QPoint first(300, AgendaWidget::kTopPad
                                    + 8 * AgendaWidget::slotHeight() + 20);
        const QPoint second = first + QPoint(40, 0);
        QSignalSpy menu(&agenda, &AgendaWidget::eventMenuRequested);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);

        // Both fingers land in the same touch event and lift together. This
        // pins OUR handling of a two-point touch; whether a real Android
        // screen reports the two fingers that way is for a real hand to say.
        QPointingDevice* device = QTest::createTouchDevice();
        QTest::touchEvent(&agenda, device).press(0, first).press(1, second);
        QTest::touchEvent(&agenda, device).release(0, first).release(1, second);
        QTRY_COMPARE(menu.count(), 1);
        QCOMPARE(menu.first().at(0).toString(), ev);
        QTest::qWait(500);
        QCOMPARE(clicked.count(), 0); // two fingers are not also a tap
    }

    // FOUND ON THE DEVICE (2026-09-15): a double-tap never opened the menu.
    // On a real screen the second tap arrives as a PRESS and then a
    // DOUBLE-CLICK, and QWidget's default double-click handler calls
    // mousePressEvent a second time - so the second tap was pressed twice,
    // and the second pass forgot it had been a second tap. The test above
    // sends two plain presses and could not see it: a test that supplies its
    // own input can never validate that input. These two send what Qt sends.
    void aRealDoubleTapWithItsDoubleClickEventOpensTheMenu()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());

        const auto send = [&agenda](QEvent::Type type, const QPoint& p) {
            QMouseEvent e(type, p, agenda.mapToGlobal(p),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                          Qt::NoModifier, QPointingDevice::primaryPointingDevice());
            QCoreApplication::sendEvent(&agenda, &e);
        };
        const QPoint onBlock(300, AgendaWidget::kTopPad
                                      + 8 * AgendaWidget::slotHeight() + 20);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QSignalSpy menu(&agenda, &AgendaWidget::eventMenuRequested);

        send(QEvent::MouseButtonPress, onBlock);
        send(QEvent::MouseButtonRelease, onBlock);
        send(QEvent::MouseButtonPress, onBlock);
        send(QEvent::MouseButtonDblClick, onBlock); // what Qt adds on a device
        send(QEvent::MouseButtonRelease, onBlock);
        QCOMPARE(menu.count(), 1);
        QCOMPARE(menu.first().at(0).toString(), ev);
        QTest::qWait(500);
        QCOMPARE(clicked.count(), 0);
    }

    void aRealQuickDoubleTapOnAFreeSlotPlansIt()
    {
        AppData data;
        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(QDate(2026, 7, 2));
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());

        const auto send = [&agenda](QEvent::Type type, const QPoint& p) {
            QMouseEvent e(type, p, agenda.mapToGlobal(p),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                          Qt::NoModifier, QPointingDevice::primaryPointingDevice());
            QCoreApplication::sendEvent(&agenda, &e);
        };
        QSignalSpy planned(&agenda, &AgendaWidget::emptySlotClicked);
        const QPoint freeSlot(AgendaWidget::kDefaultGutter + 40, 120);

        send(QEvent::MouseButtonPress, freeSlot);
        send(QEvent::MouseButtonRelease, freeSlot); // arms the slot
        send(QEvent::MouseButtonPress, freeSlot);
        send(QEvent::MouseButtonDblClick, freeSlot); // what Qt adds on a device
        send(QEvent::MouseButtonRelease, freeSlot);
        QCOMPARE(planned.count(), 1); // a FAST second tap plans too
    }

    // ---- the phone reads fingers directly (§M.8a, after the device logs) ----
    // These drive REAL touch events through the window, the route a phone now
    // takes. The one that matters most reproduces the Galaxy S21's own
    // report: the second finger arriving in a later update, never together
    // with the first.

    void aRealTouchTapOpensABlockOnceTheDoubleTapWindowHasPassed()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        const QPoint onBlock(300, AgendaWidget::kTopPad
                                      + 8 * AgendaWidget::slotHeight() + 20);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QSignalSpy menu(&agenda, &AgendaWidget::eventMenuRequested);
        QPointingDevice* device = QTest::createTouchDevice();

        QTest::touchEvent(&agenda, device).press(0, onBlock);
        QTest::touchEvent(&agenda, device).release(0, onBlock);
        QCOMPARE(clicked.count(), 0);     // a second tap may still follow
        QTRY_COMPARE(clicked.count(), 1); // none did: it opens
        QCOMPARE(clicked.first().first().toString(), ev);
        QCOMPARE(menu.count(), 0);
    }

    void aRealTouchDoubleTapOpensTheMenu()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        const QPoint onBlock(300, AgendaWidget::kTopPad
                                      + 8 * AgendaWidget::slotHeight() + 20);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QSignalSpy menu(&agenda, &AgendaWidget::eventMenuRequested);
        QPointingDevice* device = QTest::createTouchDevice();

        QTest::touchEvent(&agenda, device).press(0, onBlock);
        QTest::touchEvent(&agenda, device).release(0, onBlock);
        QTest::touchEvent(&agenda, device).press(0, onBlock);
        QTest::touchEvent(&agenda, device).release(0, onBlock);
        QCOMPARE(menu.count(), 1);
        QCOMPARE(menu.first().at(0).toString(), ev);
        QTest::qWait(500);
        QCOMPARE(clicked.count(), 0);
    }

    void aTwoFingerTapWhoseSecondFingerArrivesLateOpensTheMenu()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        const QPoint first(300, AgendaWidget::kTopPad
                                    + 8 * AgendaWidget::slotHeight() + 20);
        const QPoint second = first + QPoint(40, 0);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QSignalSpy menu(&agenda, &AgendaWidget::eventMenuRequested);
        QPointingDevice* device = QTest::createTouchDevice();

        // Exactly the S21's shape: one finger lands alone, the second joins
        // in a LATER event, then both lift.
        QTest::touchEvent(&agenda, device).press(0, first);
        QTest::touchEvent(&agenda, device).stationary(0).press(1, second);
        QTest::touchEvent(&agenda, device).release(0, first).release(1, second);
        QCOMPARE(menu.count(), 1);
        QCOMPARE(menu.first().at(0).toString(), ev);
        QTest::qWait(700);            // past the hold AND the single-tap window
        QCOMPARE(clicked.count(), 0); // the lone first finger did not open it
        auto* ghost = agenda.findChild<QLabel*>(QStringLiteral("dragGhost"));
        QVERIFY(!ghost || ghost->isHidden()); // ...and did not lift it either
    }

    void aRealTouchHoldLiftsTheBlockAndADropMovesIt()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);
        tracker.nowProvider = [] {
            return QDateTime(QDate(2026, 7, 1), QTime(9, 30));
        };
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.setBlockDragEnabled(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        const auto yAt = [](int minutes) {
            return AgendaWidget::kTopPad
                   + (minutes - plan::kDayStartMinutes) / plan::kSlotMinutes
                         * AgendaWidget::slotHeight();
        };
        const auto ghostShowing = [&agenda]() {
            auto* ghost = agenda.findChild<QLabel*>(QStringLiteral("dragGhost"));
            return ghost && !ghost->isHidden();
        };
        QSignalSpy moved(&agenda, &AgendaWidget::eventMoveRequested);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);
        QPointingDevice* device = QTest::createTouchDevice();

        const QPoint grab(300, yAt(10 * 60) + 20);
        const QPoint drop(300, yAt(14 * 60) + 20);
        QTest::touchEvent(&agenda, device).press(0, grab);
        QTest::qWait(200);
        QVERIFY(!ghostShowing());
        QTRY_VERIFY(ghostShowing()); // half a second on a still finger: lifted
        QTest::touchEvent(&agenda, device).move(0, drop);
        QTest::touchEvent(&agenda, device).release(0, drop);
        QCOMPARE(moved.count(), 1);
        QCOMPARE(moved.first().at(0).toString(), ev);
        QCOMPARE(moved.first().at(2).toInt(), 14 * 60);
        QVERIFY(!ghostShowing());
        QTest::qWait(500);
        QCOMPARE(clicked.count(), 0);
    }

    void aRealTouchOnAFreeSlotStillPlansWithTwoTaps()
    {
        AppData data;
        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(QDate(2026, 7, 2));
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());
        agenda.show();
        QVERIFY(QTest::qWaitForWindowExposed(&agenda));

        QSignalSpy planned(&agenda, &AgendaWidget::emptySlotClicked);
        QPointingDevice* device = QTest::createTouchDevice();
        const QPoint freeSlot(AgendaWidget::kDefaultGutter + 40, 120);

        QTest::touchEvent(&agenda, device).press(0, freeSlot);
        QTest::touchEvent(&agenda, device).release(0, freeSlot);
        QCOMPARE(planned.count(), 0); // the first tap only arms it
        QTest::touchEvent(&agenda, device).press(0, freeSlot);
        QTest::touchEvent(&agenda, device).release(0, freeSlot);
        QCOMPARE(planned.count(), 1); // the second plans - fast or slow
    }

    void whileMovingABlockOneTapPutsItDown()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setTouchGesturesForTesting(true);
        agenda.resize(600, agenda.minimumHeight());
        QSignalSpy tapped(&agenda, &AgendaWidget::emptySlotClicked);

        const auto tapAt = [&agenda](const QPoint& p) {
            QTest::mousePress(&agenda, Qt::LeftButton, {}, p);
            QTest::mouseRelease(&agenda, Qt::LeftButton, {}, p);
        };
        const auto yAt = [](int minutes) {
            return AgendaWidget::kTopPad
                   + (minutes - plan::kDayStartMinutes) / plan::kSlotMinutes
                         * AgendaWidget::slotHeight();
        };

        // Ordinarily a first tap only ARMS a free slot.
        tapAt(QPoint(300, yAt(15 * 60) + 10));
        QCOMPARE(tapped.count(), 0);

        // Holding a block changes that: one tap on a DIFFERENT slot places it.
        agenda.setTargetPicking(ev);
        tapAt(QPoint(300, yAt(17 * 60) + 10));
        QCOMPARE(tapped.count(), 1);
    }

    void rightClickingABlockAsksForItsMenuInsteadOfOpeningIt()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker); // a mouse: no touch seam
        agenda.setDate(day);
        agenda.resize(600, agenda.minimumHeight());

        const QPoint onBlock(300, AgendaWidget::kTopPad
                                      + 8 * AgendaWidget::slotHeight() + 20);
        QSignalSpy menuAsked(&agenda, &AgendaWidget::eventContextMenuRequested);
        QSignalSpy clicked(&agenda, &AgendaWidget::eventClicked);

        QContextMenuEvent ctx(QContextMenuEvent::Mouse, onBlock,
                              agenda.mapToGlobal(onBlock));
        QCoreApplication::sendEvent(&agenda, &ctx);
        QCOMPARE(menuAsked.count(), 1);
        QCOMPARE(menuAsked.first().at(0).toString(), ev);

        // A right PRESS no longer opens the block (it used to do both).
        QTest::mousePress(&agenda, Qt::RightButton, {}, onBlock);
        QTest::mouseRelease(&agenda, Qt::RightButton, {}, onBlock);
        QCOMPARE(clicked.count(), 0);
        // The left button still opens it.
        QTest::mouseClick(&agenda, Qt::LeftButton, {}, onBlock);
        QCOMPARE(clicked.count(), 1);
    }

    void movingModePlacesOnATapSwapsOnABlockAndKeepsItsModeOnARefusal()
    {
        AppData data;
        TrackerService tracker(&data);
        const QDate today    = QDate::currentDate();
        const QDate tomorrow = today.addDays(1);
        tracker.nowProvider = [] {
            return QDateTime(QDate::currentDate(), QTime(12, 0));
        };
        const QString a = data.addAdHocEvent(tomorrow, 10 * 60, 11 * 60, "Plan A");
        const QString b = data.addAdHocEvent(tomorrow, 13 * 60, 15 * 60, "Plan B");
        PlannerPage page(&data, &tracker);
        // Shown, because a child widget reports isVisible() as false while its
        // window is hidden - so "the banner is up" can only be asked of a page
        // that is itself on screen.
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));

        auto* banner = page.findChild<QFrame*>(QStringLiteral("movingBanner"));
        QVERIFY(banner);
        QVERIFY(!banner->isVisible());

        int offers = 0;
        QObject::connect(&page, &PlannerPage::undoBarRequested, &page,
                         [&offers](const QString&, const UndoAction&) { ++offers; });

        // Picked up, then one tap on 4 PM tomorrow (domain slot 20).
        QVERIFY(QMetaObject::invokeMethod(&page, "startMoving", Q_ARG(QString, a)));
        QVERIFY(banner->isVisible());
        QVERIFY(QMetaObject::invokeMethod(&page, "planAt",
                                          Q_ARG(QDate, tomorrow), Q_ARG(int, 20)));
        QCOMPARE(data.eventById(a)->plannedStartMinutes, 16 * 60);
        QVERIFY(!banner->isVisible()); // put down: the mode is over
        QCOMPARE(offers, 1);           // and undoable, exactly like a drag

        // Picked up again, then a tap on another block: they trade places.
        QVERIFY(QMetaObject::invokeMethod(&page, "startMoving", Q_ARG(QString, a)));
        QVERIFY(QMetaObject::invokeMethod(&page, "onEventClicked", Q_ARG(QString, b)));
        QCOMPARE(data.eventById(a)->plannedStartMinutes, 13 * 60);
        QCOMPARE(data.eventById(b)->plannedStartMinutes, 16 * 60);
        QVERIFY(!banner->isVisible());
        QCOMPARE(offers, 2);

        // A refused tap - 8 AM today has passed - keeps the block, keeps the
        // mode, and says why rather than silently doing nothing.
        QVERIFY(QMetaObject::invokeMethod(&page, "startMoving", Q_ARG(QString, a)));
        QVERIFY(QMetaObject::invokeMethod(&page, "planAt",
                                          Q_ARG(QDate, today), Q_ARG(int, 4)));
        QCOMPARE(data.eventById(a)->plannedStartMinutes, 13 * 60);
        QVERIFY(banner->isVisible());
        auto* label = banner->findChild<QLabel*>();
        QVERIFY(label && label->text().contains(QStringLiteral("over")));
        QCOMPARE(offers, 2); // nothing happened, so nothing to undo

        // Tapping the block in hand means "never mind".
        QVERIFY(QMetaObject::invokeMethod(&page, "onEventClicked", Q_ARG(QString, a)));
        QVERIFY(!banner->isVisible());
    }

    void theBlockDialogOffersMoveOnlyWhenAPageCanHonourIt()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev =
            data.addEvent(QDate(2026, 7, 2), 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);
        EventDialog dialog(&data, &tracker, ev);

        auto* move =
            dialog.findChild<QPushButton*>(QStringLiteral("moveOrSwapBtn"));
        QVERIFY(move);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        // Hidden by default: CompareDialog hosts this dialog too, and has no
        // moving mode to honour the button with.
        QVERIFY(!move->isVisible());

        dialog.setOffersMove(true);
        QVERIFY(move->isVisible());
        move->click();
        // The dialog decides nothing itself; it reports, and the page acts
        // after exec() returns.
        QCOMPARE(dialog.result(), int(EventDialog::MoveOrSwap));
    }

    void eventDialogRepeatComboAppliesOnChange()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev  = data.addEvent(QDate(2026, 7, 13),
                                          9 * 60, 10 * 60, act);
        TrackerService tracker(&data);
        EventDialog dialog(&data, &tracker, ev);

        // Find the repeat combo by its distinctive first item — the dialog
        // has another combo (segment kind), and position is layout detail.
        QComboBox* repeat = nullptr;
        for (auto* c : dialog.findChildren<QComboBox*>())
            if (c->itemText(0).contains(QStringLiteral("Does not repeat")))
                repeat = c;
        QVERIFY(repeat);
        QCOMPARE(repeat->currentIndex(), 0); // None, faithfully shown

        // This dialog is a control panel, not a form: the change applies
        // NOW, no OK anywhere in the transaction.
        //
        // v31: what it applies changed. Choosing a repeat used to set a flag
        // on this block that rolled it forward once its day had passed; it
        // now creates a SCHEDULE seeded from the block, and the horizon
        // fills at once. The assertion below is the difference between the
        // old feature and the complaint that produced this one — "weekly"
        // must mean there is a block NEXT week, today, before anything has
        // been ticked or any day has passed.
        repeat->setCurrentIndex(int(Task::Repeat::Weekly));
        QCOMPARE(data.schedules().size(), 1);
        const Schedule& made = data.schedules().first();
        QCOMPARE(made.repeat, Task::Repeat::Weekly);
        QCOMPARE(made.activityId, act);
        QCOMPARE(made.startDate, QDate(2026, 7, 13));
        // The block you were looking at BELONGS to the rule now — it was
        // adopted as the first occurrence rather than left beside a rule
        // that would strand it when stopped.
        QCOMPARE(data.eventById(ev)->scheduleId, made.id);

        // Materialising from the block's own week fills forward. The dialog
        // has already run one pass against the REAL today, so this asserts
        // the dates that must exist rather than a total -- a count would be
        // a fact about whatever day the suite happens to run on.
        data.syncSchedules(QDate(2026, 7, 13), 21);
        QSet<QDate> dates;
        for (const Event& e : data.events())
            if (e.scheduleId == made.id)
                dates.insert(e.date);
        QVERIFY(dates.contains(QDate(2026, 7, 13)));
        QVERIFY(dates.contains(QDate(2026, 7, 20))); // next week, TODAY
        QVERIFY(dates.contains(QDate(2026, 7, 27)));
        QVERIFY(dates.contains(QDate(2026, 8, 3)));

        // And back to "does not repeat" stops the rule, leaving the blocks
        // that have nothing on them withdrawn with it.
        repeat->setCurrentIndex(int(Task::Repeat::None));
        QVERIFY(data.schedules().isEmpty());
    }

    void settingsDialogWritesPrefsOnlyOnOk()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("agenda/startMinutes"));
        QSettings().remove(QStringLiteral("agenda/endMinutes"));
        QSettings().remove(QStringLiteral("week/firstDay"));

        // Untouched keys read back as the historical defaults — the
        // "absence of a preference must mean the old behaviour" rule.
        QCOMPARE(prefs::agendaWindow().first, plan::kDayStartMinutes);
        QCOMPARE(prefs::agendaWindow().second, plan::kDayEndMinutes);
        QCOMPARE(prefs::firstDayOfWeek(), Qt::Monday);

        SettingsDialog dialog;
        // By NAME, not by child order (v21.4): the dialog grew a whole
        // needs-a-block section, and `combos.size() == 3` was a layout
        // assumption pretending to be a test. Names survive growth.
        auto* startCombo = dialog.findChild<QComboBox*>(
            QStringLiteral("startHourCombo"));
        auto* endCombo = dialog.findChild<QComboBox*>(
            QStringLiteral("endHourCombo"));
        auto* weekCombo = dialog.findChild<QComboBox*>(
            QStringLiteral("weekStartCombo"));
        QVERIFY(startCombo && endCombo && weekCombo);
        startCombo->setCurrentIndex(startCombo->findData(7));      // 7 AM
        endCombo->setCurrentIndex(endCombo->findData(22));         // 10 PM
        weekCombo->setCurrentIndex(weekCombo->findData(int(Qt::Sunday)));
        auto* alarmCheck = dialog.findChild<QCheckBox*>(
            QStringLiteral("blockAlarmCheck"));
        QVERIFY(alarmCheck);
        QVERIFY(alarmCheck->isChecked()); // default ON, like the pref
        alarmCheck->setChecked(false);

        // Selecting is not saving (the Pomodoro persist-on-use rule): the
        // keys must still be untouched until OK.
        QCOMPARE(prefs::agendaWindow().first, plan::kDayStartMinutes);

        // Press the REAL OK button — driving accept() directly would pass
        // even if the button were never wired.
        QDialogButtonBox* box = dialog.findChild<QDialogButtonBox*>();
        QVERIFY(box);
        box->button(QDialogButtonBox::Ok)->click();

        QCOMPARE(prefs::agendaWindow().first, 7 * 60);
        QCOMPARE(prefs::agendaWindow().second, 22 * 60);
        QCOMPARE(prefs::firstDayOfWeek(), Qt::Sunday);
        QCOMPARE(prefs::blockStartNotify(), false);

        // Leave no trace for other tests (and other runs).
        QSettings().remove(QStringLiteral("agenda/startMinutes"));
        QSettings().remove(QStringLiteral("agenda/endMinutes"));
        QSettings().remove(QStringLiteral("week/firstDay"));
        QSettings().remove(QStringLiteral("agenda/notifyBlockStart"));
    }

    // ---- v24: the AI provider section --------------------------------------
    // The interesting behaviour isn't "does OK write" (settled above) — it's
    // that keys and models are PER PROVIDER, held in an edit buffer, and that
    // switching the combo mid-edit attributes each value to the right vendor.
    void settingsKeepsAKeyPerProvider()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("ai"));

        SettingsDialog dialog;
        auto* provider =
            dialog.findChild<QComboBox*>(QStringLiteral("aiProviderCombo"));
        auto* keyEdit =
            dialog.findChild<QLineEdit*>(QStringLiteral("aiKeyEdit"));
        auto* modelEdit =
            dialog.findChild<QLineEdit*>(QStringLiteral("aiModelEdit"));
        QVERIFY(provider && keyEdit && modelEdit);

        // Type an Anthropic key, switch away, type an OpenAI key, switch back.
        provider->setCurrentIndex(provider->findData(QStringLiteral("anthropic")));
        keyEdit->setText(QStringLiteral("ANT-KEY"));
        provider->setCurrentIndex(provider->findData(QStringLiteral("openai")));
        QCOMPARE(keyEdit->text(), QString()); // not the Anthropic one!
        keyEdit->setText(QStringLiteral("OAI-KEY"));
        modelEdit->setText(QStringLiteral("gpt-4o"));
        provider->setCurrentIndex(provider->findData(QStringLiteral("anthropic")));
        QCOMPARE(keyEdit->text(), QStringLiteral("ANT-KEY")); // buffered, intact

        // Nothing written yet — switching providers is not consent to save.
        QVERIFY(QSettings().value(
                    ai::settingsKeyForKey(QStringLiteral("anthropic")))
                    .toString().isEmpty());

        QDialogButtonBox* box = dialog.findChild<QDialogButtonBox*>();
        QVERIFY(box);
        box->button(QDialogButtonBox::Ok)->click();

        // BOTH keys land, not just the one on screen at the end.
        QSettings settings;
        QCOMPARE(settings.value(ai::settingsKeyForKey(
                                    QStringLiteral("anthropic"))).toString(),
                 QStringLiteral("ANT-KEY"));
        QCOMPARE(settings.value(ai::settingsKeyForKey(
                                    QStringLiteral("openai"))).toString(),
                 QStringLiteral("OAI-KEY"));
        QCOMPARE(settings.value(ai::settingsKeyForModel(
                                    QStringLiteral("openai"))).toString(),
                 QStringLiteral("gpt-4o"));
        // The selected provider is the one the app will use next.
        QCOMPARE(ai::configured().id, QStringLiteral("anthropic"));

        QSettings().remove(QStringLiteral("ai"));
    }

    // The address/dialect row is meaningless for a known vendor and essential
    // for a custom one, so it appears and disappears with the choice.
    void settingsShowsTheAddressRowOnlyForACustomEndpoint()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("ai"));

        SettingsDialog dialog;
        dialog.show(); // visibility is only meaningful once the parent is shown
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));

        // v28.3.3 — navigate to the ASSISTANT page first. The dialog opens
        // on page 0 and the AI section lives behind the stack; a widget is
        // visible only if every ancestor is, so on a non-current page BOTH
        // of this test's assertions are about the hidden page, not the row:
        // the !isVisible() check passed VACUOUSLY and the isVisible() check
        // could never pass at all. (First light exposed it: this assertion
        // had never actually run.) Found by title, not row number, so a
        // reordering of pages cannot silently re-vacuum the test.
        auto* nav = dialog.findChild<QListWidget*>();
        QVERIFY(nav);
        int assistantRow = -1;
        for (int r = 0; r < nav->count(); ++r)
            if (nav->item(r)->text() == QStringLiteral("Assistant"))
                assistantRow = r;
        QVERIFY(assistantRow >= 0);
        nav->setCurrentRow(assistantRow); // nav drives the stack directly

        auto* provider =
            dialog.findChild<QComboBox*>(QStringLiteral("aiProviderCombo"));
        auto* baseUrl =
            dialog.findChild<QLineEdit*>(QStringLiteral("aiBaseUrlEdit"));
        QVERIFY(provider && baseUrl);

        provider->setCurrentIndex(provider->findData(QStringLiteral("anthropic")));
        QVERIFY(!baseUrl->isVisible()); // now a REAL claim about the row
        provider->setCurrentIndex(provider->findData(QStringLiteral("custom")));
        QVERIFY(baseUrl->isVisible());

        QSettings().remove(QStringLiteral("ai"));
    }

    void loginDialogOwnsTheServerAddress()
    {
        // QSettings needs an application name to resolve a storage backend;
        // a bare test process has none. Set one for this test.
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove("sync/serverUrl");

        LoginDialog dialog(QStringLiteral("http://localhost:8080"));
        QLineEdit* server = nullptr;
        const auto edits = dialog.findChildren<QLineEdit*>();
        for (QLineEdit* e : edits)
            if (e->text().startsWith(QStringLiteral("http://")))
                server = e; // the only prefilled field on a fresh dialog
        QVERIFY(server);
        QCOMPARE(server->text(), QStringLiteral("http://localhost:8080"));

        // Scheme forgiveness: the single most common way a normal person
        // types an address is without "http://" — the accessor adds it.
        server->setText(QStringLiteral("192.168.1.50:8080"));
        QCOMPARE(dialog.serverUrl(),
                 QStringLiteral("http://192.168.1.50:8080"));

        // Typing alone persists nothing (persist-on-use, not on-type)…
        QVERIFY(!QSettings().contains("sync/serverUrl"));

        // …submitting does. The request itself will fail (nothing listens
        // there) — irrelevant: we're testing that the address was adopted
        // and saved BEFORE the network was even asked.
        const auto fields = dialog.findChildren<QLineEdit*>();
        for (QLineEdit* e : fields) {
            if (e->placeholderText() == QStringLiteral("Username"))
                e->setText(QStringLiteral("someone"));
            if (e->placeholderText() == QStringLiteral("Password"))
                e->setText(QStringLiteral("pw"));
        }
        const auto buttons = dialog.findChildren<QPushButton*>();
        int clicked = 0;
        for (QPushButton* b : buttons)
            if (b->objectName() == QStringLiteral("primary")) {
                b->click(); ++clicked; // the submit button, whatever its label
            }
        QCOMPARE(clicked, 1); // prove we actually found and hit the button
        QCOMPARE(QSettings().value("sync/serverUrl").toString(),
                 QStringLiteral("http://192.168.1.50:8080"));

        QSettings().remove("sync/serverUrl"); // leave no trace
    }

    // 31.2.1 — the web build's server is its own origin, so the login shows
    // no address field. Hidden is only half of it: an address the person did
    // not choose must not become their saved preference either, or it
    // outlives whatever launcher passed it.
    void aFixedServerIsNeitherShownNorSaved()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove("sync/serverUrl");

        LoginDialog dialog(QStringLiteral("https://ticktimer.example.com/"),
                           LoginDialog::ServerField::Fixed);

        for (QLineEdit* e : dialog.findChildren<QLineEdit*>())
            QVERIFY2(!e->text().startsWith(QStringLiteral("https://"))
                         || e->isHidden(),
                     "a fixed server's address field is still on screen");
        for (QLabel* l : dialog.findChildren<QLabel*>())
            QVERIFY2(l->text() != QStringLiteral("Server") || l->isHidden(),
                     "a fixed server's 'Server' label is still on screen");

        // The same normalisation as a typed address: one source, one rule.
        QCOMPARE(dialog.serverUrl(),
                 QStringLiteral("https://ticktimer.example.com"));
        QCOMPARE(dialog.serverField(), LoginDialog::ServerField::Fixed);

        for (QLineEdit* e : dialog.findChildren<QLineEdit*>()) {
            if (e->placeholderText() == QStringLiteral("Username"))
                e->setText(QStringLiteral("someone"));
            if (e->placeholderText() == QStringLiteral("Password"))
                e->setText(QStringLiteral("pw"));
        }
        int clicked = 0;
        for (QPushButton* b : dialog.findChildren<QPushButton*>())
            if (b->objectName() == QStringLiteral("primary")) {
                b->click(); ++clicked;
            }
        QCOMPARE(clicked, 1);
        QVERIFY2(!QSettings().contains("sync/serverUrl"),
                 "a fixed server was saved as the person's preference");
    }

    void loginDialogOpensInLoginMode()
    {
        // Pins the double-flip bug: the old ctor toggled the mode TWICE
        // and opened on "Create account" while its comment claimed login.
        // Returning users outnumber first-timers every day after day one —
        // the door should open on Log in.
        LoginDialog dialog(QStringLiteral("http://localhost:8080"));
        bool loginButtonFound = false;
        for (QPushButton* b : dialog.findChildren<QPushButton*>())
            if (b->objectName() == QStringLiteral("primary")
                && b->text() == QStringLiteral("Log in"))
                loginButtonFound = true;
        QVERIFY(loginButtonFound);
    }

    void updateBannerDismissRemembersTheVersion()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove("update/lastDismissed");

        UpdateBanner banner(QStringLiteral("20.0.0"),
                            QStringLiteral("https://example.com/releases"),
                            QStringLiteral("test notes"));
        banner.show();

        // The message a user would read: version and notes, together.
        bool textFound = false;
        const auto labels = banner.findChildren<QLabel*>();
        for (QLabel* l : labels)
            if (l->text().contains(QStringLiteral("20.0.0"))
                && l->text().contains(QStringLiteral("test notes")))
                textFound = true;
        QVERIFY(textFound);

        // Click ✕: the banner hides AND the version is recorded — the two
        // halves of "don't mention this one again". The pure decideBanner
        // rule that consumes this value is pinned in the domain suite; here
        // we pin that the glass actually writes it.
        const auto buttons = banner.findChildren<QPushButton*>();
        int clicked = 0;
        for (QPushButton* b : buttons)
            if (b->objectName() == QStringLiteral("quiet")) {
                b->click(); ++clicked;
            }
        QCOMPARE(clicked, 1);
        QVERIFY(banner.isHidden());
        QCOMPARE(QSettings().value("update/lastDismissed").toString(),
                 QStringLiteral("20.0.0"));

        QSettings().remove("update/lastDismissed"); // leave no trace
    }

    void archivePageRestoresWhatItHolds()
    {
        // The archive round-trip through REAL widgets: archive a done task
        // and an in-use activity, see them greyed on the page, click
        // Restore, watch them leave. The page derives everything from
        // AppData — this test proves the loop closes.
        AppData data;
        const QString c = data.addCategory("School", QColor("#4C6FE0"));
        const QString a = data.addActivity("Old course", c);
        const QString t = data.addTask("Old lab", c, QDate(2026, 8, 1));
        data.setTaskDone(t, true);
        data.setTaskArchived(t, true);
        data.setActivityArchived(a, true);

        ArchivePage page(&data);
        page.show();

        // Both retired things are visible on the page…
        QStringList texts;
        for (QLabel* l : page.findChildren<QLabel*>())
            texts << l->text();
        QVERIFY(texts.contains(QStringLiteral("Old lab")));
        QVERIFY(texts.contains(QStringLiteral("Old course")));

        // …and Restore actually restores (both buttons — task first, then
        // the activity's; the rebuild between clicks means we re-find).
        for (int pass = 0; pass < 2; ++pass) {
            QPushButton* restore = nullptr;
            for (QPushButton* b : page.findChildren<QPushButton*>())
                if (b->text() == QStringLiteral("Restore"))
                    restore = b;
            QVERIFY(restore);
            restore->click();
            QCoreApplication::processEvents(); // let deleteLater settle
        }
        QVERIFY(data.archivedTasks().isEmpty());
        QVERIFY(data.archivedActivities().isEmpty());
        // Restored, not resurrected-blank: the task kept its done state.
        QVERIFY(!data.upcomingTasks().contains(nullptr));
    }

    void upcomingLensesFilterByPriority()
    {
        // Upcoming became a model/view screen (v20): task rows are PAINTED by a
        // delegate, not built as QPushButton widgets — so this test now asks the
        // MODEL what's visible instead of hunting the widget tree. That's a
        // better test anyway: it checks the source of truth the delegate merely
        // renders, and it can't be fooled by a painting bug.
        AppData data;
        const QString c = data.addCategory("School", QColor("#4C6FE0"));
        const QString urgent = data.addTask("Fire", c, QDate(2026, 8, 1));
        data.addTask("Someday", c, QDate(2026, 8, 2)); // stays Medium
        data.setTaskPriority(urgent, Task::Priority::Urgent);

        UpcomingPage page(&data);
        page.show();

        auto* view = page.findChild<QListView*>();
        QVERIFY(view);
        QAbstractItemModel* shown = view->model(); // the TaskFilterProxy

        const auto titlesShown = [&]() {
            QStringList titles;
            for (int r = 0; r < shown->rowCount(); ++r)
                titles << shown->index(r, 0).data(Qt::DisplayRole).toString();
            return titles;
        };

        // The All lens shows both…
        QCOMPARE(titlesShown().size(), 2);

        // …the Urgent lens shows exactly the urgent one. Tabs are still
        // QToolButtons (page chrome, not list rows); find by label and click.
        QToolButton* urgentTab = nullptr;
        for (QToolButton* b : page.findChildren<QToolButton*>())
            if (b->text() == QStringLiteral("Urgent"))
                urgentTab = b;
        QVERIFY(urgentTab);
        urgentTab->click();
        QCoreApplication::processEvents();

        const QStringList filtered = titlesShown();
        QCOMPARE(filtered.size(), 1);
        QCOMPARE(filtered.first(), QStringLiteral("Fire"));
    }

    void upcomingDelegateHitTestsClickZones()
    {
        // A painted row has no child widgets, so the delegate turns a click into
        // a signal by hit-testing which zone was hit. Prove the mapping: body →
        // edit, far-left → done, far-right → delete. We call editorEvent
        // directly with a known row rect — no live view needed.
        AppData data;
        const QString c = data.addCategory("School", QColor("#4C6FE0"));
        const QString id = data.addTask("Lab 4", c, QDate::currentDate());

        TaskListModel model(&data);
        TaskFilterProxy proxy;
        proxy.setSourceModel(&model);
        TaskCardDelegate delegate;

        QSignalSpy doneSpy(&delegate, &TaskCardDelegate::doneToggled);
        QSignalSpy editSpy(&delegate, &TaskCardDelegate::editRequested);
        QSignalSpy delSpy(&delegate, &TaskCardDelegate::deleteRequested);

        // v22.1 lesson: this test hardcoded pixel targets ("click(18, 57)
        // over the checkbox") — then the readability pass moved the
        // furniture (card 62->86px, pad 12->14) and every magic number
        // silently aimed at the wrong zone. A hit test must ask the
        // delegate WHERE things are: the row height comes from sizeHint,
        // and the targets are edges/centre of that measured row.
        QStyleOptionViewItem opt;
        opt.font = QApplication::font();
        const int rowH =
            delegate.sizeHint(opt, proxy.index(0, 0)).height();
        opt.rect = QRect(0, 0, 680, rowH);
        const QModelIndex idx = proxy.index(0, 0);

        const auto click = [&](int x, int y) {
            QMouseEvent e(QEvent::MouseButtonRelease, QPointF(x, y),
                          QPointF(x, y), Qt::LeftButton, Qt::LeftButton,
                          Qt::NoModifier);
            delegate.editorEvent(&e, &proxy, opt, idx);
        };

        // Vertical midline of the CARD (the strip above it is the section
        // header): measured, not remembered.
        const int cardMidY = opt.rect.bottom() - (rowH - 34) / 2;

        click(300, cardMidY);           // deep in the card body → edit
        QCOMPARE(editSpy.count(), 1);
        QCOMPARE(editSpy.first().first().toString(), id);

        click(22, cardMidY);            // far left over the checkbox → done
        QCOMPARE(doneSpy.count(), 1);
        QCOMPARE(doneSpy.first().at(1).toBool(), true);

        click(658, cardMidY);           // far right over the × → delete
        QCOMPARE(delSpy.count(), 1);
        QCOMPARE(delSpy.first().first().toString(), id);
    }
    // ----- v21.1: the global capture overlay --------------------------------

    // No '#tag': the task lands in the remembered DEFAULT category — capture
    // without deciding where, the whole point of a global bar.
    void captureOverlayUsesDefaultCategory()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));
        const QString health = data.addCategory("Health", QColor("#2F7E6E"));

        QuickCaptureOverlay overlay(&data);
        overlay.setDefaultCategoryId(health);
        overlay.popup();

        auto* input = overlay.findChild<QLineEdit*>();
        QVERIFY(input);
        QTest::keyClicks(input, "stretch tomorrow");
        QTest::keyClick(input, Qt::Key_Return);

        QCOMPARE(data.tasks().size(), 1);
        QCOMPARE(data.tasks()[0].categoryId, health);   // default, not first
        QCOMPARE(data.tasks()[0].dueDate, QDate::currentDate().addDays(1));
    }

    // A '#tag' overrides the default — and commit BATCHES: the overlay stays
    // open with a cleared input, ready for the next line of the brain-dump.
    void captureOverlayHashTagOverridesAndBatches()
    {
        AppData data;
        const QString school = data.addCategory("School", QColor("#4C6FE0"));
        const QString health = data.addCategory("Health", QColor("#2F7E6E"));

        QuickCaptureOverlay overlay(&data);
        overlay.setDefaultCategoryId(health);
        QSignalSpy captured(&overlay, &QuickCaptureOverlay::taskCaptured);
        overlay.popup();

        auto* input = overlay.findChild<QLineEdit*>();
        QVERIFY(input);
        QTest::keyClicks(input, "lab 4 #school");
        QTest::keyClick(input, Qt::Key_Return);

        QCOMPARE(data.tasks()[0].categoryId, school); // tag beat the default
        QCOMPARE(captured.count(), 1);                // Shell's memory hook
        QVERIFY(overlay.isVisible());                 // batch: still open…
        QVERIFY(input->text().isEmpty());             // …input ready for more

        QTest::keyClicks(input, "run 5k");            // second line, no tag
        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(data.tasks().size(), 2);
    }

    // A remembered default whose category was DELETED must not ghost-write:
    // commit falls through to the first existing category.
    void captureOverlayStaleDefaultFallsBack()
    {
        AppData data;
        const QString school = data.addCategory("School", QColor("#4C6FE0"));

        QuickCaptureOverlay overlay(&data);
        overlay.setDefaultCategoryId(QStringLiteral("deleted-long-ago"));
        overlay.popup();

        auto* input = overlay.findChild<QLineEdit*>();
        QVERIFY(input);
        QTest::keyClicks(input, "essay outline");
        QTest::keyClick(input, Qt::Key_Return);

        QCOMPARE(data.tasks().size(), 1);
        QCOMPARE(data.tasks()[0].categoryId, school); // rule-3 fallback
    }

    // v21.2: capture is a beat, not a mode — clicking anywhere else (which
    // deactivates the overlay's window) dismisses it. Esc still works too.
    void captureOverlayClickAwayDismisses()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));

        QuickCaptureOverlay overlay(&data);
        overlay.popup();
        QVERIFY(overlay.isVisible());

        // A click on any other window arrives at the overlay as exactly this
        // event — sending it directly tests our handler without depending on
        // the offscreen platform's activation quirks.
        QEvent deactivate(QEvent::WindowDeactivate);
        QApplication::sendEvent(&overlay, &deactivate);
        QVERIFY(!overlay.isVisible());

        overlay.popup(); // and Esc, the original exit, still closes
        QVERIFY(overlay.isVisible());
        QTest::keyClick(&overlay, Qt::Key_Escape);
        QVERIFY(!overlay.isVisible());
    }

    // v21.2: Ctrl+Enter with no API key fails FAST, OFFLINE, and the hint
    // says where the fix is — the first failure every new user hits.
    void captureOverlayAiWithoutKeyExplainsItself()
    {
        // UX-1: two reasons Ask AI can decline, each with its own sentence.
        // With no key the AI assistant FEATURE defaults off (FeatureRegistry.h), so
        // the first thing a person meets is "it is off, and here is where
        // the switch is" - not a complaint about a key for a feature they
        // never turned on. Switched on with still no key, the old guidance
        // about the key is what shows. (Assumes no ANTHROPIC_API_KEY in the
        // test environment - true for CI and this sandbox.)
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));
        const auto askAi = [&](QuickCaptureOverlay& overlay) {
            overlay.popup();
            auto* input = overlay.findChild<QLineEdit*>();
            QVERIFY(input);
            QTest::keyClicks(input, "dentist next week sometime");
            QTest::keyClick(input, Qt::Key_Return, Qt::ControlModifier);
        };
        const auto hintContaining = [&](QuickCaptureOverlay& overlay,
                                        const QString& word) -> QLabel* {
            for (QLabel* l : overlay.findChildren<QLabel*>())
                if (l->text().contains(word))
                    return l;
            return nullptr;
        };

        {
            QSettings().remove(QStringLiteral("features/assistant"));
            QuickCaptureOverlay overlay(&data);
            askAi(overlay);
            QCOMPARE(data.tasks().size(), 0); // Ctrl+Enter asks, never adds
            QVERIFY2(hintContaining(overlay, QStringLiteral("Features")),
                     "with the assistant off, the hint must say where the "
                     "switch is");
        }
        {
            features::setEnabled(features::Feature::Assistant, true);
            struct Restore {
                ~Restore() { QSettings().remove(QStringLiteral("features/assistant")); }
            } restore;
            QuickCaptureOverlay overlay(&data);
            askAi(overlay);
            QCOMPARE(data.tasks().size(), 0);
            QVERIFY2(hintContaining(overlay, QStringLiteral("key")),
                     "with the assistant on and no key, the hint line must "
                     "explain the missing key");
        }
    }

    // v21.2: an AI reply ARMS the commit — Enter then commits the model's
    // interpretation, not a re-parse of the raw text. Driven through the
    // same slot the client's signal targets: the seam needs no network.
    void captureOverlayAiParseArmsCommit()
    {
        AppData data;
        const QString school = data.addCategory("School", QColor("#4C6FE0"));
        QuickCaptureOverlay overlay(&data);
        overlay.setDefaultCategoryId(school);
        overlay.popup();

        auto* input = overlay.findChild<QLineEdit*>();
        QVERIFY(input);
        // Text the deterministic parser can NOT crack ("end of next week"),
        // which is exactly the fallback's reason to exist.
        QTest::keyClicks(input, "dentist end of next week");

        nlp::ParsedTask ai;
        ai.title = QStringLiteral("dentist");
        ai.dueDate = QDate::currentDate().addDays(9);
        ai.priority = Task::Priority::Low;
        QVERIFY(QMetaObject::invokeMethod(&overlay, "onAiParsed",
                                          Q_ARG(nlp::ParsedTask, ai)));

        QTest::keyClick(input, Qt::Key_Return);
        QCOMPARE(data.tasks().size(), 1);
        QCOMPARE(data.tasks()[0].title, QStringLiteral("dentist")); // AI title
        QCOMPARE(data.tasks()[0].dueDate, ai.dueDate);              // AI date
        QCOMPARE(data.tasks()[0].priority, Task::Priority::Low);
    }

    // v21.2: ANY edit disarms the AI parse — the model answered the OLD
    // text, and committing a stale answer is the drift the preview forbids.
    void captureOverlayEditDisarmsAiParse()
    {
        AppData data;
        const QString school = data.addCategory("School", QColor("#4C6FE0"));
        QuickCaptureOverlay overlay(&data);
        overlay.setDefaultCategoryId(school);
        overlay.popup();

        auto* input = overlay.findChild<QLineEdit*>();
        QVERIFY(input);
        QTest::keyClicks(input, "dentist");

        nlp::ParsedTask ai;
        ai.title = QStringLiteral("WRONG — stale AI answer");
        QVERIFY(QMetaObject::invokeMethod(&overlay, "onAiParsed",
                                          Q_ARG(nlp::ParsedTask, ai)));

        QTest::keyClicks(input, " tomorrow"); // an edit after the AI reply
        QTest::keyClick(input, Qt::Key_Return);

        QCOMPARE(data.tasks().size(), 1);
        // The deterministic parse of the CURRENT text won, not the stale AI.
        QCOMPARE(data.tasks()[0].title, QStringLiteral("dentist"));
        QCOMPARE(data.tasks()[0].dueDate, QDate::currentDate().addDays(1));
    }

    // ---- needs-a-block, part 2: the gated glance panel --------------------
    // (design-addendum-needs-a-block §E.) The domain suite already proves
    // WHAT qualifies; these prove the panel's SHAPE: gate closed -> card
    // instead of numbers; "Show my day" -> numbers plus strip, nothing
    // dismissed; the gate re-arming on the review clock; the escalated
    // row demanding a decision. QSettings hygiene as always: clear the
    // needsBlock/* keys going in AND out, defaults do the rest.

    static void clearNeedsBlockPrefs()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings s;
        s.remove(QStringLiteral("needsBlock"));
    }

    void needsBlockGateHoldsTheNumbersUntilReviewed()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat,
                                         QDate::currentDate().addDays(3));
        data.setTaskPriority(id, Task::Priority::Urgent); // qualifies

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        panel.refresh();

        // Gate CLOSED: the numbers wait, the card is the panel.
        auto* content = panel.findChild<QWidget*>(
            QStringLiteral("glanceContent"));
        QVERIFY(content);
        QVERIFY(!content->isVisible());
        auto* open = panel.findChild<QPushButton*>(
            QStringLiteral("showMyDay"));
        QVERIFY(open);

        open->click(); // one honest look
        QTest::qWait(0); // v22.3: reviewed() is deferred one loop turn so
                         // the rebuild can never tear down the button
                         // mid-click — the test lets that turn happen

        QVERIFY(content->isVisible());               // numbers unlocked…
        QVERIFY(panel.findChild<QPushButton*>(
            QStringLiteral("needsBlockStrip")));     // …task still listed:
        QVERIFY(!data.taskById(id)->dismissedUntil   // NOTHING was dismissed
                     .isValid());                    // (§E: pause, not toll)
        clearNeedsBlockPrefs();
    }

    void needsBlockGateStaysOpenWhenNothingQualifies()
    {
        clearNeedsBlockPrefs();
        AppData data; // no tasks at all
        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        panel.refresh();

        auto* content = panel.findChild<QWidget*>(
            QStringLiteral("glanceContent"));
        QVERIFY(content);
        QVERIFY(content->isVisible()); // the panel is what it always was
        QVERIFY(!panel.findChild<QPushButton*>(QStringLiteral("showMyDay")));
        clearNeedsBlockPrefs();
    }

    void needsBlockGateRearmsOnTheReviewClock()
    {
        // The derivation under test: gateOpen = nextReturn(lastReview) >
        // now. Review at 07:00 with a daily-06:00 clock holds until
        // tomorrow 06:00 — at 06:01 the gate must close again. The panel's
        // nowProvider seam is what lets this test live a day in two lines.
        clearNeedsBlockPrefs();
        prefs::setNeedsBlockLastReview(
            QDateTime(QDate::currentDate(), QTime(7, 0)));

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat);
        data.setTaskPriority(id, Task::Priority::Urgent);

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        QDateTime now(QDate::currentDate(), QTime(12, 0)); // same day, looked
        panel.nowProvider = [&now] { return now; };
        panel.show();
        panel.refresh();

        auto* content = panel.findChild<QWidget*>(
            QStringLiteral("glanceContent"));
        QVERIFY(content->isVisible());                    // still open

        now = QDateTime(QDate::currentDate().addDays(1), QTime(6, 1));
        panel.refresh();                                  // clock passed 06:00
        QVERIFY(!content->isVisible());                   // re-armed
        clearNeedsBlockPrefs();
    }

    void escalatedRowDemandsADecision()
    {
        // §D rung 1: after the threshold, "Not today…" opens the decision
        // menu instead of dismissing in one click — and "the deadline was
        // wrong" ASKS (a signal for the page to open DueDateDialog), it
        // never mutates from inside the card.
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat);
        data.setTaskPriority(id, Task::Priority::Urgent);
        for (int i = 0; i < 3; ++i) // reach the threshold, then return
            data.dismissTask(id, QDateTime::currentDateTime().addSecs(60));
        data.clearDismissal(id);

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        panel.refresh();

        auto* later = panel.findChild<QPushButton*>(
            QStringLiteral("notToday"));
        QVERIFY(later);
        QVERIFY(later->text().endsWith(QStringLiteral("…"))); // the tell

        QSignalSpy deadlineSpy(&panel,
                               &GlancePanel::editDeadlineRequested);
        later->click(); // opens the menu (a rebuild — deleteLater land)
        auto* decide = panel.findChild<QPushButton*>(
            QStringLiteral("decideDeadline"));
        QVERIFY(decide);
        decide->click();
        QCOMPARE(deadlineSpy.count(), 1);
        QCOMPARE(deadlineSpy.takeFirst().at(0).toString(), id);
        // The card itself changed NOTHING — const view, signals only.
        QVERIFY(data.taskById(id)->dueDate.isNull());
        clearNeedsBlockPrefs();
    }

    // ---- needs-a-block, part 3: placement -------------------------------
    // (addendum §H, retired this session.) "Find time" enters placing
    // mode; planAt — the ONE planning step both views route through — is
    // intercepted, so a click on any free slot on any day places the task
    // block directly, no picker dialog (which would deadlock a test and
    // annoy a user in equal measure).

    void findTimePlacesATaskBlockInAFreeRun()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat,
                                         QDate::currentDate().addDays(3));
        data.setTaskPriority(id, Task::Priority::Urgent);

        TrackerService tracker(&data);
        PlannerPage page(&data, &tracker);
        page.show();

        auto* find = page.findChild<QPushButton*>(QStringLiteral("findTime"));
        QVERIFY(find);
        find->click(); // placing mode on

        auto* banner = page.findChild<QFrame*>(QStringLiteral("placingBanner"));
        QVERIFY(banner && banner->isVisible());

        // Click 9:00 (domain slot 6) — through the real single planning
        // step, exactly as a day click or a week-column click would arrive.
        QVERIFY(QMetaObject::invokeMethod(&page, "planAt",
                                          Q_ARG(QDate, QDate::currentDate()),
                                          Q_ARG(int, 6)));

        QCOMPARE(data.events().size(), 1);
        QCOMPARE(data.events()[0].taskId, id);              // a TASK block
        QCOMPARE(data.events()[0].plannedStartMinutes, 9 * 60);
        QCOMPARE(data.events()[0].plannedEndMinutes, 10 * 60); // 1h default
        QVERIFY(!banner->isVisible());                      // placement done
        // …and the task is COVERED, so the derived list is empty: gate open.
        QVERIFY(page.findChild<QWidget*>(QStringLiteral("glanceContent"))
                    ->isVisible());
        clearNeedsBlockPrefs();
    }

    void dayStripPreselectsTheEarliestDayThatFits()
    {
        // Today is packed solid; the deadline is +2. Entering placement
        // must land on TOMORROW — the earliest day with an hour free
        // before the wire — without the user doing the arithmetic.
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        for (int m = plan::kDayStartMinutes; m < plan::kDayEndMinutes;
             m += 120)
            data.addAdHocEvent(QDate::currentDate(), m, m + 120, "busy");
        const QString id = data.addTask("Lab 4", cat,
                                        QDate::currentDate().addDays(2));
        data.setTaskPriority(id, Task::Priority::Urgent);

        TrackerService tracker(&data);
        PlannerPage page(&data, &tracker);
        page.show();
        page.findChild<QPushButton*>(QStringLiteral("findTime"))->click();

        QPushButton* checked = nullptr;
        const auto days =
            page.findChildren<QPushButton*>(QStringLiteral("placeDay"));
        QVERIFY(days.size() >= 3); // today, +1, +2, and 2 shown-refused
        for (QPushButton* b : days)
            if (b->isChecked())
                checked = b;
        QVERIFY(checked);
        QCOMPARE(checked->property("dayOffset").toInt(), 1); // tomorrow
        // Today's button is visible but disabled — full, not hidden.
        QCOMPARE(days[0]->property("dayOffset").toInt(), 0);
        QVERIFY(!days[0]->isEnabled());
        clearNeedsBlockPrefs();
    }

    void weekViewSharesTheListAndTheOnePlanningStep()
    {
        // The list is view-independent, so the week tab renders the SAME
        // derived query (a second NeedsBlockCard) — and because planAt is
        // the one planning step, placing from a week column's date needs
        // no new code path at all.
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat,
                                         QDate::currentDate().addDays(3));
        data.setTaskPriority(id, Task::Priority::Urgent);

        TrackerService tracker(&data);
        PlannerPage page(&data, &tracker);
        page.show();

        QCOMPARE(page.findChildren<NeedsBlockCard*>().size(), 2);

        page.findChild<QPushButton*>(QStringLiteral("findTime"))->click();
        // A click on TOMORROW's column, as the week view would deliver it:
        QVERIFY(QMetaObject::invokeMethod(
            &page, "planAt",
            Q_ARG(QDate, QDate::currentDate().addDays(1)), Q_ARG(int, 6)));

        QCOMPARE(data.events().size(), 1);
        QCOMPARE(data.events()[0].date, QDate::currentDate().addDays(1));
        QCOMPARE(data.events()[0].taskId, id);
        clearNeedsBlockPrefs();
    }

    // v22.2 regression: the click-eating rebuild. The glance panel refreshes
    // once per second while a timer runs; if each refresh rebuilds the card,
    // "Show my day" is destroyed and recreated under the user's cursor and a
    // real press→release straddling a tick lands on a corpse. The fix is the
    // fingerprint gate: an unchanged card keeps its widgets. QPointer is the
    // perfect witness — it nulls itself the moment its widget is destroyed,
    // so "still non-null after five refreshes" IS the property under test.
    // (The original bug escaped this suite because open->click() invokes the
    // handler directly, skipping input delivery — a lesson in what a
    // programmatic click does and does not prove.)
    void showMyDaySurvivesLiveTicks()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat);
        data.setTaskPriority(id, Task::Priority::Urgent);

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        panel.refresh();

        QPointer<QPushButton> open =
            panel.findChild<QPushButton*>(QStringLiteral("showMyDay"));
        QVERIFY(open);

        // Five "ticks" with nothing changed: same fingerprint, same widgets.
        for (int i = 0; i < 5; ++i)
            panel.refresh();
        QVERIFY(open); // the SAME button object survived every refresh

        // And a change that IS visible must still rebuild: the click flips
        // the gate, so the fingerprint differs and the strip appears.
        open->click();
        QTest::qWait(0); // deferred reviewed(): let the loop turn
        QVERIFY(panel.findChild<QWidget*>(QStringLiteral("glanceContent"))
                    ->isVisible());
        QVERIFY(panel.findChild<QPushButton*>(
            QStringLiteral("needsBlockStrip")));
        clearNeedsBlockPrefs();
    }

    // v22.3: the click must open the gate even if the fingerprint gate, the
    // settings round-trip, or the re-derive misbehaves — the handler now
    // states the new state instead of inferring it. Because reviewed() is
    // deferred to the next event-loop turn, the test must let that turn
    // happen: qWait(0) processes the pending singleShot.
    void showMyDayOpensTheGateImmediately()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat);
        data.setTaskPriority(id, Task::Priority::Urgent);

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        panel.refresh();

        auto* open = panel.findChild<QPushButton*>(
            QStringLiteral("showMyDay"));
        QVERIFY(open);
        open->click();

        // In memory, before any re-derive has run — deliberately NO qWait
        // here: the whole point is that the gate answers honestly the very
        // instant the handler returns, before the deferred signal fires.
        auto* card = panel.findChild<NeedsBlockCard*>();
        QVERIFY(card);
        QVERIFY(!card->gateClosed());

        QTest::qWait(0); // let the deferred reviewed() land
        QVERIFY(panel.findChild<QWidget*>(QStringLiteral("glanceContent"))
                    ->isVisible());
        clearNeedsBlockPrefs();
    }

    // v22.4 (design A): the gate asks for ONE decision. Three tasks qualify,
    // one is presented; the counter offers the survey and expanding it turns
    // the same data back into the plain list — same builder, same actions.
    void gateShowsOneTaskThenTheRestOnRequest()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        for (const char* t : {"Lab 4", "Essay draft", "Reading notes"})
            data.setTaskPriority(data.addTask(t, cat),
                                 Task::Priority::Urgent);

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        panel.refresh();

        // One task on stage, not three: "Find time" appears exactly once.
        QCOMPARE(panel.findChildren<QPushButton*>(
                     QStringLiteral("findTime")).size(), 1);

        auto* all = panel.findChild<QPushButton*>(
            QStringLiteral("needsBlockShowAll"));
        QVERIFY(all); // the counter is a button because there IS more
        all->click();
        // Drain deleteLater before counting: the rebuild hides+deleteLater's
        // the old widgets, and findChildren still sees them until the loop
        // turns — the first run of this test counted 4 findTime buttons
        // where 3 exist (three new + one corpse). Count what the USER sees.
        QTest::qWait(0);
        QCOMPARE(panel.findChildren<QPushButton*>(
                     QStringLiteral("findTime")).size(), 3);

        all = panel.findChild<QPushButton*>(
            QStringLiteral("needsBlockShowAll"));
        all->click(); // and back to focus
        QTest::qWait(0); // drain deleteLater before counting (see above)
        QCOMPARE(panel.findChildren<QPushButton*>(
                     QStringLiteral("findTime")).size(), 1);
        clearNeedsBlockPrefs();
    }

    // With a single qualifying task there is nothing to survey, so the
    // counter is an inert badge rather than a button that expands to itself.
    void gateCounterIsNotAButtonForOneTask()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        data.setTaskPriority(data.addTask("Lab 4", cat),
                             Task::Priority::Urgent);

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        panel.refresh();

        QVERIFY(!panel.findChild<QPushButton*>(
            QStringLiteral("needsBlockShowAll")));
        QCOMPARE(panel.findChildren<QPushButton*>(
                     QStringLiteral("findTime")).size(), 1);
        clearNeedsBlockPrefs();
    }

    // The field bug's decisive test (v22.5): the owner reports real clicks
    // on "Show my day" doing nothing while every programmatic click()
    // passes. click() invokes the slot; THIS test synthesises a mouse
    // press+release on the top-level QWindow at the button's position, which
    // runs the full delivery pipeline — hit-testing down the widget tree,
    // overlapping siblings, event filters. If any widget were sitting over
    // the button eating input, this is the test that would catch it.
    void showMyDayRespondsToARealMouseClick()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat);
        data.setTaskPriority(id, Task::Priority::Urgent);

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.resize(360, 640);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.refresh();
        QTest::qWait(0);

        auto* open = panel.findChild<QPushButton*>(
            QStringLiteral("showMyDay"));
        QVERIFY(open);
        QVERIFY(open->isVisible());

        const QPoint inWindow = open->mapTo(&panel, open->rect().center());
        QTest::mouseClick(panel.windowHandle(), Qt::LeftButton,
                          Qt::NoModifier, inWindow);
        QTest::qWait(0); // deferred reviewed()

        QVERIFY(panel.findChild<QWidget*>(QStringLiteral("glanceContent"))
                    ->isVisible());
        clearNeedsBlockPrefs();
    }

    // v22.7, the field bug pinned: on the owner's machine QSettings writes
    // were vanishing, so the rebuild re-read an empty lastReview and slammed
    // the gate shut on release ("Opening your day…" flips on press, snaps
    // back on release). The cure is a session witness: the card remembers
    // the review it SAW. This test simulates the broken store by erasing the
    // prefs right after the click — the gate must hold open anyway, because
    // the session's memory is not the disk's to lose.
    void showMyDayHoldsEvenIfSettingsForget()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat);
        data.setTaskPriority(id, Task::Priority::Urgent);

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        panel.refresh();

        auto* open = panel.findChild<QPushButton*>(
            QStringLiteral("showMyDay"));
        QVERIFY(open);
        open->click();
        QTest::qWait(0); // deferred reviewed()

        // The storage "forgets" the review the click just wrote…
        QSettings().remove(QStringLiteral("needsBlock/lastReview"));
        // …and the world re-derives from scratch.
        panel.refresh();
        QTest::qWait(0);

        QVERIFY(panel.findChild<QWidget*>(QStringLiteral("glanceContent"))
                    ->isVisible()); // the session witness held the door
        clearNeedsBlockPrefs();
    }

    // v22.9 (owner request): the inline accordions became two chips that
    // open a slide-over drawer. This walks the whole loop: chip opens the
    // drawer with the right rows; acting INSIDE the drawer (bring back)
    // flows through the same data->changed->rebuild pipeline as everything
    // else; and when the action empties the list, the drawer closes itself
    // rather than leaving an empty sheet on stage.
    void chipsOpenTheSlidePanelAndActionsFlowThrough()
    {
        clearNeedsBlockPrefs();
        AppData data;
        const QString cat  = data.addCategory("School", QColor("#4A7CC4"));
        const QString idA  = data.addTask("Lab 4", cat);
        const QString idB  = data.addTask("Essay draft", cat);
        data.setTaskPriority(idA, Task::Priority::Urgent);
        data.setTaskPriority(idB, Task::Priority::Urgent);
        // Put idB off so the second chip has something to show.
        //
        // RELATIVE to now, not the wall-clock 23:00 this used to say. That
        // literal made the test a time bomb: run it any time after 11pm and
        // the "dismissal" was already in the past, the task came straight
        // back, the put-off list was empty, and the chip under test was never
        // built — a red suite caused by the hour, not by the code. (Caught
        // for real: a v23 run at 23:55.) The test's actual requirement is
        // "this task is currently put off", so say THAT and let the clock do
        // whatever it likes.
        QVERIFY(data.dismissTask(
            idB, QDateTime::currentDateTime().addSecs(60 * 60)));

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        // The panel FORWARDS action signals; PlannerPage normally makes the
        // data call. A bare panel in a test has no page above it, so the
        // test stands in for the page — one line, same contract. (First run
        // of this test clicked "bring back" into the void and taught the
        // lesson: know which layer OWNS the mutation before asserting it.)
        connect(&panel, &GlancePanel::bringBackRequested, &data,
                [&data](const QString& id) { data.clearDismissal(id); });
        // …and the page's OTHER job: routing changed() back into the panel.
        // Without this the mutation lands but nothing re-derives — the first
        // run cleared the dismissal and then stared at a drawer that no one
        // had told about it. The pipeline is only a pipeline when both ends
        // are connected.
        connect(&data, &AppData::changed, &panel,
                [&panel]() { panel.refresh(); });
        panel.resize(360, 640);
        panel.show();
        panel.refresh();
        auto* open = panel.findChild<QPushButton*>(
            QStringLiteral("showMyDay"));
        QVERIFY(open);
        open->click();
        QTest::qWait(0); // deferred reviewed()

        // Chip 1 → the needs-a-block drawer, carrying the compact rows.
        auto* strip = panel.findChild<QPushButton*>(
            QStringLiteral("needsBlockStrip"));
        QVERIFY(strip);
        strip->click();
        QTest::qWait(0);
        auto* sheet = panel.findChild<SlidePanel*>();
        QVERIFY(sheet && sheet->isOpen());
        QVERIFY(sheet->findChild<QPushButton*>(QStringLiteral("findTime")));

        // Chip 2 → the put-off drawer. Same sheet, different room.
        auto* putOffChip = panel.findChild<QPushButton*>(
            QStringLiteral("putOffStrip"));
        QVERIFY(putOffChip);
        putOffChip->click();
        QTest::qWait(0);
        auto* back = sheet->findChild<QPushButton*>(
            QStringLiteral("bringBack"));
        QVERIFY(back);

        // Acting inside the drawer flows through the ordinary pipeline —
        // and emptying the list closes the drawer by itself.
        back->click();
        QTest::qWait(0);
        QVERIFY(!data.taskById(idB)->dismissedUntil.isValid());
        QVERIFY(!sheet->isOpen());
        clearNeedsBlockPrefs();
    }

    // ======================================================================
    // v23 — the window's own memory (geometry + sidebar).
    //
    // Two layers, tested at two costs. The POLICY (what counts as a
    // reachable rectangle) is a pure function, so it gets cheap exhaustive
    // tests against monitor layouts nobody here owns. The WIRING (does the
    // window actually write and read it) gets a small number of expensive
    // tests that build a real Shell. That ratio is the point: push the
    // thinking into something pure, and the slow tests only have to prove
    // the plumbing is connected.
    // ======================================================================

    static void clearWindowPrefs()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings s;
        s.remove(QStringLiteral("window/geometry"));
        s.remove(QStringLiteral("window/sidebarVisible"));
        s.sync();
    }

    // ---- the phone width budget -------------------------------------------
    //
    // THE GATE. This is the test whose absence let the window's minimum width
    // drift from 318px back to 522px over four versions, until an APK on a
    // real phone clipped a third of every page off the right edge with no
    // scrollbar, no warning and no error anywhere.
    //
    // The numbers are measured, not chosen. A Galaxy S21 Ultra reports
    // 1080x2400 physical at density 480, and Qt's device pixel ratio there is
    // 2.81 — established by rendering a widget declared setFixedWidth(34) and
    // measuring it at 96 physical px in an adb screencap. 1080 / 2.81 = 384
    // logical px, which is the whole width a page gets.
    // ---- v30.7: the touch-target gate --------------------------------------
    // The sibling of everyPageFitsAPhoneScreen, and its opposite pull. That
    // one says nothing may be WIDER than the phone; this one says nothing
    // interactive may be SMALLER than a thumb. Together they are the real
    // design constraint, and the tension between them is why both have to be
    // measured rather than argued about.
    //
    // 48x48dp is Material's minimum touch target and WCAG 2.5.5. On this
    // device one Qt logical pixel is exactly one dp (see Touch.h), so a
    // widget's size() in Qt units can be compared to the guideline directly,
    // with no conversion — which is the only reason this test can be this
    // simple.
    //
    // It reports every offender WITH its size. "Something is too small" costs
    // a hunt; "SlidePanel/panelClose 28x28" does not.
    void everyTouchTargetIsBigEnoughForAThumb()
    {
        constexpr int kPhoneWidthPx  = 360;
        constexpr int kPhoneHeightPx = 800;

        if (QFontDatabase::families().isEmpty()) {
#ifdef Q_OS_WIN
            QFAIL("No fonts — see everyPageFitsAPhoneScreen().");
#else
            QSKIP("No fonts on this platform; set QT_QPA_FONTDIR.");
#endif
        }

        clearWindowPrefs();
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode()
            {
                releaseShell("TICKTIMER_COMPACT");
                clearWindowPrefs();
            }
        } compactMode;

        AppCore wCore(QStringLiteral("phanp"));
        AndroidShell w(wCore.port());
        w.resize(kPhoneWidthPx, kPhoneHeightPx);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        for (int i = 0; i < 4; ++i) {
            w.resize(kPhoneWidthPx, kPhoneHeightPx);
            QTest::qWait(5);
        }

        auto* stack = w.findChild<QStackedWidget*>();
        QVERIFY(stack);

        // A name a human can act on: the objectName if the widget has one
        // (most do, because the tests already drive them that way), then its
        // label, then its class.
        const auto describe = [](const QAbstractButton* b) {
            if (!b->objectName().isEmpty())
                return b->objectName();
            if (!b->text().isEmpty())
                return b->text().simplified().left(18);
            return QString::fromLatin1(b->metaObject()->className());
        };

        QSet<QString> small;
        const auto sweep = [&](const QString& where) {
            for (const QAbstractButton* b : w.findChildren<QAbstractButton*>()) {
                // VISIBLE only. An invisible widget has no laid-out size, and
                // a control nobody can see is not a control anybody can miss.
                if (!b->isVisible() || b->size().isEmpty())
                    continue;
                if (touch::meets(b->size()))
                    continue;
                small.insert(QStringLiteral("%1/%2 %3x%4")
                                 .arg(where, describe(b))
                                 .arg(b->width())
                                 .arg(b->height()));
            }
        };

        // Every page in turn, because a QStackedWidget lays out only the page
        // it is showing — walking once would certify one seventh of the app.
        for (int i = 0; i < stack->count(); ++i) {
            stack->setCurrentIndex(i);
            QTest::qWait(5); // the responsive dispatch is queued
            sweep(QStringLiteral("page%1").arg(i));
        }

        QStringList sorted(small.begin(), small.end());
        sorted.sort();
        QVERIFY2(sorted.isEmpty(),
                 qPrintable(QStringLiteral(
                                "%1 controls below Android's %2dp minimum "
                                "touch target:\n    %3")
                                .arg(sorted.size())
                                .arg(touch::kMinTarget)
                                .arg(sorted.join(QStringLiteral("\n    ")))));
    }

    // Not a slot (31.2.1): the measurement below is run twice, once in this
    // machine's fonts and once in the web build's, so its body is a plain
    // member the two slots share. moc would register a slot-section function
    // as a test of its own, which is why the section changes here.
private:
    void checkEveryPageFitsAPhone()
    {
        // These live INSIDE the function, and that is a moc constraint rather
        // than a style choice: everything after `private slots:` is parsed as
        // a signal or slot declaration, and a `static constexpr int` there
        // fails the whole file with "Not a signal or slot declaration" — which
        // surfaces later and much less helpfully as a missing test_ui.moc.
        // MEASURED ON THE DEVICE, not estimated from a screencap. An earlier
        // draft said 384, derived by measuring a setFixedWidth(34) widget at
        // ~96 physical px and inferring dpr 2.81; the widget's border was in
        // that measurement. The phone itself reports dpr 3.00 and a
        // 360x800 logical screen, so 384 was 24px of budget that did not
        // exist. Ask the device, not a picture of it.
        constexpr int kPhoneWidthPx  = 360;
        constexpr int kPhoneHeightPx = 800;

        // KNOWN GAP, recorded rather than rounded away: the real target is
        // 320, which is what an iPhone SE gives the WebAssembly build
        // (docs/WEB.md — the same C++ in a canvas). Today the narrowest page
        // is 376, held there by UpcomingPage's four filter chips, whose width
        // is padding from the theme. Lowering this to 320 is the touch-density
        // stage's job.
        constexpr int kPageBudgetPx = kPhoneWidthPx;

        // Widths are meaningless without real font metrics, and the offscreen
        // platform brings no fonts of its own: with Qt's substitute the same
        // window measures 1051px where the truth is 522. CMakeLists.txt
        // points QT_QPA_FONTDIR at the OS font directory to fix that, and
        // this is the check that the pointing WORKED — measuring the budget
        // against fallback metrics would fail for a reason that has nothing
        // to do with the layout.
        if (QFontDatabase::families().isEmpty()) {
#ifdef Q_OS_WIN
            QFAIL("No fonts: C:/Windows/Fonts exists on every Windows machine, "
                  "so this is a build-configuration fault (QT_QPA_FONTDIR in "
                  "CMakeLists.txt), not a missing dependency. Skipping here "
                  "would let the width budget rot silently, which is exactly "
                  "how it rotted before.");
#else
            QSKIP("No fonts on this platform — set QT_QPA_FONTDIR. The budget "
                  "cannot be measured against Qt's fallback metrics. Check by "
                  "hand with TICKTIMER_PROBE=1 on the screenshot tool.");
#endif
        }

        clearWindowPrefs();

        // RAII, deliberately, and not just tidiness: QVERIFY2 RETURNS from the
        // test on failure, so a trailing qunsetenv() is skipped exactly when
        // it matters most. The first draft of this test did that, failed on
        // its real assertion, and then leaked TICKTIMER_COMPACT=1 into four
        // later tests which failed for reasons that had nothing to do with
        // them. A destructor runs on every path out.
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode()
            {
                releaseShell("TICKTIMER_COMPACT");
                clearWindowPrefs();
            }
        } compactMode;

        // A USERNAME, deliberately. A bare Shell builds no "Welcome, x"
        // label, and the header is where this bug actually ended up hiding
        // once every page was under budget — 386px of chrome on a 360px
        // screen. A test that constructs a window no real user ever sees can
        // certify a layout no real user can use.
        AppCore wCore(QStringLiteral("phanp"));
        AndroidShell w(wCore.port());

        // SIZED BEFORE SHOWN, and this is not a shortcut — it is the only
        // faithful reproduction of a phone. Android hands the app a window
        // that is already 360px; it never starts wide and shrinks.
        //
        // The distinction matters because Qt clamps a top-level window UP to
        // its minimumSizeHint and never back down. A window born wide lays
        // out in Expanded, acquires the minimum that mode implies, and then
        // cannot shrink past it — so it settles in an equilibrium at Medium
        // and Compact becomes unreachable by resizing alone. That is real
        // behaviour worth knowing (it is why Shell's constructor sizes
        // itself to the screen on a compact device), but it is not what this
        // test is about.
        w.resize(kPhoneWidthPx, kPhoneHeightPx);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        // Re-offer the phone size a few times. Not a retry-until-it-works
        // loop: Qt clamps a window UP to its current minimum and never back
        // down, so each round is "the platform hands us 360 again, now that
        // the last mode change has lowered what we need". Android does
        // exactly this on every relayout. Convergence takes two rounds —
        // Expanded to Medium to Compact — and four is slack.
        for (int i = 0; i < 4; ++i) {
            w.resize(kPhoneWidthPx, kPhoneHeightPx);
            QTest::qWait(5); // the mode dispatch is queued; let it land
        }

        auto* stack = w.findChild<QStackedWidget*>();
        QVERIFY(stack);

        // Is the rail in the layout? It is 190px and the single biggest lever
        // on the window's minimum, so its state belongs in any failure here.
        QString railState = QStringLiteral("no 190px rail found");
        for (QWidget* c : w.findChildren<QWidget*>())
            if (c->maximumWidth() == 190 && c->minimumWidth() == 190)
                railState = QStringLiteral("rail hidden=%1 w=%2")
                                .arg(c->isHidden()).arg(c->width());

        QStringList over;
        QStringList all;
        for (int i = 0; i < stack->count(); ++i) {
            QWidget* page = stack->widget(i);
            const int min = page->minimumSizeHint().width();
            const QString name =
                QString::fromLatin1(page->metaObject()->className());
            all << QStringLiteral("%1=%2").arg(name).arg(min);
            if (min > kPageBudgetPx) {
                // Name the widgets that carry the width, not just the page.
                // A page is a sum; the failure is in one of its terms, and
                // "UpcomingPage (385px)" sent a reader guessing at the chips
                // when the term was a label (31.2.1).
                // Widest first, and down to a sixth of the budget: a row of
                // six 60px chips is over budget with no single wide widget.
                QList<QPair<int, QString>> wide;
                for (QWidget* c : page->findChildren<QWidget*>()) {
                    const int cw = c->minimumSizeHint().width();
                    if (c->isHidden() || cw <= kPageBudgetPx / 6)
                        continue;
                    // sizeHint too: a Minimum-policy widget (QToolButton)
                    // is laid out at its HINT, and its min can be far less.
                    wide << qMakePair(cw, QStringLiteral("%1#%2[min%3,hint%4]%5")
                                .arg(QString::fromLatin1(
                                         c->metaObject()->className()))
                                .arg(c->objectName())
                                .arg(cw)
                                .arg(c->sizeHint().width())
                                .arg(c->property("text").toString()
                                         .simplified().left(24)));
                }
                std::sort(wide.begin(), wide.end(),
                          [](const auto& a, const auto& b) { return a.first > b.first; });
                QStringList named;
                for (int k = 0; k < wide.size() && k < 10; ++k)
                    named << wide[k].second;
                over << QStringLiteral("%1 (%2px: %3)")
                            .arg(name).arg(min)
                            .arg(named.join(QStringLiteral(" > ")));
            }

            // ---- the hole this measurement leaves (v30.7) ------------------
            // minimumSizeHint is the PAGE's promise, and a QScrollArea's
            // minimum deliberately ignores its content — that severing is
            // the whole reason pages use one (§3.32). So a page wrapped in a
            // scroll area passes this budget no matter how wide its insides
            // are, and its content simply scrolls sideways instead.
            //
            // ArchivePage did exactly that, unnoticed, because it was
            // unreachable on a phone until v30.7 put it in the profile menu.
            // The first thing anyone saw when it became reachable was
            // clipped text and a horizontal scrollbar.
            //
            // Horizontal scrolling is never the answer on a phone: it hides
            // an overflow rather than fixing it, which is how 522px went
            // unnoticed for four versions. So assert there is nothing TO
            // scroll — the honest version of the promise this test makes.
            // Ask the SCROLLBAR, not the size hint. With widgetResizable the
            // content is stretched to the viewport, so its sizeHint says what
            // it would LIKE rather than what it needs — comparing that
            // reports pages that are perfectly fine. The scrollbar's range is
            // the direct question: is there anything here to scroll sideways?
            // It answers correctly even when the bar is hidden by policy,
            // which on compact it always is.
            stack->setCurrentIndex(i);
            QTest::qWait(5);
            for (QScrollArea* area : page->findChildren<QScrollArea*>()) {
                if (!area->isVisible())
                    continue;
                const int slack = area->horizontalScrollBar()->maximum();
                if (slack > 0)
                    over << QStringLiteral("%1 scrolls sideways by %2px")
                                .arg(name)
                                .arg(slack);
            }
        }
        // EVERY offender, not just the first. QVERIFY2 returns on failure, so
        // a per-page assert inside the loop reports page 2 and hides page 6 —
        // and during this work the hidden one was repeatedly the interesting
        // one. One assertion, the whole list.
        // If the WINDOW is over budget while its pages are not, the culprit
        // is chrome — and chrome is exactly where this bug hid last. Name it
        // here rather than making the next reader go widget-hunting.
        QStringList chrome;
        for (QWidget* c : w.findChildren<QWidget*>()) {
            if (c->isHidden() || stack->isAncestorOf(c) || c == stack)
                continue;
            if (c->minimumSizeHint().width() > kPageBudgetPx)
                chrome << QStringLiteral("%1#%2[min%3,max%4,w%5]%6")
                              .arg(QString::fromLatin1(
                                       c->metaObject()->className()))
                              .arg(c->objectName())
                              .arg(c->minimumSizeHint().width())
                              .arg(c->maximumWidth())
                              .arg(c->width())
                              .arg(c->property("text").toString().left(24));
        }

        QVERIFY2(over.isEmpty(),
                 qPrintable(QStringLiteral(
                     "over the %1px phone budget: %2  |  all pages: %3"
                     "  |  window %4 (min %5), stack %6, mode %7"
                     "  |  chrome: %8  |  %9"
                     "  |  probe: TICKTIMER_PROBE=1 TICKTIMER_COMPACT=1 "
                     "screenshot-tool out.png 0 360 800")
                     .arg(kPageBudgetPx).arg(over.join(QStringLiteral(", ")))
                     .arg(all.join(QStringLiteral(" ")))
                     .arg(w.width()).arg(w.minimumSizeHint().width())
                     .arg(stack->width())
                     .arg(QLatin1String(responsive::name(
                         static_cast<responsive::Mode>(
                             stack->property(responsive::kModeProperty)
                                 .toInt()))))
                     .arg(chrome.isEmpty() ? QStringLiteral("(none)")
                                           : chrome.join(QStringLiteral(", ")))
                     .arg(railState)));

        // THE WINDOW, not just its pages — and this assertion exists because
        // the page-only version passed while the app was still visibly broken
        // on the phone. Every page was under budget; the HEADER was not, and
        // nothing was looking at it. A QStackedWidget's pages are the usual
        // suspects, not the only ones.
        QVERIFY2(w.minimumSizeHint().width() <= kPageBudgetPx,
                 qPrintable(QStringLiteral(
                     "the WINDOW's minimum width is %1px, over the %2px phone "
                     "budget, even though every page fits. Look at the chrome: "
                     "header, status bar, anything outside the page stack.")
                     .arg(w.minimumSizeHint().width()).arg(kPageBudgetPx)));

        // And the symptom itself, not a proxy for it. Qt honours a minimum it
        // cannot fit by letting the surplus hang off the screen, so on a phone
        // the bug LOOKS like clipping and MEASURES as a resize that did not
        // take. Asking for a phone-sized window and being given a wider one is
        // the failure, stated in the same terms the user experiences it.
        QCOMPARE(w.width(), kPhoneWidthPx);
    }

private slots:
    void everyPageFitsAPhoneScreen() { checkEveryPageFitsAPhone(); }

    // 31.2.1 — the same budget in the font the phone actually draws. Qt for
    // WebAssembly ships exactly one font, DejaVu Sans, and it is wider than
    // Segoe UI: UpcomingPage measured 356px in this machine's fonts and 385
    // in DejaVu — over a 360px budget, on a page the Windows run certified.
    // The .ttf is the one Qt embeds (tests/fonts/, Bitstream Vera licence).
    //
    // The font is loaded and set at runtime rather than through
    // QT_QPA_FONTDIR because that variable is read once, at startup, and a
    // second ctest entry for one font would make "six suites" a lie in five
    // documents. A QApplication font change reaches every widget built after
    // it, and the window under test is built after it.
    void everyPageFitsAPhoneScreenInTheWebFont()
    {
        const QString ttf = QFINDTESTDATA("fonts/DejaVuSans.ttf");
        QVERIFY2(!ttf.isEmpty(), "tests/fonts/DejaVuSans.ttf is missing");
        const int id = QFontDatabase::addApplicationFont(ttf);
        QVERIFY2(id >= 0, "DejaVuSans.ttf did not load");

        const QFont before = QApplication::font();
        QFont web(QStringLiteral("DejaVu Sans"));
        web.setPointSize(before.pointSize());
        QApplication::setFont(web);
        // Restored on every exit path, pass or fail: the tests after this
        // one measure in the machine's own font and must not inherit this.
        struct Restore {
            QFont font; int id;
            ~Restore()
            {
                QApplication::setFont(font);
                QFontDatabase::removeApplicationFont(id);
            }
        } restore{before, id};

        // Prove the swap took before trusting a number measured in it. A
        // family that failed to resolve falls back silently, and the test
        // would then certify Segoe UI a second time under a different name.
        QCOMPARE(QFontInfo(QApplication::font()).family(),
                 QStringLiteral("DejaVu Sans"));

        checkEveryPageFitsAPhone();
    }

    // PS-2 (design-addendum-phone-sideways.md). The gate above asks only the
    // scroll areas that are VISIBLE, and the planner shows its day view - so
    // the week (428px) and the month (498px) were never on screen when the
    // question was asked, and both panned sideways on every phone. It also
    // builds only the Android shell.
    //
    // This one shows each calendar mode in turn, in BOTH phone shells, in
    // both fonts, on a planner that HAS a week: the week's legend rows exist
    // only when time was tracked, and their width is the user's own text.
    void noCalendarModePansSidewaysOnAPhone()
    {
        constexpr int kPhoneWidthPx = 360;
        constexpr int kPhoneHeightPx = 800;

        const QString ttf = QFINDTESTDATA("fonts/DejaVuSans.ttf");
        QVERIFY2(!ttf.isEmpty(), "tests/fonts/DejaVuSans.ttf is missing");
        const int fontId = QFontDatabase::addApplicationFont(ttf);
        QVERIFY2(fontId >= 0, "DejaVuSans.ttf did not load");
        struct Restore {
            QFont font; int id;
            ~Restore()
            {
                QApplication::setFont(font);
                QFontDatabase::removeApplicationFont(id);
                releaseShell("TICKTIMER_SHELL");
                clearWindowPrefs();
            }
        } restore{QApplication::font(), fontId};
        QFont web(QStringLiteral("DejaVu Sans"));
        web.setPointSize(restore.font.pointSize());

        QStringList over;
        for (const QFont& font : {restore.font, web}) {
            QApplication::setFont(font);
            for (const char* word : {"ios", "android"}) {
                forceShell("TICKTIMER_SHELL", word);
                clearWindowPrefs();
                {
                    AppCore core(QStringLiteral("phanp"));
                    // A week worth measuring: blocks on three days, tracked
                    // focus and break, and a life area whose name is longer
                    // than a phone is wide.
                    AppData& data = core.data();
                    const QString cat = data.addCategory(
                        QStringLiteral("Volunteering and community organising "
                                       "at the neighbourhood centre"),
                        QColor("#4C6FE0"));
                    const QString act =
                        data.addActivity(QStringLiteral("Weekly shift"), cat);
                    const QDate today = QDate::currentDate();
                    for (int d = -1; d <= 1; ++d) {
                        const QDate day = today.addDays(d);
                        const QString id =
                            data.addEvent(day, 9 * 60, 11 * 60, act);
                        Segment focus;
                        focus.kind  = SegmentKind::Focus;
                        focus.start = QDateTime(day, QTime(9, 0));
                        focus.end   = QDateTime(day, QTime(10, 15));
                        data.appendSegment(id, focus);
                        Segment rest;
                        rest.kind  = SegmentKind::Break;
                        rest.start = QDateTime(day, QTime(10, 15));
                        rest.end   = QDateTime(day, QTime(10, 40));
                        data.appendSegment(id, rest);
                    }

                    const std::unique_ptr<Shell> w =
                        shell::make(shell::pick(), core.port());
                    // Sized before shown, then re-offered: see the gate above.
                    w->resize(kPhoneWidthPx, kPhoneHeightPx);
                    w->show();
                    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
                    for (int i = 0; i < 4; ++i) {
                        w->resize(kPhoneWidthPx, kPhoneHeightPx);
                        QTest::qWait(5);
                    }
                    QCOMPARE(w->width(), kPhoneWidthPx);

                    auto* planner = w->findChild<PlannerPage*>();
                    QVERIFY(planner);
                    const char* const modeName[] = {"day", "week", "month"};
                    for (int mode = 0; mode < 3; ++mode) {
                        QVERIFY(QMetaObject::invokeMethod(
                            planner, "setMode", Qt::DirectConnection,
                            Q_ARG(int, mode)));
                        for (int i = 0; i < 3; ++i) {
                            w->resize(kPhoneWidthPx, kPhoneHeightPx);
                            QTest::qWait(10);
                        }
                        int seen = 0;
                        for (QScrollArea* area :
                             planner->findChildren<QScrollArea*>()) {
                            if (!area->isVisible())
                                continue;
                            ++seen;
                            const int slack =
                                area->horizontalScrollBar()->maximum();
                            if (slack > 0)
                                over << QStringLiteral(
                                            "%1 shell, %2 view, %3: pans "
                                            "sideways by %4px")
                                            .arg(QLatin1String(word),
                                                 QLatin1String(modeName[mode]),
                                                 QFontInfo(font).family())
                                            .arg(slack);
                        }
                        QVERIFY2(seen > 0, "the mode shows a scroll area");
                    }
                }
                releaseShell("TICKTIMER_SHELL");
            }
        }
        QVERIFY2(over.isEmpty(),
                 qPrintable(QStringLiteral(
                     "A calendar screen wider than the phone:\n  ")
                            + over.join(QStringLiteral("\n  "))));
    }

    // PS-3 (design-addendum-phone-sideways.md). A fixed 40px cell fitted a
    // 360px phone and left a 62px empty strip on a 402px one. The cell is
    // now derived from the width, so: the first column starts on the first
    // pixel, the last ends on the last, at every phone width; the desktop
    // keeps its fixed 44px.
    void theMonthGridFillsAPhonesWidth()
    {
        // December 2026 with Monday first: the 1st is a Tuesday, so the 6th
        // (a Sunday) is in the last column and the 7th in the first.
        const QDate december(2026, 12, 1);
        const int firstColumnDay = 7, lastColumnDay = 6;

        {
            struct Phone {
                Phone() { forceShell("TICKTIMER_SHELL", "android"); }
                ~Phone() { releaseShell("TICKTIMER_SHELL"); }
            } phone;
            for (int width : {336, 366, 378}) { // 360, 390, 402 less margins
                MonthGrid grid;
                grid.setMonth(december, {});
                grid.resize(width, 400);
                // Shown: a hidden widget is not sent its resize, and the
                // height is set from it.
                grid.show();
                QVERIFY(QTest::qWaitForWindowExposed(&grid));
                QCOMPARE(grid.width(), width);
                QCOMPARE(grid.cellRect(firstColumnDay).left(), 0);
                QCOMPARE(grid.cellRect(lastColumnDay).right(), width - 1);
                // Square, give or take the pixel a seventh rounds away.
                const QRect cell = grid.cellRect(15);
                QVERIFY2(qAbs(cell.width() - cell.height()) <= 1,
                         qPrintable(QStringLiteral("%1 x %2")
                                        .arg(cell.width()).arg(cell.height())));
                // The height follows: five rows of cells, gaps, the header.
                QCOMPARE(grid.height(),
                         grid.cellRect(31).bottom() + 1 + 6);
            }
            // The bounds. Narrower than any phone: cells stop at 32 and the
            // minimum the grid asks for is under 360. Wider than a phone:
            // cells stop at 64 and sit at the left.
            MonthGrid grid;
            grid.setMonth(december, {});
            // (Through QWidget: the grid keeps its size hints protected.)
            QVERIFY(static_cast<QWidget&>(grid).minimumSizeHint().width() <= 336);
            grid.resize(900, 400);
            QCOMPARE(grid.cellRect(15).width(), 64);
            QVERIFY(grid.cellRect(lastColumnDay).right() < 500);
        }
        {
            // The desktop: 44px whatever the width.
            MonthGrid grid;
            grid.setMonth(december, {});
            for (int width : {350, 600, 1200}) {
                grid.resize(width, 400);
                QCOMPARE(grid.cellRect(15).size(), QSize(44, 44));
                QCOMPARE(grid.cellRect(firstColumnDay).left(), 0);
                QCOMPARE(grid.cellRect(lastColumnDay).left(), 6 * 50);
            }
            QCOMPARE(static_cast<QWidget&>(grid).sizeHint(),
                     QSize(350, 5 * 50 + 18));
        }

        // Through a real phone shell at 402px: the grid is as wide as the
        // page allows (the screen less the page's 12px margins).
        for (const char* word : {"ios", "android"}) {
            forceShell("TICKTIMER_SHELL", word);
            clearWindowPrefs();
            {
                AppCore core(QStringLiteral("phanp"));
                const std::unique_ptr<Shell> w =
                    shell::make(shell::pick(), core.port());
                w->resize(402, 800);
                w->show();
                QVERIFY(QTest::qWaitForWindowExposed(w.get()));
                auto* planner = w->findChild<PlannerPage*>();
                QVERIFY(planner);
                QVERIFY(QMetaObject::invokeMethod(planner, "setMode",
                                                  Qt::DirectConnection,
                                                  Q_ARG(int, 2)));
                for (int i = 0; i < 4; ++i) {
                    w->resize(402, 800);
                    QTest::qWait(10);
                }
                QCOMPARE(w->width(), 402);
                // MonthGrid has no Q_OBJECT, so findChild cannot name it.
                MonthGrid* grid = nullptr;
                for (QWidget* c : w->findChildren<QWidget*>())
                    if (auto* g = dynamic_cast<MonthGrid*>(c))
                        grid = g;
                QVERIFY(grid && grid->isVisible());
                QCOMPARE(grid->width(), 402 - 2 * 12);
            }
            releaseShell("TICKTIMER_SHELL");
            clearWindowPrefs();
        }
    }

    // PS-4 (design-addendum-phone-sideways.md). After PS-3 the grid ran
    // margin to margin and the two cards above it still stopped at two
    // thirds of the width. They share the row now: Focused starts where
    // the grid starts, Distracted ends where the grid ends, in halves.
    void theMonthCardsShareThePhonesWidth()
    {
        for (const char* word : {"ios", "android"}) {
            for (int width : {360, 402}) {
                forceShell("TICKTIMER_SHELL", word);
                clearWindowPrefs();
                {
                    AppCore core(QStringLiteral("phanp"));
                    const std::unique_ptr<Shell> w =
                        shell::make(shell::pick(), core.port());
                    w->resize(width, 800);
                    w->show();
                    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
                    auto* planner = w->findChild<PlannerPage*>();
                    QVERIFY(planner);
                    QVERIFY(QMetaObject::invokeMethod(planner, "setMode",
                                                      Qt::DirectConnection,
                                                      Q_ARG(int, 2)));
                    for (int i = 0; i < 4; ++i) {
                        w->resize(width, 800);
                        QTest::qWait(10);
                    }
                    QCOMPARE(w->width(), width);

                    auto* month = w->findChild<MonthReviewPage*>();
                    QVERIFY(month && month->isVisible());
                    // Neither class has Q_OBJECT, so they are found by type.
                    MonthGrid* grid = nullptr;
                    QVector<StatBox*> cards;
                    for (QWidget* c : month->findChildren<QWidget*>(
                             Qt::FindDirectChildrenOnly)) {
                        if (auto* g = dynamic_cast<MonthGrid*>(c))
                            grid = g;
                        if (auto* b = dynamic_cast<StatBox*>(c))
                            cards.append(b);
                    }
                    QVERIFY(grid);
                    QCOMPARE(cards.size(), 2);
                    std::sort(cards.begin(), cards.end(),
                              [](StatBox* a, StatBox* b) { return a->x() < b->x(); });

                    const QRect g = grid->geometry();
                    QCOMPARE(g.width(), width - 2 * 12);
                    QCOMPARE(cards[0]->geometry().left(), g.left());
                    QCOMPARE(cards[1]->geometry().right(), g.right());
                    QVERIFY2(qAbs(cards[0]->width() - cards[1]->width()) <= 1,
                             qPrintable(QStringLiteral("%1 and %2")
                                            .arg(cards[0]->width())
                                            .arg(cards[1]->width())));
                    qInfo().noquote()
                        << QStringLiteral("%1 shell, %2px: cards %3 and %4px, "
                                          "grid %5px")
                               .arg(QLatin1String(word)).arg(width)
                               .arg(cards[0]->width()).arg(cards[1]->width())
                               .arg(g.width());
                }
                releaseShell("TICKTIMER_SHELL");
                clearWindowPrefs();
            }
        }
    }

    // ---- pinch to zoom and hold for today (design-addendum-week-touch.md) --
    //
    // PZ-3, end to end, on both phone shells. The two fingers land on two
    // DIFFERENT week columns, which is the case the design exists for: Qt
    // gives each column one finger, and only CalendarPinch sees two.
    void aPinchAcrossTwoWeekColumnsZoomsEveryGrid()
    {
        for (const char* word : {"ios", "android"}) {
            forceShell("TICKTIMER_SHELL", word);
            clearWindowPrefs();
            const ZoomReset reset;
            {
                AppCore core(QStringLiteral("phanp"));
                const std::unique_ptr<Shell> w =
                    shell::make(shell::pick(), core.port());
                w->resize(390, 800);
                w->show();
                QVERIFY(QTest::qWaitForWindowExposed(w.get()));
                auto* planner = w->findChild<PlannerPage*>();
                QVERIFY(planner);
                QVERIFY(QMetaObject::invokeMethod(planner, "setMode",
                                                  Qt::DirectConnection,
                                                  Q_ARG(int, 1)));
                QTest::qWait(50);
                auto* week = w->findChild<WeekAgendaView*>();
                QVERIFY(week && week->isVisible());
                QCOMPARE(week->columns().size(), 7);
                AgendaWidget* left  = week->columns().at(2);
                AgendaWidget* right = week->columns().at(4);
                QScrollArea* area = nullptr;
                for (QWidget* p = left->parentWidget(); p && !area;
                     p = p->parentWidget())
                    area = qobject_cast<QScrollArea*>(p);
                QVERIFY(area);
                QScrollBar* bar = area->verticalScrollBar();
                bar->setValue(200);
                QVERIFY(bar->value() > 0);

                QCOMPARE(AgendaWidget::zoom(), 1.0);
                const int rowBefore = AgendaWidget::slotHeight();
                QCOMPARE(rowBefore, 44);
                const int heightBefore = left->height();

                // Two fingers, 200px apart down the screen, one per column.
                const int topOnScreen =
                    area->viewport()->mapToGlobal(QPoint(0, 0)).y();
                const auto local = [&](AgendaWidget* col, int screenY) {
                    return QPoint(col->width() / 2,
                                  col->mapFromGlobal(QPoint(0, screenY)).y());
                };
                int upper = topOnScreen + 200;
                int lower = topOnScreen + 400;
                const int middle = (upper + lower) / 2;
                // The time under the middle of the fingers, in rows.
                const double rowsDown =
                    double(left->mapFromGlobal(QPoint(0, middle)).y()
                           - AgendaWidget::kTopPad) / rowBefore;

                QPointingDevice* device = QTest::createTouchDevice();
                QTest::touchEvent(w.get(), device)
                    .press(0, local(left, upper), left)
                    .press(1, local(right, lower), right);
                auto* pinch = planner->findChild<CalendarPinch*>();
                QVERIFY(pinch);
                QVERIFY(!pinch->isPinching());
                QSignalSpy committed(pinch, &CalendarPinch::zoomCommitted);
                for (int i = 0; i < 8; ++i) { // apart, 10px each per step
                    upper -= 10;
                    lower += 10;
                    QTest::touchEvent(w.get(), device)
                        .move(0, local(left, upper), left)
                        .move(1, local(right, lower), right);
                }
                QVERIFY(pinch->isPinching());
                // While it lasts, the page's flick is released.
                QVERIFY(pinch->holdsFlick());

                QVERIFY2(AgendaWidget::zoom() > 1.2,
                         qPrintable(QString::number(AgendaWidget::zoom())));
                const int rowAfter = AgendaWidget::slotHeight();
                QVERIFY(rowAfter > rowBefore);
                QTest::qWait(20);
                // Every grid grew, and they all agree (the day view too).
                for (AgendaWidget* col : week->columns())
                    QCOMPARE(col->height(), left->height());
                QVERIFY(left->height() > heightBefore);
                for (AgendaWidget* grid : w->findChildren<AgendaWidget*>())
                    QCOMPARE(grid->minimumHeight(), left->minimumHeight());

                // The anchor: that time is still under the middle.
                const int nowY = AgendaWidget::kTopPad
                                 + int(std::lround(rowsDown * rowAfter));
                const int nowOnScreen =
                    left->mapToGlobal(QPoint(0, nowY)).y();
                QVERIFY2(qAbs(nowOnScreen - middle) <= 2,
                         qPrintable(QStringLiteral("%1 vs %2")
                                        .arg(nowOnScreen).arg(middle)));

                QTest::touchEvent(w.get(), device)
                    .release(0, local(left, upper), left)
                    .release(1, local(right, lower), right);
                QVERIFY(!pinch->isPinching());
                QCOMPARE(committed.count(), 1);
                // The flick is back, and the zoom is a stored preference.
                QVERIFY(!pinch->holdsFlick());
                QVERIFY(aFingerScrolls(left, area));
                QSettings settings;
                QCOMPARE(settings.value(QStringLiteral("calendar/zoom")).toDouble(),
                         AgendaWidget::zoom());
                qInfo().noquote()
                    << QStringLiteral("%1 shell: zoom %2, row %3 -> %4px")
                           .arg(QLatin1String(word))
                           .arg(AgendaWidget::zoom()).arg(rowBefore).arg(rowAfter);
            }
            releaseShell("TICKTIMER_SHELL");
            clearWindowPrefs();
        }
    }

    // The pinch as a REAL finger does it. The first test moves both fingers
    // 10px a step from the same instant; a hand does neither. One finger
    // lands and rests, the second lands later, and each event moves a
    // finger by a pixel or two with milliseconds between them.
    void aPinchWorksTheWayARealHandDoesIt_data()
    {
        QTest::addColumn<QByteArray>("shellWord");
        QTest::addColumn<int>("mode");      // 0 day, 1 week
        QTest::addColumn<int>("firstCol");
        QTest::addColumn<int>("secondCol");
        for (const char* word : {"ios", "android"}) {
            QTest::addRow("%s week, two columns", word) << QByteArray(word) << 1 << 2 << 4;
            QTest::addRow("%s week, one column", word) << QByteArray(word) << 1 << 3 << 3;
            QTest::addRow("%s day", word) << QByteArray(word) << 0 << -1 << -1;
        }
    }
    void aPinchWorksTheWayARealHandDoesIt()
    {
        QFETCH(QByteArray, shellWord);
        QFETCH(int, mode);
        QFETCH(int, firstCol);
        QFETCH(int, secondCol);
        forceShell("TICKTIMER_SHELL", shellWord);
        clearWindowPrefs();
        const ZoomReset reset;
        {
            AppCore core(QStringLiteral("phanp"));
            const std::unique_ptr<Shell> w =
                shell::make(shell::pick(), core.port());
            w->resize(390, 800);
            w->show();
            QVERIFY(QTest::qWaitForWindowExposed(w.get()));
            auto* planner = w->findChild<PlannerPage*>();
            QVERIFY(planner);
            QVERIFY(QMetaObject::invokeMethod(planner, "setMode",
                                              Qt::DirectConnection,
                                              Q_ARG(int, mode)));
            QTest::qWait(50);
            AgendaWidget* first = nullptr;
            AgendaWidget* second = nullptr;
            if (mode == 1) {
                auto* week = w->findChild<WeekAgendaView*>();
                QVERIFY(week && week->isVisible());
                first = week->columns().at(firstCol);
                second = week->columns().at(secondCol);
            } else {
                for (AgendaWidget* g : w->findChildren<AgendaWidget*>())
                    if (g->isVisible())
                        first = second = g;
            }
            QVERIFY(first && second && first->isVisible());
            QScrollArea* area = nullptr;
            for (QWidget* p = first->parentWidget(); p && !area;
                 p = p->parentWidget())
                area = qobject_cast<QScrollArea*>(p);
            QVERIFY(area);
            const int top = area->viewport()->mapToGlobal(QPoint(0, 0)).y();
            const auto local = [&](AgendaWidget* col, int dx, int screenY) {
                return QPoint(col->width() / 2 + dx,
                              col->mapFromGlobal(QPoint(0, screenY)).y());
            };
            int upper = top + 250;
            int lower = top + 350;
            QPointingDevice* device = QTest::createTouchDevice();
            // Finger one lands, and trembles by a pixel as a finger does.
            QTest::touchEvent(w.get(), device).press(0, local(first, -8, upper), first);
            QTest::qWait(40);
            QTest::touchEvent(w.get(), device).move(0, local(first, -8, upper + 1), first);
            QTest::qWait(40);
            // Finger two lands; finger one is reported as not moving.
            QTest::touchEvent(w.get(), device)
                .stationary(0)
                .press(1, local(second, 8, lower), second);
            QTest::qWait(30);
            // Apart, 2px a finger per event, 8ms apart: 80px each in all.
            for (int i = 0; i < 40; ++i) {
                upper -= 2;
                lower += 2;
                QTest::touchEvent(w.get(), device)
                    .move(0, local(first, -8, upper), first)
                    .move(1, local(second, 8, lower), second);
                QTest::qWait(8);
            }
            const double zoomed = AgendaWidget::zoom();
            QTest::touchEvent(w.get(), device)
                .release(0, local(first, -8, upper), first)
                .stationary(1);
            QTest::qWait(10);
            QTest::touchEvent(w.get(), device)
                .release(1, local(second, 8, lower), second);
            QTest::qWait(30);
            QVERIFY2(zoomed > 1.5, qPrintable(QString::number(zoomed)));
            auto* pinch = planner->findChild<CalendarPinch*>();
            QVERIFY(pinch && !pinch->isPinching() && !pinch->holdsFlick());
        }
        releaseShell("TICKTIMER_SHELL");
        clearWindowPrefs();
    }

    // THE ONE THE PHONE FOUND (2026-12-11). A hand does not start spreading
    // the instant it lands: the fingers REST first. In the week view each
    // finger is alone on its own column, so each column started its own
    // half-second hold. The hold fired, a block was lifted (or a free slot
    // opened "plan a block"), and a lifted block refuses a pinch. Every
    // earlier test spread the fingers at once and passed.
    void aPinchStillWorksAfterTheFingersRest_data()
    {
        QTest::addColumn<QByteArray>("shellWord");
        QTest::addColumn<bool>("onBlocks");
        for (const char* word : {"ios", "android"}) {
            QTest::addRow("%s, fingers on two blocks", word) << QByteArray(word) << true;
            QTest::addRow("%s, fingers on free slots", word) << QByteArray(word) << false;
        }
    }
    void aPinchStillWorksAfterTheFingersRest()
    {
        QFETCH(QByteArray, shellWord);
        QFETCH(bool, onBlocks);
        forceShell("TICKTIMER_SHELL", shellWord);
        clearWindowPrefs();
        const ZoomReset reset;
        {
            AppCore core(QStringLiteral("pinchrest")); // its own planner
            const std::unique_ptr<Shell> w =
                shell::make(shell::pick(), core.port());
            w->resize(390, 800);
            w->show();
            QVERIFY(QTest::qWaitForWindowExposed(w.get()));
            auto* planner = w->findChild<PlannerPage*>();
            QVERIFY(planner);
            QVERIFY(QMetaObject::invokeMethod(planner, "setMode",
                                              Qt::DirectConnection,
                                              Q_ARG(int, 1)));
            auto* week = w->findChild<WeekAgendaView*>();
            QVERIFY(week && week->isVisible());
            AgendaWidget* first  = week->columns().at(2);
            AgendaWidget* second = week->columns().at(4);

            AppData& data = core.data();
            QStringList made;
            // Start from two empty days, whatever an earlier run left.
            for (AgendaWidget* col : {first, second}) {
                QStringList old;
                for (const Event* e : data.eventsOn(col->date()))
                    old.append(e->id);
                for (const QString& id : old)
                    data.removeEvent(id);
            }
            if (onBlocks) {
                const QString cat = data.categories().isEmpty()
                    ? data.addCategory("Work", QColor("#4C6FE0"))
                    : data.categories().first().id;
                const QString act =
                    data.addActivity(QStringLiteral("Pinch test"), cat);
                for (AgendaWidget* col : {first, second}) {
                    const QString id =
                        data.addEvent(col->date(), 9 * 60, 13 * 60, act);
                    QVERIFY(!id.isEmpty());
                    made.append(id);
                }
            }
            QTest::qWait(50);
            QScrollArea* area = nullptr;
            for (QWidget* p = first->parentWidget(); p && !area;
                 p = p->parentWidget())
                area = qobject_cast<QScrollArea*>(p);
            QVERIFY(area);
            area->verticalScrollBar()->setValue(0);

            // Both fingers inside the 9:00 to 13:00 block of their column.
            const int row = AgendaWidget::slotHeight();
            int upperY = AgendaWidget::kTopPad + 8 * row;  // 10:00 on a 6:00 grid
            int lowerY = AgendaWidget::kTopPad + 11 * row; // 11:30
            QSignalSpy planned(week, &WeekAgendaView::emptySlotClicked);
            QPointingDevice* device = QTest::createTouchDevice();
            const auto at = [](AgendaWidget* col, int y) {
                return QPoint(col->width() / 2, y);
            };
            QTest::touchEvent(w.get(), device).press(0, at(first, upperY), first);
            QTest::qWait(120);
            QTest::touchEvent(w.get(), device)
                .stationary(0)
                .press(1, at(second, lowerY), second);
            QTest::qWait(700); // the rest: longer than either hold
            for (int i = 0; i < 40; ++i) {
                upperY -= 2;
                lowerY += 2;
                QTest::touchEvent(w.get(), device)
                    .move(0, at(first, upperY), first)
                    .move(1, at(second, lowerY), second);
                QTest::qWait(8);
            }
            const double zoomed = AgendaWidget::zoom();
            bool carrying = false;
            for (AgendaWidget* col : week->columns())
                carrying = carrying || col->isCarryingBlock();
            QTest::touchEvent(w.get(), device)
                .release(0, at(first, upperY), first)
                .release(1, at(second, lowerY), second);
            QTest::qWait(400); // past the single-tap wait
            for (const QString& id : made)
                QVERIFY(data.removeEvent(id));

            QVERIFY2(!carrying, "a resting finger lifted a block");
            QCOMPARE(planned.count(), 0); // and planned nothing
            QVERIFY2(zoomed > 1.3, qPrintable(QString::number(zoomed)));
            auto* pinch = planner->findChild<CalendarPinch*>();
            QVERIFY(pinch && !pinch->isPinching() && !pinch->holdsFlick());
            QVERIFY(aFingerScrolls(first, area));
        }
        releaseShell("TICKTIMER_SHELL");
        clearWindowPrefs();
    }

    // Two fingers that hardly move are still the two-finger TAP that opens a
    // block's menu (v31.3). Under 16px of change nothing zooms.
    void twoStillFingersAreStillATapAndZoomNothing()
    {
        const ZoomReset reset;
        AppData data;
        TrackerService tracker(&data);
        QScrollArea area;
        auto* agenda = new AgendaWidget(&data, &tracker);
        agenda->setDate(QDate(2026, 7, 2));
        area.setWidget(agenda);
        area.setWidgetResizable(true);
        makeTouchScrollable(&area);
        area.resize(360, 500);
        area.show();
        QVERIFY(QTest::qWaitForWindowExposed(&area));

        CalendarPinch pinch;
        pinch.watch(agenda);
        QSignalSpy committed(&pinch, &CalendarPinch::zoomCommitted);
        const QPoint at = agenda->mapToGlobal(QPoint(100, 100));
        pinch.fingerDown(0, at);
        pinch.fingerDown(1, at + QPoint(0, 120));
        pinch.fingerMoved(1, at + QPoint(0, 120 + CalendarPinch::kStartPx - 1));
        QVERIFY(!pinch.isPinching());
        // Watching already holds the flick (PZ-5), and gives it back.
        QVERIFY(pinch.holdsFlick());
        pinch.fingerUp(0);
        QVERIFY(!pinch.holdsFlick());
        pinch.fingerUp(1);
        QCOMPARE(AgendaWidget::zoom(), 1.0);
        QCOMPARE(committed.count(), 0);
        QVERIFY(!pinch.holdsFlick());

        // One finger is never a pinch, however far it goes.
        pinch.fingerDown(0, at);
        pinch.fingerMoved(0, at + QPoint(0, 300));
        QVERIFY(!pinch.isPinching());
        pinch.fingerUp(0);
        QCOMPARE(AgendaWidget::zoom(), 1.0);
    }

    // The trap CLAUDE.md names: an ungrab that is never undone leaves a page
    // that cannot scroll again. A pinch that ends, a pinch that is cancelled
    // and a pinch whose object DIES with two fingers down all give it back.
    void aPinchAlwaysGivesThePageItsFlickBack()
    {
        const ZoomReset reset;
        AppData data;
        TrackerService tracker(&data);
        QScrollArea area;
        auto* agenda = new AgendaWidget(&data, &tracker);
        agenda->setDate(QDate(2026, 7, 2));
        area.setWidget(agenda);
        area.setWidgetResizable(true);
        makeTouchScrollable(&area);
        area.resize(360, 500);
        area.show();
        QVERIFY(QTest::qWaitForWindowExposed(&area));
        // The control: the probe below can tell a page that scrolls from
        // one that does not.
        QVERIFY(aFingerScrolls(agenda, &area));
        QScroller::ungrabGesture(area.viewport());
        QVERIFY(!aFingerScrolls(agenda, &area));
        QScroller::grabGesture(area.viewport(), QScroller::TouchGesture);
        QVERIFY(aFingerScrolls(agenda, &area));

        const QPoint at = agenda->mapToGlobal(QPoint(100, 100));
        const auto startPinch = [&](CalendarPinch& pinch) {
            pinch.fingerDown(0, at);
            pinch.fingerDown(1, at + QPoint(0, 100));
            pinch.fingerMoved(1, at + QPoint(0, 140));
            pinch.fingerMoved(1, at + QPoint(0, 200));
        };
        {
            CalendarPinch pinch;
            pinch.watch(agenda);
            startPinch(pinch);
            QVERIFY(pinch.isPinching());
            QVERIFY(pinch.holdsFlick());
            QVERIFY(AgendaWidget::zoom() > 1.0);
            pinch.fingerUp(1);
            QVERIFY(!pinch.isPinching());
            QVERIFY(!pinch.holdsFlick());

            startPinch(pinch);
            QVERIFY(pinch.holdsFlick());
            pinch.cancel();
            QVERIFY(!pinch.holdsFlick());

            startPinch(pinch);
            QVERIFY(pinch.holdsFlick());
        } // destroyed mid-pinch
        QVERIFY(aFingerScrolls(agenda, &area));
    }

    // PZ-1: the zoom is a phone preference. A phone reads it at start; a
    // desktop never does, and keeps its 30px row.
    void theZoomIsRememberedOnAPhoneAndIgnoredOnADesktop()
    {
        const ZoomReset reset;
        {
            QSettings settings;
            settings.setValue(QStringLiteral("calendar/zoom"), 2.0);
        }
        for (const char* word : {"ios", "android"}) {
            AgendaWidget::setZoom(1.0);
            forceShell("TICKTIMER_SHELL", word);
            clearWindowPrefs();
            {
                AppCore core(QStringLiteral("phanp"));
                const std::unique_ptr<Shell> w =
                    shell::make(shell::pick(), core.port());
                QCOMPARE(AgendaWidget::zoom(), 2.0);
                QCOMPARE(AgendaWidget::slotHeight(), 88);
            }
            releaseShell("TICKTIMER_SHELL");
            clearWindowPrefs();
        }
        AgendaWidget::setZoom(1.0);
        {
            AppCore core(QStringLiteral("phanp"));
            DesktopShell w(core.port());
            QCOMPARE(AgendaWidget::zoom(), 1.0);
            QCOMPARE(AgendaWidget::slotHeight(), 30);
            QVERIFY(!w.findChild<CalendarPinch*>());
            QVERIFY(!w.findChild<HoldGesture*>());
        }
        clearWindowPrefs();
    }

    // PZ-6: zoomed in, a name too long for its block WRAPS instead of being
    // cut. The same one-hour block is painted with a one-letter name and
    // with a long one; the rows where the two pictures differ are where the
    // name's ink is.
    void zoomedInALongNameWrapsInsteadOfBeingCut()
    {
        for (const char* word : {"ios", "android"}) {
            forceShell("TICKTIMER_SHELL", word);
            const ZoomReset reset;
            {
                const QDate day(2026, 7, 2);
                const auto picture = [&](const QString& name) {
                    AppData data;
                    const QString cat =
                        data.addCategory("Work", QColor("#4C6FE0"));
                    const QString act = data.addActivity(name, cat);
                    data.addEvent(day, 10 * 60, 11 * 60, act);
                    TrackerService tracker(&data);
                    tracker.nowProvider = [] {
                        return QDateTime(QDate(2026, 7, 1), QTime(9, 30));
                    };
                    AgendaWidget agenda(&data, &tracker);
                    agenda.setDate(day);
                    agenda.resize(360, agenda.minimumHeight());
                    return agenda.grab().toImage();
                };
                const QString longName = QStringLiteral(
                    "Advanced distributed systems laboratory preparation "
                    "and review session with the whole project team");
                // First and last pixel row the long name changes.
                const auto inkSpan = [&](double zoom) {
                    AgendaWidget::setZoom(zoom);
                    const QImage shortOne = picture(QStringLiteral("A"));
                    const QImage longOne  = picture(longName);
                    int first = -1, last = -1;
                    for (int y = 0; y < shortOne.height(); ++y) {
                        for (int x = 0; x < shortOne.width(); ++x) {
                            if (shortOne.pixel(x, y) != longOne.pixel(x, y)) {
                                if (first < 0)
                                    first = y;
                                last = y;
                                break;
                            }
                        }
                    }
                    return first < 0 ? 0 : last - first + 1;
                };
                const int at10 = inkSpan(1.0);
                const int at20 = inkSpan(2.0);
                qInfo().noquote()
                    << QStringLiteral("%1 shell: a long name spans %2 rows at "
                                      "zoom 1, %3 rows at zoom 2")
                           .arg(QLatin1String(word)).arg(at10).arg(at20);
                QVERIFY(at10 > 0);
                QVERIFY2(at10 <= 22, qPrintable(QString::number(at10))); // one line
                QVERIFY2(at20 >= 30, qPrintable(QString::number(at20))); // wrapped
            }
            releaseShell("TICKTIMER_SHELL");
        }
    }

    // HT: hold the date half a second and the calendar is on today again,
    // in the SAME view. The release that follows is not a tap; a real tap
    // still changes the view.
    // PZ-4: zoom in and a block shows more of its task's description. The
    // same one-hour block is painted with and without a description. Where
    // the two pictures are the same, the description is not being drawn.
    void zoomingInShowsMoreOfATasksDescription()
    {
        for (const char* word : {"ios", "android"}) {
            forceShell("TICKTIMER_SHELL", word);
            const ZoomReset reset;
            {
                AppData data;
                const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
                const QDate day(2026, 7, 2);
                const QString task = data.addTask("Lab 4", cat, day);
                QVERIFY(!task.isEmpty());
                const QString ev = data.addTaskEvent(day, 10 * 60, 11 * 60, task);
                QVERIFY(!ev.isEmpty());
                const QString notes = QStringLiteral(
                    "Read chapter seven first. Then write the queue with two "
                    "stacks, test it with ten thousand items, measure the "
                    "time, draw the chart, and send the report to the "
                    "teacher before Friday at noon. Bring the printed copy "
                    "to the lab and ask about question three. ").repeated(5);
                // (Long on purpose: it must not run out before the block
                // does, or a taller block has nothing more to show.)
                const auto describe = [&](const QString& text) {
                    QVERIFY(data.updateTask(task, "Lab 4", text, day, QTime(),
                                            Task::Repeat::None));
                };

                TrackerService tracker(&data);
                tracker.nowProvider = [] {
                    return QDateTime(QDate(2026, 7, 1), QTime(9, 30));
                };
                AgendaWidget agenda(&data, &tracker);
                agenda.setDate(day);
                QCOMPARE(AgendaWidget::baseSlotHeight(), 44);

                // How many pixel rows of the picture the description changes.
                const auto rowsTheDescriptionDraws = [&](double zoom) {
                    AgendaWidget::setZoom(zoom);
                    agenda.resize(360, agenda.minimumHeight());
                    describe(QString());
                    const QImage bare = agenda.grab().toImage();
                    describe(notes);
                    const QImage told = agenda.grab().toImage();
                    int rows = 0;
                    for (int y = 0; y < bare.height(); ++y) {
                        for (int x = 0; x < bare.width(); ++x) {
                            if (bare.pixel(x, y) != told.pixel(x, y)) {
                                ++rows;
                                break;
                            }
                        }
                    }
                    return rows;
                };

                const int at05 = rowsTheDescriptionDraws(0.5);
                const int at10 = rowsTheDescriptionDraws(1.0);
                const int at15 = rowsTheDescriptionDraws(1.5);
                const int at20 = rowsTheDescriptionDraws(2.0);
                const int at25 = rowsTheDescriptionDraws(2.5);
                qInfo().noquote()
                    << QStringLiteral("%1 shell, 1 hour block: description "
                                      "rows at zoom 0.5/1/1.5/2/2.5 = "
                                      "%2/%3/%4/%5/%6")
                           .arg(QLatin1String(word))
                           .arg(at05).arg(at10).arg(at15).arg(at20).arg(at25);
                QCOMPARE(at05, 0); // name only
                QCOMPARE(at10, 0); // name and time
                QVERIFY(at15 > 0); // the description appears
                QVERIFY(at20 > at15); // and a taller block shows more of it
                QVERIFY(at25 > at20);

                // The "Task notes" switch still has the last word.
                agenda.setShowTaskDescriptions(false);
                QCOMPARE(rowsTheDescriptionDraws(2.5), 0);
            }
            releaseShell("TICKTIMER_SHELL");
        }
    }

    void holdingTheDateGoesBackToTodayAndKeepsTheView()
    {
        for (const char* word : {"ios", "android"}) {
            forceShell("TICKTIMER_SHELL", word);
            clearWindowPrefs();
            const ZoomReset reset;
            {
                AppCore core(QStringLiteral("phanp"));
                const std::unique_ptr<Shell> w =
                    shell::make(shell::pick(), core.port());
                w->resize(390, 800);
                w->show();
                QVERIFY(QTest::qWaitForWindowExposed(w.get()));
                auto* planner = w->findChild<PlannerPage*>();
                QVERIFY(planner);
                QVERIFY(QMetaObject::invokeMethod(planner, "setMode",
                                                  Qt::DirectConnection,
                                                  Q_ARG(int, 1)));
                auto* week = w->findChild<WeekAgendaView*>();
                QVERIFY(week && week->isVisible());
                const QDate thisMonday = week->columns().first()->date();
                for (int i = 0; i < 3; ++i)
                    QVERIFY(QMetaObject::invokeMethod(planner, "shiftPeriod",
                                                      Qt::DirectConnection,
                                                      Q_ARG(int, 1)));
                QCOMPARE(week->columns().first()->date(),
                         thisMonday.addDays(21));

                auto* label = planner->findChild<QPushButton*>(
                    QStringLiteral("viewSwitcher"));
                QVERIFY(label && label->isVisible());
                const QPoint mid = label->rect().center();

                // A press shorter than the hold changes nothing yet.
                QTest::mousePress(label, Qt::LeftButton, {}, mid);
                QTest::qWait(HoldGesture::kHoldMs / 2);
                QCOMPARE(week->columns().first()->date(),
                         thisMonday.addDays(21));
                QTRY_COMPARE(week->columns().first()->date(), thisMonday);
                QTest::mouseRelease(label, Qt::LeftButton, {}, mid);
                QTest::qWait(20);
                // Still the week, on today's week.
                QVERIFY(week->isVisible());
                QCOMPARE(week->columns().first()->date(), thisMonday);

                // A finger that slides off is not a hold.
                QVERIFY(QMetaObject::invokeMethod(planner, "shiftPeriod",
                                                  Qt::DirectConnection,
                                                  Q_ARG(int, 1)));
                QTest::mousePress(label, Qt::LeftButton, {}, mid);
                QTest::mouseMove(label, mid + QPoint(60, 0));
                QTest::qWait(HoldGesture::kHoldMs + 150);
                QCOMPARE(week->columns().first()->date(),
                         thisMonday.addDays(7));
                QTest::mouseRelease(label, Qt::LeftButton, {},
                                    QPoint(-50, -50)); // off the button
                QVERIFY(week->isVisible());

                // And a tap is still a tap: the view changes.
                QTest::mouseClick(label, Qt::LeftButton, {}, mid);
                QTRY_VERIFY(!week->isVisible());
            }
            releaseShell("TICKTIMER_SHELL");
            clearWindowPrefs();
        }
    }

    // The gate above walks a Shell built on whatever data.json the test
    // account happens to hold — which is EMPTY. So Archive and Special days
    // were measured as three "nothing here yet" labels, passed, and shipped a
    // page that clipped every row the moment it had rows ("2 activitie",
    // "GTI35" on the device). A width budget measured against an empty page
    // certifies nothing: the content IS the width.
    //
    // These two pages are the ones whose rows pair free text with more free
    // text, so they are the ones seeded here — deliberately with names longer
    // than a phone is wide, because that is the case that has to wrap rather
    // than the case that happens to fit.
    void crowdedPagesStillFitAPhoneScreen()
    {
        constexpr int kPhoneWidthPx  = 360;
        constexpr int kPhoneHeightPx = 800;

        if (QFontDatabase::families().isEmpty()) {
#ifdef Q_OS_WIN
            QFAIL("No fonts — see everyPageFitsAPhoneScreen().");
#else
            QSKIP("No fonts on this platform; set QT_QPA_FONTDIR.");
#endif
        }

        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat =
            data.addCategory("University coursework", QColor("#4C6FE0"));
        const QString act = data.addActivity("Reading set texts", cat);
        const QString task =
            data.addTask("Finish the comparative literature essay", cat);
        data.setTaskArchived(task, true);
        data.setActivityArchived(act, true);
        const QString spare = data.addCategory("Old side projects", QColor("#D9873B"));
        data.setCategoryArchived(spare, true);
        data.addSpecialDay("Grandmother's ninetieth birthday",
                           QDate(2026, 9, 17), false);

        ArchivePage archive(&data);
        SpecialDaysPage special(&data);

        QStringList over;
        const auto measure = [&](QWidget* page, const char* name) {
            page->resize(kPhoneWidthPx, kPhoneHeightPx);
            page->show();
            QVERIFY(QTest::qWaitForWindowExposed(page));
            page->resize(kPhoneWidthPx, kPhoneHeightPx);
            QTest::qWait(5);

            const int min = page->minimumSizeHint().width();
            if (min > kPhoneWidthPx)
                over << QStringLiteral("%1 asks for %2px").arg(name).arg(min);

            // Same question as the page gate: not "how wide would it like to
            // be" but "is there anything here to scroll sideways".
            for (QScrollArea* area : page->findChildren<QScrollArea*>()) {
                if (!area->isVisible())
                    continue;
                const int slack = area->horizontalScrollBar()->maximum();
                if (slack > 0)
                    over << QStringLiteral("%1 scrolls sideways by %2px")
                                .arg(name)
                                .arg(slack);
            }
        };
        measure(&archive, "ArchivePage");
        measure(&special, "SpecialDaysPage");

        QVERIFY2(over.isEmpty(),
                 qPrintable(QStringLiteral(
                     "with real content on a %1px phone: %2. The usual cause "
                     "is an unwrapped QLabel — its minimum width is its whole "
                     "text — so setWordWrap(true) on the row's labels is the "
                     "first thing to check.")
                     .arg(kPhoneWidthPx)
                     .arg(over.join(QStringLiteral(", ")))));
    }

    // CompareDialog is reachable from SharingDialog, which is reachable from
    // the profile menu, so it is part of the phone app — and it was the
    // widest surface in it: two agendas side by side plus a 250dp fixed
    // stats column plus 48dp of margin, on a 360dp screen. Nothing measured
    // it, because building one needs a peer snapshot and every other width
    // test builds its surfaces from a bare AppData.
    //
    // A peer blob is cheap to fake: JsonStore's own serialisation of a second
    // AppData IS the wire format, so this asks the app to compare a day
    // against a real second day rather than an empty one — an empty peer
    // would prove nothing, the same way an empty Archive proved nothing.
    void theCompareScreenFitsAPhoneScreen()
    {
        constexpr int kPhoneWidthPx = 360;

        if (QFontDatabase::families().isEmpty()) {
#ifdef Q_OS_WIN
            QFAIL("No fonts — see everyPageFitsAPhoneScreen().");
#else
            QSKIP("No fonts on this platform; set QT_QPA_FONTDIR.");
#endif
        }

        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        const QDate day = QDate::currentDate();

        AppData mine;
        const QString myCat = mine.addCategory("School", QColor("#4C6FE0"));
        const QString myAct = mine.addActivity("Study", myCat);
        mine.addEvent(day, 9 * 60, 10 * 60, myAct);
        TrackerService tracker(&mine);

        AppData theirs;
        const QString theirCat = theirs.addCategory("Work", QColor("#D9873B"));
        const QString theirAct = theirs.addActivity("Standup", theirCat);
        theirs.addEvent(day, 9 * 60 + 30, 10 * 60 + 30, theirAct);

        CompareDialog compare(&mine, &tracker, QStringLiteral("Phan"),
                              QStringLiteral("Alex"),
                              JsonStore::toJsonObject(theirs));
        compare.resize(kPhoneWidthPx, 720);
        compare.show();
        QVERIFY(QTest::qWaitForWindowExposed(&compare));
        compare.resize(kPhoneWidthPx, 720);
        QTest::qWait(5);

        QStringList over;
        const int min = compare.minimumSizeHint().width();
        if (min > kPhoneWidthPx)
            over << QStringLiteral("asks for %1px").arg(min);
        for (QScrollArea* area : compare.findChildren<QScrollArea*>()) {
            if (!area->isVisible())
                continue;
            const int slack = area->horizontalScrollBar()->maximum();
            if (slack > 0)
                over << QStringLiteral("scrolls sideways by %1px").arg(slack);
        }
        QVERIFY2(over.isEmpty(),
                 qPrintable(QStringLiteral(
                     "the compare screen on a %1px phone: %2. The levers are "
                     "the stats column (250px fixed on a desktop, stacked "
                     "underneath on a phone) and the outer margins.")
                     .arg(kPhoneWidthPx)
                     .arg(over.join(QStringLiteral(", ")))));
    }

    // The task detail form has TWO containers — a docked drawer beside the
    // page, and a modal — and on a phone the drawer collapses to its 200dp
    // floor (kWidth 440 capped by "the window minus kKeepClear 220", which
    // on 360 is 140, floored at 200). A full form does not go in 200dp, so
    // a compact device is routed to the modal, which the dialog fitter
    // gives the whole screen.
    //
    // Pinned here rather than left to a screenshot because the routing is
    // invisible: both paths open a working form, and only the width says
    // which one you got.
    void thePhoneGetsTheTaskModalNotTheDrawer()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString task = data.addTask("Lab 4", cat);

        QWidget host;
        auto* panel = new TaskDetailPanel(&data, &host);
        host.resize(360, 800);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));

        // The DECISION, not the outcome, and that is the only version of
        // this test that can exist: the modal fallback runs its own event
        // loop, so calling runTaskDetail here would block until something
        // closed a dialog nothing is going to close. (The first draft did
        // exactly that and hung the suite for five minutes.) So the routing
        // is a public function and this asks it directly.
        QVERIFY(panel); // the drawer exists, as Shell builds one
        QVERIFY2(dockedTaskPanelFor(&host) == nullptr,
                 "a phone was routed to the 200dp docked drawer; "
                 "dockedTaskPanelFor() in TaskDetailDialog.cpp is the one "
                 "place that decides this");

        // ...and the other half of the same rule, or the assertion above
        // would also pass if the function simply always said nullptr and
        // every desktop lost its drawer.
        releaseShell("TICKTIMER_COMPACT");
        QVERIFY2(dockedTaskPanelFor(&host) == panel,
                 "a desktop lost its docked drawer");
        forceShell("TICKTIMER_COMPACT", "1"); // CompactMode's dtor still runs
    }

    // The week view is the one surface where the phone budget is not a
    // question of padding: seven day columns plus an hour axis have to share
    // 360dp however tidy each one is. It is reachable from the planner's view
    // switcher, so it is part of the phone app whether or not it was designed
    // for one, and nothing was measuring it — everyPageFitsAPhoneScreen sees
    // PlannerPage in DAY mode only.
    void theWeekViewFitsAPhoneScreen()
    {
        constexpr int kPhoneWidthPx = 360;

        if (QFontDatabase::families().isEmpty()) {
#ifdef Q_OS_WIN
            QFAIL("No fonts — see everyPageFitsAPhoneScreen().");
#else
            QSKIP("No fonts on this platform; set QT_QPA_FONTDIR.");
#endif
        }

        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        data.addEvent(QDate::currentDate(), 9 * 60, 10 * 60, act);
        TrackerService tracker(&data);

        WeekAgendaView week(&data, &tracker);
        week.resize(kPhoneWidthPx, 700);
        week.show();
        QVERIFY(QTest::qWaitForWindowExposed(&week));
        week.resize(kPhoneWidthPx, 700);
        QTest::qWait(5);

        // Fitting is the easy half and it already passed: a day column has
        // no minimum worth the name, so seven of them "fit" 360dp by each
        // becoming a sliver. The question worth gating is whether a column
        // is still something a thumb can hit and an eye can read.
        //
        // 40dp, not Material's 48: a day column is a CANVAS, the same
        // argument the agenda's slot height makes for its half-hour rows.
        // Blocks inside it are targets; the column is the surface they are
        // drawn on. WCAG's 24dp floor is the hard rule and 40 clears it
        // comfortably while leaving the axis its labels.
        QStringList thin;
        for (const AgendaWidget* col : week.findChildren<AgendaWidget*>())
            if (col->width() < 40)
                thin << QString::number(col->width());
        QVERIFY2(thin.isEmpty(),
                 qPrintable(QStringLiteral(
                     "day columns are %1dp wide on a %2dp phone — the axis "
                     "(AgendaWidget::gutterWidth()) is the lever, it takes "
                     "its width off the top before the seven columns share "
                     "what is left.")
                     .arg(thin.join(QStringLiteral(", ")))
                     .arg(kPhoneWidthPx)));

        const int min = week.minimumSizeHint().width();
        QVERIFY2(min <= kPhoneWidthPx,
                 qPrintable(QStringLiteral(
                     "the week view needs %1px on a %2px phone. Seven columns "
                     "plus the hour axis is the whole budget, so the lever is "
                     "the axis (AgendaWidget::gutterWidth()) and the day "
                     "header text, not padding.")
                     .arg(min).arg(kPhoneWidthPx)));
    }

    // A DIALOG IS ITS OWN TOP-LEVEL WINDOW with its own minimum, so
    // everyPageFitsAPhoneScreen() — which measures Shell — says nothing
    // about any of these. That gap was not theoretical: with every page under
    // budget, the phone still clipped the quick-capture bar, the "what are you
    // doing?" picker and the login screen, because each is a separate surface
    // nothing was measuring.
    void dialogsFitAPhoneScreen()
    {
        constexpr int kPhoneWidthPx = 360;

        if (QFontDatabase::families().isEmpty()) {
#ifdef Q_OS_WIN
            QFAIL("No fonts — see everyPageFitsAPhoneScreen().");
#else
            QSKIP("No fonts on this platform; set QT_QPA_FONTDIR.");
#endif
        }

        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        data.addActivity("Study", cat);

        LoginDialog login(QStringLiteral("http://localhost:8080"));
        QuickCaptureOverlay capture(&data);
        PickActivityDialog pick(&data, QDate(2026, 7, 15), 2);

        // v30.7 — four dialogs were never in this list and all four were over
        // budget: EventDialog and SharingDialog asked for 420px, SyncDialog
        // and TaskDetailDialog for 380px, against a 360px phone. A dialog is
        // not covered by "every PAGE fits a phone screen" — it is its own
        // top-level window with its own minimum, and nothing was measuring
        // it. That is exactly the gap TROUBLESHOOTING predicted and left
        // open after v30.5.1.
        //
        // NOT MEASURED HERE, and said out loud rather than left to look like
        // coverage: SharingDialog and SyncDialog. Both had their minimums
        // fixed in the same change, but constructing them needs a
        // SyncService and a SyncClient, i.e. a socket, which does not belong
        // in this suite. Two of six remain unpinned; the day either grows a
        // cheap constructor it should join this list.
        TrackerService widthTracker(&data);
        const QString widthAct = data.activities().first().id;
        const QString widthEv =
            data.addEvent(QDate(2026, 7, 15), 9 * 60, 10 * 60, widthAct);
        EventDialog eventDlg(&data, &widthTracker, widthEv);
        BlockSheet blockSheet(&data, &widthTracker, widthEv);
        blockSheet.setOffersMove(true); // three buttons in the row, not two
        BlockMoreScreen blockMore(&data, &widthTracker, widthEv);
        TaskDetailDialog taskDlg(QStringLiteral("Lab 4"), QString(),
                                 QDate(2026, 7, 20), QTime(), Task::Repeat::None,
                                 Task::Priority::Medium, 0, false);

        // v30.8 — SettingsDialog joins the list, and it is the widest thing
        // in the app: a 168px nav column, 20px of spacing and 40px of margin
        // left 132dp of a 360dp phone for the settings themselves. It was
        // never measured here because it FITS — its scroll area absorbs the
        // overflow and pans sideways, which is the same hole ArchivePage fell
        // through. The shown-and-scrolled check below is the one that sees it.
        SettingsDialog settingsDlg;

        // v31 — the two new dialogs join the list IN THE SAME DROP that adds
        // them, which is the whole point of the comment above: four dialogs
        // were once missing from here and all four were over budget. A gate
        // that has to be remembered later is a gate that catches the next
        // one late.
        //
        // ActivityDetailDialog is seeded WITH a schedule, deliberately. An
        // empty one draws "Not on the calendar yet." and measures nothing —
        // the same trap ArchivePage fell through for three versions, where
        // an empty fixture certified a page that clipped the moment it held
        // real content. The seeded row draws the widest thing this dialog
        // can contain: a full recur::summary line.
        ActivityDetailDialog activityDlg(QStringLiteral("act-1"),
                                         QStringLiteral("GTI350 Laboratoire"),
                                         QStringLiteral("Room A-1234"));
        Schedule widthSched;
        widthSched.startDate       = QDate(2026, 8, 25);
        widthSched.endDate         = QDate(2026, 12, 15);
        widthSched.startMinutes    = 13 * 60 + 30;
        widthSched.endMinutes      = 17 * 60;
        widthSched.repeat          = Task::Repeat::Weekly;
        widthSched.reminderMinutes = 15;
        activityDlg.seedSchedules({widthSched});

        // Seeded with the SAME rule, so the reminder combo carries its
        // longest item and both date fields their longest rendering.
        ScheduleEditDialog scheduleDlg(widthSched);

        const QVector<QPair<QString, QWidget*>> surfaces = {
            {QStringLiteral("LoginDialog"), &login},
            {QStringLiteral("QuickCaptureOverlay"), &capture},
            {QStringLiteral("PickActivityDialog"), &pick},
            {QStringLiteral("EventDialog"), &eventDlg},
            {QStringLiteral("BlockSheet"), &blockSheet},
            {QStringLiteral("BlockMoreScreen"), &blockMore},
            {QStringLiteral("TaskDetailDialog"), &taskDlg},
            {QStringLiteral("SettingsDialog"), &settingsDlg},
            {QStringLiteral("ActivityDetailDialog"), &activityDlg},
            {QStringLiteral("ScheduleEditDialog"), &scheduleDlg},
        };

        // WHEN THIS FAILS IT NAMES THE CULPRIT (v30.7). "EventDialog is
        // 402px" tells you there is a problem; it does not tell you which of
        // forty widgets caused it, and the v30.5 minimum-width hunt burned a
        // session on exactly that question before the layout probe was built
        // (android addendum §3.32 — "diagnosis became a command"). A budget
        // test that only reports the total makes the same hunt necessary
        // every time it trips, so this one reports the widest offenders too.
        //
        // Both widgets AND layouts, because they fail differently: one
        // unwrapped label is a wide WIDGET, while four buttons of 100px in a
        // row is a wide LAYOUT made of perfectly reasonable children.
        const auto blame = [](QWidget* surface) {
            QVector<QPair<int, QString>> rows;
            for (QWidget* child : surface->findChildren<QWidget*>()) {
                const int w = child->minimumSizeHint().width();
                if (w > 0)
                    rows.append({w, QStringLiteral("%1/%2")
                                        .arg(QLatin1String(
                                                 child->metaObject()->className()),
                                             child->objectName().isEmpty()
                                                 ? child->property("text")
                                                       .toString()
                                                       .left(14)
                                                 : child->objectName())});
            }
            for (QLayout* l : surface->findChildren<QLayout*>()) {
                const int w = l->minimumSize().width();
                if (w > 0)
                    rows.append({w, QStringLiteral("layout:%1").arg(
                                        QLatin1String(l->metaObject()->className()))});
            }
            std::sort(rows.begin(), rows.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first; });
            QStringList out;
            for (int i = 0; i < qMin(6, int(rows.size())); ++i)
                out << QStringLiteral("%1=%2").arg(rows[i].second).arg(rows[i].first);
            return out.join(QStringLiteral(" "));
        };

        QStringList over;
        QStringList all;
        for (const auto& s : surfaces) {
            const int min = s.second->minimumSizeHint().width();
            all << QStringLiteral("%1=%2").arg(s.first).arg(min);
            if (min > kPhoneWidthPx)
                over << QStringLiteral("%1 (%2px) widest: [%3]")
                            .arg(s.first)
                            .arg(min)
                            .arg(blame(s.second));
        }

        // A minimum a dialog can HONOUR is not the same as content that
        // FITS. Every surface above is asked the second question too: show
        // it at phone size and ask each scroll area whether it has anything
        // to scroll sideways. Answering yes is never right on a phone — it
        // hides the overflow instead of resolving it, which is exactly how
        // Settings and Archive stayed broken while passing this test.
        for (const auto& s : surfaces) {
            s.second->resize(kPhoneWidthPx, 720);
            s.second->show();
            QVERIFY(QTest::qWaitForWindowExposed(s.second));
            s.second->resize(kPhoneWidthPx, 720);
            QTest::qWait(5);
            for (QScrollArea* area : s.second->findChildren<QScrollArea*>()) {
                if (!area->isVisible())
                    continue;
                const int slack = area->horizontalScrollBar()->maximum();
                if (slack > 0)
                    over << QStringLiteral("%1 scrolls sideways by %2px "
                                           "widest: [%3]")
                                .arg(s.first)
                                .arg(slack)
                                .arg(blame(area));
            }
            s.second->hide();
        }

        QVERIFY2(over.isEmpty(),
                 qPrintable(QStringLiteral(
                     "dialogs over the %1px phone budget: %2  |  all: %3")
                     .arg(kPhoneWidthPx)
                     .arg(over.join(QStringLiteral("  ")))
                     .arg(all.join(QStringLiteral(" ")))));

        // Fitting inside the screen is necessary but not sufficient: the
        // LOGIN dialog's minimum was only 234px and it was still reported as
        // "not sized to the screen", because a dialog that merely FITS is a
        // small floating panel adrift on a phone. installCompactDialogFitter()
        // gives it the screen instead, and this is that mechanism under test —
        // the login screen itself cannot be reached from a signed-in device.
        responsive::installCompactDialogFitter(qApp);
        LoginDialog fitted(QStringLiteral("http://localhost:8080"));
        fitted.show();
        QVERIFY(QTest::qWaitForWindowExposed(&fitted));
        // The fit is QUEUED (it has to run after the dialog is polished, or
        // stylesheet padding is missing from every size hint), so let the loop
        // turn before measuring. qWaitForWindowExposed happens to spin it too,
        // but relying on that would make this test pass by luck.
        QTest::qWait(1);
        const QRect room = QGuiApplication::primaryScreen()->availableGeometry();
        QCOMPARE(fitted.size(), room.size());

        // 31.2.1 — a dialog that IS the screen has no title bar. On
        // WebAssembly Qt draws one with a close button, and closing the login
        // gate ended the app. Asked of the QWindow, because that is where the
        // fitter sets it (see fitToRoom for why not on the widget).
        QVERIFY(fitted.windowHandle());
        QVERIFY2(fitted.windowHandle()->flags().testFlag(Qt::FramelessWindowHint),
                 "a full-screen dialog on a phone still has a title bar");

        // 31.2.1 — and the fit FOLLOWS the room. The iPhone keyboard shrinks
        // the screen under a dialog that is already open; fitted once at
        // show, the login kept its lower half under the keys. The rect rides
        // on the signal, so the test can hand over a room the offscreen
        // screen will never report — then give the real one back.
        QScreen* phone = QGuiApplication::primaryScreen();
        const QRect withKeyboard(room.x(), room.y(), room.width(),
                                 room.height() * 2 / 3);
        emit phone->availableGeometryChanged(withKeyboard);
        QCOMPARE(fitted.size(), withKeyboard.size());
        emit phone->availableGeometryChanged(room);
        QCOMPARE(fitted.size(), room.size());
        fitted.close();

        // ...and the OTHER answer. A dialog that sits over content the
        // user is still reading does not take the screen. Since UI_SPEC C33
        // the plan pop-up says "bottom": full width, as tall as its content
        // and never more than nine tenths of the room, on the bottom edge.
        //
        // The pairing is the point: these assertions and the login's above
        // are why the fit is DECLARED and not measured. LoginDialog's
        // minimum is 234px, so a "shrink to content" rule would hand it the
        // floating panel that full-screen fitting was introduced to cure.
        const QString cat2 = data.addCategory("Sport", QColor("#2F7E6E"));
        data.addActivity("Gym", cat2);
        PickActivityDialog sheet(&data, QDate(2026, 7, 15), 2);
        sheet.setOffersReserved(true);
        sheet.show();
        QVERIFY(QTest::qWaitForWindowExposed(&sheet));
        QTest::qWait(1);
        QCOMPARE(sheet.width(), room.width());
        QCOMPARE(sheet.geometry().bottom(), room.bottom());
        QVERIFY2(sheet.height() <= room.height() * 9 / 10,
                 "a bottom sheet took more than nine tenths of the screen");
        QVERIFY2(sheet.height() <= sheet.sizeHint().height(),
                 "a bottom sheet is taller than its content");

        // It FOLLOWS its content: the Reserved side has a different height,
        // and the sheet stays on the bottom edge with it.
        const int blockHeight = sheet.height();
        sheet.showSide(true);
        QTest::qWait(20);
        QCOMPARE(sheet.geometry().bottom(), room.bottom());
        QVERIFY(sheet.height() <= room.height() * 9 / 10);
        QVERIFY2(sheet.height() != blockHeight
                     || sheet.height() == room.height() * 9 / 10,
                 "the sheet kept its first height when its content changed");
        // C46: one button on a phone. No Cancel.
        for (QPushButton* b : sheet.findChildren<QPushButton*>())
            QVERIFY(!b->property("pickCancel").toBool());
        sheet.close();
    }

    // UI_SPEC C47 - while a search is typed, its matches are above the
    // keyboard, not only the field.
    // A40: a window opened while Android's keyboard closes aborts the app. The
    // abort needs the device; what is pinned here is the wait.
    void allWaitsForTheKeyboardToClose()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;
        responsive::installCompactFocusKeeper(qApp);
        AppData data;
        data.addActivity("Reading", data.addCategory("School", QColor("#4C6FE0")));
        QDialog owner;
        owner.show();
        const auto open = [&]() {
            return choices::openScreen(&owner, &data, "All", choices::Kinds::All,
                                       [](const QString&, bool) {});
        };
        // Offscreen has no keyboard: this is its signal saying "just closed".
        emit QGuiApplication::inputMethod()->visibleChanged();
        QDialog* screen = open();
        QVERIFY2(!screen->isVisible(), "opened while the keyboard was closing");
        QCOMPARE(open(), screen); // an impatient second tap
        QTRY_VERIFY_WITH_TIMEOUT(screen->isVisible(), 2000);
        screen->close();
        QTRY_VERIFY(owner.findChildren<QDialog*>("pickAllScreen").isEmpty());
        QVERIFY2(open()->isVisible(), "no keyboard, so no wait");
    }

    // A42: a form that does not scroll slides, or its low fields are typed
    // into behind the keyboard.
    void aFormTallerThanTheRoomSlidesUpToTheFieldBeingTyped()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;
        responsive::installCompactDialogFitter(qApp);
        responsive::installCompactFocusKeeper(qApp);
        QScreen* phone = QGuiApplication::primaryScreen();
        struct RoomBack {
            QScreen* s; QRect r;
            ~RoomBack() { emit s->availableGeometryChanged(r); }
        } roomBack{phone, phone->availableGeometry()};

        QDialog form;
        QVBoxLayout column(&form);
        QLineEdit first, last;
        column.addWidget(&first);
        column.addSpacing(560);
        column.addWidget(&last);
        form.show();
        form.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&form));
        const QRect whole(0, 30, 360, 776), above(0, 30, 360, 430);
        emit phone->availableGeometryChanged(whole);
        QTest::qWait(20);
        QCOMPARE(form.y(), whole.top());

        last.setFocus();
        emit phone->availableGeometryChanged(above); // the keyboard
        QTest::qWait(20);
        const int bottom = last.mapToGlobal(QPoint(0, last.height())).y();
        QVERIFY2(bottom <= above.bottom() && bottom > above.top(),
                 qPrintable(QString::number(bottom)));

        first.setFocus(); // the keyboard stays, the form comes back down
        QTest::qWait(20);
        QCOMPARE(form.y(), above.top());

        last.setFocus();
        QTest::qWait(20);
        emit phone->availableGeometryChanged(whole); // the keyboard is gone
        QTest::qWait(20);
        QCOMPARE(form.y(), whole.top());
    }

    // A41: a list opens inside its own press, so the press is what waits.
    void aListWaitsForTheKeyboardAndASecondTapOpensNothingMore()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;
        responsive::installCompactFocusKeeper(qApp);

        QWidget page;
        QVBoxLayout column(&page);
        QComboBox combo;
        combo.addItems({"Low", "High"});
        QDateEdit date;
        date.setCalendarPopup(true);
        column.addWidget(&combo);
        column.addWidget(&date);
        page.resize(300, 160);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));

        emit QGuiApplication::inputMethod()->visibleChanged(); // just closed
        QTest::mouseClick(&combo, Qt::LeftButton);
        QVERIFY2(!combo.view()->isVisible(), "opened while the keyboard closed");
        QTest::mouseClick(&combo, Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(combo.view()->isVisible(), 2000);
        combo.hidePopup();

        const QPoint arrow(date.width() - 6, date.height() / 2);
        emit QGuiApplication::inputMethod()->visibleChanged();
        QTest::mouseClick(&date, Qt::LeftButton, {}, arrow);
        QVERIFY(!QApplication::activePopupWidget());
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::activePopupWidget(), 2000);
        QApplication::activePopupWidget()->close();

        // Two taps on a button that opens a dialog: one dialog.
        emit QGuiApplication::inputMethod()->visibleChanged();
        for (int i = 0; i < 2; ++i) {
            auto* dialog = new QDialog(&page);
            dialog->setObjectName("twice");
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            responsive::openAfterKeyboard(dialog);
            QVERIFY(!dialog->isVisible());
        }
        QTRY_COMPARE_WITH_TIMEOUT(page.findChildren<QDialog*>("twice").size(), 1,
                                  2000);
        auto* only = page.findChild<QDialog*>("twice");
        QTRY_VERIFY_WITH_TIMEOUT(only->isVisible(), 2000);
        only->close();

        // A desktop never waits (C67).
        releaseShell("TICKTIMER_COMPACT");
        emit QGuiApplication::inputMethod()->visibleChanged();
        QTest::mouseClick(&combo, Qt::LeftButton);
        QVERIFY(combo.view()->isVisible());
        combo.hidePopup();
        QTest::qWait(300); // the next test starts with the keyboard settled
    }

    // A41: no suggestions window while typing, so no field to type in.
    void onThePhoneLinkATaskOpensTheListOfTasks()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString task = data.addTask("Read chapter 3", cat, QDate());
        const QDate day(2026, 7, 13);
        ReservedTime r;
        r.title        = "Work shift";
        r.startDate    = day;
        r.startMinutes = 480;
        r.endMinutes   = 960;
        const QString rid = data.addReservedTime(r);
        QVERIFY(!rid.isEmpty());

        ReservedSheet sheet(&data, rid, day, 480);
        sheet.show();
        QVERIFY(!sheet.findChild<QLineEdit*>("reservedLinkBox"));
        auto* link = sheet.findChild<QPushButton*>("reservedLinkBtn");
        QVERIFY(link);
        link->click();
        auto* list = sheet.findChild<ChoiceList*>("pickAllList");
        QVERIFY(list);
        emit list->chosen(task, true);
        QCOMPARE(data.reservedTimeById(rid)->taskLinks.size(), 1);
    }

    void typingInThePlanSheetKeepsTheMatchesAboveTheKeyboard()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;
        responsive::installCompactDialogFitter(qApp);
        responsive::installCompactFocusKeeper(qApp);

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        for (int i = 0; i < 12; ++i)
            data.addActivity(QStringLiteral("Course number %1").arg(i), cat);

        struct PhoneSheet { // the phone's sizes: 48 high fields and buttons
            QString was = qApp->styleSheet();
            PhoneSheet() { qApp->setStyleSheet(theme::appStyleSheet(true)); }
            ~PhoneSheet() { qApp->setStyleSheet(was); }
        } phoneSheet;

        // The keyboard is a smaller room, as Android and the web page say it.
        // Offscreen has no keyboard, so the test says it.
        QScreen* phone = QGuiApplication::primaryScreen();
        const QRect real = phone->availableGeometry();
        struct RoomBack {
            QScreen* s; QRect r;
            ~RoomBack() { emit s->availableGeometryChanged(r); }
        } roomBack{phone, real};

        PickActivityDialog pick(&data, QDate(2026, 7, 15), 2);
        pick.setOffersReserved(true);
        pick.show();
        pick.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&pick));
        QTest::qWait(20);
        emit phone->availableGeometryChanged(QRect(0, 0, 360, 776));
        QTest::qWait(20);

        auto* scroll =
            pick.findChild<QScrollArea*>(QStringLiteral("pickScroll"));
        auto* strip = pick.findChild<QWidget*>(QStringLiteral("pickChips"));
        QLineEdit* field = nullptr;
        for (QLineEdit* e : pick.findChildren<QLineEdit*>())
            if (e->parentWidget() == strip->parentWidget())
                field = e;
        QVERIFY(scroll && strip && field);
        field->setFocus();
        QVERIFY(field->hasFocus());

        // How much of it is inside the part of the sheet that shows.
        const auto seen = [scroll](QWidget* w) {
            const QRect in(w->mapTo(scroll->viewport(), QPoint(0, 0)),
                           w->size());
            return in.intersected(scroll->viewport()->rect()).height();
        };
        const auto where = [&]() {
            return QStringLiteral("view %1, field %2 of %3, chips %4 of %5")
                .arg(scroll->viewport()->height())
                .arg(seen(field)).arg(field->height())
                .arg(seen(strip)).arg(strip->height());
        };

        // The keyboard comes: the Galaxy's, about 45% of the screen.
        emit phone->availableGeometryChanged(QRect(0, 0, 360, 430));
        QTest::qWait(20);
        QVERIFY2(seen(field) == field->height()
                     && seen(strip) == strip->height(), qPrintable(where()));

        // One match is one line; two lines of matches are still in view.
        QTest::keyClicks(field, QStringLiteral("number 11"));
        emit phone->availableGeometryChanged(QRect(0, 0, 360, 430));
        QTest::qWait(20);
        QCOMPARE(strip->height(), 44);
        field->clear();
        QTest::keyClicks(field, QStringLiteral("number"));
        emit phone->availableGeometryChanged(QRect(0, 0, 360, 430));
        QTest::qWait(20);
        QCOMPARE(strip->height(), 96);
        QVERIFY2(seen(field) == field->height()
                     && seen(strip) == strip->height(), qPrintable(where()));

        // A smaller room than both: the field stays, and a line of matches.
        emit phone->availableGeometryChanged(QRect(0, 0, 360, 330));
        QTest::qWait(20);
        QVERIFY2(seen(field) == field->height() && seen(strip) >= 44,
                 qPrintable(where()));

        // The full list's own screen: rows above the keyboard too.
        pick.close();
        QDialog* all = choices::openScreen(nullptr, &data,
                                           QStringLiteral("All"),
                                           choices::Kinds::All, {});
        QVERIFY(QTest::qWaitForWindowExposed(all));
        emit phone->availableGeometryChanged(QRect(0, 0, 360, 430));
        QTest::qWait(20);
        auto* list = all->findChild<QListWidget*>(QStringLiteral("pickAllList"));
        QVERIFY2(all->height() == 430 && list->height() >= 4 * 56,
                 qPrintable(QStringLiteral("screen %1, list %2")
                                .arg(all->height()).arg(list->height())));
        all->close();
    }

    // UI_SPEC C41, C42, C49 - the phone's plan sheet offers chips, a tap
    // selects, and Plan it plans.
    void thePhonePickerOffersChipsAndATapSelectsWithoutPlanning()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        QStringList activities;
        for (int i = 0; i < 8; ++i)
            activities << data.addActivity(QStringLiteral("Course %1").arg(i),
                                           cat);
        const QString essay =
            data.addTask("Write the essay", cat, QDate(2026, 7, 20));
        // Seven of them were planned, on seven past days.
        const QDate today = QDate::currentDate();
        for (int i = 0; i < 7; ++i)
            QVERIFY(!data.addEvent(today.addDays(-i - 1), 9 * 60, 10 * 60,
                                   activities[i]).isEmpty());

        // The chips that have a place, left to right and top to bottom.
        // A discarded chip is hidden before it is deleted, and a chip that
        // did not fit is hidden too, so "not hidden" is "on the sheet".
        const auto chipsOf = [](PickActivityDialog& pick) {
            auto* strip = pick.findChild<QWidget*>(QStringLiteral("pickChips"));
            QVector<QPushButton*> out;
            if (strip)
                for (QPushButton* b : strip->findChildren<QPushButton*>())
                    if (!b->isHidden())
                        out << b;
            std::sort(out.begin(), out.end(),
                      [](QPushButton* a, QPushButton* b) {
                          return a->y() != b->y() ? a->y() < b->y()
                                                  : a->x() < b->x();
                      });
            return out;
        };
        const auto names = [&](PickActivityDialog& pick) {
            QStringList out;
            for (QPushButton* b : chipsOf(pick))
                out << b->property("chipText").toString();
            return out;
        };
        const auto planButton = [](PickActivityDialog& pick) {
            return pick.findChild<QPushButton*>(
                QStringLiteral("pickPlanAdHoc"));
        };

        PickActivityDialog pick(&data, today, 2);
        pick.resize(360, 640);
        pick.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pick));
        QTest::qWait(20);
        // The list is gone from the sheet (C41).
        QVERIFY(!pick.findChild<QListWidget*>());

        // The most recent first, "All" last, on two lines at most (C41).
        QStringList shown = names(pick);
        QVERIFY2(shown.size() >= 3, qPrintable(shown.join(QLatin1Char('|'))));
        QVERIFY(shown.size() <= 7);
        QCOMPARE(shown.first(), QStringLiteral("Course 0"));
        QCOMPARE(shown.at(1), QStringLiteral("Course 1"));
        QCOMPARE(shown.last(), QStringLiteral("All"));
        auto* strip = pick.findChild<QWidget*>(QStringLiteral("pickChips"));
        QVERIFY(strip->height() <= 2 * 44 + 8);
        for (QPushButton* chip : chipsOf(pick)) {
            QCOMPARE(chip->height(), 44); // C42
            QVERIFY(chip->geometry().right() < strip->width());
            QVERIFY(!chip->text().contains(QChar(0x2610))); // C49
        }

        // A tap SELECTS. Nothing is planned and the sheet stays (C41).
        QVERIFY(!planButton(pick)->isEnabled());
        QPushButton* first = chipsOf(pick).first();
        QTest::mouseClick(first, Qt::LeftButton);
        QVERIFY(first->isChecked());
        QCOMPARE(pick.selectedId(), activities[0]);
        QCOMPARE(pick.chosenKind(), PickActivityDialog::Kind::None);
        QVERIFY(pick.isVisible());
        QVERIFY(planButton(pick)->isEnabled());
        // Another chip takes the selection; there is only ever one.
        QPushButton* second = chipsOf(pick).at(1);
        QTest::mouseClick(second, Qt::LeftButton);
        QVERIFY(second->isChecked());
        QVERIFY(!first->isChecked());
        QCOMPARE(pick.selectedId(), activities[1]);
        // A second tap takes it back, and Plan it has nothing to plan.
        QTest::mouseClick(second, Qt::LeftButton);
        QVERIFY(!second->isChecked());
        QVERIFY(pick.selectedId().isEmpty());
        QVERIFY(!planButton(pick)->isEnabled());

        // Typing searches every activity and every open task: the chips
        // become the matches, and a task says so in words (C42).
        auto* field = pick.findChild<QLineEdit*>();
        QVERIFY(field);
        field->setText(QStringLiteral("essay"));
        shown = names(pick);
        QCOMPARE(shown, (QStringList{QStringLiteral("Write the essay (task)"),
                                     QStringLiteral("All")}));
        field->setText(QStringLiteral("course 7")); // never planned, found
        QCOMPARE(names(pick).first(), QStringLiteral("Course 7"));
        // Nothing by that name: the last chip stands alone and says what
        // it is.
        field->setText(QStringLiteral("zzz"));
        QCOMPARE(names(pick),
                 QStringList{QStringLiteral("All activities and tasks")});
        field->clear();
        QCOMPARE(names(pick).first(), QStringLiteral("Course 0"));

        // A selected chip stays first while the person types.
        QTest::mouseClick(chipsOf(pick).at(1), Qt::LeftButton);
        QCOMPARE(pick.selectedId(), activities[1]);
        field->setText(QStringLiteral("essay"));
        shown = names(pick);
        QCOMPARE(shown.first(), QStringLiteral("Course 1"));
        QVERIFY(chipsOf(pick).first()->isChecked());
        QVERIFY(shown.contains(QStringLiteral("Write the essay (task)")));
        field->clear();

        // Plan it plans the selected chip, and only then (C41).
        QVERIFY(pick.isVisible());
        QTest::mouseClick(planButton(pick), Qt::LeftButton);
        QCOMPARE(pick.chosenKind(), PickActivityDialog::Kind::Activity);
        QCOMPARE(pick.chosenActivityId(), activities[1]);
        QCOMPARE(pick.result(), int(QDialog::Accepted));

        // With no chip selected, Plan it still plans what is typed.
        PickActivityDialog typed(&data, today, 2);
        typed.findChild<QLineEdit*>()->setText(QStringLiteral("Dentist"));
        QTest::mouseClick(planButton(typed), Qt::LeftButton);
        QCOMPARE(typed.chosenKind(), PickActivityDialog::Kind::AdHoc);

        // A planner with nothing planned has nothing to suggest: one chip.
        AppData fresh;
        const QString c2 = fresh.addCategory("Home", QColor("#2F7E6E"));
        fresh.addActivity("Cook", c2);
        PickActivityDialog firstDay(&fresh, today, 2);
        firstDay.resize(360, 640);
        firstDay.show();
        QVERIFY(QTest::qWaitForWindowExposed(&firstDay));
        QTest::qWait(20);
        QCOMPARE(names(firstDay),
                 QStringList{QStringLiteral("All activities and tasks")});
    }

    // UI_SPEC C42 - "All" opens the full list as a screen of its own. A row
    // tapped there comes back to the sheet as the first chip, selected.
    void theAllChipOpensTheFullListAndARowComesBackSelected()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        QStringList activities;
        for (int i = 0; i < 8; ++i)
            activities << data.addActivity(QStringLiteral("Course %1").arg(i),
                                           cat);
        const QString essay =
            data.addTask("Write the essay", cat, QDate(2026, 7, 20));
        const QDate today = QDate::currentDate();
        QVERIFY(!data.addEvent(today.addDays(-1), 9 * 60, 10 * 60,
                               activities[0]).isEmpty());

        PickActivityDialog pick(&data, today, 2);
        pick.resize(360, 640);
        pick.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pick));
        QTest::qWait(20);

        const auto allChip = [&]() -> QPushButton* {
            for (QPushButton* b : pick.findChildren<QPushButton*>())
                if (b->property("pickChipAll").toBool() && !b->isHidden())
                    return b;
            return nullptr;
        };
        const auto screenOf = [&]() {
            return pick.findChild<QDialog*>(QStringLiteral("pickAllScreen"));
        };
        QVERIFY(allChip());
        QVERIFY(!screenOf());
        QTest::mouseClick(allChip(), Qt::LeftButton);
        QDialog* screen = screenOf();
        QVERIFY(screen);
        QVERIFY(QTest::qWaitForWindowExposed(screen));
        // The sheet is still there underneath, and nothing is planned.
        QVERIFY(pick.isVisible());
        QCOMPARE(pick.chosenKind(), PickActivityDialog::Kind::None);
        // It fits a phone: 360 wide is enough for it.
        QVERIFY2(screen->minimumSizeHint().width() <= 360,
                 qPrintable(QString::number(
                     screen->minimumSizeHint().width())));
        // C47: opening it does not put the cursor in the search field.
        auto* search =
            screen->findChild<QLineEdit*>(QStringLiteral("pickAllSearch"));
        QVERIFY(search);
        QVERIFY(!search->hasFocus());

        // Everything, by life area: the name, eight activities, the task.
        auto* list =
            screen->findChild<QListWidget*>(QStringLiteral("pickAllList"));
        QVERIFY(list);
        QCOMPARE(list->count(), 1 + 8 + 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("SCHOOL"));
        for (int i = 0; i < list->count(); ++i) {
            // C42: a row has room, and a life area's name is its own row.
            QCOMPARE(list->sizeHintForRow(i),
                     list->item(i)->flags() == Qt::NoItemFlags ? 40 : 56);
            QVERIFY(!list->item(i)->text().contains(QChar(0x2610))); // C49
        }
        QCOMPARE(list->item(9)->text(), QStringLiteral("Write the essay"));
        QVERIFY(list->item(9)->data(Qt::UserRole + 2).toString()
                    .startsWith(QStringLiteral("task")));

        // The search narrows it to one flat list, and says when it is empty.
        search->setText(QStringLiteral("course 7"));
        QCOMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->text(), QStringLiteral("Course 7"));
        search->setText(QStringLiteral("zzz"));
        QCOMPARE(list->count(), 1);
        QCOMPARE(list->item(0)->flags(), Qt::ItemFlags(Qt::NoItemFlags));
        search->setText(QStringLiteral("essay"));
        QCOMPARE(list->count(), 1);

        // A row SELECTS and returns. The screen closes; the sheet does not.
        QPointer<QDialog> gone(screen);
        emit list->itemClicked(list->item(0));
        QTRY_VERIFY(!gone);
        QVERIFY(pick.isVisible());
        QCOMPARE(pick.chosenKind(), PickActivityDialog::Kind::None);
        QCOMPARE(pick.selectedId(), essay);
        // It is the first chip on the sheet, and it is the selected one.
        QPushButton* firstChip = nullptr;
        for (QPushButton* b : pick.findChildren<QPushButton*>())
            if (!b->isHidden() && b->property("pickChip").isValid()
                && (!firstChip || b->y() < firstChip->y()
                    || (b->y() == firstChip->y() && b->x() < firstChip->x())))
                firstChip = b;
        QVERIFY(firstChip);
        QCOMPARE(firstChip->property("chipText").toString(),
                 QStringLiteral("Write the essay (task)"));
        QVERIFY(firstChip->isChecked());

        // Plan it plans it, as a task.
        auto* plan =
            pick.findChild<QPushButton*>(QStringLiteral("pickPlanAdHoc"));
        QVERIFY(plan->isEnabled());
        QTest::mouseClick(plan, Qt::LeftButton);
        QCOMPARE(pick.chosenKind(), PickActivityDialog::Kind::Task);
        QCOMPARE(pick.chosenTaskId(), essay);

        // Closing the screen by its mark returns with nothing selected.
        PickActivityDialog again(&data, today, 2);
        again.resize(360, 640);
        again.show();
        QVERIFY(QTest::qWaitForWindowExposed(&again));
        QTest::qWait(20);
        for (QPushButton* b : again.findChildren<QPushButton*>())
            if (b->property("pickChipAll").toBool() && !b->isHidden()) {
                QTest::mouseClick(b, Qt::LeftButton);
                break;
            }
        QPointer<QDialog> second(
            again.findChild<QDialog*>(QStringLiteral("pickAllScreen")));
        QVERIFY(second);
        second->reject();
        QTRY_VERIFY(!second);
        QVERIFY(again.isVisible());
        QVERIFY(again.selectedId().isEmpty());
    }

    // UI_SPEC C50 - "When I scroll down and accidentally click on an
    // option, it instantly selects it." A row of the full list gets a
    // press and a release for a scroll too.
    void aScrollOverTheFullListChoosesNothing()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        for (int i = 0; i < 30; ++i)
            data.addActivity(QStringLiteral("Course %1").arg(i), cat);

        // Thirty rows of 56: more than the screen holds, so the list has
        // somewhere to scroll.
        ChoiceList list(&data);
        QSignalSpy chosen(&list, &ChoiceList::chosen);
        list.resize(328, 500);
        list.show();
        QVERIFY(QTest::qWaitForWindowExposed(&list));
        QScrollBar* bar = list.verticalScrollBar();
        QVERIFY2(bar->maximum() > 40, "the list has nothing to scroll");

        // The list's own events, sent straight to it: what a row receives
        // when the scroller above it lets a press and a release through.
        QWidget* port = list.viewport();
        const auto send = [&](QEvent::Type type, const QPoint& at) {
            QMouseEvent event(type, at, port->mapToGlobal(at), Qt::LeftButton,
                              type == QEvent::MouseButtonPress
                                  ? Qt::LeftButton : Qt::NoButton,
                              Qt::NoModifier);
            QCoreApplication::sendEvent(port, &event);
        };
        const QPoint row = list.visualItemRect(list.item(2)).center();

        // 1. The finger travelled, and lifted on the same row.
        send(QEvent::MouseButtonPress, row);
        send(QEvent::MouseButtonRelease, row + QPoint(0, 22));
        QTest::qWait(1);
        QCOMPARE(chosen.count(), 0);
        QVERIFY2(list.selectedItems().isEmpty(), "a scroll left a row marked");

        // 2. The finger stayed put and the list moved under it.
        // The list's scroller holds a press back for a quarter of a second
        // before the row gets it (it may still turn into a pan), so the
        // finger rests that long first.
        send(QEvent::MouseButtonPress, row);
        QTest::qWait(400);
        bar->setValue(bar->value() + 20);
        send(QEvent::MouseButtonRelease, row);
        QTest::qWait(1);
        QCOMPARE(chosen.count(), 0);

        // 3. A tap still chooses, at once.
        const QPoint tap = list.visualItemRect(list.item(2)).center();
        send(QEvent::MouseButtonPress, tap);
        send(QEvent::MouseButtonRelease, tap);
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(chosen.first().at(1).toBool(), false);
        QVERIFY(!chosen.first().at(0).toString().isEmpty());
    }

    // UI_SPEC C61, C67 - one place decides what a tap on a block opens.
    void aTapOnABlockOpensTheSheetOnAPhoneAndTheDialogOnADesktop()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev =
            data.addEvent(QDate(2026, 7, 2), 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);

        // A desktop: the dialog it always had, with every control in it.
        {
            QScopedPointer<QDialog> desk(
                EventDialog::makeFor(&data, &tracker, ev, true, nullptr));
            QVERIFY(qobject_cast<EventDialog*>(desk.data()));
            QVERIFY(!qobject_cast<BlockSheet*>(desk.data()));
            QVERIFY(desk->findChild<QComboBox*>(
                QStringLiteral("blockRepeatCombo")));
            QVERIFY(desk->testAttribute(Qt::WA_DeleteOnClose));
        }
        // A phone: the sheet.
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;
        QScopedPointer<QDialog> phone(
            EventDialog::makeFor(&data, &tracker, ev, true, nullptr));
        QVERIFY(qobject_cast<BlockSheet*>(phone.data()));
        QCOMPARE(phone->property("compactFit").toString(),
                 QStringLiteral("bottom")); // C61
    }

    // UI_SPEC C61 to C65 - the Planned block's sheet.
    void theBlockSheetShowsANoteHoursAndThreeQuietButtons()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);
        // A note written before this sheet existed (C62).
        data.setEventNote(ev, QStringLiteral("Bring the lab report"));
        TrackerService tracker(&data);

        BlockSheet sheet(&data, &tracker, ev);
        sheet.resize(360, 640);
        sheet.show();
        QVERIFY(QTest::qWaitForWindowExposed(&sheet));
        const auto action = [&](const char* name) -> QPushButton* {
            for (QPushButton* b : sheet.findChildren<QPushButton*>())
                if (b->property("blockAction").toString()
                    == QLatin1String(name))
                    return b;
            return nullptr;
        };

        // The header names the block (C52).
        auto* name =
            sheet.findChild<QLabel*>(QStringLiteral("blockSheetName"));
        QVERIFY(name);
        QCOMPARE(name->text(), QStringLiteral("Study"));

        // ---- C62: Description is the saved note, two lines tall -------------
        auto* note = sheet.findChild<QPlainTextEdit*>(
            QStringLiteral("blockDescription"));
        QVERIFY(note);
        QCOMPARE(note->placeholderText(),
                 QStringLiteral("Add a note for this block"));
        QCOMPARE(note->toPlainText(), QStringLiteral("Bring the lab report"));
        // C47: opening the sheet does not put the cursor in it.
        QVERIFY(!note->hasFocus());
        const int twoLines = note->height();
        QCOMPARE(note->minimumHeight(), note->maximumHeight());
        const int line = QFontMetrics(note->font()).lineSpacing();
        QVERIFY2(twoLines >= 2 * line && twoLines < 3 * line + 14,
                 qPrintable(QStringLiteral("%1 high, a line is %2")
                                .arg(twoLines).arg(line)));
        // Typed text is saved as it is typed...
        note->setPlainText(QStringLiteral("Room 204"));
        QCOMPARE(data.eventById(ev)->note, QStringLiteral("Room 204"));
        // ...and a long note does not make the field, or the sheet, taller:
        // it scrolls inside the field.
        const int sheetHeight = sheet.height();
        note->setPlainText(QStringLiteral("one\ntwo\nthree\nfour\nfive\nsix"));
        QTest::qWait(20);
        QCOMPARE(note->height(), twoLines);
        QCOMPARE(sheet.height(), sheetHeight);
        QVERIFY(note->verticalScrollBar()->maximum() > 0);
        QCOMPARE(data.eventById(ev)->note,
                 QStringLiteral("one\ntwo\nthree\nfour\nfive\nsix"));
        // A note changed elsewhere reaches a field nobody is typing in.
        data.setEventNote(ev, QStringLiteral("From the other screen"));
        QCOMPARE(note->toPlainText(),
                 QStringLiteral("From the other screen"));

        // ---- C63: the hours, applied at once --------------------------------
        auto* hours = sheet.findChild<TimeRangeEdit*>();
        QVERIFY(hours);
        QCOMPARE(hours->startMinutes(), 10 * 60);
        QCOMPARE(hours->endMinutes(), 11 * 60);
        auto* why = sheet.findChild<QLabel*>(QStringLiteral("blockWhy"));
        QVERIFY(why && why->isHidden());
        hours->selectTile(1);
        hours->stepSelected(15);
        QCOMPARE(data.eventById(ev)->plannedEndMinutes, 11 * 60 + 15);
        QVERIFY(why->isHidden());
        // Hours the day cannot take: From after To. The block is not
        // touched, the tiles go back, and one line says so.
        hours->selectTile(0);
        hours->stepSelected(600);
        QCOMPARE(data.eventById(ev)->plannedStartMinutes, 10 * 60);
        QCOMPARE(hours->startMinutes(), 10 * 60);
        QVERIFY(!why->isHidden());
        QVERIFY(!why->text().isEmpty());
        // The next change that works clears the line.
        hours->selectTile(1);
        hours->stepSelected(-15);
        QCOMPARE(data.eventById(ev)->plannedEndMinutes, 11 * 60);
        QVERIFY(why->isHidden());
        // The pad: digits are not applied one by one, only at Done.
        hours->selectTile(1);
        hours->openPad();
        hours->padDigit(1);
        hours->padDigit(2);
        QCOMPARE(data.eventById(ev)->plannedEndMinutes, 11 * 60);
        hours->padDigit(3);
        hours->padDigit(0);
        hours->closePad();
        QCOMPARE(data.eventById(ev)->plannedEndMinutes, 12 * 60 + 30);

        // ---- C64: Rename ----------------------------------------------------
        QVERIFY(action("rename") && action("delete") && action("move"));
        for (const char* each : {"rename", "delete"})
            QVERIFY(action(each)->height() >= 48);
        QTest::mouseClick(action("rename"), Qt::LeftButton);
        auto* ask = sheet.findChild<QDialog*>(QStringLiteral("askTextSheet"));
        QVERIFY(ask);
        QCOMPARE(ask->property("compactFit").toString(),
                 QStringLiteral("bottom"));
        auto* field =
            ask->findChild<QLineEdit*>(QStringLiteral("askTextField"));
        QVERIFY(field);
        field->setText(QStringLiteral("  Chapter 4  "));
        QPointer<QDialog> askGone(ask);
        for (QPushButton* b : ask->findChildren<QPushButton*>())
            if (b->property("askTextSave").toBool())
                QTest::mouseClick(b, Qt::LeftButton);
        QCOMPARE(data.eventById(ev)->title, QStringLiteral("Chapter 4"));
        QTRY_VERIFY(!askGone);
        QVERIFY(sheet.isVisible());
        // It is the text on this block, not the activity's name.
        QCOMPARE(data.activityById(act)->name, QStringLiteral("Study"));
        // Closing the Rename sheet by its mark changes nothing.
        QTest::mouseClick(action("rename"), Qt::LeftButton);
        QPointer<QDialog> second(
            sheet.findChild<QDialog*>(QStringLiteral("askTextSheet")));
        QVERIFY(second);
        second->findChild<QLineEdit*>()->setText(QStringLiteral("Other"));
        second->reject();
        QTRY_VERIFY(!second);
        QCOMPARE(data.eventById(ev)->title, QStringLiteral("Chapter 4"));

        // ---- C64: Move is there only when the page can honour it ------------
        QVERIFY(action("move")->isHidden());
        sheet.setOffersMove(true);
        QVERIFY(!action("move")->isHidden());

        // ---- C64, C70: Delete asks, and reports what it deleted -------------
        const auto question = [&]() -> QDialog* {
            for (QDialog* d : sheet.findChildren<QDialog*>(
                     QStringLiteral("messageSheet")))
                if (d->isVisible())
                    return d;
            return nullptr;
        };
        const auto answer = [&](const QString& text) {
            QTest::qWait(sheets::kDeafMs + 20); // C57
            for (QPushButton* b : question()->findChildren<QPushButton*>())
                if (b->text() == text) {
                    b->click();
                    return;
                }
        };
        QSignalSpy gone(&sheet, &BlockSheet::blockDeleted);
        QTest::mouseClick(action("delete"), Qt::LeftButton);
        QVERIFY(question());
        QVERIFY(data.eventById(ev)); // still there
        answer(QStringLiteral("Keep"));
        QVERIFY(!question());
        QVERIFY(data.eventById(ev));
        QVERIFY(sheet.isVisible());
        QCOMPARE(gone.count(), 0);
        QTest::mouseClick(action("delete"), Qt::LeftButton);
        QVERIFY(question());
        answer(QStringLiteral("Delete"));
        QVERIFY(!data.eventById(ev));
        QVERIFY(!sheet.isVisible());
        QCOMPARE(gone.count(), 1);
        const Event reported = gone.first().at(0).value<Event>();
        QCOMPARE(reported.id, ev);
        QCOMPARE(reported.title, QStringLiteral("Chapter 4"));

        // A block that has only its text for a name cannot lose it.
        const QString adHoc =
            data.addAdHocEvent(day, 14 * 60, 15 * 60, QStringLiteral("Dentist"));
        BlockSheet named(&data, &tracker, adHoc);
        named.rename(QString());
        QCOMPARE(data.eventById(adHoc)->title, QStringLiteral("Dentist"));
        auto* namedWhy = named.findChild<QLabel*>(QStringLiteral("blockWhy"));
        QVERIFY(!namedWhy->isHidden());

        // Move reports and closes; the page does the moving.
        BlockSheet moving(&data, &tracker, adHoc);
        moving.setOffersMove(true);
        moving.show();
        for (QPushButton* b : moving.findChildren<QPushButton*>())
            if (b->property("blockAction").toString()
                == QLatin1String("move"))
                QTest::mouseClick(b, Qt::LeftButton);
        QCOMPARE(moving.result(), int(EventDialog::MoveOrSwap));
    }

    // UI_SPEC C65, C71 - "More" opens the rest, and only the rest.
    void theBlockSheetsMoreRowOpensOnlyTheRest()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev =
            data.addEvent(QDate(2026, 7, 2), 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);

        BlockSheet sheet(&data, &tracker, ev);
        sheet.show();
        QVERIFY(QTest::qWaitForWindowExposed(&sheet));
        auto* more =
            sheet.findChild<QPushButton*>(QStringLiteral("blockMore"));
        QVERIFY(more);
        QVERIFY(more->height() >= 48);
        QTest::mouseClick(more, Qt::LeftButton);
        QPointer<BlockMoreScreen> rest = sheet.findChild<BlockMoreScreen*>();
        QVERIFY(rest);
        QVERIFY(!sheet.findChild<EventDialog*>()); // not the desktop's dialog
        QVERIFY(QTest::qWaitForWindowExposed(rest));
        QVERIFY(sheet.isVisible()); // the sheet stays under it (A32)
        // It takes the whole screen: no fit of its own is declared.
        QVERIFY(!rest->property("compactFit").isValid());

        // The rows, 56 high (C60), and none of the old controls.
        for (const char* name : {"moreRepeats", "moreTask", "moreAddTime"}) {
            auto* row = rest->findChild<QPushButton*>(QLatin1String(name));
            QVERIFY2(row, name);
            QCOMPARE(row->height(), 56);
        }
        QVERIFY(rest->findChildren<QComboBox*>().isEmpty());
        QVERIFY(rest->findChildren<QTimeEdit*>().isEmpty());
        QVERIFY(rest->findChildren<QPlainTextEdit*>().isEmpty());
        // What the sheet shows is not shown twice.
        for (QPushButton* b : rest->findChildren<QPushButton*>())
            for (const char* other : {"Focus", "Stop", "Delete", "Move"})
                QVERIFY2(b->text() != QLatin1String(other), other);

        // Closing it returns to the sheet.
        rest->accept();
        QTRY_VERIFY(!rest);
        QVERIFY(sheet.isVisible());
    }

    // UI_SPEC C72 - Repeats and Linked task.
    void theMoreScreenSetsTheRepeatAndTheTaskAndKeepsTheBlock()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat  = data.addCategory("School", QColor("#4C6FE0"));
        const QString act  = data.addActivity("Study", cat);
        const QString task = data.addTask("Lab 4", cat);
        // Two days ahead: a block the rule is free to withdraw.
        const QDate day = QDate::currentDate().addDays(2);
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act);
        data.setEventNote(ev, QStringLiteral("Room 204"));
        TrackerService tracker(&data);
        BlockMoreScreen more(&data, &tracker, ev);
        more.show();
        QVERIFY(QTest::qWaitForWindowExposed(&more));

        const auto shown = [&](const char* name) -> QDialog* {
            for (QDialog* d :
                 more.findChildren<QDialog*>(QLatin1String(name)))
                if (d->isVisible())
                    return d;
            return nullptr;
        };
        const auto press = [](QDialog* on, const QString& text) {
            if (on)
                for (QPushButton* b : on->findChildren<QPushButton*>())
                    if (b->text() == text) {
                        b->click();
                        return true;
                    }
            return false;
        };
        const auto said = [&](const char* row) {
            return more.findChild<QPushButton*>(QLatin1String(row))
                ->accessibleName();
        };
        const auto blocksOn = [&](QDate d) { return data.eventsOn(d).size(); };

        // The five choices; Weekly makes the rule.
        QCOMPARE(said("moreRepeats"),
                 QStringLiteral("Repeats, Does not repeat"));
        more.findChild<QPushButton*>(QStringLiteral("moreRepeats"))->click();
        QVERIFY(press(shown("actionSheet"), QStringLiteral("Weekly")));
        QCOMPARE(said("moreRepeats"), QStringLiteral("Repeats, Weekly"));
        QCOMPARE(blocksOn(day.addDays(7)), 1);

        // Weekly to Daily re-makes the rule's blocks. This one is open: it
        // stays the same block, with its note, and it is not doubled.
        more.applyRepeat(Task::Repeat::Daily);
        QVERIFY(more.isVisible());
        QVERIFY(data.eventById(ev));
        QCOMPARE(data.eventById(ev)->note, QStringLiteral("Room 204"));
        QCOMPARE(blocksOn(day), 1);
        QCOMPARE(blocksOn(day.addDays(1)), 1);
        QCOMPARE(said("moreRepeats"), QStringLiteral("Repeats, Daily"));

        // Stopping asks. Keep changes nothing.
        more.applyRepeat(Task::Repeat::None);
        QVERIFY(shown("messageSheet"));
        QCOMPARE(blocksOn(day.addDays(1)), 1);
        QTest::qWait(sheets::kDeafMs + 20);
        QVERIFY(press(shown("messageSheet"),
                      QStringLiteral("Keep repeating")));
        QVERIFY(!data.eventById(ev)->scheduleId.isEmpty());
        // Stop: the others go, this block stays and the screen with it.
        more.applyRepeat(Task::Repeat::None);
        QTest::qWait(sheets::kDeafMs + 20);
        QVERIFY(press(shown("messageSheet"),
                      QStringLiteral("Stop repeating")));
        QVERIFY(more.isVisible());
        QVERIFY(data.eventById(ev));
        QVERIFY(data.eventById(ev)->scheduleId.isEmpty());
        QCOMPARE(data.eventById(ev)->note, QStringLiteral("Room 204"));
        QCOMPARE(blocksOn(day.addDays(1)), 0);
        QVERIFY(data.schedules().isEmpty());

        // Linked task: the list holds the open tasks and no activity.
        QCOMPARE(said("moreTask"), QStringLiteral("Linked task, None"));
        more.chooseTask();
        QDialog* screen = shown("pickAllScreen");
        QVERIFY(screen);
        auto* list =
            screen->findChild<QListWidget*>(QStringLiteral("pickAllList"));
        QVERIFY(list);
        QStringList rows;
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->flags() & Qt::ItemIsEnabled)
                rows << list->item(i)->text();
        QCOMPARE(rows, QStringList{QStringLiteral("Lab 4")});
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->text() == QStringLiteral("Lab 4"))
                emit list->itemClicked(list->item(i));
        QCOMPARE(data.eventById(ev)->taskId, task);
        QCOMPARE(said("moreTask"), QStringLiteral("Linked task, Lab 4"));
        // Linked: the row offers Unlink.
        more.chooseTask();
        QVERIFY(press(shown("actionSheet"), QStringLiteral("Unlink")));
        QVERIFY(data.eventById(ev)->taskId.isEmpty());

        // Not when the task is the block's only name.
        const QString only = data.addTaskEvent(day, 15 * 60, 16 * 60, task);
        BlockMoreScreen named(&data, &tracker, only);
        named.show();
        named.chooseTask();
        auto* menu =
            named.findChild<QDialog*>(QStringLiteral("actionSheet"));
        QVERIFY(menu);
        QVERIFY(!press(menu, QStringLiteral("Unlink")));
    }

    // UI_SPEC C74 - tracked time is added on a sheet and removed by a mark.
    void theMoreScreenAddsAndRemovesTrackedTime()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        // The last hour of the day: its end is midnight.
        const QString ev = data.addEvent(day, 23 * 60, 24 * 60, act);
        QVERIFY(!ev.isEmpty());
        TrackerService tracker(&data);
        BlockMoreScreen more(&data, &tracker, ev);
        more.show();
        QVERIFY(QTest::qWaitForWindowExposed(&more));

        // The phone's sheet, put back on every way out: its min-height is
        // what beats a plain setMinimumHeight().
        struct PhoneSheet {
            QString was = qApp->styleSheet();
            PhoneSheet() { qApp->setStyleSheet(theme::appStyleSheet(true)); }
            ~PhoneSheet() { qApp->setStyleSheet(was); }
        } phoneSheet;
        more.openAddTime();
        QPointer<QDialog> sheet =
            more.findChild<QDialog*>(QStringLiteral("addTimeSheet"));
        QVERIFY(sheet);
        QCOMPARE(sheet->property("compactFit").toString(),
                 QStringLiteral("bottom"));
        // The chosen chip is SEEN to be chosen: filled, the others white.
        // Asking isChecked() passed while the phone showed three alike.
        const auto chipsMatchTheirState = [&sheet]() {
            int chips = 0, filled = 0;
            for (QPushButton* b : sheet->findChildren<QPushButton*>()) {
                if (!b->property("segmentKind").isValid())
                    continue;
                ++chips;
                if (b->height() < 48) // C52: what a finger needs
                    return false;
                const QImage shot = b->grab().toImage();
                const QColor seen =
                    shot.pixelColor(shot.width() / 2, shot.height() / 8);
                const QColor want =
                    b->isChecked() ? theme::focus() : theme::surface();
                if (seen.rgb() != want.rgb())
                    return false;
                filled += b->isChecked();
            }
            return chips == 3 && filled == 1;
        };
        QVERIFY(chipsMatchTheirState());

        QPushButton* add = nullptr;
        for (QPushButton* b : sheet->findChildren<QPushButton*>()) {
            if (b->property("addTimeSave").toBool())
                add = b;
            if (b->property("segmentKind").isValid()
                && b->text() == QStringLiteral("Break"))
                b->click();
        }
        QVERIFY(add);
        QVERIFY(chipsMatchTheirState()); // now it is Break
        auto* hours = sheet->findChild<TimeRangeEdit*>();
        QCOMPARE(hours->endMinutes(), 24 * 60); // the block's own hours

        // An end before the start is refused, and said.
        hours->setRange(23 * 60, 22 * 60);
        add->click();
        QVERIFY(data.eventById(ev)->segments.isEmpty());
        QVERIFY(sheet && sheet->isVisible());
        QVERIFY(!sheet->findChild<QLabel*>(QStringLiteral("addTimeWhy"))
                     ->isHidden());

        // Up to midnight is an hour, not minus twenty-three.
        hours->setRange(23 * 60, 24 * 60);
        add->click();
        QVERIFY(!sheet || !sheet->isVisible());
        QCOMPARE(data.eventById(ev)->segments.size(), 1);
        const Segment seg = data.eventById(ev)->segments.first();
        QCOMPARE(seg.kind, SegmentKind::Break);
        QCOMPARE(seg.seconds(), qint64(3600));

        // Its row has the mark that removes it.
        QPushButton* remove = nullptr;
        for (QPushButton* b : more.findChildren<QPushButton*>())
            if (b->property("removeSegment").isValid())
                remove = b;
        QVERIFY(remove);
        QVERIFY(remove->height() >= 48);
        remove->click();
        QVERIFY(data.eventById(ev)->segments.isEmpty());
        QVERIFY(more.isVisible());
    }

    // UI_SPEC C66 - the big button follows the block.
    void theBlockSheetsBigButtonFollowsTheBlock()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate today = QDate::currentDate();
        const QString liveEv   = data.addEvent(today,  660,  720, act); // 11-12
        const QString futureEv = data.addEvent(today, 1020, 1080, act); // 17-18
        TrackerService tracker(&data);
        tracker.nowProvider = [today] {
            return QDateTime(today, QTime(11, 30));
        };
        const auto mainOf = [](BlockSheet& s) {
            return s.findChild<QPushButton*>(QStringLiteral("blockMain"));
        };
        const auto secondOf = [](BlockSheet& s) -> QPushButton* {
            for (QPushButton* b : s.findChildren<QPushButton*>())
                if (b->property("blockAction").toString()
                    == QLatin1String("second"))
                    return b;
            return nullptr;
        };
        const auto stateOf = [](BlockSheet& s) {
            return s.findChild<QLabel*>(QStringLiteral("blockStateLine"));
        };

        // Its time is not now: greyed, and one line says when it opens.
        {
            BlockSheet future(&data, &tracker, futureEv);
            QCOMPARE(mainOf(future)->text(), QStringLiteral("Focus"));
            QVERIFY(!mainOf(future)->isEnabled());
            QVERIFY(secondOf(future)->isHidden());
            QVERIFY(!stateOf(future)->isHidden());
            QVERIFY(stateOf(future)->text().contains(
                QStringLiteral("tracking opens at")));
        }

        // Its time is now: Focus, one button, no line.
        BlockSheet live(&data, &tracker, liveEv);
        live.show();
        QVERIFY(QTest::qWaitForWindowExposed(&live));
        QCOMPARE(mainOf(live)->text(), QStringLiteral("Focus"));
        QVERIFY(mainOf(live)->isEnabled());
        QVERIFY(mainOf(live)->height() >= 48);
        // C61: the hours, the big button, More, then the quiet row.
        {
            const auto topOf = [&live](QWidget* w) {
                return w->mapTo(&live, QPoint(0, 0)).y();
            };
            QWidget* rename = nullptr;
            for (QPushButton* b : live.findChildren<QPushButton*>())
                if (b->property("blockAction").toString()
                    == QLatin1String("rename"))
                    rename = b;
            QWidget* more = live.findChild<QPushButton*>(
                QStringLiteral("blockMore"));
            QVERIFY(rename && more);
            QVERIFY(topOf(live.findChild<TimeRangeEdit*>())
                    < topOf(mainOf(live)));
            QVERIFY(topOf(mainOf(live)) < topOf(more));
            QVERIFY(topOf(more) < topOf(rename));
        }
        QVERIFY(secondOf(live)->isHidden());
        QVERIFY(stateOf(live)->isHidden());

        // Focus: now it is Stop, with Break beside it.
        QTest::mouseClick(mainOf(live), Qt::LeftButton);
        QVERIFY(tracker.isTrackingEvent(liveEv));
        QCOMPARE(tracker.state(), TrackerService::State::Focusing);
        QCOMPARE(mainOf(live)->text(), QStringLiteral("Stop"));
        QCOMPARE(secondOf(live)->text(), QStringLiteral("Break"));
        QVERIFY(secondOf(live)->isVisible());
        QCOMPARE(stateOf(live)->text(), QStringLiteral("Focusing"));

        // Break: the quiet button offers Focus back.
        QTest::mouseClick(secondOf(live), Qt::LeftButton);
        QCOMPARE(tracker.state(), TrackerService::State::OnBreak);
        QCOMPARE(mainOf(live)->text(), QStringLiteral("Stop"));
        QCOMPARE(secondOf(live)->text(), QStringLiteral("Focus"));
        QCOMPARE(stateOf(live)->text(), QStringLiteral("On a break"));
        QTest::mouseClick(secondOf(live), Qt::LeftButton);
        QCOMPARE(tracker.state(), TrackerService::State::Focusing);

        // Stop: back to Focus.
        QTest::mouseClick(mainOf(live), Qt::LeftButton);
        QVERIFY(!tracker.isTrackingEvent(liveEv));
        QCOMPARE(mainOf(live)->text(), QStringLiteral("Focus"));
        QVERIFY(secondOf(live)->isHidden());

        // Deleting a block that is being tracked stops the timer first.
        QTest::mouseClick(mainOf(live), Qt::LeftButton);
        QVERIFY(tracker.isTrackingEvent(liveEv));
        live.deleteBlock();
        QVERIFY(!data.eventById(liveEv));
        QCOMPARE(tracker.state(), TrackerService::State::Idle);
    }

    // UI_SPEC C52 - every bottom sheet has the handle, and it is paint only.
    void aBottomSheetHasAHandleAndNoWidgetUnderIt()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev =
            data.addEvent(QDate(2026, 7, 2), 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);

        BlockSheet block(&data, &tracker, ev);
        PickActivityDialog pick(&data, QDate(2026, 7, 2), 2);
        for (QDialog* sheet : {static_cast<QDialog*>(&block),
                               static_cast<QDialog*>(&pick)}) {
            sheet->resize(360, 600);
            sheet->show();
            QVERIFY(QTest::qWaitForWindowExposed(sheet));
            const QImage picture = sheet->grab().toImage();
            // The handle: grey, centred, in the top margin.
            const QColor mark = picture.pixelColor(sheet->width() / 2, 9);
            QCOMPARE(mark, QColor("#C4CBC5"));
            // Beside it, the sheet's own background.
            QVERIFY(picture.pixelColor(sheet->width() / 2 - 60, 9) != mark);
            // Nothing can be pressed there: it is paint, not a widget.
            QVERIFY(!sheet->childAt(sheet->width() / 2, 9));
        }
    }

    // UI_SPEC C56 - a menu is an action sheet: a row per action, Cancel,
    // and a dimmed page that cancels.
    void anActionSheetRunsTheRowThatWasTappedAndTheDimmedPageCancels()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        QWidget owner;
        int ran = -1;
        const auto open = [&]() {
            QPointer<QDialog> sheet = sheets::showActions(
                &owner, QStringLiteral("ENT201"),
                {{QStringLiteral("Rename"), [&ran]() { ran = 0; }},
                 {QStringLiteral("Duplicate"), [&ran]() { ran = 1; }},
                 {QStringLiteral("Delete"), [&ran]() { ran = 2; }, true}});
            sheet->setGeometry(0, 0, 360, 640);
            return sheet;
        };
        const auto rowsOf = [](QDialog* sheet) {
            QVector<QPushButton*> rows;
            for (QPushButton* b : sheet->findChildren<QPushButton*>())
                if (b->property("sheetAction").isValid())
                    rows << b;
            return rows;
        };

        QPointer<QDialog> sheet = open();
        QVERIFY(QTest::qWaitForWindowExposed(sheet));
        const QVector<QPushButton*> rows = rowsOf(sheet);
        QCOMPARE(rows.size(), 3);
        for (QPushButton* row : rows)
            QVERIFY2(row->height() >= 56, qPrintable(row->text()));
        // The row that deletes is the last one, and it is red.
        QVERIFY(rows.last()->styleSheet().contains(theme::danger().name()));
        QVERIFY(!rows.first()->styleSheet().contains(theme::danger().name()));
        // Cancel is under the rows, and there is no close mark (C56).
        QPushButton* cancel = nullptr;
        for (QPushButton* b : sheet->findChildren<QPushButton*>())
            if (b->property("sheetCancel").toBool())
                cancel = b;
        QVERIFY(cancel);
        QVERIFY(cancel->mapTo(sheet, QPoint(0, 0)).y()
                > rows.last()->mapTo(sheet, QPoint(0, 0)).y());
        QCOMPARE(sheet->findChildren<QPushButton*>().size(), 4);

        // The panel is at the bottom; above it the page is dimmed, not
        // hidden: that pixel is neither clear nor solid.
        auto* panel = sheet->findChild<QWidget*>(
            QStringLiteral("actionSheetPanel"));
        QVERIFY(panel);
        QCOMPARE(panel->geometry().bottom(), sheet->rect().bottom());
        QVERIFY(panel->geometry().top() > 100);
        QVERIFY(sheet->testAttribute(Qt::WA_TranslucentBackground));

        // A tap on a row closes the sheet and runs that row, only.
        QTest::mouseClick(rows.at(1), Qt::LeftButton);
        QCOMPARE(ran, 1);
        QVERIFY(!sheet || !sheet->isVisible());

        // A tap on the dimmed page cancels: nothing runs.
        ran = -1;
        sheet = open();
        QVERIFY(QTest::qWaitForWindowExposed(sheet));
        QTest::mouseClick(sheet, Qt::LeftButton, {}, QPoint(180, 40));
        QVERIFY(!sheet || !sheet->isVisible());
        QCOMPARE(ran, -1);

        // A tap on the panel's own background does not.
        sheet = open();
        QVERIFY(QTest::qWaitForWindowExposed(sheet));
        panel = sheet->findChild<QWidget*>(QStringLiteral("actionSheetPanel"));
        QTest::mouseClick(sheet, Qt::LeftButton, {},
                          panel->geometry().topLeft() + QPoint(4, 4));
        QVERIFY(sheet && sheet->isVisible());
        // Cancel does, and runs nothing.
        for (QPushButton* b : sheet->findChildren<QPushButton*>())
            if (b->property("sheetCancel").toBool())
                QTest::mouseClick(b, Qt::LeftButton);
        QVERIFY(!sheet || !sheet->isVisible());
        QCOMPARE(ran, -1);
    }

    // UI_SPEC C75 - a pop-up shades what is behind it, a sheet over a sheet
    // shades that sheet too, and the shade leaves with its pop-up.
    void aPopUpShadesThePageBehindItAndTakesTheShadeAway()
    {
        responsive::installCompactDialogFitter(qApp);
        const auto shades = [](QWidget* w) {
            int seen = 0;
            for (QWidget* s : w->findChildren<QWidget*>(
                     QStringLiteral("pageShade"), Qt::FindDirectChildrenOnly))
                seen += s->isVisible();
            return seen;
        };
        const auto ask = [](QWidget* owner) {
            return QPointer<QDialog>(sheets::askText(
                owner, QStringLiteral("Rename"), QString(), QString(),
                QStringLiteral("Save"), {}));
        };
        QWidget page;
        page.setStyleSheet(QStringLiteral("background:#FFFFFF;"));
        page.resize(360, 640);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        const auto pixel = [](QWidget* w, QPoint at) {
            return w->grab().toImage().pixelColor(at);
        };
        {
            struct CompactMode {
                CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
                ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
            } compactMode;

            QPointer<QDialog> first = ask(&page);
            QVERIFY(QTest::qWaitForWindowExposed(first));
            QCOMPARE(shades(&page), 1);
            // Slight: darker than the page, and nearer to it than to ink.
            const int grey = pixel(&page, QPoint(180, 100)).lightness();
            QVERIFY2(grey < 225 && grey > 170, qPrintable(QString::number(grey)));
            // It follows the window, and lets a touch through.
            page.resize(640, 360);
            auto* shade = page.findChild<QWidget*>(QStringLiteral("pageShade"));
            QCOMPARE(shade->geometry(), page.rect());
            QVERIFY(shade->testAttribute(Qt::WA_TransparentForMouseEvents));

            // A tap there can give the page's window the focus, and then no
            // key reaches anything. The sheet takes it back.
            bool pageHadIt = false; // else the line after it proves nothing
            const auto watch = connect(
                qGuiApp, &QGuiApplication::focusWindowChanged, this,
                [&pageHadIt, &page](QWindow* w) {
                    pageHadIt |= w == page.windowHandle();
                });
            page.windowHandle()->requestActivate();
            QTRY_VERIFY(pageHadIt);
            disconnect(watch);
            QTRY_COMPARE(QGuiApplication::focusWindow(), first->windowHandle());

            // A sheet over the sheet: the lower one is shaded, the page is
            // not shaded twice.
            QPointer<QDialog> second = ask(first);
            QVERIFY(QTest::qWaitForWindowExposed(second));
            QCOMPARE(shades(first), 1);
            QCOMPARE(shades(&page), 1);
            QCOMPARE(shades(second), 0);
            second->reject();
            QVERIFY(first);
            QCOMPARE(shades(first), 0);
            QCOMPARE(shades(&page), 1);
            first->reject();
            QCOMPARE(shades(&page), 0);
            QCOMPARE(pixel(&page, QPoint(180, 100)).lightness(), 255);

            // A full-screen pop-up has nothing to shade.
            QDialog full(&page);
            full.open();
            QCOMPARE(shades(&page), 0);
            full.reject();
        }
        // C67: a desktop's pop-up shades nothing.
        QPointer<QDialog> desktop = ask(&page);
        QVERIFY(QTest::qWaitForWindowExposed(desktop));
        QCOMPARE(shades(&page), 0);
        desktop->reject();
    }

    // UI_SPEC C57 - a question is a message sheet: the safe answer is the
    // big button and does nothing.
    void aMessageSheetMakesTheSafeAnswerTheBigButton()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        QWidget owner;
        int deleted = 0;
        const auto open = [&]() {
            QPointer<QDialog> sheet = sheets::ask(
                &owner, QStringLiteral("Delete this block?"),
                QStringLiteral("Keep"),
                {{QStringLiteral("Delete"), [&deleted]() { ++deleted; },
                  true}});
            sheet->resize(360, sheet->sizeHint().height());
            return sheet;
        };
        const auto buttonWith = [](QDialog* sheet, const char* property) {
            for (QPushButton* b : sheet->findChildren<QPushButton*>())
                if (b->property(property).isValid())
                    return b;
            return static_cast<QPushButton*>(nullptr);
        };

        QPointer<QDialog> sheet = open();
        QVERIFY(QTest::qWaitForWindowExposed(sheet));
        QCOMPARE(sheet->property("compactFit").toString(),
                 QStringLiteral("bottom"));
        QPushButton* safe = buttonWith(sheet, "sheetSafe");
        QPushButton* other = buttonWith(sheet, "sheetAnswer");
        QVERIFY(safe && other);
        QCOMPARE(safe->text(), QStringLiteral("Keep"));
        QCOMPARE(safe->objectName(), QStringLiteral("primary"));
        QVERIFY(safe->height() >= 48);
        QVERIFY(safe->width() >= sheet->width() - 2 * 16 - 1); // full width
        QVERIFY(other->geometry().bottom() < safe->geometry().top());
        QVERIFY(other->styleSheet().contains(theme::danger().name()));
        // The sentence is on the sheet.
        bool said = false;
        for (QLabel* l : sheet->findChildren<QLabel*>())
            said = said || l->text() == QStringLiteral("Delete this block?");
        QVERIFY(said);

        // Deaf at first: the second of two quick taps answers nothing, and
        // the question is still there to be read.
        QTest::mouseClick(other, Qt::LeftButton);
        QTest::mouseClick(safe, Qt::LeftButton);
        QVERIFY(sheet && sheet->isVisible());
        QCOMPARE(deleted, 0);

        QTest::qWait(sheets::kDeafMs + 20);
        QTest::mouseClick(safe, Qt::LeftButton);
        QVERIFY(!sheet || !sheet->isVisible());
        QCOMPARE(deleted, 0);

        sheet = open();
        QVERIFY(QTest::qWaitForWindowExposed(sheet));
        QTest::qWait(sheets::kDeafMs + 20);
        QTest::mouseClick(buttonWith(sheet, "sheetAnswer"), Qt::LeftButton);
        QVERIFY(!sheet || !sheet->isVisible());
        QCOMPARE(deleted, 1);
    }

    // UI_SPEC C58 - the calendar is one sheet.
    void theCalendarSheetGivesTheDayThatWasPickedOrNoDate()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        QWidget owner;
        QDate got(1999, 1, 1);
        int answers = 0;
        const auto open = [&](bool offersNoDate) {
            QPointer<QDialog> sheet = sheets::pickDate(
                &owner, QStringLiteral("Due date"), QDate(2026, 7, 2),
                QStringLiteral("Set date"), offersNoDate,
                [&](const QDate& d) { got = d; ++answers; },
                QDate(2026, 7, 1));
            return sheet;
        };
        const auto buttonWith = [](QDialog* sheet, const char* property) {
            for (QPushButton* b : sheet->findChildren<QPushButton*>())
                if (b->property(property).isValid())
                    return b;
            return static_cast<QPushButton*>(nullptr);
        };

        // No "No date" where no date is not an answer.
        QPointer<QDialog> sheet = open(false);
        QCOMPARE(sheet->property("compactFit").toString(),
                 QStringLiteral("bottom"));
        QVERIFY(!buttonWith(sheet, "sheetNoDate"));
        auto* calendar = sheet->findChild<QCalendarWidget*>(
            QStringLiteral("sheetCalendar"));
        QVERIFY(calendar);
        QCOMPARE(calendar->selectedDate(), QDate(2026, 7, 2));
        QCOMPARE(calendar->minimumDate(), QDate(2026, 7, 1));
        calendar->setSelectedDate(QDate(2026, 7, 9));
        QPushButton* pick = buttonWith(sheet, "sheetPick");
        QVERIFY(pick);
        QCOMPARE(pick->text(), QStringLiteral("Set date"));
        pick->click();
        QCOMPARE(got, QDate(2026, 7, 9));
        QCOMPARE(answers, 1);
        QVERIFY(!sheet || !sheet->isVisible());

        // Closing it gives nothing.
        sheet = open(true);
        sheet->reject();
        QCOMPARE(answers, 1);

        // "No date" gives a date that is not one.
        sheet = open(true);
        QPushButton* none = buttonWith(sheet, "sheetNoDate");
        QVERIFY(none);
        none->click();
        QCOMPARE(answers, 2);
        QVERIFY(!got.isValid());
    }

    // UI_SPEC C68 - on a phone the block's menu is an action sheet, and
    // Delete asks before it deletes.
    void onAPhoneTheBlocksMenuIsAnActionSheetAndDeleteAsksFirst()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev =
            data.addEvent(QDate::currentDate(), 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);
        PlannerPage page(&data, &tracker);

        const auto askForMenu = [&]() {
            QVERIFY(QMetaObject::invokeMethod(
                &page, "onEventMenuRequested", Q_ARG(QString, ev),
                Q_ARG(QPoint, QPoint(10, 10))));
        };
        const auto rowNamed = [](QDialog* sheet, const QString& text) {
            for (QPushButton* b : sheet->findChildren<QPushButton*>())
                if (b->text() == text)
                    return b;
            return static_cast<QPushButton*>(nullptr);
        };

        askForMenu();
        QPointer<QDialog> menu =
            page.findChild<QDialog*>(QStringLiteral("actionSheet"));
        QVERIFY(menu);
        QVERIFY(!page.findChild<QMenu*>()); // not the desktop's menu
        // Named after the block; three rows in this order, then Cancel.
        bool named = false;
        for (QLabel* l : menu->findChildren<QLabel*>())
            named = named || l->text() == QStringLiteral("Study");
        QVERIFY(named);
        QStringList rows;
        for (QPushButton* b : menu->findChildren<QPushButton*>())
            rows << b->text();
        QCOMPARE(rows, (QStringList{QStringLiteral("Open"),
                                    QStringLiteral("Move or swap"),
                                    QStringLiteral("Duplicate"),
                                    QStringLiteral("Delete"),
                                    QStringLiteral("Cancel")}));

        // Delete asks; the block is still there.
        rowNamed(menu, QStringLiteral("Delete"))->click();
        QVERIFY(data.eventById(ev));
        QPointer<QDialog> question =
            page.findChild<QDialog*>(QStringLiteral("messageSheet"));
        QVERIFY(question);
        // Keep keeps.
        QTest::qWait(sheets::kDeafMs + 20);
        rowNamed(question, QStringLiteral("Keep"))->click();
        QVERIFY(data.eventById(ev));

        // Again, and this time Delete.
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        askForMenu();
        menu.clear();
        for (QDialog* d : page.findChildren<QDialog*>(
                 QStringLiteral("actionSheet")))
            if (d->isVisible())
                menu = d;
        QVERIFY(menu);
        rowNamed(menu, QStringLiteral("Delete"))->click();
        question.clear();
        for (QDialog* d : page.findChildren<QDialog*>(
                 QStringLiteral("messageSheet")))
            if (d->isVisible())
                question = d;
        QVERIFY(question);
        // A second quick tap does not go through the question (C57).
        rowNamed(question, QStringLiteral("Delete"))->click();
        QVERIFY(data.eventById(ev));
        QTest::qWait(sheets::kDeafMs + 20);
        QSignalSpy bar(&page, &PlannerPage::undoBarRequested);
        rowNamed(question, QStringLiteral("Delete"))->click();
        QVERIFY(!data.eventById(ev));
        // C70: the bar names it, and Undo brings the same block back.
        QCOMPARE(bar.count(), 1);
        QVERIFY(bar.first().at(0).toString().contains(
            QStringLiteral("Study")));
        const UndoAction undo = bar.first().at(1).value<UndoAction>();
        QVERIFY(bool(undo));
        undo();
        QVERIFY(data.eventById(ev));
        // Pressed when it cannot work, it says why and offers nothing.
        undo();
        QCOMPARE(bar.count(), 2);
        QVERIFY(!bool(bar.last().at(1).value<UndoAction>()));

        // Open opens the Planned block's sheet (C61).
        const QString second =
            data.addEvent(QDate::currentDate(), 13 * 60, 14 * 60, act);
        QVERIFY(QMetaObject::invokeMethod(
            &page, "onEventMenuRequested", Q_ARG(QString, second),
            Q_ARG(QPoint, QPoint(10, 10))));
        menu.clear();
        for (QDialog* d : page.findChildren<QDialog*>(
                 QStringLiteral("actionSheet")))
            if (d->isVisible())
                menu = d;
        QVERIFY(menu);
        rowNamed(menu, QStringLiteral("Open"))->click();
        QVERIFY(page.findChild<BlockSheet*>());
    }

    // UI_SPEC C69 - Duplicate plans a copy in the first free time after
    // the block, and the bar's Undo removes it.
    void duplicatingABlockPlansACopyInTheFirstFreeTimeAfterIt()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day = QDate::currentDate();
        const QString ev = data.addEvent(day, 10 * 60, 11 * 60, act,
                                         QStringLiteral("Chapter 3"));
        data.setEventNote(ev, QStringLiteral("Bring the lab report"));
        // Something right after it, half an hour long: the copy must skip
        // the half hour that is left before noon and land after 12:30.
        data.addAdHocEvent(day, 11 * 60 + 30, 12 * 60 + 30,
                           QStringLiteral("Lunch"));
        TrackerService tracker(&data);
        PlannerPage page(&data, &tracker);
        QSignalSpy bar(&page, &PlannerPage::undoBarRequested);

        QVERIFY(QMetaObject::invokeMethod(&page, "duplicateBlock",
                                          Q_ARG(QString, ev)));
        const Event* copy = nullptr;
        for (const Event* e : data.eventsOn(day))
            if (e->id != ev && e->activityId == act)
                copy = e;
        QVERIFY(copy);
        QCOMPARE(copy->plannedStartMinutes, 12 * 60 + 30);
        QCOMPARE(copy->plannedEndMinutes, 13 * 60 + 30);
        QCOMPARE(copy->title, QStringLiteral("Chapter 3"));
        QCOMPARE(copy->note, QStringLiteral("Bring the lab report"));
        QVERIFY(copy->segments.isEmpty());
        QVERIFY(copy->scheduleId.isEmpty());
        const QString copyId = copy->id;
        QCOMPARE(bar.count(), 1);
        QCOMPARE(bar.first().at(0).toString(), QStringLiteral("Copied to 12:30"));

        // Undo removes the copy and leaves the block.
        const UndoAction undo = bar.first().at(1).value<UndoAction>();
        QVERIFY(bool(undo));
        undo();
        QVERIFY(!data.eventById(copyId));
        QVERIFY(data.eventById(ev));

        // A day with nothing free after the block: nothing is planned.
        const int last = plan::kDayEndMinutes;
        const QString late = data.addAdHocEvent(day, last - 60, last,
                                                QStringLiteral("Late"));
        QVERIFY(!late.isEmpty());
        const int before = data.eventsOn(day).size();
        QVERIFY(QMetaObject::invokeMethod(&page, "duplicateBlock",
                                          Q_ARG(QString, late)));
        QCOMPARE(data.eventsOn(day).size(), before);
        QCOMPARE(bar.count(), 2);
        QVERIFY(!bool(bar.last().at(1).value<UndoAction>()));
    }

    // UI_SPEC C68, D26 - a desktop keeps the menu it has.
    void onADesktopTheBlocksMenuIsStillAMenu()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev =
            data.addEvent(QDate::currentDate(), 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);
        PlannerPage page(&data, &tracker);
        QVERIFY(QMetaObject::invokeMethod(
            &page, "onEventContextMenu", Q_ARG(QString, ev),
            Q_ARG(QPoint, QPoint(10, 10))));
        QMenu* menu = page.findChild<QMenu*>();
        QVERIFY(menu);
        QCOMPARE(menu->actions().size(), 2);
        QVERIFY(!page.findChild<QDialog*>(QStringLiteral("actionSheet")));
        menu->hide();
    }

    // The two bugs seen on the phone in 31.3.0, and D24.
    void theDesktopPickerNamesItsPillsAndKeepsItsFullList()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        for (int i = 0; i < 8; ++i)
            data.addActivity(QStringLiteral("Course %1").arg(i), cat);
        data.addTask("Write the essay", cat, QDate());

        PickActivityDialog pick(&data, QDate(2026, 7, 15), 2);
        // The pills say minutes. They read "1m 2m 3m 4m" in 31.3.0.
        QStringList pills;
        for (QPushButton* b : pick.findChildren<QPushButton*>())
            if (b->property("pickPill").isValid())
                pills << b->text();
        QCOMPARE(pills, (QStringList{QStringLiteral("30m"), QStringLiteral("1h"),
                                     QStringLiteral("1h 30m"),
                                     QStringLiteral("2h")}));

        // Every activity and the task, with the header, and no glyph.
        auto* list = pick.findChild<QListWidget*>(QStringLiteral("pickList"));
        QVERIFY(list);
        QCOMPARE(list->count(), 1 + 8 + 1);
        for (int i = 0; i < list->count(); ++i)
            QVERIFY(!list->item(i)->text().contains(QChar(0x2610)));
        QCOMPARE(list->item(list->count() - 1)->text(),
                 QStringLiteral("Write the essay"));
    }

    // UI_SPEC C38 (amended) - on a phone the FIRST tap on a tile opens the
    // number pad in the sheet, and the phone's own keyboard is never asked
    // for. The owner tried the first build, where the second tap focused
    // the field: Android answered with a keyboard full of letters.
    void theFirstTapOnAnHourTileOpensThePadAndNeverAsksForAKeyboard()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;

        TimeRangeEdit hours(TimeRangeEdit::Look::Tiles);
        hours.setFieldNames(QStringLiteral("from"), QStringLiteral("to"));
        hours.setRange(8 * 60, 9 * 60);
        hours.resize(328, 400);
        hours.show();
        QVERIFY(QTest::qWaitForWindowExposed(&hours));
        hours.activateWindow();

        auto* from = hours.findChild<QTimeEdit*>(QStringLiteral("from"));
        auto* to   = hours.findChild<QTimeEdit*>(QStringLiteral("to"));
        auto* pad  = hours.findChild<QWidget*>(QStringLiteral("hourPad"));
        QVERIFY(from && to && pad);
        QPushButton* step = nullptr;
        for (QPushButton* b : hours.findChildren<QPushButton*>())
            if (b->property("stepMinutes").toInt() == 15)
                step = b;
        QVERIFY(step);

        // Before any tap: the step buttons, no pad.
        QVERIFY(!hours.padOpen());
        QVERIFY(step->isVisibleTo(&hours));
        QVERIFY(!pad->isVisibleTo(&hours));

        // ONE tap, on the digits themselves (the field's inner line edit
        // is what a finger actually lands on).
        QSignalSpy changed(&hours, &TimeRangeEdit::rangeChanged);
        auto* inner = from->findChild<QLineEdit*>();
        QVERIFY(inner);
        QTest::mouseClick(inner, Qt::LeftButton);
        QVERIFY2(hours.padOpen(), "the first tap on a tile did not open the pad");
        QCOMPARE(hours.selectedTile(), 0);
        QVERIFY(pad->isVisibleTo(&hours));
        QVERIFY(!step->isVisibleTo(&hours)); // in place of the step buttons

        // No keyboard: nothing in the control can hold the focus, and
        // nothing does. Focus is the only thing that asks for one.
        QCOMPARE(from->focusPolicy(), Qt::NoFocus);
        QCOMPARE(inner->focusPolicy(), Qt::NoFocus);
        QVERIFY(!from->hasFocus() && !inner->hasFocus());
        for (QPushButton* b : hours.findChildren<QPushButton*>())
            QCOMPARE(b->focusPolicy(), Qt::NoFocus);
        QVERIFY2(!hours.isAncestorOf(QApplication::focusWidget()),
                 "a tap on an hour tile gave something the focus");

        // The keys, pressed as a finger presses them.
        const auto press = [&hours](int digit) {
            for (QPushButton* b : hours.findChildren<QPushButton*>())
                if (b->property("padRole").toString() == QStringLiteral("digit")
                    && b->property("padDigit").toInt() == digit) {
                    b->click();
                    return;
                }
            QFAIL("no such key on the pad");
        };
        const auto role = [&hours](const char* name) {
            QPushButton* found = nullptr;
            for (QPushButton* b : hours.findChildren<QPushButton*>())
                if (b->property("padRole").toString() == QLatin1String(name))
                    found = b;
            return found;
        };
        QVERIFY(role("erase") && role("done"));

        press(0); press(6);
        QCOMPARE(hours.startMinutes(), 6 * 60);        // 06:00 so far
        press(1); press(5);
        QCOMPARE(hours.startMinutes(), 6 * 60 + 15);   // 06:15
        QCOMPARE(from->time(), QTime(6, 15));
        QVERIFY(changed.size() >= 1);                  // announced as an edit
        QCOMPARE(hours.endMinutes(), 9 * 60);          // the other tile is not touched

        role("erase")->click();
        QCOMPARE(hours.startMinutes(), 6 * 60 + 10);
        role("erase")->click(); role("erase")->click(); role("erase")->click();
        QCOMPARE(hours.startMinutes(), 8 * 60);        // nothing typed: as before
        press(7); press(3); press(0);
        QCOMPARE(hours.startMinutes(), 7 * 60 + 30);   // 7 is an hour by itself
        press(9);                                      // a full time: start again
        QCOMPARE(hours.startMinutes(), 9 * 60);

        // The other tile, with the pad open: the pad stays and changes target.
        QTest::mouseClick(to->findChild<QLineEdit*>(), Qt::LeftButton);
        QVERIFY(hours.padOpen());
        QCOMPARE(hours.selectedTile(), 1);
        press(1); press(3); press(3); press(0);
        QCOMPARE(hours.endMinutes(), 13 * 60 + 30);
        QCOMPARE(hours.startMinutes(), 9 * 60);
        press(0); press(0); press(0); press(0);        // midnight is the END here
        QCOMPARE(hours.endMinutes(), 24 * 60);

        // Done: the pad goes, the step buttons return, and they still work.
        QSignalSpy finished(&hours, &TimeRangeEdit::editingFinished);
        role("done")->click();
        QVERIFY(!hours.padOpen());
        QVERIFY(step->isVisibleTo(&hours));
        QCOMPARE(finished.size(), 1);
        hours.setRange(9 * 60, 10 * 60);
        step->click();
        QCOMPARE(hours.endMinutes(), 10 * 60 + 15);
    }

    // D25 - a desktop has a keyboard: a click puts the cursor in the tile
    // and no pad appears.
    void aDesktopHourTileTakesTheCursorAndShowsNoPad()
    {
        TimeRangeEdit hours(TimeRangeEdit::Look::Tiles);
        hours.setFieldNames(QStringLiteral("from"), QStringLiteral("to"));
        hours.setRange(8 * 60, 9 * 60);
        hours.show();
        QVERIFY(QTest::qWaitForWindowExposed(&hours));
        hours.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&hours));
        auto* from = hours.findChild<QTimeEdit*>(QStringLiteral("from"));
        QVERIFY(from);
        QTest::mouseClick(from->findChild<QLineEdit*>(), Qt::LeftButton);
        QVERIFY(!hours.padOpen());
        QVERIFY(from->hasFocus());
        QCOMPARE(hours.selectedTile(), 0);
    }

    // UI_SPEC C37, C38 - the hours as tiles with step buttons.
    void theHourTilesStepTheChosenTileAndStayInsideTheDay()
    {
        TimeRangeEdit hours(TimeRangeEdit::Look::Tiles);
        hours.setFieldNames(QStringLiteral("from"), QStringLiteral("to"));
        hours.setRange(6 * 60 + 15, 13 * 60 + 30);
        auto* length = hours.findChild<QLabel*>(QStringLiteral("hourLength"));
        QVERIFY(length);
        QCOMPARE(length->text(), QStringLiteral("7 h 15 min"));

        QSignalSpy changed(&hours, &TimeRangeEdit::rangeChanged);
        // To is the chosen tile to begin with.
        QCOMPARE(hours.selectedTile(), 1);
        QPushButton* plusQuarter = nullptr;
        for (QPushButton* b : hours.findChildren<QPushButton*>())
            if (b->property("stepMinutes").toInt() == 15)
                plusQuarter = b;
        QVERIFY(plusQuarter);
        plusQuarter->click();
        QCOMPARE(hours.endMinutes(), 13 * 60 + 45);
        QCOMPARE(hours.startMinutes(), 6 * 60 + 15);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(length->text(), QStringLiteral("7 h 30 min"));

        hours.selectTile(0);
        hours.stepSelected(-60);
        QCOMPARE(hours.startMinutes(), 5 * 60 + 15);
        hours.stepSelected(-600); // clamped to the day, never wrapped
        QCOMPARE(hours.startMinutes(), 0);

        hours.selectTile(1);
        hours.setRange(22 * 60, 23 * 60 + 45);
        hours.stepSelected(60);
        QCOMPARE(hours.endMinutes(), 24 * 60); // midnight is the end
        QCOMPARE(length->text(), QStringLiteral("2 h"));

        // D25: Up in a tile is a quarter of an hour, not one minute.
        auto* from = hours.findChild<QTimeEdit*>(QStringLiteral("from"));
        QVERIFY(from);
        from->setTime(QTime(8, 0));
        from->stepBy(1);
        QCOMPARE(hours.startMinutes(), 8 * 60 + 15);

        // setRange() is the caller, not the user: it announces nothing.
        const int announced = changed.size();
        hours.setRange(9 * 60, 10 * 60);
        QCOMPARE(changed.size(), announced);
    }

    // 31.2.1 — the field you tap stays above the keyboard. On a phone a
    // tapped field deep in a scroll area had nothing moving it into view, and
    // the keyboard that opened next covered it. Pinned both ways: a desktop
    // focus change must NOT scroll (a click already lands on something the
    // person can see), a phone one must.
    void aFocusedFieldScrollsIntoViewOnlyOnAPhone()
    {
        responsive::installCompactFocusKeeper(qApp);

        QScrollArea area;
        area.setWidgetResizable(true);
        auto* content = new QWidget;
        auto* column = new QVBoxLayout(content);
        auto* filler = new QLabel(QStringLiteral("tall"), content);
        filler->setMinimumHeight(3000); // the field starts far below the fold
        column->addWidget(filler);
        auto* deep = new QLineEdit(content);
        column->addWidget(deep);
        auto* top = new QLineEdit(content);
        column->insertWidget(0, top);
        area.setWidget(content);
        area.resize(400, 300);
        area.show();
        QVERIFY(QTest::qWaitForWindowExposed(&area));
        // setFocus() is a no-op on offscreen until the window is active.
        area.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&area));

        // Desktop: focus moves, the view does not.
        releaseShell("TICKTIMER_COMPACT");
        deep->setFocus();
        QVERIFY(deep->hasFocus());
        QTest::qWait(1); // the keeper is queued; give it the turn it would use
        QCOMPARE(area.verticalScrollBar()->value(), 0);

        // Phone: the same focus change brings the field into view.
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        } compactMode;
        top->setFocus();
        QTest::qWait(1);
        QCOMPARE(area.verticalScrollBar()->value(), 0); // already visible
        deep->setFocus();
        QTest::qWait(1);
        QVERIFY2(area.verticalScrollBar()->value() > 0,
                 "a focused field below the fold was left there on a phone");
        const QRect seen = area.viewport()->rect();
        const QRect field(deep->mapTo(area.viewport(), QPoint(0, 0)),
                          deep->size());
        QVERIFY2(seen.contains(field),
                 "the focused field was scrolled toward, but not into, view");
    }

    // v30.7 — the ad-hoc path had exactly one door and a phone has no key
    // for it. Typing a block's name was bound to QLineEdit::returnPressed,
    // and the only place that was written down was the placeholder, which
    // Qt hides as soon as you type. Driven by objectName, like every other
    // control this suite presses.
    void aTypedBlockCanBeConfirmedWithoutAnEnterKey()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        data.addActivity("Study", cat);

        PickActivityDialog pick(&data, QDate(2026, 7, 15), 2);
        auto* plan =
            pick.findChild<QPushButton*>(QStringLiteral("pickPlanAdHoc"));
        auto* field = pick.findChild<QLineEdit*>();
        QVERIFY(plan && field);

        // Disabled with nothing to plan: the button teaches the rule rather
        // than failing silently the way Enter did.
        QVERIFY(!plan->isEnabled());

        field->setText(QStringLiteral("   ")); // whitespace is not an answer
        QVERIFY(!plan->isEnabled());

        field->setText(QStringLiteral("Fix the bike"));
        QVERIFY(plan->isEnabled());

        QSignalSpy accepted(&pick, &QDialog::accepted);
        plan->click();
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(pick.chosenKind(), PickActivityDialog::Kind::AdHoc);
        QCOMPARE(pick.enteredTitle(), QStringLiteral("Fix the bike"));
        // The caller performs the write; the dialog only answers. Unchanged,
        // and worth re-asserting beside a new confirm path.
        QVERIFY(data.events().isEmpty());
    }

    // ---- planning by touch --------------------------------------------------
    // Hand-built events with an explicit source, because QTest::mousePress
    // sends an unsynthesised one and so takes the DESKTOP branch — which is
    // exactly the distinction under test.

    void aSecondTapOnAFreeSlotPlansIt()
    {
        AppData data;
        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.resize(360, 900);
        // Qt decides touch-vs-mouse from QMouseEvent::source(), which only IT
        // can set — hence the seam. Without it this test silently exercises
        // the desktop path and proves nothing about the phone.
        agenda.setTouchGesturesForTesting(true);
        QSignalSpy spy(&agenda, &AgendaWidget::emptySlotClicked);

        // A point inside a free slot, below the top padding and right of the
        // hour gutter.
        const QPoint p(AgendaWidget::kDefaultGutter + 40, 120);
        const auto tap = [&]() {
            QMouseEvent press(QEvent::MouseButtonPress, p, agenda.mapToGlobal(p),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier,
                              QPointingDevice::primaryPointingDevice());
            press.setTimestamp(0);
            QMouseEvent release(QEvent::MouseButtonRelease, p,
                                agenda.mapToGlobal(p), Qt::LeftButton,
                                Qt::NoButton, Qt::NoModifier,
                                QPointingDevice::primaryPointingDevice());
            release.setTimestamp(0);
            QCoreApplication::sendEvent(&agenda, &press);
            QCoreApplication::sendEvent(&agenda, &release);
        };

        tap();
        QCOMPARE(spy.count(), 0); // the first tap only ARMS the slot
        tap();
        QCOMPARE(spy.count(), 1); // the second opens the planner

        // ...and a MOUSE still plans on the first click. Adding a hold or a
        // double-click to a desktop would be a regression, so it is pinned.
        AgendaWidget desktop(&data, &tracker);
        desktop.resize(900, 900);
        QSignalSpy mouseSpy(&desktop, &AgendaWidget::emptySlotClicked);
        QTest::mousePress(&desktop, Qt::LeftButton, Qt::NoModifier, p);
        QCOMPARE(mouseSpy.count(), 1);
    }

    // ---- the three shells (design-addendum-shells.md, slice S1) ------------
    // Each leaf class builds offscreen and reports its own kind. This is the
    // guard that lets the next slices MOVE members between these classes: a
    // move that breaks construction order fails here, on the desktop, instead
    // of on a phone weeks later.
    //
    // TICKTIMER_SHELL is set for the phone leaves because the pages still ask
    // shell::onPhone() until slice S6, and a phone shell around desktop
    // pages is a window no device would ever show.
    // ---- slice S3: the core lives without a window ------------------------

    void theCoreLoadsMutatesAndAutosavesWithNoWindow()
    {
        const QString user = QStringLiteral("s3-core-only");
        QFile::remove(JsonStore::filePathForUser(user));
        QString taskId;
        {
            AppCore core(user); // no shell anywhere in this scope
            QVERIFY(!core.plannerRefused());
            QVERIFY2(!core.data().categories().isEmpty(),
                     "a first run seeds the starter categories");
            taskId = core.data().addTask(QStringLiteral("written with no window"),
                                         core.data().categories().first().id);
            QVERIFY(!taskId.isEmpty());
        }
        // A second core on the same account reads what the first one saved:
        // the autosave is the core's, not a window's.
        AppCore again(user);
        bool found = false;
        for (const Task& t : again.data().tasks())
            found = found || t.id == taskId;
        QVERIFY2(found, "the task must have reached the disk with no window");
        QFile::remove(JsonStore::filePathForUser(user));
    }

    void twoShellsInARowShowTheSameCore()
    {
        // The point of S3 in one test: the planner outlives a window. Build
        // a shell, destroy it, build a DIFFERENT shell over the same core.
        AppCore core;
        const int tasksBefore = core.data().tasks().size();
        {
            DesktopShell first(core.port());
            QCOMPARE(first.kind(), shell::Kind::Desktop);
        }
        QCOMPARE(core.data().tasks().size(), tasksBefore);
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); clearWindowPrefs(); }
        } compactMode;
        AndroidShell second(core.port());
        QCOMPARE(second.kind(), shell::Kind::Android);
        QVERIFY(second.findChild<MobileNavBar*>());
        QCOMPARE(core.data().tasks().size(), tasksBefore);
    }

    // ---- Shells slice S4: a shell depends on the CONTRACT, nothing else ----
    //
    // FakeCore is a CorePort with no AppCore behind it: no store, no alarm
    // service, no sync service. If a shell builds and works over it, the
    // shell needs only what CorePort.h lists.
    static QToolButton* syncButtonOf(QWidget& w)
    {
        for (QToolButton* b : w.findChildren<QToolButton*>())
            if (b->text().endsWith(QStringLiteral("Sync")))
                return b;
        return nullptr;
    }

    // Slice S7: WHICH notifier is the leaf's answer, asked once, and the
    // alarm schedule reaches it with no platform check on the way.
    // Slice S8: each build compiles only its own leaves. THIS build is the
    // one that must have all three - it constructs each by name.
    void theTestBuildHasEveryShellAndTheFactoryBuildsEach()
    {
        clearWindowPrefs();
        for (shell::Kind kind : {shell::Kind::Desktop, shell::Kind::Ios,
                                 shell::Kind::Android}) {
            QVERIFY2(shell::available(kind), shell::name(kind));
            FakeCore fake;
            std::unique_ptr<Shell> w = shell::make(kind, fake);
            QVERIFY2(w, shell::name(kind));
        }
        // A forced shell that IS in the build is honoured as before.
        struct Hook { ~Hook() { releaseShell("TICKTIMER_SHELL"); } } hook;
        qputenv("TICKTIMER_SHELL", "ios");
        QCOMPARE(shell::pick(), shell::Kind::Ios);
        clearWindowPrefs();
    }

    void aShellSpeaksThroughTheNotifierItsLeafMade()
    {
        clearWindowPrefs();
        FakeCore fake;
        NotifierCounts counts;
        {
            NotifierProbeShell w(fake, &counts);
            QCOMPARE(counts.made, 1); // asked once, by build()
            const int before = counts.published;
            emit fake.scheduleChanged({});
            QCOMPARE(counts.published, before + 1);
        }
        QCOMPARE(counts.made, 1);
        clearWindowPrefs();
    }

    // The real leaves still build with the base answer on a desktop build -
    // AndroidShell included, whose override only differs on Android.
    void everyLeafHasANotifierOnThisBuild()
    {
        clearWindowPrefs();
        for (shell::Kind kind : {shell::Kind::Desktop, shell::Kind::Ios,
                                 shell::Kind::Android}) {
            FakeCore fake;
            std::unique_ptr<Shell> w = shell::make(kind, fake);
            QVERIFY(w);
            // A schedule arriving must not crash a shell that has no OS to
            // hand it to: DesktopNotifier::publish() is a no-op by design.
            emit fake.scheduleChanged({});
            QCOMPARE(w->kind(), kind);
        }
        clearWindowPrefs();
    }

    void aShellShowsWhatAFakeCoreSays()
    {
        struct ShellHook {
            ShellHook() { forceShell("TICKTIMER_SHELL", "android"); }
            ~ShellHook() { releaseShell("TICKTIMER_SHELL"); clearWindowPrefs(); }
        } hook;
        FakeCore fake;
        fake.fakeUsername = QStringLiteral("zed");
        AndroidShell w(fake);
        QCOMPARE(w.kind(), shell::Kind::Android);
        auto* avatar = w.findChild<QAbstractButton*>(QStringLiteral("profileBtn"));
        QVERIFY2(avatar, "the phone shell builds its avatar over a fake core");
        QCOMPARE(avatar->text(), QStringLiteral("Z"));
        QVERIFY2(fake.republishCalls >= 1,
                 "a new shell asks the core to repeat the alarm schedule");
    }

    void closingAShellAsksTheCoreToShutDownOnce()
    {
        clearWindowPrefs();
        FakeCore fake;
        {
            DesktopShell w(fake);
            QCOMPARE(fake.shutdownCalls, 0);
            w.close();
            QCOMPARE(fake.shutdownCalls, 1);
        }
        QCOMPARE(fake.shutdownCalls, 1); // destroying it is not a second ask
        clearWindowPrefs();
    }

    void turningSyncOnGoesThroughThePortAndTheButtonFollowsIt()
    {
        clearWindowPrefs();
        FakeCore fake;
        fake.fakeUsername = QStringLiteral("zed");
        DesktopShell w(fake);
        QVERIFY2(!syncButtonOf(w), "no Sync button before sync is on");

        w.enableSync(QStringLiteral("http://example.invalid"), QStringLiteral("t"));
        QCOMPARE(fake.enableSyncCalls, 1);
        QCOMPARE(fake.syncUrl, QStringLiteral("http://example.invalid"));
        QVERIFY2(fake.autoSync, "the shell turns auto-sync on through the port");
        QToolButton* b = syncButtonOf(w);
        QVERIFY2(b, "the rail gains a Sync button");
        QVERIFY(!b->text().contains(QChar(0x26A0)));

        // The guard is asked of the port too: a second call does nothing.
        w.enableSync(QStringLiteral("http://example.invalid"), QStringLiteral("t"));
        QCOMPARE(fake.enableSyncCalls, 1);

        // The warning sign is DERIVED from the port after each signal.
        fake.fakeConflict = true;
        emit fake.syncStateChanged();
        QVERIFY2(b->text().contains(QChar(0x26A0)),
                 "a pending conflict turns the button into a warning");
        fake.fakeConflict = false;
        emit fake.syncStateChanged();
        QVERIFY(!b->text().contains(QChar(0x26A0)));
        clearWindowPrefs();
    }

    void eachShellBuildsAndKnowsWhichOneItIs()
    {
        struct ShellHook {
            explicit ShellHook(const char* word) { forceShell("TICKTIMER_SHELL", word); }
            ~ShellHook() { releaseShell("TICKTIMER_SHELL"); clearWindowPrefs(); }
        };
        clearWindowPrefs();

        {
            ShellHook hook("desktop");
            AppCore wCore(QStringLiteral("phanp"));
            DesktopShell w(wCore.port());
            QCOMPARE(w.kind(), shell::Kind::Desktop);
            QVERIFY2(!w.findChild<MobileNavBar*>(),
                     "the desktop shell has no bottom bar");
        }
        {
            ShellHook hook("ios");
            AppCore wCore(QStringLiteral("phanp"));
            IosShell w(wCore.port());
            QCOMPARE(w.kind(), shell::Kind::Ios);
            // Its OWN bottom bar since the iOS chrome slice (IS-1): four
            // labelled tabs, and not the icon bar Android keeps.
            QVERIFY2(w.findChild<IosTabBar*>(),
                     "a phone shell builds a bottom bar");
            QVERIFY(!w.findChild<MobileNavBar*>());
            // The inheritance the addendum draws: one home for what both
            // phones share.
            QVERIFY(qobject_cast<PhoneShell*>(&w));
        }
        {
            ShellHook hook("android");
            AppCore wCore(QStringLiteral("phanp"));
            AndroidShell w(wCore.port());
            QCOMPARE(w.kind(), shell::Kind::Android);
            QVERIFY(w.findChild<MobileNavBar*>());
            QVERIFY(qobject_cast<PhoneShell*>(&w));
        }
    }

    // The factory main() and the screenshot tool both use: one place maps a
    // Kind to a class, so the two cannot drift apart.
    void theFactoryBuildsTheLeafTheKindNames()
    {
        struct ShellHook {
            explicit ShellHook(const char* word) { forceShell("TICKTIMER_SHELL", word); }
            ~ShellHook() { releaseShell("TICKTIMER_SHELL"); clearWindowPrefs(); }
        };
        clearWindowPrefs();

        for (shell::Kind kind : {shell::Kind::Desktop, shell::Kind::Ios,
                                 shell::Kind::Android}) {
            ShellHook hook(shell::name(kind));
            // The hook is what pick() reads first...
            QCOMPARE(shell::pick(), kind);
            // ...and make() builds exactly that leaf.
            AppCore core(QStringLiteral("phanp")); // first: it must outlive w
            const std::unique_ptr<Shell> w = shell::make(kind, core.port());
            QVERIFY(w);
            QCOMPARE(w->kind(), kind);
            // A phone has a bottom bar; which CLASS is the leaf's business
            // (the iPhone's is IosTabBar since IS-1).
            QCOMPARE(shell::isPhone(kind),
                     w->findChild<MobileNavBar*>() != nullptr
                         || w->findChild<IosTabBar*>() != nullptr);
        }
    }

    // --- The calendar's paint (design-addendum-agenda-paint.md) -----------

    // AP-1: a block drawn from a tile is the block drawn directly. Both
    // roads paint into images at the pixel ratios where tiling is allowed,
    // and the images are compared channel by channel.
    void aTiledBlockEqualsADirectlyDrawnBlock()
    {
        roundtile::Look block;
        block.fill        = theme::pastel(QColor("#4C6FE0"));
        block.radius      = 9;
        block.border      = theme::mix(QColor("#4C6FE0"), theme::surface(), 0.55f);
        block.stripe      = QColor("#4C6FE0");
        block.stripeWidth = 5;
        roundtile::Look pill;
        pill.fill   = theme::focus();
        pill.radius = 2;

        struct Case { roundtile::Look look; QRect rect; };
        const QVector<Case> cases = {
            {block, QRect(7, 5, 150, 90)},  // a week column's block
            {block, QRect(3, 3, 20, 20)},   // exactly two corners: no middle
            {block, QRect(11, 9, 333, 41)}, // a day view's block
            {pill,  QRect(6, 40, 120, 5)},  // the bar's track
            {pill,  QRect(6, 50, 4, 5)},    // narrower than two corners
        };

        for (int ratio : {1, 2, 3}) {
            for (const Case& c : cases) {
                auto paint = [&](bool tiled) {
                    QImage img(QSize(360, 110) * ratio,
                               QImage::Format_ARGB32_Premultiplied);
                    img.setDevicePixelRatio(ratio);
                    img.fill(theme::surface());
                    QPainter p(&img);
                    p.setRenderHint(QPainter::Antialiasing);
                    if (tiled)
                        roundtile::draw(p, c.rect, c.look);
                    else
                        roundtile::drawDirect(p, c.rect, c.look);
                    return img;
                };
                const QImage direct = paint(false);
                const QImage tiled  = paint(true);
                int worst = 0;
                for (int y = 0; y < direct.height(); ++y) {
                    for (int x = 0; x < direct.width(); ++x) {
                        const QRgb a = direct.pixel(x, y), b = tiled.pixel(x, y);
                        worst = qMax(worst, qAbs(qRed(a) - qRed(b)));
                        worst = qMax(worst, qAbs(qGreen(a) - qGreen(b)));
                        worst = qMax(worst, qAbs(qBlue(a) - qBlue(b)));
                        worst = qMax(worst, qAbs(qAlpha(a) - qAlpha(b)));
                    }
                }
                // 1 of 255 is the rounding of a smooth edge stored in a
                // picture and then copied; anything more is a wrong pixel.
                QVERIFY2(worst <= 1,
                         qPrintable(QStringLiteral("ratio %1, rect %2x%3: "
                                                   "worst channel difference %4")
                                        .arg(ratio).arg(c.rect.width())
                                        .arg(c.rect.height()).arg(worst)));
            }
        }
        QVERIFY2(roundtile::cachedTiles() >= 2, "the tiles were really used");
    }

    // AP-1's guards: where a tile could differ, the direct road is taken.
    void theTileStepsAsideWhereItCouldDiffer()
    {
        roundtile::Look block;
        block.fill   = QColor("#DDE6FB");
        block.radius = 9;
        block.border = QColor("#9FB2EE");
        const QRect roomy(10, 10, 100, 60);

        auto painterOn = [](QImage& img, qreal ratio) {
            img = QImage(QSize(200, 100) * ratio,
                         QImage::Format_ARGB32_Premultiplied);
            img.setDevicePixelRatio(ratio);
        };
        QImage img;
        {
            painterOn(img, 2.0);
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing);
            QVERIFY(roundtile::canTile(p, roomy, block));
            QVERIFY2(!roundtile::canTile(p, QRect(10, 10, 19, 60), block),
                     "too narrow for two corners");
            p.setOpacity(0.45); // a moved-away block
            QVERIFY2(!roundtile::canTile(p, roomy, block), "a faded painter");
            p.setOpacity(1.0);
            p.scale(1.3, 1.3);
            QVERIFY2(!roundtile::canTile(p, roomy, block), "a scaled painter");
        }
        {
            painterOn(img, 1.5); // a desktop at 150 %; Android is 2.81
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing);
            QVERIFY2(!roundtile::canTile(p, roomy, block),
                     "a fractional pixel ratio");
        }
        {
            painterOn(img, 2.0);
            QPainter p(&img); // no antialiasing: the tile is smooth
            QVERIFY(!roundtile::canTile(p, roomy, block));
        }
    }

    // AP-2 and AP-4: the calendar fills what it is asked to paint, and a
    // PART painted alone equals the same part of the whole. This is what
    // would break if the dirty-rectangle skip dropped a block or a line
    // that reaches into the part.
    void aPartOfTheCalendarPaintsLikeTheWhole()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Lecture", cat);
        const QDate day(2026, 3, 10);
        data.addEvent(day, 7 * 60, 8 * 60 + 30, act);
        data.addEvent(day, 9 * 60, 10 * 60, act);
        data.addEvent(day, 9 * 60, 10 * 60, act); // stacked beside it
        data.addEvent(day, 13 * 60, 13 * 60 + 30, act);
        data.addEvent(day, 18 * 60, 21 * 60, act);

        TrackerService tracker(&data);
        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(day);
        agenda.setGutter(60);
        agenda.resize(390, agenda.minimumHeight());
        QVERIFY(agenda.testAttribute(Qt::WA_OpaquePaintEvent));

        auto fresh = [&agenda]() {
            QImage img(agenda.size(), QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::magenta); // a colour the calendar never draws
            return img;
        };
        QImage whole = fresh();
        agenda.render(&whole, QPoint(), QRegion(agenda.rect()),
                      QWidget::RenderFlags());
        // Opaque means every pixel was painted.
        for (int y = 0; y < whole.height(); y += 7)
            for (int x = 0; x < whole.width(); x += 7)
                QVERIFY2(whole.pixel(x, y) != QColor(Qt::magenta).rgb(),
                         "the calendar left a pixel unpainted");

        // Parts that cut blocks, lines and labels at awkward places.
        const int h = agenda.height();
        const QVector<QRect> parts = {
            QRect(0, 0, 390, 40),
            QRect(0, h / 5, 390, 37),
            QRect(100, h / 4, 120, h / 3),
            QRect(0, h / 2 - 3, 390, 11),
            QRect(0, h - 60, 390, 60),
        };
        for (const QRect& part : parts) {
            QImage img = fresh();
            agenda.render(&img, part.topLeft(), QRegion(part),
                          QWidget::RenderFlags());
            QCOMPARE(img.copy(part), whole.copy(part));
        }
    }

    // --- The iPhone chrome (design-addendum-ios-shell.md) ----------------

    // IS-1: four tabs, with words, in the spec's order (UI_SPEC_IOS I3).
    void theIphoneHasFourLabelledTabs()
    {
        IosHook hook;
        AppCore core(QStringLiteral("phanp"));
        IosShell w(core.port());
        w.resize(390, 844);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        auto* bar = w.findChild<IosTabBar*>();
        QVERIFY(bar && bar->isVisible());
        QCOMPARE(bar->labels(),
                 QStringList({QStringLiteral("Today"), QStringLiteral("Calendar"),
                              QStringLiteral("Focus"), QStringLiteral("Tasks")}));
        QCOMPARE(bar->currentTab(), int(IosShell::TodayTab));
        // Apple's 49 pt, with no safe-area inset in a test.
        QCOMPARE(bar->height(), IosTabBar::kBarHeight);
    }

    // IS-1: Today and Calendar are two tabs over ONE page. The shell calls
    // two of PlannerPage's slots by NAME, so the names are pinned here: a
    // rename there would otherwise fail silently at run time.
    void todayAndCalendarAreOnePageInTwoModes()
    {
        IosHook hook;
        AppCore core(QStringLiteral("phanp"));
        IosShell w(core.port());
        w.resize(390, 844);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        auto* stack = w.findChild<QStackedWidget*>();
        auto* bar = w.findChild<IosTabBar*>();
        auto* planner = w.findChild<PlannerPage*>();
        auto* title = w.findChild<QLabel*>(QStringLiteral("h1"));
        QVERIFY(stack && bar && planner && title);
        const QMetaObject* mo = planner->metaObject();
        QVERIFY2(mo->indexOfSlot("setMode(int)") >= 0,
                 "IosShell invokes PlannerPage::setMode by name");
        QVERIFY2(mo->indexOfSlot("goToToday()") >= 0,
                 "IosShell invokes PlannerPage::goToToday by name");
        auto* switcher =
            planner->findChild<QPushButton*>(QStringLiteral("viewSwitcher"));
        QVERIFY(switcher);

        emit bar->tabRequested(IosShell::CalendarTab);
        QCOMPARE(stack->currentIndex(), 0);
        QCOMPARE(bar->currentTab(), int(IosShell::CalendarTab));
        QCOMPARE(title->text(), QStringLiteral("Calendar"));
        QVERIFY2(switcher->text().startsWith(QStringLiteral("Week of")),
                 qPrintable(switcher->text()));

        emit bar->tabRequested(IosShell::TodayTab);
        QCOMPARE(stack->currentIndex(), 0);
        QCOMPARE(bar->currentTab(), int(IosShell::TodayTab));
        QCOMPARE(title->text(), QStringLiteral("Today"));
        QCOMPARE(switcher->text(), QStringLiteral("Today"));
    }

    // IS-2: the top bar names the page; a pushed page shows the chevron,
    // hides the avatar and lights no tab.
    void theIphoneTopBarNamesThePage()
    {
        IosHook hook;
        AppCore core(QStringLiteral("phanp"));
        IosShell w(core.port());
        w.resize(390, 844);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        auto* bar = w.findChild<IosTabBar*>();
        auto* title = w.findChild<QLabel*>(QStringLiteral("h1"));
        auto* back = w.findChild<QPushButton*>(QStringLiteral("navBack"));
        auto* avatar = w.findChild<QPushButton*>(QStringLiteral("profileBtn"));
        QVERIFY(bar && title && back && avatar);

        QCOMPARE(title->text(), QStringLiteral("Today"));
        QVERIFY(!back->isVisible());
        QVERIFY(avatar->isVisible());

        emit bar->tabRequested(IosShell::TasksTab);
        QCOMPARE(title->text(), QStringLiteral("Tasks"));
        QCOMPARE(bar->currentTab(), int(IosShell::TasksTab));

        w.pushPage(2); // Life areas: no tab owns it
        QCOMPARE(title->text(), QStringLiteral("Life areas"));
        QVERIFY(back->isVisible());
        QVERIFY(!avatar->isVisible());
        QCOMPARE(bar->currentTab(), -1);

        QTest::mouseClick(back, Qt::LeftButton);
        QCOMPARE(title->text(), QStringLiteral("Tasks"));
        QVERIFY(!back->isVisible());
        QCOMPARE(bar->currentTab(), int(IosShell::TasksTab));
    }

    // IS-3: no button floats over the page; add is in the top bar.
    void theIphoneAddButtonIsInTheTopBar()
    {
        IosHook hook;
        AppCore core(QStringLiteral("phanp"));
        IosShell w(core.port());
        w.resize(390, 844);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        QVERIFY2(!w.findChild<QWidget*>(QStringLiteral("captureFab")),
                 "the iPhone has no floating +");
        auto* add = w.findChild<QPushButton*>(QStringLiteral("navAdd"));
        QVERIFY(add && add->isVisible());
        QVERIFY(add->width() >= 44 && add->height() >= 44);
        // The whole chrome fits a 390 pt screen: nothing pans sideways.
        QVERIFY2(w.minimumSizeHint().width() <= 390,
                 qPrintable(QString::number(w.minimumSizeHint().width())));
    }

    // IS-1 + UX-1: a feature switched off takes its tab with it.
    void theFocusTabFollowsItsFeature()
    {
        IosHook hook;
        struct Restore {
            bool was = features::enabled(features::Feature::Pomodoro);
            ~Restore() { features::setEnabled(features::Feature::Pomodoro, was); }
        } restore;
        features::setEnabled(features::Feature::Pomodoro, true);

        AppCore core(QStringLiteral("phanp"));
        IosShell w(core.port());
        w.resize(390, 844);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* bar = w.findChild<IosTabBar*>();
        QVERIFY(bar);
        QCOMPARE(bar->labels().size(), 4);

        features::setEnabled(features::Feature::Pomodoro, false);
        w.applyFeatures();
        QCOMPARE(bar->labels(),
                 QStringList({QStringLiteral("Today"), QStringLiteral("Calendar"),
                              QStringLiteral("Tasks")}));
    }

    // The older hook still works, as an alias: every phone test in this file
    // sets TICKTIMER_COMPACT, and it now means "the Android shell".
    void theOlderCompactHookMeansTheAndroidShell()
    {
        struct CompactMode {
            explicit CompactMode(const char* v) { forceShell("TICKTIMER_COMPACT", v); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
        };
        {
            CompactMode on("1");
            QCOMPARE(shell::pick(), shell::Kind::Android);
        }
        {
            CompactMode off("0");
            QCOMPARE(shell::pick(), shell::Kind::Desktop);
        }
        // With no hook at all the platform decides, and this suite is a
        // desktop build.
        QCOMPARE(shell::pick(), shell::Kind::Desktop);
    }

    // ---- the phone shell ---------------------------------------------------
    // Gated on the DEVICE (TICKTIMER_COMPACT), not on container width, so
    // these construct a genuinely different window rather than a narrow one.

    void theMobileShellReplacesTheRail()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); clearWindowPrefs(); }
        } compactMode;
        clearWindowPrefs();

        AppCore wCore(QStringLiteral("phanp"));
        AndroidShell w(wCore.port());
        w.resize(360, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::qWait(5);

        auto* bar = w.findChild<MobileNavBar*>();
        QVERIFY2(bar, "the phone shell must build a bottom bar");
        QVERIFY(bar->isVisible());

        // Slice S2: the rail is the DESKTOP shell's. A phone shell does not
        // build one at all - before S2 it built one and kept it hidden.
        const auto isRail = [](const QWidget* c) {
            return c->maximumWidth() == 190 && c->minimumWidth() == 190;
        };
        for (QWidget* c : w.findChildren<QWidget*>())
            QVERIFY2(!isRail(c), "a phone shell must not build a rail");

        // The profile button replaces the hamburger.
        QVERIFY(w.findChild<QPushButton*>(QStringLiteral("profileBtn")));
        QVERIFY(w.findChild<QPushButton*>(QStringLiteral("captureFab")));
        QVERIFY2(!w.findChild<QPushButton*>(QStringLiteral("railToggle")),
                 "the rail toggle has no job on a phone, so it is not built");

        // And the mirror, so the test cannot pass by nobody building a rail:
        // the desktop shell has the rail and the toggle, and no phone chrome.
        releaseShell("TICKTIMER_COMPACT");
        AppCore dCore(QStringLiteral("phanp"));
        DesktopShell d(dCore.port());
        bool desktopHasRail = false;
        for (QWidget* c : d.findChildren<QWidget*>())
            desktopHasRail = desktopHasRail || isRail(c);
        QVERIFY2(desktopHasRail, "the desktop shell builds the rail");
        QVERIFY(d.findChild<QPushButton*>(QStringLiteral("railToggle")));
        QVERIFY(!d.findChild<MobileNavBar*>());
        QVERIFY(!d.findChild<QPushButton*>(QStringLiteral("profileBtn")));
        QVERIFY(!d.findChild<QPushButton*>(QStringLiteral("captureFab")));
        QVERIFY(!d.findChild<QPushButton*>(QStringLiteral("backBtn")));
    }

    // The bar's tab order is NOT the stack's order, so this pins the mapping
    // rather than the positions: Assistant is the third tab and page six.
    void theMobileBarRoutesToTheRightPages()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); clearWindowPrefs(); }
        } compactMode;
        clearWindowPrefs();

        AppCore wCore(QStringLiteral("phanp"));
        AndroidShell w(wCore.port());
        w.resize(360, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::qWait(5);

        auto* stack = w.findChild<QStackedWidget*>();
        auto* bar = w.findChild<MobileNavBar*>();
        QVERIFY(stack && bar);

        const auto tabs = bar->findChildren<QAbstractButton*>();
        QCOMPARE(tabs.size(), 5);
        tabs[2]->click();                 // the Assistant sits third
        QCOMPARE(stack->currentIndex(), 6); // ...and is page six
        tabs[3]->click();
        QCOMPARE(stack->currentIndex(), 2); // Life areas
        tabs[0]->click();
        QCOMPARE(stack->currentIndex(), 0);
    }

    // Archive is gone from the phone's NAVIGATION but must remain a page.
    // Without this, "tidying" it out of the stack would silently renumber the
    // Assistant, and index 6 is load-bearing (the check-in toast opens it).
    void theMobileBarHasNoArchiveButKeepsThePage()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); clearWindowPrefs(); }
        } compactMode;
        clearWindowPrefs();

        AppCore wCore(QStringLiteral("phanp"));
        AndroidShell w(wCore.port());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::qWait(5);

        auto* stack = w.findChild<QStackedWidget*>();
        auto* bar = w.findChild<MobileNavBar*>();
        QVERIFY(stack && bar);

        for (QAbstractButton* t : bar->findChildren<QAbstractButton*>()) {
            t->click();
            QVERIFY2(stack->currentIndex() != 5,
                     "no phone tab may open the Archive");
        }
        w.showPage(5);
        QCOMPARE(QString::fromLatin1(
                     stack->currentWidget()->metaObject()->className()),
                 QStringLiteral("ArchivePage"));
    }

    // The highlight is derived from the stack, and must be able to show
    // NOTHING — pages without a tab exist. An autoExclusive group physically
    // cannot express that, which is why the tabs are not autoExclusive.
    void theMobileBarClearsItselfOnAPageWithNoTab()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); clearWindowPrefs(); }
        } compactMode;
        clearWindowPrefs();

        AppCore wCore(QStringLiteral("phanp"));
        AndroidShell w(wCore.port());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::qWait(5);

        auto* bar = w.findChild<MobileNavBar*>();
        QVERIFY(bar);
        const auto tabs = bar->findChildren<QAbstractButton*>();

        w.showPage(4); // Pomodoro — the fifth tab
        QVERIFY(tabs[4]->isChecked());

        w.showPage(3); // Special days — no tab owns it
        for (QAbstractButton* t : tabs)
            QVERIFY2(!t->isChecked(),
                     "no tab may stay lit on a page it does not own");
    }

    // The glance is put in a drawer at CONSTRUCTION on a phone and never
    // moved, which is why there is no "does it come back?" case to test.
    void theGlanceLivesInADrawerOnThePhone()
    {
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); clearWindowPrefs(); }
        } compactMode;
        clearWindowPrefs();

        AppCore wCore(QStringLiteral("phanp"));
        AndroidShell w(wCore.port());
        w.resize(360, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::qWait(5);

        auto* glance = w.findChild<GlancePanel*>();
        QVERIFY(glance);
        bool inDrawer = false;
        for (QWidget* p = glance->parentWidget(); p; p = p->parentWidget())
            if (qobject_cast<SlidePanel*>(p))
                inDrawer = true;
        QVERIFY2(inDrawer, "on a phone the glance belongs to a SlidePanel");

        // The affordance lives in the app HEADER, not inside the page: a
        // per-page action belongs at the top right of the SCREEN, where a
        // thumb reaches, rather than buried in the panel it acts on. One
        // button, re-labelled per page.
        auto* action = w.findChild<QPushButton*>(QStringLiteral("headerAction"));
        QVERIFY(action);
        w.showPage(0);
        QVERIFY2(action->isVisible(), "the calendar offers Glance");
        QCOMPARE(action->text(), QStringLiteral("Glance"));

        // ...but NOT on Activities any more (v30.7). That page carried a ≡
        // here, and being the only door to the area sheet — in the app
        // header, diagonally opposite the area name it changed, wearing a
        // glyph that means "menu" in general and nothing in particular — is
        // exactly what made switching areas hard to find. The page's own
        // heading is the switcher now, so this corner goes quiet rather than
        // offering a second, worse door to the same job.
        w.showPage(2);
        QVERIFY2(!action->isVisible(),
                 "Activities switches areas from its own heading, so the "
                 "header action must stay hidden there");
        auto* areaSwitcher =
            w.findChild<QPushButton*>(QStringLiteral("areaSwitcher"));
        QVERIFY2(areaSwitcher && areaSwitcher->isVisible(),
                 "the life-area heading must BE the switcher — removing the "
                 "header ≡ without it would leave no door at all");

        // Special days has no tab of its own; Upcoming's header is its door.
        w.showPage(1);
        QVERIFY(action->isVisible());
        auto* stack = w.findChild<QStackedWidget*>();
        QVERIFY(stack);
        action->click();
        QCOMPARE(stack->currentIndex(), 3); // SpecialDaysPage

        // ...and the way back is the header's ‹ chevron, at the LEADING edge
        // (UX-3, slice 1), not a link naming the destination at the trailing
        // one: Apple's rule for Back, and the same door the Android key and
        // the web's swipe use. The header action goes quiet on this page so
        // the corner keeps one meaning; the avatar steps aside for the
        // chevron for the same reason.
        auto* back   = w.findChild<QPushButton*>(QStringLiteral("backBtn"));
        auto* avatar = w.findChild<QPushButton*>(QStringLiteral("profileBtn"));
        QVERIFY(back && avatar);
        QVERIFY(!action->isVisible());
        QVERIFY(back->isVisible());
        QVERIFY(!avatar->isVisible());
        back->click();
        QCOMPARE(stack->currentIndex(), 1);
        QVERIFY(!back->isVisible());
        QVERIFY(avatar->isVisible());
    }

    // ---- responsive:: — the layout-mode pipe ------------------------------
    // These two prove the MACHINE, before any page depends on it: a width
    // change reaches the stack and is classified. What a page then does with
    // the answer is asserted separately, page by page.

    void resizingTheWindowChangesThePagesLayoutMode()
    {
        clearWindowPrefs();
        AppCore wCore;
        DesktopShell w(wCore.port());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        auto* stack = w.findChild<QStackedWidget*>();
        QVERIFY(stack);

        // Qt clamps a top-level window UP to its minimum and never back down,
        // and a mode change is what lowers that minimum — so "ask for a size,
        // let the loop turn, ask again" is how a width actually takes effect.
        // The dispatch is queued too (ResponsiveWatcher.cpp), so a test that
        // resizes and asserts in the same breath reads the previous mode.
        const auto settleAt = [&](int px) {
            for (int i = 0; i < 4; ++i) {
                w.resize(px, 560);
                QTest::qWait(5);
            }
        };
        const auto modeNow = [&] {
            return static_cast<responsive::Mode>(
                stack->property(responsive::kModeProperty).toInt());
        };

        settleAt(1180);
        // The property exists at all: the first dispatch happened. Without the
        // m_everClassified sentinel this is exactly what would be missing,
        // because the stack's width is 0 when the watcher is installed.
        QVERIFY(stack->property(responsive::kModeProperty).isValid());
        // NOT asserted as Expanded: the offscreen platform's virtual screen is
        // 800px, so a 1180px window is never granted and the stack lands in
        // Medium. The claim that matters is that a wide window is not Compact
        // and that the class matches the width the container actually got.
        QVERIFY2(modeNow() != responsive::Mode::Compact,
                 qPrintable(QStringLiteral("wide window gave %1 at stack %2")
                                .arg(QLatin1String(responsive::name(modeNow())))
                                .arg(stack->width())));
        const responsive::Mode wide = modeNow();

        settleAt(360);
        // Not a hard-coded width: whatever the window settled on, the class
        // must be the one the pure judgement gives for the width the
        // CONTAINER actually got.
        QCOMPARE(modeNow(), responsive::modeFor(stack->width()));
        QCOMPARE(modeNow(), responsive::Mode::Compact);
        QVERIFY(modeNow() != wide); // the width change actually crossed

        clearWindowPrefs();
    }

    // The test that says why this is container-driven rather than
    // screen-driven, and the one that would have caught the phone bug's
    // cousin: pressing the rail toggle hides 190px, which changes the PAGE's
    // width by 190px and the WINDOW's width by nothing at all. A watcher on
    // the window — or a mode sampled once from the screen — sees no event
    // here and keeps a layout that no longer fits.
    void togglingTheRailRelayoutsWithoutResizingTheWindow()
    {
        clearWindowPrefs();
        AppCore wCore;
        DesktopShell w(wCore.port());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        auto* stack = w.findChild<QStackedWidget*>();
        QVERIFY(stack);
        const auto modeNow = [&] {
            return static_cast<responsive::Mode>(
                stack->property(responsive::kModeProperty).toInt());
        };

        // Width chosen to clear the DEADBAND on both sides, not merely the
        // breakpoint. The window comes DOWN from Expanded, so leaving Medium
        // needs < 600-24 and re-entering it needs >= 600+24. At 700 with the
        // rail showing the stack is ~510 (Compact); hiding the rail makes it
        // ~700 (Medium). Both are outside the sticky band, so the crossing is
        // unambiguous in both directions.
        for (int i = 0; i < 4; ++i) {
            w.resize(700, 560);
            QTest::qWait(5);
        }

        // By objectName, not by text: "≡" is also the phone's life-area
        // switcher now, and matching on a glyph would find whichever came
        // first in the child list.
        auto* railToggle =
            w.findChild<QPushButton*>(QStringLiteral("railToggle"));
        QVERIFY2(railToggle, "the hamburger toggle should exist");
        QVERIFY2(!w.findChild<QStackedWidget*>()->parentWidget()
                      ->isHidden(), "body should be visible");

        const int windowWidthBefore = w.width();
        const int stackWidthBefore  = stack->width();
        const responsive::Mode before = modeNow();

        // Pressed directly rather than through its Ctrl+B shortcut: on the
        // offscreen platform nothing activates a window, and a QPushButton
        // shortcut only fires for an ACTIVE window — the same trap the
        // EventDialog focus tests document above. The shortcut is not what
        // this test is about; the relayout is.
        railToggle->click();
        QTest::qWait(5);

        QCOMPARE(w.width(), windowWidthBefore);      // the window did NOT move
        QVERIFY2(stack->width() != stackWidthBefore, // the page did
                 qPrintable(QStringLiteral("stack stayed %1").arg(stackWidthBefore)));
        QVERIFY2(modeNow() != before,
                 qPrintable(QStringLiteral(
                     "hiding the rail must cross the %1px breakpoint: window "
                     "%2, stack %3 -> %4, mode %5 -> %6")
                     .arg(responsive::kMediumMin)
                     .arg(w.width())
                     .arg(stackWidthBefore)
                     .arg(stack->width())
                     .arg(QLatin1String(responsive::name(before)))
                     .arg(QLatin1String(responsive::name(modeNow())))));

        clearWindowPrefs();
    }

    // 31.2.1 — a page that is not on screen is never re-laid-out by Qt, and
    // its stale minimum is still the stack's minimum. Two pages: A is shown,
    // B is hidden and holds a label whose minimum is its whole text until the
    // mode event tells it to wrap. Without the watcher's hidden-relayout
    // pass, B's cached minimum outlives the wrap and the stack — and any
    // window above it — stays too wide for the phone.
    void aHiddenPagesMinimumFollowsTheModeChange()
    {
        struct WrapOnCompact : QObject {
            QLabel* label;
            explicit WrapOnCompact(QLabel* l) : QObject(l), label(l) {}
            bool eventFilter(QObject*, QEvent* e) override
            {
                if (e->type() == ResponsiveModeEvent::type())
                    label->setWordWrap(
                        static_cast<ResponsiveModeEvent*>(e)->mode()
                        == responsive::Mode::Compact);
                return false;
            }
        };

        // The stack is a CHILD, not a window: a top-level widget cannot be
        // resized below its minimum, and its minimum is the wide page — the
        // first draft of this test was stopped by the exact loop §3.65 fixes.
        QWidget host;
        auto& stack = *new QStackedWidget(&host);
        auto* a = new QWidget(&stack);
        stack.addWidget(a);
        auto* b = new QWidget(&stack);
        auto* column = new QVBoxLayout(b);
        auto* row = new QHBoxLayout; // the nested layout is the one Qt
        column->addLayout(row);      // leaves stale; keep it nested
        auto* label = new QLabel(QStringLiteral(
            "a sentence long enough that its unwrapped width is well past any "
            "phone, so wrapping it is what makes the page fit"), b);
        row->addWidget(label);
        label->installEventFilter(new WrapOnCompact(label));
        stack.addWidget(b);
        stack.setCurrentWidget(a); // B stays hidden throughout

        new ResponsiveWatcher(&stack);
        host.resize(1000, 400);
        stack.resize(1000, 400);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        QTest::qWait(0); // the first dispatch is queued
        const int wide = stack.minimumSizeHint().width();
        QVERIFY2(wide > 400, "the unwrapped label did not make page B wide");

        stack.resize(360, 400);
        QTest::qWait(0);
        QVERIFY(label->wordWrap()); // the mode reached the hidden page...
        QVERIFY2(stack.minimumSizeHint().width() < wide,
                 qPrintable(QStringLiteral(
                     "...but the hidden page still reports %1px: its layout "
                     "was never recomputed")
                     .arg(stack.minimumSizeHint().width())));
    }

    // ---- the pure policy --------------------------------------------------

    void reachableWindowOverlapsAScreen()
    {
        const QList<QRect> oneMonitor{ QRect(0, 0, 1920, 1040) };

        // Dead centre — obviously fine.
        QVERIFY(overlapsAnyScreen(QRect(400, 200, 800, 600), oneMonitor));

        // Hanging off the right edge: the user dragged it there on purpose,
        // and the title bar is still grabbable. Generous test, by design.
        QVERIFY(overlapsAnyScreen(QRect(1850, 300, 800, 600), oneMonitor));

        // One pixel of overlap is still overlap.
        QVERIFY(overlapsAnyScreen(QRect(1919, 1039, 800, 600), oneMonitor));
    }

    void unplugMonitorLeavesTheWindowUnreachable()
    {
        // The scenario the whole guard exists for: the app was closed on the
        // second monitor at x=1920, and that monitor is now gone.
        const QList<QRect> twoMonitors{ QRect(0, 0, 1920, 1040),
                                        QRect(1920, 0, 1920, 1040) };
        const QRect wasOnSecond(2200, 300, 900, 700);
        QVERIFY(overlapsAnyScreen(wasOnSecond, twoMonitors));

        const QList<QRect> oneMonitor{ QRect(0, 0, 1920, 1040) };
        QVERIFY(!overlapsAnyScreen(wasOnSecond, oneMonitor));
    }

    void negativeCoordinatesAreNotAutomaticallyWrong()
    {
        // A monitor arranged to the LEFT of the primary has negative x. A
        // naive "x < 0 means broken" check — which is what people write
        // before they've owned a multi-monitor machine — would reject a
        // perfectly good window here.
        const QList<QRect> leftAndPrimary{ QRect(-1920, 0, 1920, 1040),
                                           QRect(0, 0, 1920, 1040) };
        QVERIFY(overlapsAnyScreen(QRect(-1500, 100, 800, 600),
                                  leftAndPrimary));
    }

    void noScreensMeansNothingIsReachable()
    {
        // Degenerate but real (a headless session mid-teardown). The answer
        // must be false, not a crash and not an accidental true — false
        // routes Shell to its default size, which is the safe outcome.
        QVERIFY(!overlapsAnyScreen(QRect(0, 0, 800, 600), QList<QRect>{}));
    }

    // ---- the wiring -------------------------------------------------------

    void sidebarChoiceSurvivesARelaunch()
    {
        clearWindowPrefs();
        {
            AppCore wCore;
            DesktopShell w(wCore.port());
            auto* toggle = w.findChild<QPushButton*>();
            QVERIFY(toggle); // the ☰ is the first button in the header
            // Rail starts open on a desktop-sized (here: offscreen) display.
            QSettings().setValue(QStringLiteral("window/sidebarVisible"),
                                 false);
        }
        // A fresh window, same machine: the choice is honoured.
        {
            AppCore wCore;
            DesktopShell w(wCore.port());
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            // The rail is the fixed-width 190px widget in the body.
            bool railHidden = true;
            const auto kids = w.findChildren<QWidget*>();
            for (QWidget* c : kids)
                if (c->width() == 190 && c->isVisible())
                    railHidden = false;
            QVERIFY(railHidden);
        }
        clearWindowPrefs();
    }

    void corruptGeometryFallsBackToTheDefaultSize()
    {
        clearWindowPrefs();
        // Bytes Qt will refuse: no version tag, no magic number. The window
        // must open at its ordinary size and say nothing — an unreadable
        // preference is not an error the user can act on.
        QSettings().setValue(QStringLiteral("window/geometry"),
                             QByteArray("not a geometry blob"));
        AppCore wCore;
        DesktopShell w(wCore.port());
        QCOMPARE(w.size(), QSize(1150, 780));
        clearWindowPrefs();
    }

    void geometryIsWrittenOnClose()
    {
        clearWindowPrefs();
        QVERIFY(QSettings()
                    .value(QStringLiteral("window/geometry"))
                    .toByteArray()
                    .isEmpty());
        {
            AppCore wCore;
            DesktopShell w(wCore.port());
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            w.resize(900, 640);
            w.close(); // closeEvent is the save hook
        }
        QVERIFY(!QSettings()
                     .value(QStringLiteral("window/geometry"))
                     .toByteArray()
                     .isEmpty());
        clearWindowPrefs();
    }

    // v23.1 — the field bug this arc closed within a day of shipping:
    // write-on-close protects nothing when the process is KILLED instead of
    // closed, and Qt Creator's Stop button kills. Geometry must now be on
    // disk ~1s after the window stops moving, with no close at all. The test
    // deliberately never calls close(): the window just resizes, the clock
    // runs past the debounce, and the memory must already be there — the
    // exact sequence "Stop button after fiddling with the window" produces.
    void geometryIsWrittenWithoutAClose()
    {
        clearWindowPrefs();
        AppCore wCore;
        DesktopShell w(wCore.port());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.resize(870, 610);
        // Past the 1s debounce. qWait keeps the event loop SPINNING, which a
        // sleep would not — a timer can only fire in a running loop.
        QTest::qWait(1300);
        QVERIFY(!QSettings()
                     .value(QStringLiteral("window/geometry"))
                     .toByteArray()
                     .isEmpty());
        clearWindowPrefs();
        // No w.close(): the destructor tearing the window down IS the test.
    }

    // The gate the debounce depends on: construction and restore also fire
    // move/resize events, and a save scheduled THEN would overwrite the real
    // memory with the half-built default on every startup — the feature
    // erasing itself. So: plant a memory, build a window, let the loop spin
    // briefly WITHOUT any user-shaped geometry change, and the stored blob
    // must come through untouched.
    void startupDoesNotOverwriteTheStoredGeometry()
    {
        clearWindowPrefs();
        {
            AppCore wCore;
            DesktopShell w(wCore.port());
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            // The resize is only a nudge so SOMETHING gets saved; its value
            // is deliberately not asserted anywhere. Three drafts of this
            // test tried to pin the width and all three lost, each to a
            // different owner: 870 was clamped by restoreGeometry() to the
            // offscreen screen (800x600); 780 was pushed back UP by the
            // next layout pass, because the window's layout enforces a
            // minimum wider than that; and the restored window measures
            // 798 only because the ctor's restore runs BEFORE its first
            // layout pass enforces that minimum. Pre-layout clamps,
            // post-layout minimums, screen fitting — three owners of
            // "width" on this platform, none of them the code under test.
            // So the width is nobody's claim here; the test asserts only
            // what its NAME says, below.
            //
            // This comment used to blame that minimum on "Qt's no-fonts
            // fallback metrics (~1166)", and that WAS true: the offscreen
            // plugin found no fonts and substituted a much wider one, so
            // every width in this suite was roughly double life size. The
            // suite now runs with QT_QPA_FONTDIR pointing at the OS fonts
            // (see CMakeLists.txt), which brings it within ~1% of a native
            // run — that is what makes everyPageFitsAPhoneScreen() able to
            // assert a width budget at all. The three-owners lesson above
            // survives the fix unchanged; only the number moved.
            w.resize(780, 560);
            QTest::qWait(1300); // debounce writes
            w.close();          // close writes again (the courtesy pass)
        }
        // Baseline read AFTER the first window is completely gone. First
        // draft read it mid-lifetime, before close() — which bakes in an
        // assumption the test never meant to make (that the debounce write
        // and the close write are byte-identical; the offscreen platform
        // says otherwise). The claim under test is only "CONSTRUCTION does
        // not mutate storage", so the baseline is whatever storage holds
        // when construction begins.
        const QByteArray planted =
            QSettings().value(QStringLiteral("window/geometry")).toByteArray();
        QVERIFY(!planted.isEmpty());
        {
            AppCore w2Core;
            DesktopShell w2(w2Core.port()); // constructor restores from the blob, events fly
            // Restore ACTED — the size is not the untouched 1150x780
            // default, which is all "acted" needs to mean; the exact size
            // it lands on belongs to the platform and the layout (see the
            // block comment above). The claim this test exists for is the
            // storage comparison below: whatever construction did to the
            // WINDOW, it did nothing to the BLOB.
            QVERIFY(w2.size() != QSize(1150, 780));
            QTest::qWait(50); // a beat of event loop, no user action
            // Whatever construction did, it did not schedule a save of the
            // default rectangle over the real one.
            QCOMPARE(QSettings()
                         .value(QStringLiteral("window/geometry"))
                         .toByteArray(),
                     planted);
        }
        clearWindowPrefs();
    }

    // ---- v25.1: the Settings Test button -----------------------------------

    // The button must test WHAT IS ON SCREEN — and its failures must arrive
    // offline, inline, and without a single QSettings write (the dialog's
    // Cancel-writes-nothing promise extends to Test). Driven through the two
    // synchronous fail-fast paths, so no socket ever opens.
    void settingsTestKeyFailsFastOfflineAndWritesNothing()    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("ai"));
        // A developer machine's real credential must not turn this into a
        // live call: the env half of the field-first/env-second composition
        // has to be empty for the fail-fast path to fire.
        qunsetenv("ANTHROPIC_API_KEY");

        SettingsDialog dialog;
        auto* provider =
            dialog.findChild<QComboBox*>(QStringLiteral("aiProviderCombo"));
        auto* keyEdit =
            dialog.findChild<QLineEdit*>(QStringLiteral("aiKeyEdit"));
        auto* test =
            dialog.findChild<QPushButton*>(QStringLiteral("aiTestButton"));
        auto* result =
            dialog.findChild<QLabel*>(QStringLiteral("aiTestResult"));
        QVERIFY(provider && keyEdit && test && result);

        // Scene 1: a key-needing provider with no key anywhere.
        provider->setCurrentIndex(
            provider->findData(QStringLiteral("anthropic")));
        keyEdit->clear();
        test->click();
        QVERIFY(result->text().contains(QStringLiteral("no API key set")));
        QVERIFY(result->text().contains(QStringLiteral("Anthropic")));
        QVERIFY(test->isEnabled()); // failure re-arms the button

        // Scene 2: a custom endpoint with no address — the other offline
        // guard, and the one that catches the commonest self-hosting slip.
        provider->setCurrentIndex(provider->findData(QStringLiteral("custom")));
        QCOMPARE(result->text(), QString()); // a verdict never survives a
                                             // provider switch
        test->click();
        QVERIFY(result->text().contains(
            QStringLiteral("no server address set")));

        // The promise: Test wrote NOTHING. No key slot, no provider id —
        // QSettings is exactly as empty as it started.
        QVERIFY(!QSettings().contains(
            ai::settingsKeyForKey(QStringLiteral("anthropic"))));
        QVERIFY(!QSettings().contains(QStringLiteral("ai/provider")));
        QSettings().remove(QStringLiteral("ai"));
    }

    // The provider the probe fires at is built from the FIELDS, not from
    // QSettings — a key typed but unsaved must be the key that gets tested.
    // Proven negatively: saved settings say Anthropic-with-key, the screen
    // says custom-with-no-address, and the failure is the SCREEN's.
    void settingsTestUsesTheFieldsNotTheSavedSettings()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings s;
        s.remove(QStringLiteral("ai"));
        s.setValue(QStringLiteral("ai/provider"), QStringLiteral("anthropic"));
        s.setValue(ai::settingsKeyForKey(QStringLiteral("anthropic")),
                   QStringLiteral("SAVED-KEY"));

        SettingsDialog dialog;
        auto* provider =
            dialog.findChild<QComboBox*>(QStringLiteral("aiProviderCombo"));
        auto* test =
            dialog.findChild<QPushButton*>(QStringLiteral("aiTestButton"));
        auto* result =
            dialog.findChild<QLabel*>(QStringLiteral("aiTestResult"));
        QVERIFY(provider && test && result);

        provider->setCurrentIndex(provider->findData(QStringLiteral("custom")));
        test->click();
        // Settings hold a perfectly good Anthropic setup; the screen's custom
        // endpoint has no address — and it is the screen that gets tested.
        QVERIFY(result->text().contains(
            QStringLiteral("no server address set")));
        s.remove(QStringLiteral("ai"));
    }

    // v25.3 — the persona rows keep the dialog's two standing promises:
    // only OK writes (Cancel-writes-nothing), and what OK writes is what
    // the screen showed. Also pins the repair: a hand-edited unknown id
    // must land the combo on Calm, never on index -1 (a combo with no
    // current row silently saves an empty id — a fresh way to brick).
    void settingsPersonaRoundTripsOnOkOnly()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings s;
        s.remove(QStringLiteral("ai"));

        {
            SettingsDialog dialog;
            auto* combo = dialog.findChild<QComboBox*>(
                QStringLiteral("aiPersonaCombo"));
            auto* text = dialog.findChild<QLineEdit*>(
                QStringLiteral("aiPersonaTextEdit"));
            QVERIFY(combo && text);
            // Fresh settings: the combo sits on Calm — the catalog's first
            // entry, same default the prompt layer promises.
            QCOMPARE(combo->currentData().toString(), QStringLiteral("calm"));

            combo->setCurrentIndex(
                combo->findData(QStringLiteral("coach")));
            text->setText(QStringLiteral("call me Sam"));
            // Cancel: the dialog dies without save() — nothing written.
        }
        QVERIFY(!s.contains(chat::settingsKeyPersona()));
        QVERIFY(!s.contains(chat::settingsKeyPersonaText()));

        {
            SettingsDialog dialog;
            auto* combo = dialog.findChild<QComboBox*>(
                QStringLiteral("aiPersonaCombo"));
            auto* text = dialog.findChild<QLineEdit*>(
                QStringLiteral("aiPersonaTextEdit"));
            combo->setCurrentIndex(combo->findData(QStringLiteral("brief")));
            text->setText(QStringLiteral("  no emoji  ")); // save() trims
            // Press the REAL OK button, as the other settings tests do —
            // driving save() directly would skip whatever accept() guards.
            dialog.findChild<QDialogButtonBox*>()
                ->button(QDialogButtonBox::Ok)
                ->click();
        }
        QCOMPARE(s.value(chat::settingsKeyPersona()).toString(),
                 QStringLiteral("brief"));
        QCOMPARE(s.value(chat::settingsKeyPersonaText()).toString(),
                 QStringLiteral("no emoji"));

        // The repair, on screen: an unknown stored id lands on Calm.
        s.setValue(chat::settingsKeyPersona(), QStringLiteral("wat"));
        {
            SettingsDialog dialog;
            auto* combo = dialog.findChild<QComboBox*>(
                QStringLiteral("aiPersonaCombo"));
            QVERIFY(combo->currentIndex() >= 0);
            QCOMPARE(combo->currentData().toString(), QStringLiteral("calm"));
        }
        s.remove(QStringLiteral("ai"));
    }

    // v26 — the fall-through walk, end to end through the REAL machinery
    // via the TICKTIMER_AI_DOWN hook (§E: testing a fallback must not
    // require unplugging a router). Primary down -> announced, next seat
    // tried; both down -> failed; and the SECOND send hits the breaker's
    // fast-fail with the seats named, instead of re-proving the outage.
    void chatRouteFallsThroughOnUnreachableAndBreakerFastFails()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings s;
        s.remove(QStringLiteral("ai"));
        s.setValue(ai::settingsKeyRoute(ai::Feature::Chat),
                   QStringList{QStringLiteral("anthropic"),
                               QStringLiteral("ollama")});
        qputenv("TICKTIMER_AI_DOWN", "anthropic,ollama");
        // Shared, in-memory, process-wide: start this test clean and leave
        // it clean, or the breaker verdicts here poison unrelated tests.
        ai::breaker().noteOk(QStringLiteral("anthropic"));
        ai::breaker().noteOk(QStringLiteral("ollama"));

        ChatClient client;
        QSignalSpy unreachable(&client, &ChatClient::seatUnreachable);
        QSignalSpy failed(&client, &ChatClient::failed);

        client.send(QStringLiteral("sys"),
                    {ai::Message{ai::Role::User, QStringLiteral("hi")}});
        // The forced-down path is synchronous: no socket, no event loop.
        QCOMPARE(unreachable.count(), 1);
        QCOMPARE(unreachable.first().at(0).toString(),
                 QStringLiteral("anthropic"));
        QCOMPARE(unreachable.first().at(1).toString(),
                 QStringLiteral("ollama"));
        QCOMPARE(failed.count(), 1); // the last seat has nowhere to go

        // Send #2, inside the cooldown: the breaker answers instantly,
        // names the seats, and the walk never starts.
        client.send(QStringLiteral("sys"),
                    {ai::Message{ai::Role::User, QStringLiteral("hi")}});
        QCOMPARE(unreachable.count(), 1); // unchanged — nothing was tried
        QCOMPARE(failed.count(), 2);
        QVERIFY(failed.last().at(0).toString().contains(
            QStringLiteral("retry")));

        qunsetenv("TICKTIMER_AI_DOWN");
        ai::breaker().noteOk(QStringLiteral("anthropic"));
        ai::breaker().noteOk(QStringLiteral("ollama"));
        s.remove(QStringLiteral("ai"));
    }

    // v26 — the fallback row round-trips, and a fallback equal to the
    // primary collapses to a one-seat route: [x, x] is not a preference,
    // it is a typo the dialog refuses to store.
    void settingsChatFallbackWritesTheRouteOnOk()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings s;
        s.remove(QStringLiteral("ai"));

        {
            SettingsDialog dialog;
            auto* fallback = dialog.findChild<QComboBox*>(
                QStringLiteral("aiChatFallbackCombo"));
            QVERIFY(fallback);
            // Fresh settings: no route stored, the row says fail-fast.
            QCOMPARE(fallback->currentData().toString(), QString());
            fallback->setCurrentIndex(
                fallback->findData(QStringLiteral("ollama")));
            dialog.findChild<QDialogButtonBox*>()
                ->button(QDialogButtonBox::Ok)
                ->click();
        }
        QCOMPARE(s.value(ai::settingsKeyRoute(ai::Feature::Chat))
                     .toStringList(),
                 (QStringList{QStringLiteral("anthropic"),
                              QStringLiteral("ollama")}));

        // Reopen: the stored second seat is what the row shows.
        {
            SettingsDialog dialog;
            auto* fallback = dialog.findChild<QComboBox*>(
                QStringLiteral("aiChatFallbackCombo"));
            QCOMPARE(fallback->currentData().toString(),
                     QStringLiteral("ollama"));
            // Fallback == primary: stored as one seat, not [x, x].
            fallback->setCurrentIndex(
                fallback->findData(QStringLiteral("anthropic")));
            dialog.findChild<QDialogButtonBox*>()
                ->button(QDialogButtonBox::Ok)
                ->click();
        }
        QCOMPARE(s.value(ai::settingsKeyRoute(ai::Feature::Chat))
                     .toStringList(),
                 QStringList{QStringLiteral("anthropic")});
        s.remove(QStringLiteral("ai"));
    }


    // THE OFF-BY-ONE THIS PAGE NEARLY SHIPPED WITH. The Assistant's rail
    // button sits ABOVE Archive's, but its page index (6) comes after
    // Archive's (5) — rail position and stack identity are deliberately
    // different orders now, and m_navButtons must follow the STACK. Appending
    // it in visual order would make showPage(5) display the Archive while
    // lighting up the Assistant; both are QToolButton*, so only a test can
    // catch it.
    void assistantPageHighlightsItsOwnButton()
    {
        AppCore windowCore;
        DesktopShell window(windowCore.port());
        window.show();

        auto* pages = window.findChild<QStackedWidget*>();
        QVERIFY(pages);

        const auto checkedNavText = [&window]() -> QString {
            const auto buttons = window.findChildren<QToolButton*>();
            for (QToolButton* b : buttons)
                if (b->objectName() == QLatin1String("nav") && b->isChecked())
                    return b->text();
            return {};
        };

        window.showPage(6);
        QVERIFY(qobject_cast<ChatPage*>(pages->currentWidget()));
        QVERIFY(checkedNavText().contains(QStringLiteral("Assistant")));

        window.showPage(5); // and the neighbour it must not steal from
        QVERIFY(qobject_cast<ArchivePage*>(pages->currentWidget()));
        QVERIFY(checkedNavText().contains(QStringLiteral("Archive")));
    }

    // Enter sends; Shift+Enter is a newline. The one behaviour ChatInput
    // exists for, driven through real key events.
    void chatInputEnterSendsShiftEnterNewlines()
    {
        ChatInput input;
        QSignalSpy submitted(&input, &ChatInput::submitted);

        QTest::keyClick(&input, Qt::Key_A);
        QTest::keyClick(&input, Qt::Key_Return, Qt::ShiftModifier);
        QTest::keyClick(&input, Qt::Key_B);
        QCOMPARE(submitted.count(), 0); // Shift+Enter typed, nothing sent
        QCOMPARE(input.toPlainText(), QStringLiteral("a\nb"));

        QTest::keyClick(&input, Qt::Key_Return);
        QCOMPARE(submitted.count(), 1);
    }

    // A send that fails must land in the LOG as a warning bubble and put the
    // page back to idle — not raise a dialog, not leave "Thinking…" forever.
    // Driven entirely offline through the fail-fast path: a provider that
    // needs a key, with no key anywhere (envVar cleared so a developer
    // machine's real ANTHROPIC_API_KEY can't turn this into a live call).
    void chatFailureBecomesALogBubbleAndReleasesTheUi()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("ai"));

        AppData data;
        ChatPage page(&data);
        page.show();

        ai::Provider keyless = ai::byId(QStringLiteral("anthropic"));
        keyless.envVar.clear();
        page.client()->setProviderOverride(keyless);

        auto* input = page.findChild<ChatInput*>();
        QVERIFY(input);
        input->setPlainText(QStringLiteral("hello?"));
        page.sendCurrentInput();

        // The failure is synchronous on this path, so the log already holds
        // the user's bubble AND the warning bubble.
        bool userBubble = false, warnBubble = false;
        const auto labels = page.findChildren<QLabel*>();
        for (QLabel* l : labels) {
            if (l->text() == QLatin1String("hello?"))
                userBubble = true;
            if (l->text().contains(QStringLiteral("no API key set")))
                warnBubble = true;
        }
        QVERIFY(userBubble); // what you typed stays visible
        QVERIFY(warnBubble); // what went wrong sits next to it

        // …and the composer is usable again: the dual-role button reads
        // "Send", not "Stop".
        auto* send =
            page.findChild<QPushButton*>(QStringLiteral("chatSend"));
        QVERIFY(send);
        QCOMPARE(send->text(), QStringLiteral("Send"));
    }

    // The briefing is generated at ASK time from live data, on the page's
    // clock seam — add a task, and the very next question knows about it.
    void chatBriefingIsLiveAndOnTheSeamClock()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));

        ChatPage page(&data);
        page.nowProvider = [] {
            return QDateTime(QDate(2026, 7, 19), QTime(10, 0));
        };

        QVERIFY(page.currentBriefing().contains(QStringLiteral("2026-07-19")));
        QVERIFY(!page.currentBriefing().contains(QStringLiteral("Lab 4")));

        data.addTask("Lab 4", cat, QDate(2026, 7, 20));
        QVERIFY(page.currentBriefing().contains(QStringLiteral("Lab 4")));
    }

    // ======================================================================
    // v26.2–v26.7 — catch-up: the settings page, and the chip+drawer card
    // ======================================================================
    //
    // v26.7 rewrote the card as ONE chip opening a SlidePanel drawer, so
    // these tests drive that flow: refresh -> chip -> (drawer fills) -> the
    // verb buttons. The drawer's host falls back to the card itself when
    // the card has no parent (exactly the bare embedding a test is), which
    // is what keeps findChild working: the sheet is a child of the card.

    void catchUpSettingsSaveOnOkOnly()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("catchup"));

        SettingsDialog dialog;
        auto* threshold = dialog.findChild<QComboBox*>(
            QStringLiteral("catchUpThresholdCombo"));
        auto* onOpen = dialog.findChild<QCheckBox*>(
            QStringLiteral("catchUpOnOpenCheck"));
        QVERIFY(threshold && onOpen);

        threshold->setCurrentIndex(threshold->findData(75));
        onOpen->setChecked(false);
        QCOMPARE(prefs::missedRule().minPercent, 50); // untouched until OK

        QDialogButtonBox* box = dialog.findChild<QDialogButtonBox*>();
        QVERIFY(box);
        box->button(QDialogButtonBox::Ok)->click();

        QCOMPARE(prefs::missedRule().minPercent, 75);
        QCOMPARE(prefs::catchUpOnOpen(), false);
        QCOMPARE(prefs::catchUpAtEndOfDay(), true); // untouched -> default

        QSettings().remove(QStringLiteral("catchup"));
    }

    // Chip -> drawer -> Skip: the block is resolved through the wired door,
    // and the chip demotes itself to the muted "resolved" form (still
    // present — that is the way back staying on the map).
    void catchUpChipOpensDrawerAndResolves()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("catchup"));

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString id =
            data.addEvent(QDate(2026, 7, 19), 9 * 60, 10 * 60, act, "");
        QVERIFY(!id.isEmpty());

        CatchUpCard card(&data);
        QObject::connect(&card, &CatchUpCard::resolveRequested,
                         [&](const QString& eventId, BlockOutcome outcome) {
                             data.resolveBlock(eventId, outcome);
                         });

        const QDateTime now(QDate(2026, 7, 20), QTime(8, 0));
        card.refresh(now);
        QVERIFY(card.hasAnything());
        QVERIFY(!card.isHidden());

        auto* chip =
            card.findChild<QPushButton*>(QStringLiteral("catchUpChip"));
        QVERIFY(chip);
        // Before the chip is pressed, no drawer content exists — the panel
        // is genuinely just a chip now.
        QVERIFY(card.findChild<QPushButton*>(
                    QStringLiteral("catchUpSkip")) == nullptr);
        chip->click();

        auto* skip =
            card.findChild<QPushButton*>(QStringLiteral("catchUpSkip"));
        QVERIFY(skip);
        skip->click();

        QCOMPARE(data.eventById(id)->outcome, BlockOutcome::Dropped);
        card.refresh(now);
        QVERIFY(!card.hasAnything());
        QVERIFY(!card.isHidden()); // muted "1 resolved" chip — not gone

        QSettings().remove(QStringLiteral("catchup"));
    }

    // Accepting the pre-filled proposal carries the exact pieces the
    // proposer computed — the button is still propose-don't-move.
    void catchUpDrawerAcceptCarriesTheProposal()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("catchup"));

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString id =
            data.addEvent(QDate(2026, 7, 19), 9 * 60, 10 * 60, act, "");

        CatchUpCard card(&data);
        QObject::connect(
            &card, &CatchUpCard::acceptProposalRequested,
            [&](const QString& eventId, const reschedule::Option& o) {
                QVERIFY(o.pieces.size() == 1);
                const reschedule::Piece& p = o.pieces.first();
                data.rescheduleBlock(eventId, p.date, p.startMinutes,
                                     p.endMinutes);
            });

        const QDateTime now(QDate(2026, 7, 20), QTime(8, 0));
        card.refresh(now);
        card.findChild<QPushButton*>(QStringLiteral("catchUpChip"))->click();
        auto* move =
            card.findChild<QPushButton*>(QStringLiteral("catchUpMove"));
        QVERIFY(move);
        move->click();

        const Event* old = data.eventById(id);
        QVERIFY(old);
        QCOMPARE(old->outcome, BlockOutcome::Moved);
        QVERIFY(!old->movedToIds.isEmpty());
        QVERIFY(data.eventById(old->movedToIds.value(0)) != nullptr);

        // Moved blocks are excluded from BOTH derived sets, so the chip has
        // nothing left to say: the card hides entirely.
        card.refresh(now);
        QVERIFY(!card.hasAnything());
        QVERIFY(card.isHidden());

        QSettings().remove(QStringLiteral("catchup"));
    }

    // The 46-block accident, in the drawer: Skip all leaves the receipt in
    // place, Undo replays the same ids as Unset, everything returns.
    void catchUpDrawerUndoRevivesABulkSkip()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("catchup"));

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        // All four blocks INSIDE the 3-day horizon (v26.8: the default
        // shrank from 7, and a date at now-4 would silently fall out of
        // the derived set — Skip all only carries what it rendered, so
        // the fourth assertion below would fail for a horizon reason,
        // not an undo reason. Tests that straddle a default are tests of
        // the default, and this one is about the receipt.)
        QStringList ids;
        for (int d = 1; d <= 3; ++d)
            ids << data.addEvent(QDate(2026, 7, 20).addDays(-d), 9 * 60,
                                 10 * 60, act, "");
        ids << data.addEvent(QDate(2026, 7, 19), 11 * 60, 12 * 60, act, "");

        CatchUpCard card(&data);
        QObject::connect(&card, &CatchUpCard::resolveAllRequested,
                         [&](const QStringList& eventIds,
                             BlockOutcome outcome) {
                             data.resolveBlocks(eventIds, outcome);
                         });

        const QDateTime now(QDate(2026, 7, 20), QTime(8, 0));
        card.refresh(now);
        card.findChild<QPushButton*>(QStringLiteral("catchUpChip"))->click();
        auto* skipAll =
            card.findChild<QPushButton*>(QStringLiteral("catchUpSkipAll"));
        QVERIFY(skipAll);
        skipAll->click();

        for (const QString& id : ids)
            QCOMPARE(data.eventById(id)->outcome, BlockOutcome::Dropped);

        // The drawer stays open, receipt first under the title.
        auto* undo =
            card.findChild<QPushButton*>(QStringLiteral("catchUpUndo"));
        QVERIFY(undo);
        undo->click();

        for (const QString& id : ids)
            QCOMPARE(data.eventById(id)->outcome, BlockOutcome::Unset);
        card.refresh(now);
        QVERIFY(card.hasAnything());

        QSettings().remove(QStringLiteral("catchup"));
    }

    // The retroactive rescue (§K.3), drawer edition: resolutions with no
    // receipt in RAM are reachable because the bring-back section derives
    // from the DATA. Fresh card -> muted chip -> drawer -> bring all back.
    void catchUpDrawerBringBackReachesOldAccidents()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("catchup"));

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        QStringList ids;
        for (int d = 1; d <= 2; ++d)
            ids << data.addEvent(QDate(2026, 7, 20).addDays(-d), 9 * 60,
                                 10 * 60, act, "");
        QCOMPARE(data.resolveBlocks(ids, BlockOutcome::Dropped), 2);

        CatchUpCard card(&data); // fresh — no receipt, no session state
        QObject::connect(&card, &CatchUpCard::resolveAllRequested,
                         [&](const QStringList& eventIds,
                             BlockOutcome outcome) {
                             data.resolveBlocks(eventIds, outcome);
                         });

        const QDateTime now(QDate(2026, 7, 20), QTime(8, 0));
        card.refresh(now);
        QVERIFY(!card.hasAnything()); // nothing unresolved…
        QVERIFY(!card.isHidden());    // …but the muted chip keeps the card up

        card.findChild<QPushButton*>(QStringLiteral("catchUpChip"))->click();
        auto* toggle = card.findChild<QPushButton*>(
            QStringLiteral("catchUpResolvedChip"));
        QVERIFY(toggle);
        toggle->click(); // opens the bring-back section

        auto* all = card.findChild<QPushButton*>(
            QStringLiteral("catchUpBringAllBack"));
        QVERIFY(all);
        all->click();

        for (const QString& id : ids)
            QCOMPARE(data.eventById(id)->outcome, BlockOutcome::Unset);
        card.refresh(now);
        QVERIFY(card.hasAnything());

        QSettings().remove(QStringLiteral("catchup"));
    }

    // Snooze is de-emphasis, not a lock (§K.5): after Later the chip stays,
    // and one tap on the muted chip reopens the drawer — no "Show now"
    // needed, because access was never what the snooze governed.
    void catchUpSnoozeDemotesTheChipButNeverLocksTheDrawer()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("catchup"));

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        data.addEvent(QDate(2026, 7, 19), 9 * 60, 10 * 60, act, "");
        data.addEvent(QDate(2026, 7, 18), 9 * 60, 10 * 60, act, "");

        CatchUpCard card(&data);
        const QDateTime now(QDate(2026, 7, 20), QTime(8, 0));
        card.refresh(now);

        auto* chip =
            card.findChild<QPushButton*>(QStringLiteral("catchUpChip"));
        QVERIFY(chip);
        const QString prominentText = chip->text();
        chip->click();
        auto* later =
            card.findChild<QPushButton*>(QStringLiteral("catchUpLater"));
        QVERIFY(later);
        later->click(); // the accidental press, reproduced once more

        // Demoted, not gone: card visible, label now carries the return
        // time instead of the call to action.
        QVERIFY(!card.isHidden());
        QVERIFY(chip->text() != prominentText);
        QVERIFY(chip->text().contains(QStringLiteral("back")));

        // And the drawer is one tap away regardless of the snooze.
        chip->click();
        QVERIFY(card.findChild<QPushButton*>(
                    QStringLiteral("catchUpSkip")) != nullptr);

        QSettings().remove(QStringLiteral("catchup"));
    }

    // v26.7.1: the gate's veto goes through setSuppressed, and — the part a
    // naive panel-side hide() gets wrong — the chip COMES BACK when the
    // veto lifts even though the data (and thus the fingerprint) never
    // changed in between.
    void catchUpChipYieldsToTheGateAndReturns()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings().remove(QStringLiteral("catchup"));

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        data.addEvent(QDate(2026, 7, 19), 9 * 60, 10 * 60, act, "");

        CatchUpCard card(&data);
        const QDateTime now(QDate(2026, 7, 20), QTime(8, 0));

        card.refresh(now);
        QVERIFY(!card.isHidden());

        card.setSuppressed(true);   // the gate closes
        card.refresh(now);          // same data, same clock
        QVERIFY(card.isHidden());

        card.setSuppressed(false);  // "Show my day" opens the gate
        card.refresh(now);          // STILL the same data and clock
        QVERIFY(!card.isHidden());  // the print-clearing setter is why

        QSettings().remove(QStringLiteral("catchup"));
    }

    // ---- v28.5 — the piece's own panel -----------------------------------

    // The core contract of the slice, pinned by name: clicking a piece's
    // title RECORDS where to go and accepts — the dialog performs nothing.
    // (runTaskDetail, which acts on the record, is exec()-driven glue and
    // is exercised by hand per the QA checklist; the recordable half is
    // what a unit test can and should own.)
    void openingAPieceIsRecordedNotPerformed()
    {
        TaskDetailDialog dialog(QStringLiteral("Study for finals"), {},
                                QDate(), QTime(), Task::Repeat::None,
                                Task::Priority::Medium, 0, false);

        TaskDetailDialog::Piece ch3;
        ch3.id    = QStringLiteral("piece-ch3");
        ch3.title = QStringLiteral("Chapter 3");
        dialog.seedPieces({ch3});

        auto* open = dialog.findChild<QPushButton*>(
            QStringLiteral("pieceOpenButton"));
        QVERIFY(open);
        open->click();

        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QCOMPARE(dialog.navigationTarget(), QStringLiteral("piece-ch3"));
    }

    // Navigating away must never cost the user their edits: the hop is a
    // SAVE, not a cancel. A tick made just before clicking through still
    // reads back from chosenPieces() — the apply step will see it.
    void navigatingAwayStillSavesTheSitting()
    {
        TaskDetailDialog dialog(QStringLiteral("Study for finals"), {},
                                QDate(), QTime(), Task::Repeat::None,
                                Task::Priority::Medium, 0, false);

        TaskDetailDialog::Piece read;
        read.id    = QStringLiteral("piece-read");
        read.title = QStringLiteral("Read the spec");
        TaskDetailDialog::Piece ch3;
        ch3.id    = QStringLiteral("piece-ch3");
        ch3.title = QStringLiteral("Chapter 3");
        dialog.seedPieces({read, ch3});

        // Tick the first piece, then click through to the second.
        auto boxes = dialog.findChildren<QCheckBox*>();
        QCheckBox* firstBox = nullptr;
        for (QCheckBox* b : boxes)
            if (b->text().isEmpty()) { firstBox = b; break; } // piece boxes
        QVERIFY(firstBox);                                    // are textless
        firstBox->setChecked(true);

        auto opens = dialog.findChildren<QPushButton*>(
            QStringLiteral("pieceOpenButton"));
        QCOMPARE(opens.size(), 2);
        opens.last()->click();

        QCOMPARE(dialog.navigationTarget(), QStringLiteral("piece-ch3"));
        const auto answers = dialog.chosenPieces();
        QCOMPARE(answers.size(), 2);
        QVERIFY(answers[0].done); // the tick survived the hop
    }

    // A newborn line (typed here, id still empty) offers no door — there
    // is nothing to navigate TO until Save creates it. One seeded piece,
    // one newborn: exactly one open button. (This is a PARENT's dialog,
    // so no breadcrumb — the two never co-occur, per the one-level rule.)
    void newbornPiecesHaveNoDoorUntilSaved()
    {
        TaskDetailDialog dialog(QStringLiteral("Study for finals"), {},
                                QDate(), QTime(), Task::Repeat::None,
                                Task::Priority::Medium, 0, false);

        TaskDetailDialog::Piece real;
        real.id    = QStringLiteral("piece-real");
        real.title = QStringLiteral("Seeded");
        TaskDetailDialog::Piece newborn; // id stays empty: born here
        newborn.title = QStringLiteral("Typed this sitting");
        dialog.seedPieces({real, newborn});

        QCOMPARE(dialog.findChildren<QPushButton*>(
                     QStringLiteral("pieceOpenButton")).size(), 1);
    }

    // A PIECE's dialog: breadcrumb up top, no checklist at all. Clicking
    // the crumb records the parent id and accepts — same save-then-go
    // contract as the piece title, tested from the other end of the link.
    void theBreadcrumbGoesUpAndSaves()
    {
        TaskDetailDialog dialog(QStringLiteral("Chapter 3"), {},
                                QDate(), QTime(), Task::Repeat::None,
                                Task::Priority::Medium, 0, false);
        dialog.setBreadcrumb(QStringLiteral("task-finals"),
                             QStringLiteral("Study for finals"));

        auto* crumb = dialog.findChild<QPushButton*>(
            QStringLiteral("pieceBreadcrumb"));
        QVERIFY(crumb);
        crumb->click();
        QCOMPARE(dialog.navigationTarget(), QStringLiteral("task-finals"));
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    }
    // ---- v28.6 — the docked panel and explicit save ----------------------

    // The save contract, both feedback directions: the button lights on a
    // real difference, applying writes to AppData, and the button goes
    // quiet after — with the ✓ flash shown.
    void thePanelSavesExplicitlyWithFeedback()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));
        const QString c  = data.categories().first().id;
        const QString id = data.addTask("Study for finals", c,
                                        QDate(2026, 8, 8));

        TaskDetailPanel panel(&data);
        panel.openTask(id);
        QVERIFY(panel.isOpen());

        auto* save = panel.findChild<QPushButton*>(
            QStringLiteral("panelSaveButton"));
        QVERIFY(save);
        QVERIFY(!save->isEnabled()); // clean form: nothing to save

        QLineEdit* title = nullptr;
        for (QLineEdit* e : panel.findChildren<QLineEdit*>())
            if (e->placeholderText() == QStringLiteral("What needs doing?"))
                title = e;
        QVERIFY(title);
        title->setText(QStringLiteral("Study for finals — ch. 1-4"));
        QVERIFY(save->isEnabled()); // lit: you have unsaved work

        save->click();
        QCOMPARE(data.taskById(id)->title,
                 QStringLiteral("Study for finals — ch. 1-4"));
        QVERIFY(!save->isEnabled()); // quiet again: saved truth == form
        QVERIFY(!panel.findChild<QLabel*>(
                          QStringLiteral("panelSavedFlash"))->isHidden());

        // And the honest-flag property: retyping the ORIGINAL goes quiet
        // without saving — dirty is a comparison, not an accumulator.
        title = nullptr;
        for (QLineEdit* e : panel.findChildren<QLineEdit*>())
            if (e->placeholderText() == QStringLiteral("What needs doing?"))
                title = e;
        QVERIFY(title);
        title->setText(QStringLiteral("edited"));
        QVERIFY(save->isEnabled());
        title->setText(QStringLiteral("Study for finals — ch. 1-4"));
        QVERIFY(!save->isEnabled());
    }

    // The guard: leaving dirty work asks first, and every answer does
    // exactly what it says. Stay = the click does nothing; Discard =
    // move on, nothing written; Save = written, then move on.
    void switchingTasksWhileDirtyAsksFirst()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));
        const QString c = data.categories().first().id;
        const QString a = data.addTask("Task A", c, QDate(2026, 8, 8));
        const QString b = data.addTask("Task B", c, QDate(2026, 8, 9));

        TaskDetailPanel panel(&data);
        panel.openTask(a);

        auto editTitle = [&panel](const QString& text) {
            for (QLineEdit* e : panel.findChildren<QLineEdit*>())
                if (e->placeholderText()
                    == QStringLiteral("What needs doing?"))
                    e->setText(text);
        };

        editTitle(QStringLiteral("Task A edited"));

        panel.setUnsavedPromptForTests(
            []() { return TaskDetailPanel::UnsavedChoice::Stay; });
        panel.openTask(b);
        QCOMPARE(panel.currentTaskId(), a); // Stay means STAY

        panel.setUnsavedPromptForTests(
            []() { return TaskDetailPanel::UnsavedChoice::Discard; });
        panel.openTask(b);
        QCOMPARE(panel.currentTaskId(), b);
        QCOMPARE(data.taskById(a)->title,
                 QStringLiteral("Task A")); // nothing was written

        editTitle(QStringLiteral("Task B edited"));
        panel.setUnsavedPromptForTests(
            []() { return TaskDetailPanel::UnsavedChoice::Save; });
        panel.openTask(a);
        QCOMPARE(panel.currentTaskId(), a);
        QCOMPARE(data.taskById(b)->title,
                 QStringLiteral("Task B edited")); // saved on the way out
    }

    // Navigation is a swap-in-place: clicking a piece's title re-points
    // the SAME panel (breadcrumb appears), the breadcrumb points back —
    // no dialog, no close-and-reopen. Clean forms hop without questions.
    void pieceClickSwapsThePanelInPlace()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));
        const QString c = data.categories().first().id;
        const QString parent =
            data.addTask("Study for finals", c, QDate(2026, 8, 8));
        const QString piece = data.addSubtask(parent, "Chapter 3");
        QVERIFY(!piece.isEmpty());

        TaskDetailPanel panel(&data);
        panel.openTask(parent);

        auto* open = panel.findChild<QPushButton*>(
            QStringLiteral("pieceOpenButton"));
        QVERIFY(open);
        open->click();
        QCoreApplication::processEvents(); // the queued swap lands

        QCOMPARE(panel.currentTaskId(), piece);
        auto* crumb = panel.findChild<QPushButton*>(
            QStringLiteral("pieceBreadcrumb"));
        QVERIFY(crumb); // the piece's form, way back up included

        crumb->click();
        QCoreApplication::processEvents();
        QCOMPARE(panel.currentTaskId(), parent); // and back — same panel
    }

    // v28.6.1 — "click anywhere else closes" never means "click anywhere
    // else discards": the scrim routes through the SAME guard as ✕ and
    // Esc. Stay keeps the panel (and the click lands on nothing);
    // Discard closes it.
    void clickingOutsideRunsTheSameGuard()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));
        const QString c  = data.categories().first().id;
        const QString id = data.addTask("Task A", c, QDate(2026, 8, 8));

        QWidget host;
        host.resize(900, 600);
        host.show();

        auto* panel = new TaskDetailPanel(&data, &host);
        panel->openTask(id);
        QVERIFY(panel->isOpen());

        auto* scrim = host.findChild<QWidget*>(QStringLiteral("panelScrim"));
        QVERIFY(scrim);
        QVERIFY(!scrim->isHidden()); // the lower-contrast layer is up

        for (QLineEdit* e : panel->findChildren<QLineEdit*>())
            if (e->placeholderText() == QStringLiteral("What needs doing?"))
                e->setText(QStringLiteral("edited"));

        panel->setUnsavedPromptForTests(
            []() { return TaskDetailPanel::UnsavedChoice::Stay; });
        QTest::mouseClick(scrim, Qt::LeftButton);
        QVERIFY(panel->isOpen()); // Stay: the stray click cost nothing

        panel->setUnsavedPromptForTests(
            []() { return TaskDetailPanel::UnsavedChoice::Discard; });
        QTest::mouseClick(scrim, Qt::LeftButton);
        QVERIFY(!panel->isOpen());
        QCOMPARE(data.taskById(id)->title,
                 QStringLiteral("Task A")); // discarded, not written
    }

    // v28.6.2 — the Theme.h v3 trap, pinned at its second detonation:
    // QScrollArea::setWidget() flips the child's autoFillBackground ON,
    // and a form that fills itself paints palette grey inside the white
    // panel (the owner's patchwork screenshot). The panel must switch it
    // back off after EVERY setWidget — including the rebuilds a save and
    // a navigation do.
    void theFormNeverFillsItsOwnBackground()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));
        const QString c  = data.categories().first().id;
        const QString id = data.addTask("Task A", c, QDate(2026, 8, 8));

        TaskDetailPanel panel(&data);
        panel.openTask(id);
        auto* form = panel.findChild<TaskDetailForm*>();
        QVERIFY(form);
        QVERIFY(!form->autoFillBackground());

        // And after the rebuild a save performs — a fresh form, a fresh
        // setWidget, the trap re-armed.
        panel.findChild<QPushButton*>(
                 QStringLiteral("panelSaveButton"));
        for (QLineEdit* e : panel.findChildren<QLineEdit*>())
            if (e->placeholderText() == QStringLiteral("What needs doing?"))
                e->setText(QStringLiteral("edited"));
        panel.findChild<QPushButton*>(
                 QStringLiteral("panelSaveButton"))->click();
        form = panel.findChild<TaskDetailForm*>();
        QVERIFY(form);
        QVERIFY(!form->autoFillBackground());
    }

    // v28.7 — the TickTick door: right-click → "Add a piece" lands in
    // startPieceUnder. Create-first-name-second: a real "New piece"
    // subtask exists immediately; and aimed at a PIECE, the domain's
    // one-level guard turns the whole thing into a no-op.
    void startPieceCreatesUnderParentOnly()
    {
        AppData data;
        data.addCategory("School", QColor("#4C6FE0"));
        const QString c = data.categories().first().id;
        const QString parent =
            data.addTask("Finals", c, QDate(2026, 8, 20));

        // Page AND panel under one window — the shipped arrangement, and
        // the reason this test can run at all: with no panel in the
        // window, runTaskDetailNaming falls back to the MODAL dialog,
        // whose exec() blocks forever under offscreen ctest. (Caught by
        // this very test hanging: the fallback is a real code path with a
        // real cost — panel-less windows get a blocking session.)
        QWidget host;
        auto* page  = new ActivitiesPage(&data, &host);
        auto* panel = new TaskDetailPanel(&data, &host);

        page->startPieceUnder(parent);

        const auto pieces = data.subtasksOf(parent);
        QCOMPARE(pieces.size(), 1);
        QCOMPARE(pieces.first()->title, QStringLiteral("New piece"));
        QCOMPARE(panel->currentTaskId(),
                 pieces.first()->id); // the panel opened ON the newborn

        // Aim it at the piece itself: the one-level rule holds — no
        // grandchildren, and no crash from the empty-id early return.
        page->startPieceUnder(pieces.first()->id);
        QCOMPARE(data.subtasksOf(pieces.first()->id).size(), 0);
    }

    // v28.8 — the SIZE dropdown speaks hours past the hour mark, and the
    // ladder's steps are the designed ones (16h cap: past two workdays,
    // break it into pieces instead).
    void estimateDropdownSpeaksHours()
    {
        TaskDetailForm form(QStringLiteral("Finals"), {}, QDate(), QTime(),
                            Task::Repeat::None, Task::Priority::Medium,
                            /*estimateMinutes=*/720, false);
        auto* combo = form.findChild<QComboBox*>(
            QStringLiteral("estimateCombo"));
        QVERIFY(combo);
        QCOMPARE(combo->currentText(), QStringLiteral("12h"));
        QCOMPARE(form.chosenEstimateMinutes(), 720);
        QCOMPARE(combo->itemData(combo->count() - 1).toInt(), 960); // 16h cap
        QCOMPARE(combo->maxVisibleItems(), 6); // v28.9.1 — popup scrolls
        QVERIFY(combo->findData(15) > 0);  // "Fits short gaps"' own number
        QVERIFY(combo->findData(90) > 0);  // half-hour rungs through 8h
        QCOMPARE(combo->findData(510), -1); // no 8h30 — whole hours past 8h
    }

    // Values off the ladder (the spinbox era, parsed captures) survive
    // the control swap: inserted at their sorted rung, never snapped —
    // opening the panel must not be an edit.
    void oddEstimatesSurviveTheDropdown()
    {
        TaskDetailForm form(QStringLiteral("Finals"), {}, QDate(), QTime(),
                            Task::Repeat::None, Task::Priority::Medium,
                            /*estimateMinutes=*/100, false);
        auto* combo = form.findChild<QComboBox*>(
            QStringLiteral("estimateCombo"));
        QVERIFY(combo);
        QCOMPARE(form.chosenEstimateMinutes(), 100);
        QCOMPARE(combo->currentText(), QStringLiteral("1h 40m"));
        QVERIFY(!form.isDirty()); // seeding an odd value is not an edit
        // Sorted into place: 1h 30m sits just above, 2h just below.
        const int at = combo->currentIndex();
        QCOMPARE(combo->itemData(at - 1).toInt(), 90);
        QCOMPARE(combo->itemData(at + 1).toInt(), 120);
    }

    // ---- v28.10: the debug seams ------------------------------------------

    // The rehearsal button's whole contract in one scene: the gate would
    // say NO (empty day, 15:00 — no morning window, nothing heavy), the
    // offer fires anyway, and the ledger is NOT spent — the real morning's
    // one ask survives the rehearsal.
    void checkInForceOfferSkipsGateAndSparesLedger()
    {
        QSettings().remove(QStringLiteral("checkin/lastOffered"));

        AppData data; // deliberately empty: nothing about this day is heavy
        CheckInService svc(&data);
        svc.setNowProvider([] {
            return QDateTime(QDate(2026, 7, 20), QTime(15, 0));
        });

        QSignalSpy offered(&svc, &CheckInService::offer);

        svc.sweep(); // the honest gate: afternoon + light day = silence
        QCOMPARE(offered.count(), 0);

        svc.forceOffer(); // the rehearsal: same signal, gate skipped
        QCOMPARE(offered.count(), 1);
        QVERIFY(QSettings()
                    .value(QStringLiteral("checkin/lastOffered"))
                    .toString()
                    .isEmpty()); // nothing spent

        // And the ledger door the panel presses: set, clear, gone.
        QSettings().setValue(QStringLiteral("checkin/lastOffered"),
                             QStringLiteral("2026-07-20"));
        CheckInService::clearTodaysAsk();
        QVERIFY(QSettings()
                    .value(QStringLiteral("checkin/lastOffered"))
                    .toString()
                    .isEmpty());
    }

    // The panel is glass: every control presses an existing seam and
    // decides nothing. Driven by objectName — the same findChild contract
    // the Settings pages defend — so a reworded button label can never
    // break this test, and a renamed seam always will.
    void debugPanelPressesTheSeams()
    {
        AppData data;
        AffordabilityService afford(&data);
        CheckInService checkIn(&data);
        AlarmService alarms(&data);

        int  clockCalls   = 0;
        bool lastWasReal  = false;
        bool briefedOnce  = false;
        int  injections   = 0;
        int  interviews   = 0;
        int  schedulesShown = 0;
        DebugPanel panel(
            &afford, &checkIn, &alarms,
            [&] {
                briefedOnce = true;
                return QStringLiteral("BRIEFING TEXT");
            },
            [&](const std::optional<QDateTime>& fake) {
                ++clockCalls;
                lastWasReal = !fake.has_value();
            },
            [&]() -> QString {
                ++injections;
                return QStringLiteral("INJECTED");
            },
            [&]() -> QString {
                ++interviews;
                return QStringLiteral("INTERVIEWING");
            },
            [&]() -> QString {
                ++schedulesShown;
                return QStringLiteral("SCHEDULE TEXT");
            });

        // Force check-in reaches the service's rehearsal door.
        QSignalSpy offered(&checkIn, &CheckInService::offer);
        auto* force =
            panel.findChild<QPushButton*>(QStringLiteral("debugForceCheckIn"));
        QVERIFY(force);
        force->click();
        QCOMPARE(offered.count(), 1);

        // The clock buttons hand the composition root a moment / a nullopt.
        auto* apply =
            panel.findChild<QPushButton*>(QStringLiteral("debugApplyClock"));
        auto* real =
            panel.findChild<QPushButton*>(QStringLiteral("debugRealClock"));
        QVERIFY(apply && real);
        apply->click();
        QCOMPARE(clockCalls, 1);
        QVERIFY(!lastWasReal);
        real->click();
        QCOMPARE(clockCalls, 2);
        QVERIFY(lastWasReal);

        // The briefing viewer fetches FRESH text per press (derived state,
        // never cached — the catch-up drawer's stale-print lesson).
        auto* show =
            panel.findChild<QPushButton*>(QStringLiteral("debugShowBriefing"));
        QVERIFY(show);
        show->click();
        QVERIFY(briefedOnce);

        // The injector presses the composition root's lambda and shows
        // its answer — the panel neither composes nor judges proposals.
        auto* inject = panel.findChild<QPushButton*>(
            QStringLiteral("debugInjectProposal"));
        auto* injectStatus =
            panel.findChild<QLabel*>(QStringLiteral("debugInjectStatus"));
        QVERIFY(inject && injectStatus);
        inject->click();
        QCOMPARE(injections, 1);
        QCOMPARE(injectStatus->text(), QStringLiteral("INJECTED"));

        auto* interview = panel.findChild<QPushButton*>(
            QStringLiteral("debugStartIntake"));
        QVERIFY(interview);
        interview->click();
        QCOMPARE(interviews, 1);
        QCOMPARE(injectStatus->text(), QStringLiteral("INTERVIEWING"));

        // v30.6 — the alarm group. Poll and republish are plain public
        // methods on the service (the raw-pointer shape); the schedule
        // viewer goes through the composition root, because rendering it
        // needs to say which side is HOLDING the schedule and that fact
        // lives on the Notifier, not here.
        QSignalSpy republished(&alarms, &AlarmService::scheduleChanged);
        auto* poll =
            panel.findChild<QPushButton*>(QStringLiteral("debugAlarmPoll"));
        auto* republish = panel.findChild<QPushButton*>(
            QStringLiteral("debugAlarmRepublish"));
        auto* schedule = panel.findChild<QPushButton*>(
            QStringLiteral("debugAlarmSchedule"));
        QVERIFY(poll && republish && schedule);
        poll->click();      // no crash, no alarms: an empty planner is quiet
        republish->click();
        QCOMPARE(republished.count(), 1);
        schedule->click();
        QCOMPARE(schedulesShown, 1);

        // The AI switch owns the wildcard, this process only.
        auto* down =
            panel.findChild<QCheckBox*>(QStringLiteral("debugAiDown"));
        QVERIFY(down);
        QVERIFY(!down->isChecked()); // no env set → box agrees
        down->setChecked(true);
        QCOMPARE(qEnvironmentVariable("TICKTIMER_AI_DOWN"),
                 QStringLiteral("*"));
        QVERIFY(ai::forcedDown(QStringLiteral("anthropic"))); // wire closed
        down->setChecked(false);
        QVERIFY(qEnvironmentVariable("TICKTIMER_AI_DOWN").isEmpty());
        QVERIFY(!ai::forcedDown(QStringLiteral("anthropic")));
    }

    // v29.0.2 — the SOURCE fix: whatever slash-bearing thing seeds or is
    // typed into the login dialog's server field, the value it hands the
    // rest of the program is born clean. (v29.0.1 normalized in one
    // consumer and armed the next; this is the fix at the birth.)
    void loginDialogServerUrlIsBornClean()
    {
        LoginDialog d(QStringLiteral("http://10.61.241.202:8080/"));
        QCOMPARE(d.serverUrl(),
                 QStringLiteral("http://10.61.241.202:8080"));
    }

    // ---- v29.0: the write boundary in the UI ------------------------------

    // The card is glass: born-valid enables Apply, born-broken shows the
    // reason and never does; settle() kills both buttons and is the
    // container's ONLY channel back into it.
    void proposalCardShowsAndSettles()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString id  = data.addTask("Lab 4", cat);
        verbs::HandleMap handles;
        verbs::Proposal p;
        p.targetHandle    = handles.addTask(id);
        p.estimateMinutes = 90;

        ProposalCard ok(p, p.summary(data, handles, verbs::World{}),
                        verbs::Verdict{ true, QString() });
        auto* apply =
            ok.findChild<QPushButton*>(QStringLiteral("proposalApply"));
        auto* discard =
            ok.findChild<QPushButton*>(QStringLiteral("proposalDiscard"));
        QVERIFY(apply && discard);
        QVERIFY(apply->isEnabled());
        QSignalSpy applied(&ok, &ProposalCard::applyRequested);
        apply->click();
        QCOMPARE(applied.count(), 1);
        ok.settle(QStringLiteral("Applied."));
        QVERIFY(!apply->isEnabled());
        QVERIFY(!discard->isEnabled());

        ProposalCard broken(p, p.summary(data, handles, verbs::World{}),
                            verbs::Verdict{ false,
                                            QStringLiteral("No.") });
        auto* brokenApply =
            broken.findChild<QPushButton*>(QStringLiteral("proposalApply"));
        QVERIFY(brokenApply);
        QVERIFY(!brokenApply->isEnabled()); // readable refusal, dead button
    }

    // The whole road through the page: briefing refreshes the handle
    // world, the card lands in the log, the tap runs preApplyHook FIRST,
    // the estimate lands through the guarded door, and the receipt enters
    // the transcript. Discard on a second card changes nothing.
    void chatAppliesProposalsThroughTheBoundary()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString id  = data.addTask("Lab 4", cat); // unsized, undated

        ChatPage page(&data);
        int copiedAside = 0;
        page.preApplyHook = [&] { ++copiedAside; };

        page.currentBriefing(); // this turn's names
        const int at = page.handles().taskIds.indexOf(id);
        QVERIFY(at >= 0);

        verbs::Proposal p;
        p.targetHandle    = QStringLiteral("T%1").arg(at + 1);
        p.estimateMinutes = 120;
        page.presentProposal(p, verbs::Role::Intake);

        auto* apply =
            page.findChild<QPushButton*>(QStringLiteral("proposalApply"));
        QVERIFY(apply);
        apply->click();
        QCOMPARE(copiedAside, 1); // aside BEFORE the mutation
        QCOMPARE(data.taskById(id)->estimateMinutes, 120);
        QVERIFY(!apply->isEnabled()); // settled

        // Discard: a second proposal for a fresh task dies untouched.
        const QString id2 = data.addTask("Essay", cat);
        page.currentBriefing();
        const int at2 = page.handles().taskIds.indexOf(id2);
        QVERIFY(at2 >= 0);
        verbs::Proposal p2;
        p2.targetHandle    = QStringLiteral("T%1").arg(at2 + 1);
        p2.estimateMinutes = 60;
        page.presentProposal(p2, verbs::Role::Intake);
        const auto discards =
            page.findChildren<QPushButton*>(QStringLiteral("proposalDiscard"));
        QVERIFY(!discards.isEmpty());
        discards.last()->click(); // the newest card
        QCOMPARE(data.taskById(id2)->estimateMinutes, 0); // untouched
        QCOMPARE(copiedAside, 1); // no aside for a discard
    }

    // v30.1 — the page remembers exactly one thing: the move IT applied, so
    // the assistant can be asked to take it back. Nobody tells it which
    // block; that is the whole point, because a target the reply could name
    // is a target the reply could get wrong.
    void chatRemembersItsOwnMoveSoTheUndoCanTakeItBack()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString id =
            data.addEvent(QDate(2026, 7, 20), 9 * 60, 10 * 60, act, "");

        ChatPage page(&data);
        page.nowProvider = [] {
            return QDateTime(QDate(2026, 7, 21), QTime(8, 0));
        };

        // Nothing of its own yet — the honest default.
        QVERIFY(page.currentWorld().undoableMoveId.isEmpty());

        page.currentBriefing(); // this turn's block names
        const int at = page.handles().blockIds.indexOf(id);
        QVERIFY(at >= 0);

        const verbs::World w = page.currentWorld();
        const missed::Verdict v =
            missed::judge(*data.eventById(id), w.missedRule, w.now);
        const reschedule::Piece piece =
            reschedule::propose(*data.eventById(id), v, data.events(),
                                w.reschedule).first().pieces.first();

        verbs::Proposal move;
        move.verb            = verbs::Verb::MoveBlock;
        move.targetHandle    = QStringLiteral("B%1").arg(at + 1);
        move.newDate         = piece.date;
        move.newStartMinutes = piece.startMinutes;
        move.newEndMinutes   = piece.endMinutes;
        page.presentProposal(move, verbs::Role::Chat);

        auto* apply =
            page.findChild<QPushButton*>(QStringLiteral("proposalApply"));
        QVERIFY(apply);
        apply->click();
        QCOMPARE(data.eventById(id)->outcome, BlockOutcome::Moved);

        // Remembered at the TAP, not at the render — a proposal that was
        // never applied is not a move that happened.
        QCOMPARE(page.currentWorld().undoableMoveId, id);

        verbs::Proposal undo;
        undo.verb = verbs::Verb::UndoMove;
        page.presentProposal(undo, verbs::Role::Chat);
        const auto applies =
            page.findChildren<QPushButton*>(QStringLiteral("proposalApply"));
        QVERIFY(applies.size() >= 2);
        applies.last()->click(); // the newest card

        QCOMPARE(data.eventById(id)->outcome, BlockOutcome::Unset);
        QCOMPARE(data.eventsOn(piece.date).size(), 0); // replacement gone

        // And forgotten, so asking twice reverses nothing else.
        QVERIFY(page.currentWorld().undoableMoveId.isEmpty());
    }

    // ---- v29.1: the interview in the room ---------------------------------

    // The guess path, whole road, zero model: history builds the guess,
    // beginIntake asks with it, one tap composes the proposal, the card
    // confirms, the door fills the blank. The chained continuation then
    // finds nothing else and closes out loud.
    void intakeGuessPathEndToEnd()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QDate day(2026, 7, 6);
        for (int i = 0; i < 2; ++i) { // the history behind the guess
            const QString t = data.addTask(QString("Old %1").arg(i), cat);
            const QString e = data.addTaskEvent(day.addDays(i), 540, 700, t);
            Segment seg; // test_domain's makeSegment, inlined — this suite
                         // has no fixture header to share (yet; rule of
                         // three watches)
            seg.kind  = SegmentKind::Focus;
            seg.start = QDateTime(day.addDays(i), QTime(9, 0));
            seg.end   = seg.start.addSecs(120 * 60);
            data.appendSegment(e, seg);
            data.setTaskDone(t, true);
        }
        const QString id =
            data.addTask("Lab 4", cat, QDate::currentDate().addDays(5));

        ChatPage page(&data);
        QVERIFY(page.beginIntake());

        auto* yes =
            page.findChild<QPushButton*>(QStringLiteral("intakeGuess"));
        QVERIFY(yes); // the history spoke
        yes->click();

        auto* apply =
            page.findChild<QPushButton*>(QStringLiteral("proposalApply"));
        QVERIFY(apply);
        apply->click();
        QCOMPARE(data.taskById(id)->estimateMinutes, 120); // the median,
                                                           // through the
                                                           // card, through
                                                           // the door
        QTest::qWait(20); // let the chained beginIntake run and close out
    }

    // Skip is the OWNER's act through the domain door: dismissed for a
    // year, never re-asked, and a fresh beginIntake finds nothing.
    void intakeSkipDismissesOnce()
    {
        AppData data;
        const QString cat = data.addCategory("School", QColor("#4C6FE0"));
        const QString id =
            data.addTask("Lab 4", cat, QDate::currentDate().addDays(5));

        ChatPage page(&data);
        QVERIFY(page.beginIntake());
        auto* skip =
            page.findChild<QPushButton*>(QStringLiteral("intakeSkip"));
        QVERIFY(skip);
        skip->click();

        QVERIFY(data.taskById(id)->dismissedUntil.isValid());
        QVERIFY(data.taskById(id)->dismissedUntil
                > QDateTime::currentDateTime().addDays(300));
        QTest::qWait(20); // the deferred continuation runs, finds nothing
        QVERIFY(!page.beginIntake()); // ask once means once
    }

    // ---- v30.0: the memory settings page (§L) ------------------------------

    // The page is the only surface that WRITES the memory file, and the one
    // property it must never break is that the file belongs to its owner. A
    // hand-written section this build cannot parse has to survive an OK —
    // including one added while the dialog sat open, which is why save()
    // re-reads rather than trusting the copy it loaded at construction.
    void memoryPageEditsItsSectionsAndKeepsWhatItCannotParse()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("memory-ui.md");

        {
            memory::File seed;
            seed.routines = {QStringLiteral("Breakfast at 07:30")};
            QVERIFY(MemoryStore(path).save(seed));
        }

        MemorySettingsPage page(path);
        auto* routines = page.findChild<QPlainTextEdit*>(
            QStringLiteral("memoryRoutinesEdit"));
        auto* people = page.findChild<QPlainTextEdit*>(
            QStringLiteral("memoryPeopleEdit"));
        QVERIFY(routines && people);
        QCOMPARE(routines->toPlainText(), QStringLiteral("Breakfast at 07:30"));

        // Edit one section, add another, and leave a blank line behind — a
        // blank line is not an entry.
        routines->setPlainText(QStringLiteral("Breakfast at 07:00\n\nGym Tuesdays"));
        people->setPlainText(QStringLiteral("Marc — budget extra"));

        // Meanwhile, someone opens the file in an editor and appends a
        // section this build knows nothing about.
        {
            memory::File onDisk = MemoryStore(path).load();
            onDisk.preserved = QStringLiteral("## Rutines\n- typed by hand");
            QVERIFY(MemoryStore(path).save(onDisk));
        }

        page.save();

        const memory::File saved = MemoryStore(path).load();
        QCOMPARE(saved.routines,
                 QStringList({QStringLiteral("Breakfast at 07:00"),
                              QStringLiteral("Gym Tuesdays")}));
        QCOMPARE(saved.people,
                 QStringList{QStringLiteral("Marc — budget extra")});
        // The unparsed text is still there, untouched by an OK it never
        // appeared in.
        QVERIFY(saved.preserved.contains(QStringLiteral("typed by hand")));
        // And it is still never sent to a model.
        QVERIFY(!memory::promptBand(saved).contains(QStringLiteral("typed by hand")));
    }

    // The counter is the point of the page: memory is billed on every turn,
    // so the cost has to be visible while you type it.
    void memoryPageShowsWhatTheBandWillCost()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("memory-cost.md");

        MemorySettingsPage page(path);
        auto* cost = page.findChild<QLabel*>(QStringLiteral("memoryCostLabel"));
        auto* prefsEdit = page.findChild<QPlainTextEdit*>(
            QStringLiteral("memoryPreferencesEdit"));
        QVERIFY(cost && prefsEdit);

        // Nothing written yet — say so plainly rather than showing "0".
        QVERIFY(cost->text().contains(QStringLiteral("Nothing stored")));

        prefsEdit->setPlainText(QStringLiteral("Nothing before 09:00"));
        QVERIFY(!cost->text().contains(QStringLiteral("Nothing stored")));
        QVERIFY(cost->text().contains(QString::number(memory::kDefaultBudgetChars)));

        // Past the budget, the label must say entries are being LEFT OUT —
        // silently trimming what someone typed is the one outcome this
        // feature cannot afford.
        QStringList many;
        for (int i = 0; i < 200; ++i)
            many << QStringLiteral("a preference number %1 that is fairly long")
                        .arg(i);
        prefsEdit->setPlainText(many.join(QLatin1Char('\n')));
        QVERIFY(cost->text().contains(QStringLiteral("over the limit")));
    }

    // ---- the phone's affordances must not reach a mouse ------------------
    // Both of these shipped ungated, so phone work changed the desktop app
    // without anyone choosing that. Neither failure was visible to a test,
    // because every existing phone test asserts what the PHONE gets; nothing
    // asserted what the desktop is spared. Two branches, two assertions.
    void touchAffordancesStayOnThePhone()
    {
        const auto fill = [](QListWidget* v) {
            for (int i = 0; i < 40; ++i)
                v->addItem(QStringLiteral("a row long enough to overflow %1").arg(i));
        };

        // DESKTOP. The offscreen platform's fake screen is 800x600, and the
        // threshold is `< 600`, so this really is the desktop branch.
        {
            QVERIFY(!shell::onPhone());
            QListWidget view;
            fill(&view);
            makeTouchScrollable(&view);

            // Pixel-smooth scrolling is the one part that is right everywhere.
            QCOMPARE(view.verticalScrollMode(), QAbstractItemView::ScrollPerPixel);

            QVERIFY2(view.horizontalScrollBarPolicy() != Qt::ScrollBarAlwaysOff,
                     "A desktop list must keep the bar that says its content is "
                     "wider than it looks. Hiding it does not narrow anything - "
                     "it makes the overflow unreachable, which is the v30.8 bug "
                     "arriving through a different door.");
            QVERIFY2(!QScroller::hasScroller(view.viewport()),
                     "LeftMouseButtonGesture is NOT TouchGesture: under a mouse "
                     "it converts a left-drag into a pan. A desktop list must "
                     "not have a scroller attached at all.");
        }

        // PHONE.
        {
            struct CompactMode {
                CompactMode()  { forceShell("TICKTIMER_COMPACT", "1"); }
                ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
            } compactMode;
            QVERIFY(shell::onPhone());

            QListWidget view;
            fill(&view);
            makeTouchScrollable(&view);

            QCOMPARE(view.horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
            QCOMPARE(view.verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
            QVERIFY2(QScroller::hasScroller(view.viewport()),
                     "A phone list is scrolled by finger; without the gesture it "
                     "can only be moved by a scrollbar nobody can grab.");
        }
    }

    // The switch LOOKS identical on both - a 52x32 track - and only its hit
    // area grows, which is the distinction Touch.h exists to make.
    void toggleSwitchPadsOnlyForAThumb()
    {
        {
            QVERIFY(!shell::onPhone());
            ToggleSwitch sw;
            QCOMPARE(sw.width(), 52);
            QCOMPARE(sw.height(), 32); // the track alone: no dead space
        }
        {
            struct CompactMode {
                CompactMode()  { forceShell("TICKTIMER_COMPACT", "1"); }
                ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
            } compactMode;
            ToggleSwitch sw;
            QCOMPARE(sw.width(), 52);
            QCOMPARE(sw.height(), touch::kMinTarget); // padded to 48dp
        }
    }

    // -----------------------------------------------------------------------
    // The layout probe (ProbeOverlay.h). Two properties, and the first one is
    // the one that protects the desktop: with TICKTIMER_PROBE unset, NOTHING
    // is built. A diagnostic that leaks into the shipped app is not a
    // diagnostic, it is a feature nobody asked for.
    // -----------------------------------------------------------------------
    void theProbeIsBuiltOnlyWhenItIsAskedFor()
    {
        QVERIFY(!probe::isRequested());
        QCOMPARE(ProbeOverlay::showIfRequested(), nullptr);

        struct Probing {
            Probing()  { qputenv("TICKTIMER_PROBE", "1"); }
            ~Probing() { qunsetenv("TICKTIMER_PROBE"); }
        } probing;

        QVERIFY(probe::isRequested());
        ProbeOverlay* overlay = ProbeOverlay::showIfRequested();
        QVERIFY(overlay != nullptr);

        // It must actually carry the readings, not merely exist. The label is
        // looked up by name because the probe's whole value is what it SAYS —
        // an empty overlay would pass a "did it appear" check and be useless
        // to the person photographing it.
        auto* text = overlay->findChild<QLabel*>(QStringLiteral("probeOverlayText"));
        QVERIFY(text != nullptr);
        QVERIFY(text->text().contains(QStringLiteral("available geometry")));
        QVERIFY(text->text().contains(QStringLiteral("phone shell")));

        overlay->close(); // WA_DeleteOnClose owns it from here
        QVERIFY(QTest::qWaitFor([&] { return overlay == nullptr
                                             || !overlay->isVisible(); }, 1000));
    }

    // The pure half, pinned against screens nobody here owns — which is the
    // entire reason the formatting was split out of the widget. The values
    // below are a Galaxy S21 Ultra in device-independent pixels: the exact
    // device whose availableGeometry() came back in PHYSICAL pixels and made
    // shell::onPhone() answer "desktop" on a phone.
    void theProbeShowsTheNumberTheLayoutRuleActuallyUses()
    {
        const QStringList phone =
            probe::lines(QRect(0, 0, 360, 800), QRect(0, 0, 360, 800),
                         3.0, 480.0, /*compactVerdict=*/true, QSize(360, 800));
        const QString joined = phone.join(QLatin1Char('\n'));

        // The short side is what the rule compares, so it must be readable
        // without arithmetic — a photograph is not a calculator.
        QVERIFY(joined.contains(QStringLiteral("short side")));
        QVERIFY(joined.contains(QStringLiteral("360")));
        QVERIFY(joined.contains(QStringLiteral("YES - phone layout")));
        QVERIFY(!joined.contains(QStringLiteral("FORCED")));

        // And the physical-pixel reading that started all of this: the same
        // device reported as 1080x2400 is NOT compact by the rule, and the
        // probe has to say so plainly rather than leaving it to be inferred.
        const QString wrong =
            probe::lines(QRect(0, 0, 1080, 2400), QRect(0, 0, 1080, 2400),
                         3.0, 480.0, /*compactVerdict=*/false, QSize(1080, 2400))
                .join(QLatin1Char('\n'));
        QVERIFY(wrong.contains(QStringLiteral("no  - desktop layout")));
        QVERIFY(wrong.contains(QStringLiteral("1080")));

        // TICKTIMER_COMPACT forces the verdict away from the geometry. When
        // that happens the numbers no longer explain the answer, and a probe
        // that did not say so would be actively misleading — the screenshot
        // would look like evidence for a rule it is not evidence for.
        const QString forced =
            probe::lines(QRect(0, 0, 1920, 1080), QRect(0, 0, 1920, 1080),
                         1.0, 96.0, /*compactVerdict=*/true, QSize(1180, 800))
                .join(QLatin1Char('\n'));
        QVERIFY(forced.contains(QStringLiteral("FORCED: the shell was not chosen by this screen")));
    }

    // ======================================================================
    // UX-3 (slice 1) — one Back, three doors.
    // ======================================================================
    void everyFullScreenDialogHasItsOwnWayOut()
    {
        // B10: on the iPhone web app a full-screen dialog is frameless and
        // there is no Back key, so a dialog without a button of its own was a
        // dead end. EventDialog and CompareDialog had none (Sync and Share
        // too; they need a live service to build, and share the same line).
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QString ev =
            data.addEvent(QDate(2026, 7, 2), 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);

        EventDialog block(&data, &tracker, ev);
        auto* done = block.findChild<QPushButton*>(QStringLiteral("doneButton"));
        QVERIFY(done);
        block.show();
        QVERIFY(QTest::qWaitForWindowExposed(&block));
        done->click();
        QCOMPARE(block.result(), int(QDialog::Accepted));
        QVERIFY(!block.isVisible());

        CompareDialog compare(&data, &tracker, QStringLiteral("me"),
                              QStringLiteral("peer"), QJsonObject());
        auto* close =
            compare.findChild<QPushButton*>(QStringLiteral("closeButton"));
        QVERIFY(close);
        compare.show();
        QVERIFY(QTest::qWaitForWindowExposed(&compare));
        close->click();
        QVERIFY(!compare.isVisible());
    }

    void backClosesTheTopmostSurfaceFirst()
    {
        // Dialogs register through the app-wide filter; drawers register
        // themselves. Driven through NavStack::app() directly here; the
        // Key_Back door is the next test, the chevron the one after.
        responsive::installCompactDialogFitter(qApp);
        const int base = NavStack::app().depth();

        QWidget host;
        host.resize(400, 600);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));

        SlidePanel drawer(&host);
        drawer.open();
        QCOMPARE(NavStack::app().depth(), base + 1);

        QDialog dialog(&host);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QCOMPARE(NavStack::app().depth(), base + 2);

        // Back closes the dialog (on top), not the drawer under it...
        QVERIFY(NavStack::app().back());
        QVERIFY(!dialog.isVisible());
        QCOMPARE(dialog.result(), int(QDialog::Rejected));
        QVERIFY(drawer.isOpen());
        QCOMPARE(NavStack::app().depth(), base + 1);

        // ...then the drawer.
        QVERIFY(NavStack::app().back());
        QVERIFY(!drawer.isOpen());
        QCOMPARE(NavStack::app().depth(), base);

        // A surface that closes ITSELF leaves nothing behind for Back.
        drawer.open();
        drawer.closePanel();
        QCOMPARE(NavStack::app().depth(), base);
    }

    void androidsBackKeyAsksTheStackNotTheWidgetItLandedOn()
    {
        responsive::installCompactDialogFitter(qApp);
        QWidget host;
        host.resize(400, 600);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        SlidePanel drawer(&host);
        drawer.open();
        const int withDrawer = NavStack::app().depth();

        // The key is delivered to the HOST, which knows nothing about the
        // drawer; the application filter answers for whatever is on top.
        QTest::keyClick(&host, Qt::Key_Back);
        QVERIFY(!drawer.isOpen());
        QCOMPARE(NavStack::app().depth(), withDrawer - 1);

        // At the root the key is left alone: nothing closes, nothing breaks.
        // Drain whatever earlier tests left open first - the stack is
        // process-wide and this test is about the key, not about them.
        while (NavStack::app().back()) {
        }
        QTest::keyClick(&host, Qt::Key_Back);
        QCOMPARE(NavStack::app().depth(), 0);
    }

    // UI_SPEC A43. A list and a menu are windows of their own and are not in
    // NavStack, so Back used to close the form under the open list.
    void backClosesAnOpenListAndNotTheFormUnderIt()
    {
        struct PhoneShellHook {
            PhoneShellHook() { forceShell("TICKTIMER_SHELL", "android"); }
            ~PhoneShellHook() { releaseShell("TICKTIMER_SHELL"); }
        } phone;
        responsive::installCompactDialogFitter(qApp);

        QDialog form;
        auto* layout = new QVBoxLayout(&form);
        auto* repeat = new QComboBox(&form);
        repeat->addItems({"Does not repeat", "Daily", "Weekly"});
        layout->addWidget(repeat);
        form.show();
        QVERIFY(QTest::qWaitForWindowExposed(&form));
        const int withForm = NavStack::app().depth();

        // The release is sent by hand: what matters is whether it is TAKEN.
        // Qt on Android closes the window in front when it is not.
        const auto releaseTaken = [](QWidget* to) {
            QKeyEvent up(QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier);
            QApplication::sendEvent(to, &up);
            return up.isAccepted();
        };

        repeat->showPopup();
        QWidget* list = QApplication::activePopupWidget();
        QVERIFY(list);
        QTest::keyPress(list, Qt::Key_Back);
        QVERIFY(!QApplication::activePopupWidget());
        QVERIFY2(form.isVisible(), "Back closed the form under the list");
        QCOMPARE(NavStack::app().depth(), withForm);
        QVERIFY2(releaseTaken(&form), "the release was left for Qt");

        // A menu is the same kind of window.
        QMenu menu(&form);
        menu.addAction("Rename");
        menu.popup(form.mapToGlobal(QPoint(5, 5)));
        QCOMPARE(QApplication::activePopupWidget(), &menu);
        QTest::keyPress(&menu, Qt::Key_Back);
        QVERIFY(!menu.isVisible());
        QVERIFY(form.isVisible());
        QVERIFY(releaseTaken(&form));

        // With nothing open over it, Back closes the form, as before.
        QTest::keyPress(&form, Qt::Key_Back);
        QVERIFY(!form.isVisible());
        QWidget host;
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        QVERIFY(releaseTaken(&host));
        // Only the release that belongs to a press we took.
        QVERIFY(!releaseTaken(&host));
    }

    void aPushedPageGetsAChevronAndBackReturnsToWhereItCameFrom()
    {
        clearWindowPrefs();
        struct CompactMode {
            CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
            ~CompactMode()
            {
                releaseShell("TICKTIMER_COMPACT");
                clearWindowPrefs();
            }
        } compactMode;

        AppCore wCore(QStringLiteral("phanp"));
        AndroidShell w(wCore.port());
        w.resize(360, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* stack = w.findChild<QStackedWidget*>();
        QVERIFY(stack);
        auto* back   = w.findChild<QPushButton*>(QStringLiteral("backBtn"));
        auto* avatar = w.findChild<QPushButton*>(QStringLiteral("profileBtn"));
        QVERIFY(back && avatar);
        const int base = NavStack::app().depth();

        w.showPage(1); // a tab: not history (HIG, Material)
        QCOMPARE(NavStack::app().depth(), base);
        QVERIFY(!back->isVisible());

        w.pushPage(3); // Upcoming -> Special days
        QCOMPARE(stack->currentIndex(), 3);
        QCOMPARE(NavStack::app().depth(), base + 1);
        QVERIFY(back->isVisible());
        QVERIFY(!avatar->isVisible()); // the corner keeps one meaning

        back->click(); // the chevron door
        QCOMPARE(stack->currentIndex(), 1);
        QCOMPARE(NavStack::app().depth(), base);
        QVERIFY(!back->isVisible());
        QVERIFY(avatar->isVisible());

        w.pushPage(5); // Archive from the menu...
        QCOMPARE(NavStack::app().depth(), base + 1);
        w.showPage(0); // ...then a tab moves on: the entry is dropped
        QCOMPARE(NavStack::app().depth(), base);
        QVERIFY(!back->isVisible());
    }

    // ======================================================================
    // UX-1 (slice 3) — the Features registry: off means gone.
    // ======================================================================
    static void clearFeaturePrefs()
    {
        QCoreApplication::setApplicationName(QStringLiteral("TickTimerTest"));
        QSettings s;
        s.remove(QStringLiteral("features"));
        s.sync();
    }

    // Shells SH-5 (slice S5): a feature the shell does not offer has no
    // switch, no orphan heading, and no tab.
    void aWithheldFeatureHasNoRowNoHeadingAndNoTab()
    {
        clearFeaturePrefs();
        clearWindowPrefs();
        struct Restore {
            ~Restore()
            {
                qunsetenv("TICKTIMER_WITHHOLD");
                clearFeaturePrefs();
                clearWindowPrefs();
            }
        } restore;
        features::setEnabled(features::Feature::Pomodoro, true);

        const auto headings = [](QWidget& page) {
            QStringList out;
            for (QLabel* l : page.findChildren<QLabel*>())
                if (l->objectName() == QLatin1String("h2"))
                    out << l->text();
            return out;
        };
        const auto railShows = [](QWidget& w, const QString& word) {
            for (QToolButton* b : w.findChildren<QToolButton*>())
                if (b->text().contains(word) && !b->isHidden())
                    return true;
            return false;
        };

        // Before: everything is offered.
        {
            FeaturesSettingsPage page;
            QVERIFY(page.findChild<QCheckBox*>(QStringLiteral("feature_assistant")));
            QVERIFY(page.findChild<QCheckBox*>(QStringLiteral("feature_pomodoro")));
            QVERIFY(headings(page).contains(QStringLiteral("Assistant")));
            AppCore core;
            DesktopShell w(core.port());
            QVERIFY2(railShows(w, QStringLiteral("Pomodoro")),
                     "the rail has a Pomodoro button while it is offered and on");
        }

        // The assistant is the ONLY row of its group: withhold it and the
        // group's heading must go with it. Pomodoro shares "Focus" with
        // Block alarms: its row goes, the heading stays.
        qputenv("TICKTIMER_WITHHOLD", "assistant,pomodoro");
        {
            FeaturesSettingsPage page;
            QVERIFY2(!page.findChild<QCheckBox*>(QStringLiteral("feature_assistant")),
                     "no switch for a feature this shell does not offer");
            QVERIFY(!page.findChild<QCheckBox*>(QStringLiteral("feature_pomodoro")));
            QVERIFY(page.findChild<QCheckBox*>(QStringLiteral("feature_blockAlarms")));
            const QStringList h = headings(page);
            QVERIFY2(!h.contains(QStringLiteral("Assistant")),
                     "a group with no offered row has no heading");
            QVERIFY(h.contains(QStringLiteral("Focus")));
            QVERIFY(!page.isOn(features::Feature::Pomodoro));

            AppCore core;
            DesktopShell w(core.port());
            QVERIFY2(!railShows(w, QStringLiteral("Pomodoro")),
                     "withheld removes the tab although the user has it on");
        }
        // The stored choice survived being withheld.
        QCOMPARE(QSettings().value(
                     features::settingsKey(features::Feature::Pomodoro)).toBool(), true);
    }

    void theFeaturesPageListsEverySwitchAndWritesOnlyOnOk()
    {
        clearFeaturePrefs();
        struct Restore { ~Restore() { clearFeaturePrefs(); } } restore;

        SettingsDialog dialog;
        auto* nav = dialog.findChild<QListWidget*>();
        QVERIFY(nav);
        QCOMPARE(nav->item(0)->text(), QStringLiteral("Features")); // first

        for (const features::Info& row : features::kTable) {
            auto* box = dialog.findChild<QCheckBox*>(
                QStringLiteral("feature_") + QLatin1String(row.key));
            QVERIFY2(box, row.key);
            QCOMPARE(box->isChecked(), features::enabled(row.id));
        }

        // Switching a feature off takes its page out of the nav NOW...
        auto* needs =
            dialog.findChild<QCheckBox*>(QStringLiteral("feature_needsBlock"));
        QVERIFY(needs && needs->isChecked());
        int needsRow = -1;
        for (int r = 0; r < nav->count(); ++r)
            if (nav->item(r)->text() == QStringLiteral("Needs a block"))
                needsRow = r;
        QVERIFY(needsRow >= 0);
        QVERIFY(!nav->item(needsRow)->isHidden());
        needs->setChecked(false);
        QVERIFY(nav->item(needsRow)->isHidden());
        needs->setChecked(true);
        QVERIFY(!nav->item(needsRow)->isHidden());
        needs->setChecked(false);

        // ...but nothing is written until OK: the dialog's one promise.
        QVERIFY(features::enabled(features::Feature::NeedsBlock));
        auto* buttons = dialog.findChild<QDialogButtonBox*>();
        QVERIFY(buttons);
        buttons->button(QDialogButtonBox::Ok)->click();
        QVERIFY(!features::enabled(features::Feature::NeedsBlock));
    }

    void aFeatureThatIsOffHasNoButtonAndNoTab()
    {
        clearFeaturePrefs();
        clearWindowPrefs();
        features::setEnabled(features::Feature::Pomodoro, false);
        features::setEnabled(features::Feature::Assistant, false);
        features::setEnabled(features::Feature::SpecialDays, false);
        struct Restore {
            ~Restore() { clearFeaturePrefs(); clearWindowPrefs(); }
        } restore;

        // Desktop: the rail.
        {
            AppCore wCore(QStringLiteral("phanp"));
            DesktopShell w(wCore.port());
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            const auto railButton = [&](const QString& text) -> QToolButton* {
                for (QToolButton* b : w.findChildren<QToolButton*>())
                    if (b->objectName() == QStringLiteral("nav")
                        && b->text().contains(text))
                        return b;
                return nullptr;
            };
            QVERIFY(railButton(QStringLiteral("Calendar"))
                    && railButton(QStringLiteral("Calendar"))->isVisible());
            QVERIFY(railButton(QStringLiteral("Pomodoro"))
                    && !railButton(QStringLiteral("Pomodoro"))->isVisible());
            QVERIFY(railButton(QStringLiteral("Assistant"))
                    && !railButton(QStringLiteral("Assistant"))->isVisible());
            QVERIFY(railButton(QStringLiteral("Special days"))
                    && !railButton(QStringLiteral("Special days"))->isVisible());

            // Standing on a page that goes off: the calendar is home.
            auto* stack = w.findChild<QStackedWidget*>();
            QVERIFY(stack);
            features::setEnabled(features::Feature::Pomodoro, true);
            w.applyFeatures();
            QVERIFY(railButton(QStringLiteral("Pomodoro"))->isVisible());
            w.showPage(4);
            QCOMPARE(stack->currentIndex(), 4);
            features::setEnabled(features::Feature::Pomodoro, false);
            w.applyFeatures();
            QCOMPARE(stack->currentIndex(), 0);
        }

        // Phone: the tabs.
        {
            struct CompactMode {
                CompactMode() { forceShell("TICKTIMER_COMPACT", "1"); }
                ~CompactMode() { releaseShell("TICKTIMER_COMPACT"); }
            } compactMode;
            AppCore wCore(QStringLiteral("phanp"));
            AndroidShell w(wCore.port());
            w.resize(360, 800);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            auto* bar = w.findChild<MobileNavBar*>();
            QVERIFY(bar);
            int visibleTabs = 0;
            for (QAbstractButton* b : bar->findChildren<QAbstractButton*>())
                if (b->isVisible())
                    ++visibleTabs;
            QCOMPARE(visibleTabs, 3); // Calendar, Upcoming, Life areas
        }
    }

    void theNeedsBlockCardIsGoneWhenItsFeatureIsOffAndTheGateOpens()
    {
        clearNeedsBlockPrefs();
        clearFeaturePrefs();
        features::setEnabled(features::Feature::NeedsBlock, false);
        struct Restore {
            ~Restore() { clearFeaturePrefs(); clearNeedsBlockPrefs(); }
        } restore;

        AppData data;
        const QString cat = data.addCategory("School", QColor("#4A7CC4"));
        const QString id  = data.addTask("Lab 4", cat,
                                         QDate::currentDate().addDays(3));
        data.setTaskPriority(id, Task::Priority::Urgent); // would gate

        TrackerService tracker(&data);
        GlancePanel panel(&data, &tracker);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.refresh();

        auto* content =
            panel.findChild<QWidget*>(QStringLiteral("glanceContent"));
        auto* card = panel.findChild<NeedsBlockCard*>();
        QVERIFY(content && card);
        QVERIFY(content->isVisible()); // no gate while the card is off
        QVERIFY(!card->isVisible());   // and no card

        // Back on: the gate returns exactly as designed, data intact.
        features::setEnabled(features::Feature::NeedsBlock, true);
        panel.refresh();
        QVERIFY(!content->isVisible());
        QVERIFY(card->isVisible());
    }

    void aboutShowsTheVersionAndOffersSignOut()
    {
        SettingsDialog dialog(nullptr, QString(), QStringLiteral("phanp"));
        auto* nav = dialog.findChild<QListWidget*>();
        QVERIFY(nav);
        QCOMPARE(nav->item(nav->count() - 1)->text(), QStringLiteral("About"));

        bool versionShown = false;
        for (QLabel* l : dialog.findChildren<QLabel*>())
            if (l->text().contains(version::current()))
                versionShown = true;
        QVERIFY2(versionShown, "the version was shown nowhere before UX-2");

        auto* out = dialog.findChild<QPushButton*>(QStringLiteral("signOutButton"));
        QVERIFY(out && out->isEnabled());
        QSignalSpy asked(&dialog, &SettingsDialog::signOutRequested);
        out->click();
        QCOMPARE(asked.count(), 1); // the dialog relays; the window acts
    }

    // ======================================================================
    // UX-4 (slice 4) — the Now card and the tracking pill.
    // ======================================================================
    void theNowCardOffersStartForTheLiveBlockAndStopWhileTracking()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString live  = data.addEvent(day, 10 * 60, 11 * 60, act);
        const QString later = data.addEvent(day, 14 * 60, 15 * 60, act);
        TrackerService tracker(&data);
        tracker.nowProvider = [day] { return QDateTime(day, QTime(10, 20)); };

        NowCard card(&data, &tracker);
        card.show();
        QVERIFY(QTest::qWaitForWindowExposed(&card));
        card.refresh();
        auto* action = card.findChild<QPushButton*>();
        QVERIFY(action);
        QCOMPARE(card.shownEventId(), live);
        QCOMPARE(action->text(), QStringLiteral("Start"));
        QVERIFY(action->isVisible());

        action->click(); // ONE tap from the day to tracking
        QCOMPARE(tracker.state(), TrackerService::State::Focusing);
        QCOMPARE(tracker.trackedEventId(), live);
        QCOMPARE(action->text(), QStringLiteral("Stop"));

        action->click();
        QCOMPARE(tracker.state(), TrackerService::State::Idle);
        QCOMPARE(action->text(), QStringLiteral("Start"));

        // Between blocks: the next one, and nothing to press.
        tracker.nowProvider = [day] { return QDateTime(day, QTime(12, 0)); };
        card.refresh();
        QCOMPARE(card.shownEventId(), later);
        QVERIFY(!action->isVisible());

        // Nothing left today: the card owes the screen nothing.
        tracker.nowProvider = [day] { return QDateTime(day, QTime(16, 0)); };
        card.refresh();
        QVERIFY(!card.isVisible());
    }

    void theTrackingPillShowsOnOtherPagesWhileTracking()
    {
        AppData data;
        const QString cat = data.addCategory("Work", QColor("#4C6FE0"));
        const QString act = data.addActivity("Study", cat);
        const QDate day(2026, 7, 2);
        const QString live = data.addEvent(day, 10 * 60, 11 * 60, act);
        TrackerService tracker(&data);
        tracker.nowProvider = [day] { return QDateTime(day, QTime(10, 20)); };

        QWidget host;
        host.resize(400, 200);
        auto* pill = new TrackingPill(&data, &tracker, &host);
        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        QVERIFY(!pill->isVisible()); // idle: nothing to say

        tracker.startFocus(live);
        QVERIFY(pill->isVisible());
        auto* text = pill->findChild<QLabel*>();
        QVERIFY(text && text->text().contains(QStringLiteral("Study"))
                && text->text().contains(QStringLiteral("Focusing")));

        pill->setPageSuppressed(true); // the calendar has the Now card
        QVERIFY(!pill->isVisible());
        pill->setPageSuppressed(false);
        QVERIFY(pill->isVisible());

        auto* stop = pill->findChild<QPushButton*>();
        QVERIFY(stop);
        stop->click();
        QCOMPARE(tracker.state(), TrackerService::State::Idle);
        QVERIFY(!pill->isVisible());
    }

    // =======================================================================
    // Exact minutes and reserved time (design-addendum-reserved-time.md)
    // =======================================================================

    void midnightInTheEndFieldIsTheEndOfTheDay()
    {
        // EM-5. 00:00 is two different minutes depending on which field it
        // is typed in: the start of the day, or the end of it. The control
        // owns that rule so no dialog can get it wrong again.
        TimeRangeEdit range;
        range.setFieldNames(QStringLiteral("from"), QStringLiteral("to"));
        range.setRange(6 * 60 + 15, 13 * 60 + 30);
        QCOMPARE(range.startMinutes(), 375);
        QCOMPARE(range.endMinutes(), 810);

        auto* from = range.findChild<QTimeEdit*>(QStringLiteral("from"));
        auto* to   = range.findChild<QTimeEdit*>(QStringLiteral("to"));
        QVERIFY(from && to);
        from->setTime(QTime(0, 0));
        to->setTime(QTime(0, 0));
        QCOMPARE(range.startMinutes(), 0);
        QCOMPARE(range.endMinutes(), 24 * 60);

        range.setRange(22 * 60, 24 * 60); // and it shows midnight as 00:00
        QCOMPARE(to->time(), QTime(0, 0));
        QCOMPARE(range.endMinutes(), 24 * 60);
    }

    void aQuarterPastBlockIsDrawnAQuarterHourDownAtAnyZoom()
    {
        // EM-3. A 06:15 block starts a quarter of an hour below the 06:00
        // line: a click at 06:05 misses it, a click at 06:30 opens it. (Not
        // closer to the top than that: the first pixels of a block are its
        // resize grip, and a press there starts a resize, not an open.)
        // Asked through clicks, the way a person finds out.
        AppData data;
        TrackerService tracker(&data);
        const QDate day(2026, 7, 6);
        const QString id = data.addAdHocEvent(day, 375, 495, "Shift start");
        QVERIFY(!id.isEmpty());

        const double zoomBefore = AgendaWidget::zoom();
        for (const double zoom : {1.0, 2.0}) {
            AgendaWidget::setZoom(zoom);
            AgendaWidget agenda(&data, &tracker);
            agenda.setDate(day);
            agenda.setGutter(60);
            agenda.resize(600, agenda.minimumHeight());
            const auto yAt = [](int minute) {
                return AgendaWidget::kTopPad
                       + (minute - plan::kDayStartMinutes)
                             * AgendaWidget::slotHeight() / plan::kSlotMinutes;
            };
            QSignalSpy opened(&agenda, &AgendaWidget::eventClicked);
            QTest::mouseClick(&agenda, Qt::LeftButton, {},
                              QPoint(300, yAt(365)));
            QCOMPARE(opened.size(), 0);
            QTest::mouseClick(&agenda, Qt::LeftButton, {},
                              QPoint(300, yAt(390)));
            QCOMPARE(opened.size(), 1);
        }
        AgendaWidget::setZoom(zoomBefore);
    }

    void reservedShadingOpensItsOwnSurfaceAndNeverPlans()
    {
        AppData data;
        TrackerService tracker(&data);
        const QDate mon(2026, 7, 6);
        ReservedTime work;
        work.title        = QStringLiteral("Work");
        work.startDate    = mon;
        work.startMinutes = 375;
        work.endMinutes   = 810;
        const QString rid = data.addReservedTime(work);
        QVERIFY(!rid.isEmpty());
        const QString inside = data.addAdHocEvent(mon, 600, 660, "Dentist");

        AgendaWidget agenda(&data, &tracker);
        agenda.setDate(mon);
        agenda.setGutter(60);
        agenda.resize(600, agenda.minimumHeight());
        const auto yAt = [](int minute) {
            return AgendaWidget::kTopPad
                   + (minute - plan::kDayStartMinutes)
                         * AgendaWidget::slotHeight() / plan::kSlotMinutes
                   + AgendaWidget::slotHeight() / 2;
        };

        QSignalSpy reservedSpy(&agenda, &AgendaWidget::reservedClicked);
        QSignalSpy planned(&agenda, &AgendaWidget::emptySlotClicked);
        QSignalSpy opened(&agenda, &AgendaWidget::eventClicked);

        // Shading with no block under the pointer: the reserved surface.
        QTest::mouseClick(&agenda, Qt::LeftButton, {}, QPoint(300, yAt(480)));
        QCOMPARE(reservedSpy.size(), 1);
        QCOMPARE(reservedSpy.last().at(0).toString(), rid);
        QCOMPARE(reservedSpy.last().at(1).toInt(), 480);
        QCOMPARE(planned.size(), 0);

        // A block that sits on the shading is still a block.
        QTest::mouseClick(&agenda, Qt::LeftButton, {}, QPoint(300, yAt(600)));
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.last().first().toString(), inside);
        QCOMPARE(reservedSpy.size(), 1);

        // Outside the shading, an empty slot plans as it always has.
        QTest::mouseClick(&agenda, Qt::LeftButton, {}, QPoint(300, yAt(900)));
        QCOMPARE(planned.size(), 1);
        QCOMPARE(reservedSpy.size(), 1);

        // And it paints without complaint, shading, name and all.
        const QPixmap shot = agenda.grab();
        QVERIFY(!shot.isNull());
    }

    void aWindowPreferenceCannotHideReservedTime()
    {
        AppData data;
        const QDate mon(2026, 7, 6);
        QCOMPARE(AgendaWidget::windowCovering(&data, mon, 9 * 60, 17 * 60),
                 (QPair<int, int>{9 * 60, 17 * 60}));
        ReservedTime work;
        work.title        = QStringLiteral("Work");
        work.startDate    = mon;
        work.startMinutes = 375;
        work.endMinutes   = 810;
        QVERIFY(!data.addReservedTime(work).isEmpty());
        // Stretched back to the slot line under 06:15, never shrunk.
        QCOMPARE(AgendaWidget::windowCovering(&data, mon, 9 * 60, 17 * 60),
                 (QPair<int, int>{6 * 60, 17 * 60}));
    }

    void theReservedFormHandsBackTheShiftAndSaysWhatIsWrong()
    {
        ReservedTime known;
        known.id           = QStringLiteral("r1");
        known.title        = QStringLiteral("Work");
        known.startDate    = QDate(2026, 7, 6);
        known.startMinutes = 375;
        known.endMinutes   = 810;

        ReservedTime seed; // new: as the picker's switch seeds it
        seed.startDate    = QDate(2026, 7, 11);
        seed.startMinutes = 6 * 60;
        seed.endMinutes   = 7 * 60;
        ReservedTimeDialog form(seed, {known});

        // No name yet: Save is refused in the form, in the domain's words.
        QVERIFY(!form.problem().isEmpty());
        QPushButton* save = nullptr;
        for (QPushButton* b : form.findChildren<QPushButton*>())
            if (b->objectName() == QStringLiteral("primary"))
                save = b;
        QVERIFY(save);
        QSignalSpy accepted(&form, &QDialog::accepted);
        save->click();
        QCOMPARE(accepted.size(), 0);
        auto* why = form.findChild<QLabel*>(QStringLiteral("reservedWhy"));
        QVERIFY(why && !why->isHidden() && !why->text().isEmpty());

        // The reuse chip (C22) fills the name and the hours in one tap.
        QPushButton* chip = nullptr;
        for (QPushButton* b : form.findChildren<QPushButton*>())
            if (b->property("reuseChip").toBool())
                chip = b;
        QVERIFY(chip);
        chip->click();
        QCOMPARE(form.chosen().title, QStringLiteral("Work"));
        QCOMPARE(form.chosen().startMinutes, 375);
        QCOMPARE(form.chosen().endMinutes, 810);
        QCOMPARE(form.chosen().startDate, QDate(2026, 7, 11));

        // Weekly, Monday to Friday.
        // C44: repeat is five chips, and exactly one is chosen.
        auto* weekly = form.findChild<QPushButton*>(
            QStringLiteral("reservedRepeat%1").arg(int(Task::Repeat::Weekly)));
        auto* once = form.findChild<QPushButton*>(
            QStringLiteral("reservedRepeat%1").arg(int(Task::Repeat::None)));
        QVERIFY(weekly && once && once->isChecked());
        auto* dayOne =
            form.findChild<QPushButton*>(QStringLiteral("reservedDay1"));
        auto* until =
            form.findChild<QPushButton*>(QStringLiteral("reservedUntilRow"));
        QVERIFY(dayOne && until);
        // Once: no day buttons and no "until" (C45).
        QVERIFY(!dayOne->isVisibleTo(&form));
        QVERIFY(!until->isVisibleTo(&form));
        weekly->click();
        QVERIFY(weekly->isChecked() && !once->isChecked());
        QVERIFY(dayOne->isVisibleTo(&form));
        QVERIFY(until->isVisibleTo(&form));
        QVERIFY2(until->text().contains(QStringLiteral("no end")),
                 qPrintable(until->text()));
        weekly->click(); // the chosen chip cannot be un-chosen
        QVERIFY(weekly->isChecked());
        for (int day = 1; day <= 7; ++day)
            form.findChild<QPushButton*>(
                    QStringLiteral("reservedDay%1").arg(day))
                ->setChecked(day <= 5);
        const ReservedTime out = form.chosen();
        QCOMPARE(out.repeat, Task::Repeat::Weekly);
        QCOMPARE(out.weekdays, (QList<int>{1, 2, 3, 4, 5}));
        QVERIFY(!out.endDate.isValid()); // "No end date" is the default
        QVERIFY(form.problem().isEmpty());
        save->click();
        QCOMPARE(accepted.size(), 1);

        // An edit offers no chips: it already has its name and hours.
        ReservedTimeDialog edit(known, {known});
        for (QPushButton* b : edit.findChildren<QPushButton*>())
            QVERIFY(!b->property("reuseChip").toBool());
        QCOMPARE(edit.chosen().id, QStringLiteral("r1"));
        // D24: on a desktop it is a dialog with Cancel.
        QVERIFY(edit.findChild<QPushButton*>(QStringLiteral("reservedCancel")));
    }

    void theReservedSheetListsLinkedTasksAndReportsItsActions()
    {
        AppData data;
        const QDate mon(2026, 7, 6);
        const QString cat = data.addCategory("School", QColor("#2F7E6E"));
        const QString a   = data.addTask("Bring the badge", cat, QDate());
        const QString b   = data.addTask("Hand in the form", cat, QDate());
        ReservedTime work;
        work.title        = QStringLiteral("Work");
        work.startDate    = mon;
        work.startMinutes = 375;
        work.endMinutes   = 810;
        const QString rid = data.addReservedTime(work);
        QVERIFY(data.linkTaskToReserved(rid, mon, a));
        QVERIFY(data.linkTaskToReserved(rid, mon, b));

        ReservedSheet sheet(&data, rid, mon, 480);
        const auto boxFor = [&sheet](const QString& taskId) -> QCheckBox* {
            for (QCheckBox* box : sheet.findChildren<QCheckBox*>())
                // isVisibleTo, not isHidden: a rebuilt row is hidden as a
                // whole, and its checkbox was never hidden itself.
                if (box->isVisibleTo(&sheet)
                    && box->property("linkedTaskId").toString() == taskId)
                    return box;
            return nullptr;
        };
        QVERIFY(boxFor(a) && boxFor(b));
        auto* count =
            sheet.findChild<QLabel*>(QStringLiteral("reservedSheetCount"));
        QVERIFY(count->text().contains(QStringLiteral("0 of 2")));

        // The PERSON ticks a task here; the count follows.
        boxFor(a)->click();
        QVERIFY(data.taskById(a)->done);
        QVERIFY(count->text().contains(QStringLiteral("1 of 2")));

        // Unlink removes the pair, and the row with it.
        for (QPushButton* btn : sheet.findChildren<QPushButton*>())
            if (btn->isVisibleTo(&sheet)
                && btn->property("unlinkTaskId").toString() == b) {
                btn->click();
                break;
            }
        QCOMPARE(data.tasksLinkedTo(rid, mon).size(), 1);
        QVERIFY(!boxFor(b));

        // An over-full day says so (C27): 9h of open tasks in 7h 15m.
        const QString big = data.addTask("Inventory", cat, QDate());
        data.setTaskSize(big, 9 * 60, false);
        QVERIFY(data.linkTaskToReserved(rid, mon, big));
        QVERIFY2(count->text().contains(QStringLiteral("9h")),
                 qPrintable(count->text()));

        // Each action is a signal; the sheet decides nothing itself.
        QSignalSpy freed(&sheet, &ReservedSheet::freeDayRequested);
        for (QPushButton* btn : sheet.findChildren<QPushButton*>())
            if (btn->property("sheetAction").toString()
                == QStringLiteral("free"))
                btn->click();
        QCOMPARE(freed.size(), 1);
        QCOMPARE(data.reservedOn(mon).size(), 1); // nothing changed by itself
    }

    void thePlannerFreesADayOrDeletesWithAnUndoAndFindTimeLinks()
    {
        AppData data;
        TrackerService tracker(&data);
        const QDate mon(2026, 7, 6);
        const QString cat  = data.addCategory("School", QColor("#2F7E6E"));
        const QString task = data.addTask("Come in Monday", cat, QDate());
        ReservedTime work;
        work.title        = QStringLiteral("Work");
        work.startDate    = mon;
        work.startMinutes = 375;
        work.endMinutes   = 810;
        work.repeat       = Task::Repeat::Daily;
        const QString rid = data.addReservedTime(work);
        QVERIFY(data.linkTaskToReserved(rid, mon, task));

        PlannerPage page(&data, &tracker);
        struct Offer
        {
            QString    text;
            UndoAction onUndo;
        };
        Offer offered;
        int   offers = 0;
        QObject::connect(&page, &PlannerPage::undoBarRequested, &page,
                         [&](const QString& text, const UndoAction& onUndo) {
                             offered = {text, onUndo};
                             ++offers;
                         });

        // A tap on the shading opens the sheet, not the picker.
        QVERIFY(QMetaObject::invokeMethod(&page, "onReservedClicked",
                                          Q_ARG(QDate, mon),
                                          Q_ARG(QString, rid), Q_ARG(int, 480)));
        auto* sheet = page.findChild<ReservedSheet*>();
        QVERIFY(sheet);

        // Free this day: gone with its link, and offered back.
        emit sheet->freeDayRequested();
        QVERIFY(data.reservedOn(mon).isEmpty());
        QCOMPARE(data.reservedOn(mon.addDays(1)).size(), 1);
        QCOMPARE(offers, 1);
        QVERIFY(offered.text.contains(QStringLiteral("Work")));
        QVERIFY(bool(offered.onUndo));
        offered.onUndo();
        QCOMPARE(data.reservedOn(mon).size(), 1);
        QCOMPARE(data.tasksLinkedTo(rid, mon).size(), 1);

        // Delete: the whole rule, and the same way back.
        emit sheet->deleteRequested();
        QVERIFY(data.reservedTimes().isEmpty());
        QCOMPARE(offers, 2);
        offered.onUndo();
        QCOMPARE(data.reservedTimes().size(), 1);
        QCOMPARE(data.tasksLinkedTo(rid, mon).size(), 1);
        sheet->close();

        // "Find time" on a task, then a tap on the shading: linked to that
        // day, and placing is over (RT-8).
        const QString second = data.addTask("Hand in the form", cat, QDate());
        QVERIFY(QMetaObject::invokeMethod(&page, "onNbPlan",
                                          Q_ARG(QString, second)));
        QVERIFY(QMetaObject::invokeMethod(&page, "onReservedClicked",
                                          Q_ARG(QDate, mon.addDays(1)),
                                          Q_ARG(QString, rid), Q_ARG(int, 480)));
        QCOMPARE(data.tasksLinkedTo(rid, mon.addDays(1)).size(), 1);
        QCOMPARE(data.reservedDaysOf(second).size(), 1);
        QCOMPARE(data.events().size(), 0); // a link, never a block
    }

    void thePickerOffersReservedOnlyWhenAskedAndSaysWhenItIsInsideOne()
    {
        AppData data;
        const QDate mon(2026, 7, 6);
        ReservedTime work;
        work.title        = QStringLiteral("Work");
        work.startDate    = mon;
        work.startMinutes = 375;
        work.endMinutes   = 810;
        QVERIFY(!data.addReservedTime(work).isEmpty());

        const auto reservedButton = [](PickActivityDialog& pick) {
            QPushButton* found = nullptr;
            for (QPushButton* b : pick.findChildren<QPushButton*>())
                if (b->property("pickKind").toString()
                    == QStringLiteral("reserved"))
                    found = b;
            return found;
        };

        // Compare's picker: no switch.
        PickActivityDialog plain(&data, mon.addDays(5), 2);
        QVERIFY(reservedButton(plain));
        QVERIFY(reservedButton(plain)->isHidden()
                || reservedButton(plain)->parentWidget()->isHidden());

        // The planner's (C32): the switch changes the content IN PLACE.
        // Nothing is accepted, nothing closes, and the hours come along.
        PickActivityDialog pick(&data, mon.addDays(5), 2);
        pick.setOffersReserved(true);
        QVERIFY(!reservedButton(pick)->parentWidget()->isHidden());
        QSignalSpy accepted(&pick, &QDialog::accepted);
        auto* hours = pick.findChild<QTimeEdit*>(QStringLiteral("pickEndTime"));
        QVERIFY(hours);
        hours->setTime(QTime(11, 45));
        const int from = pick.chosenStartMinutes();
        reservedButton(pick)->click();
        QCOMPARE(accepted.size(), 0);
        QVERIFY(pick.onReservedSide());
        QVERIFY(reservedButton(pick)->isChecked());
        QCOMPARE(pick.chosenReserved().startMinutes, from);
        QCOMPARE(pick.chosenReserved().endMinutes, 11 * 60 + 45);
        QCOMPARE(pick.chosenReserved().startDate, mon.addDays(5));
        QVERIFY(pick.chosenReserved().id.isEmpty());

        // Save with no name: refused in the form, in the domain's words.
        QPushButton* save = nullptr;
        QPushButton* cancel = nullptr;
        for (QPushButton* b : pick.findChildren<QPushButton*>()) {
            if (b->property("pickSave").toBool())
                save = b;
            if (b->property("pickCancel").toBool())
                cancel = b;
        }
        QVERIFY(save);
        QVERIFY2(cancel, "the desktop pop-up lost its Cancel (D24)");
        save->click();
        QCOMPARE(accepted.size(), 0);
        auto* why = pick.findChild<QLabel*>(QStringLiteral("reservedWhy"));
        QVERIFY(why && !why->text().isEmpty());

        // Back to Block and over again: the hours still follow.
        pick.showSide(false);
        QVERIFY(!pick.onReservedSide());
        QCOMPARE(pick.chosenEndMinutes(), 11 * 60 + 45);
        pick.showSide(true);

        // With a name it is the answer, and the caller does the writing.
        pick.findChild<QLineEdit*>(QStringLiteral("reservedName"))
            ->setText(QStringLiteral("On call"));
        const int before = data.reservedTimes().size();
        save->click();
        QCOMPARE(accepted.size(), 1);
        QCOMPARE(pick.chosenKind(), PickActivityDialog::Kind::Reserved);
        QCOMPARE(pick.chosenReserved().title, QStringLiteral("On call"));
        QCOMPARE(data.reservedTimes().size(), before);

        // Opened on reserved hours (Plan a block here): one line says so.
        PickActivityDialog inside(&data, mon, 6); // 09:00 on a work day
        auto* line =
            inside.findChild<QLabel*>(QStringLiteral("pickReservedLine"));
        QVERIFY(line);
        QVERIFY2(line->text().contains(QStringLiteral("Inside Work")),
                 qPrintable(line->text()));
    }
};

QTEST_MAIN(TestUi)
#include "test_ui.moc"
