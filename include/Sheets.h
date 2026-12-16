#pragma once
// ---------------------------------------------------------------------------
// Sheets.h - small bottom sheets that ask one thing (UI_SPEC section 10).
//
// Each function builds a dialog, opens it with open() (never exec(), UX-3)
// and returns at once. The answer arrives later, through the callback. The
// dialog deletes itself when it closes.
//
// WHAT THE CALLBACK MAY CAPTURE. It runs long after the caller has
// returned, so it must own what it uses: copy values into it, and guard a
// pointer to a widget that may be gone by then. Passing `owner` covers the
// common case: the sheet is a child of `owner`, so when `owner` is
// destroyed the sheet and the callback are destroyed with it, and a
// callback that only touches `owner` cannot run too late.
// ---------------------------------------------------------------------------

#include <QDate>
#include <QString>
#include <QVector>

#include <functional>

class QDialog;
class QWidget;

namespace sheets
{
// One line of text and one button. `answered` gets the text, trimmed, when
// the button or Enter is pressed. Closing the sheet any other way calls
// nothing. Returns the sheet, already open, so a test can reach it.
QDialog* askText(QWidget* owner, const QString& title,
                 const QString& placeholder, const QString& initial,
                 const QString& buttonText,
                 const std::function<void(const QString&)>& answered);

// One thing a person can choose in a sheet: the words on it, what to do
// when it is chosen, and whether it destroys something (drawn red).
struct Action {
    QString               text;
    std::function<void()> run;
    bool                  destructive = false;
};

// C57 - how long a question ignores its answers after it opens. Without it,
// a second quick tap on whatever opened the question could answer it.
constexpr int kDeafMs = 600;

// C56 - a menu. The page dims; the sheet shows `title`, one row per action
// and Cancel. Choosing a row closes the sheet and then runs it. Cancel, a
// tap on the dimmed page and Back run nothing.
QDialog* showActions(QWidget* owner, const QString& title,
                     const QVector<Action>& actions);

// C57 - a question. One sentence; `safeText` is the full-width button and
// only closes the sheet; `others` are quiet buttons above it. Closing the
// sheet any other way runs nothing, which is the safe answer too.
QDialog* ask(QWidget* owner, const QString& sentence, const QString& safeText,
             const QVector<Action>& others);

// C58 - a date. The month, opened on `initial` (today when that is not a
// date), and one full-width button. `picked` gets the chosen date. With
// `offersNoDate`, a quiet "No date" gives it a date that is not valid.
// Nothing before `earliest` can be chosen, when that is a date.
QDialog* pickDate(QWidget* owner, const QString& title, const QDate& initial,
                  const QString& buttonText, bool offersNoDate,
                  const std::function<void(const QDate&)>& picked,
                  const QDate& earliest = QDate());
} // namespace sheets
