#include "Sheets.h"

#include "Theme.h"
#include "Widgets.h"

#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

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
    sheet->open();
    return sheet;
}
