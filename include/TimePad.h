#pragma once
// ---------------------------------------------------------------------------
// TimePad.h — "which time do these digits mean?" (UI_SPEC.md section 9, C38)
//
// The number pad in the plan pop-up is twelve buttons. Its one real
// judgement is here, as pure functions: text in, a number out, no widget.
// A table of tests pins it (tests/test_domain.cpp), and the pad itself is
// left with nothing to get wrong but its layout.
//
// THE RULE. Up to four digits, read as HH MM from the left; what has not
// been typed yet counts as zero, so the tile can show a time after every
// key:   "0" -> 00:00   "06" -> 06:00   "061" -> 06:10   "0615" -> 06:15
//
// Two shortcuts, because nobody thinks "zero seven":
//   - a first digit of 3 to 9 is the whole hour:   "7", "73", "730" -> 07:30
//   - so is a 2 followed by 4 to 9:                "25"  -> 02:50
// Neither can be confused with a two-digit hour: no hour starts with 3 to
// 9, and none is 24 to 29.
//
// It answers in MINUTES AFTER MIDNIGHT, the domain's unit. Whether 00:00
// means the start of the day or the end of it is not decided here: that is
// TimeRangeEdit's rule, by which tile the time is typed in.
//
// No Qt Widgets, so it can be tested in the suites that link without them.
// ---------------------------------------------------------------------------

#include <QString>

#include <optional>

namespace timepad
{
// The digits as four places, HHMM, or fewer while they are being typed.
// "730" becomes "0730": the shortcut is applied here and nowhere else.
inline QString normalised(const QString& digits)
{
    if (digits.isEmpty())
        return digits;
    const bool hourIsOneDigit =
        digits[0] >= QLatin1Char('3')
        || (digits.size() >= 2 && digits[0] == QLatin1Char('2')
            && digits[1] >= QLatin1Char('4'));
    return hourIsOneDigit ? QLatin1Char('0') + digits : digits;
}

// The time these digits mean, or nothing when they cannot be a time.
//
// std::optional<int> is a box that holds either an int or nothing. It is
// the honest return type for "there may be no answer": a plain int would
// need a magic value such as -1, and every caller would have to remember
// to check for it. Here the caller writes `if (minutes)` and `*minutes`.
inline std::optional<int> minutesFor(const QString& digits)
{
    const QString n = normalised(digits);
    if (n.isEmpty() || n.size() > 4)
        return std::nullopt;
    for (const QChar c : n)
        if (c < QLatin1Char('0') || c > QLatin1Char('9'))
            return std::nullopt;

    const QString full = n.leftJustified(4, QLatin1Char('0'));
    const int hour   = full.left(2).toInt();
    const int minute = full.mid(2).toInt();
    if (hour > 23 || minute > 59)
        return std::nullopt;
    return hour * 60 + minute;
}

// Nothing more can be typed: all four places are filled.
inline bool complete(const QString& digits)
{
    return normalised(digits).size() >= 4;
}

// May `digit` follow what has been typed? The pad ignores a key that
// cannot lead to a time, so the tile never shows 27:80.
inline bool accepts(const QString& digits, int digit)
{
    if (digit < 0 || digit > 9 || complete(digits))
        return false;
    return minutesFor(digits + QString::number(digit)).has_value();
}
} // namespace timepad
