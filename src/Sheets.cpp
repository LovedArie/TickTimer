#include "Sheets.h"

#include "Theme.h"
#include "Widgets.h"
#include "ResponsiveWatcher.h"

#include <QCalendarWidget>
#include <QDialog>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

// C52: one line. What the sheet is about, and the close mark.
QHBoxLayout* headerLine(QDialog* sheet, const QString& text)
{
    auto* header = new QHBoxLayout;
    auto* name = new QLabel(text, sheet);
    name->setObjectName("h2");
    name->setWordWrap(true);
    auto* close = new QPushButton(QString(QChar(0x00D7)), sheet);
    close->setFixedSize(32, 32);
    close->setCursor(Qt::PointingHandCursor);
    QObject::connect(close, &QPushButton::clicked, sheet, &QDialog::reject);
    header->addWidget(name, 1);
    header->addWidget(close, 0, Qt::AlignTop);
    return header;
}

// A quiet button for an Action: red when it destroys something.
QPushButton* quietFor(const sheets::Action& action, QWidget* parent)
{
    auto* button = new QPushButton(action.text, parent);
    button->setCursor(Qt::PointingHandCursor);
    // Colour only: a style sheet that sets no box leaves the minimum
    // height below in force (the trap BlockSheet.cpp records).
    if (action.destructive)
        button->setStyleSheet(
            QStringLiteral("color:%1;").arg(theme::danger().name()));
    if (shell::onPhone())
        button->setMinimumHeight(48);
    return button;
}

// The action sheet's window (C56). On a phone it is as large as the screen:
// the upper part is the dimmed page and the sheet is a panel at the bottom.
//
// WHY ONE WINDOW AND NOT A SHEET PLUS A DIM LAYER. The sheet is modal, and
// a modal window takes every press away from the windows behind it. A dim
// layer that belonged to the page could be seen and never tapped. Making
// the dimmed area part of this window is what lets a tap there arrive
// here, as an ordinary press.
//
// No Q_OBJECT: it declares no signal, slot or property, so moc has nothing
// to generate for it and it can live in this .cpp file alone.
class ActionSheet : public QDialog
{
public:
    explicit ActionSheet(QWidget* owner)
        : QDialog(owner), m_dims(shell::onPhone())
    {
        if (m_dims) {
            // Unpainted pixels must show the page: the same attribute a
            // bottom sheet uses for its rounded corners.
            setWindowFlag(Qt::FramelessWindowHint);
            setAttribute(Qt::WA_TranslucentBackground);
        }
    }
    QWidget* panel = nullptr; // set by showActions(); a child, so owned

protected:
    void paintEvent(QPaintEvent* event) override
    {
        if (!m_dims) {
            QDialog::paintEvent(event);
            return;
        }
        QPainter p(this);
        p.fillRect(rect(), theme::shade()); // C75: every pop-up's shade
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        // A press no child took. Outside the panel it is the dimmed page.
        if (m_dims && panel && !panel->geometry().contains(event->pos())) {
            reject();
            return;
        }
        QDialog::mousePressEvent(event);
    }

private:
    const bool m_dims;
};

} // namespace

QDialog* sheets::askText(QWidget* owner, const QString& title,
                         const QString& placeholder, const QString& initial,
                         const QString& buttonText,
                         const std::function<void(const QString&)>& answered)
{
    const bool phone = shell::onPhone();
    auto* sheet = new QDialog(owner);
    sheet->setObjectName(QStringLiteral("askTextSheet"));
    sheet->setAttribute(Qt::WA_DeleteOnClose);
    sheet->setWindowTitle(title);
    makeBottomSheet(sheet); // C33; nothing on a desktop

    auto* layout = new QVBoxLayout(sheet);
    layout->setContentsMargins(16, phone ? 18 : 14, 16, 14); // C53
    layout->setSpacing(12);

    // C52: one line. What it is about, and the close mark.
    auto* header = new QHBoxLayout;
    auto* name = new QLabel(title, sheet);
    name->setObjectName("h2");
    name->setWordWrap(true);
    auto* close = new QPushButton(QString(QChar(0x00D7)), sheet);
    close->setFixedSize(32, 32);
    close->setCursor(Qt::PointingHandCursor);
    QObject::connect(close, &QPushButton::clicked, sheet, &QDialog::reject);
    header->addWidget(name, 1);
    header->addWidget(close, 0, Qt::AlignTop);
    layout->addLayout(header);

    auto* field = new QLineEdit(initial, sheet);
    field->setObjectName(QStringLiteral("askTextField"));
    field->setPlaceholderText(placeholder);
    field->setClearButtonEnabled(true);
    if (phone)
        field->setMinimumHeight(48);
    layout->addWidget(field);

    // C54: one full-width button.
    auto* save = new QPushButton(buttonText, sheet);
    save->setObjectName(QStringLiteral("primary"));
    save->setProperty("askTextSave", true);
    save->setCursor(Qt::PointingHandCursor);
    if (phone)
        save->setMinimumHeight(48);
    layout->addWidget(save);

    // `answered` is COPIED into the lambda: the reference this function was
    // given dies when it returns, and the click comes later. The lambda is
    // stored in the connection, which belongs to the sheet.
    const auto answer = [sheet, field, answered]() {
        const QString text = field->text().trimmed();
        sheet->accept(); // first: the answer may open the next surface
        if (answered)
            answered(text);
    };
    QObject::connect(save, &QPushButton::clicked, sheet, answer);
    QObject::connect(field, &QLineEdit::returnPressed, sheet, answer);

    // This sheet exists to be typed into, so the field takes the focus and
    // the keyboard comes with it. (C47 is about sheets that hold more than
    // a text field.)
    field->setFocus();
    field->selectAll();
    responsive::openAfterKeyboard(sheet);
    return sheet;
}

QDialog* sheets::showActions(QWidget* owner, const QString& title,
                             const QVector<Action>& actions)
{
    const bool phone = shell::onPhone();
    auto* sheet = new ActionSheet(owner);
    sheet->setObjectName(QStringLiteral("actionSheet"));
    sheet->setAttribute(Qt::WA_DeleteOnClose);
    sheet->setWindowTitle(title);
    // No compactFit: the phone's fitter gives such a dialog the whole
    // screen, which is what the dimmed area needs.

    auto* outer = new QVBoxLayout(sheet);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    if (phone)
        outer->addStretch(1); // the dimmed page, above the panel

    auto* panel = new QWidget(sheet);
    panel->setObjectName(QStringLiteral("actionSheetPanel"));
    if (phone) // the rounded background and the handle, as on every sheet
        panel->installEventFilter(new BottomSheetPainter(panel));
    sheet->panel = panel;
    outer->addWidget(panel);

    auto* column = new QVBoxLayout(panel);
    column->setContentsMargins(16, phone ? 18 : 14, 16, 14); // C53
    column->setSpacing(8);

    auto* name = new QLabel(title, panel);
    name->setObjectName("h2");
    name->setWordWrap(true);
    column->addWidget(name);
    column->addSpacing(4);

    for (int i = 0; i < actions.size(); ++i) {
        const Action& action = actions.at(i);
        auto* row = new QPushButton(action.text, panel);
        row->setProperty("sheetAction", i);
        row->setCursor(Qt::PointingHandCursor);
        // 56 high (C56). In the style sheet, because a sheet that draws a
        // box decides the minimum height itself.
        row->setStyleSheet(QStringLiteral(
            "QPushButton { background:#FFFFFF; border:1px solid %1;"
            "  border-radius:10px; color:%2; text-align:left;"
            "  padding:0px 14px; min-height:54px; }")
            .arg(theme::line().name(),
                 (action.destructive ? theme::danger() : theme::ink()).name()));
        // The Action is copied into the lambda: `actions` belongs to the
        // caller and is gone long before a row is tapped.
        QObject::connect(row, &QPushButton::clicked, sheet, [sheet, action]() {
            sheet->accept(); // first: the action may open the next surface
            if (action.run)
                action.run();
        });
        column->addWidget(row);
    }

    column->addSpacing(4);
    auto* cancel = new QPushButton(QObject::tr("Cancel"), panel);
    cancel->setProperty("sheetCancel", true);
    cancel->setCursor(Qt::PointingHandCursor);
    if (phone)
        cancel->setMinimumHeight(48);
    QObject::connect(cancel, &QPushButton::clicked, sheet, &QDialog::reject);
    column->addWidget(cancel);

    responsive::openAfterKeyboard(sheet);
    return sheet;
}

QDialog* sheets::ask(QWidget* owner, const QString& sentence,
                     const QString& safeText, const QVector<Action>& others)
{
    const bool phone = shell::onPhone();
    auto* sheet = new QDialog(owner);
    sheet->setObjectName(QStringLiteral("messageSheet"));
    sheet->setAttribute(Qt::WA_DeleteOnClose);
    sheet->setWindowTitle(sentence);
    makeBottomSheet(sheet); // C33; nothing on a desktop

    auto* layout = new QVBoxLayout(sheet);
    layout->setContentsMargins(16, phone ? 18 : 14, 16, 14); // C53
    layout->setSpacing(12);
    layout->addLayout(headerLine(sheet, sentence));

    // C57: deaf at first. The tap that opened this question may be followed
    // by a second one in the same place, and an answer can be in that place
    // (measured on the Galaxy: the menu's Delete and this sheet's Delete
    // overlap). A QElapsedTimer is a small value, the moment it was started;
    // each lambda keeps its own copy, so nothing here has to outlive this
    // function.
    QElapsedTimer opened;
    opened.start();
    const auto tooSoon = [opened]() { return opened.elapsed() < kDeafMs; };

    // C57: the other answers, quiet, in one row above the safe one.
    if (!others.isEmpty()) {
        auto* row = new QHBoxLayout;
        row->setSpacing(8);
        for (int i = 0; i < others.size(); ++i) {
            const Action action = others.at(i);
            QPushButton* button = quietFor(action, sheet);
            button->setProperty("sheetAnswer", i);
            QObject::connect(button, &QPushButton::clicked, sheet,
                             [sheet, action, tooSoon]() {
                                 if (tooSoon())
                                     return;
                                 sheet->accept();
                                 if (action.run)
                                     action.run();
                             });
            row->addWidget(button, 1);
        }
        layout->addLayout(row);
    }

    auto* safe = new QPushButton(safeText, sheet);
    safe->setObjectName(QStringLiteral("primary"));
    safe->setProperty("sheetSafe", true);
    safe->setCursor(Qt::PointingHandCursor);
    safe->setDefault(true); // Enter never destroys
    if (phone)
        safe->setMinimumHeight(48);
    QObject::connect(safe, &QPushButton::clicked, sheet, [sheet, tooSoon]() {
        if (!tooSoon())
            sheet->reject();
    });
    layout->addWidget(safe);

    responsive::openAfterKeyboard(sheet);
    return sheet;
}

QDialog* sheets::pickDate(QWidget* owner, const QString& title,
                          const QDate& initial, const QString& buttonText,
                          bool offersNoDate,
                          const std::function<void(const QDate&)>& picked,
                          const QDate& earliest)
{
    const bool phone = shell::onPhone();
    auto* sheet = new QDialog(owner);
    sheet->setObjectName(QStringLiteral("calendarSheet"));
    sheet->setAttribute(Qt::WA_DeleteOnClose);
    sheet->setWindowTitle(title);
    makeBottomSheet(sheet);

    auto* layout = new QVBoxLayout(sheet);
    layout->setContentsMargins(16, phone ? 18 : 14, 16, 14);
    layout->setSpacing(12);
    layout->addLayout(headerLine(sheet, title));

    auto* calendar = new QCalendarWidget(sheet);
    calendar->setObjectName(QStringLiteral("sheetCalendar"));
    calendar->setGridVisible(false);
    calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    if (earliest.isValid())
        calendar->setMinimumDate(earliest);
    calendar->setSelectedDate(initial.isValid() ? initial
                                                : QDate::currentDate());
    // The stock month packs its days into rows about 24 high. Given room,
    // it shares the height among its six weeks: about 44 each.
    if (phone)
        calendar->setMinimumHeight(320);
    layout->addWidget(calendar);

    const auto answer = [sheet, picked](const QDate& date) {
        sheet->accept();
        if (picked)
            picked(date);
    };

    if (offersNoDate) {
        QPushButton* none =
            quietFor(Action{QObject::tr("No date"), {}, false}, sheet);
        none->setProperty("sheetNoDate", true);
        // QDate() is "not a date": isValid() is false on it.
        QObject::connect(none, &QPushButton::clicked, sheet,
                         [answer]() { answer(QDate()); });
        layout->addWidget(none);
    }

    auto* pick = new QPushButton(buttonText, sheet);
    pick->setObjectName(QStringLiteral("primary"));
    pick->setProperty("sheetPick", true);
    pick->setCursor(Qt::PointingHandCursor);
    if (phone)
        pick->setMinimumHeight(48);
    QObject::connect(pick, &QPushButton::clicked, sheet, [answer, calendar]() {
        answer(calendar->selectedDate());
    });
    layout->addWidget(pick);

    responsive::openAfterKeyboard(sheet);
    return sheet;
}
