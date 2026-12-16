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

#include <QString>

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
} // namespace sheets
