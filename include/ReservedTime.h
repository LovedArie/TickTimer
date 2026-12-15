#pragma once
// ---------------------------------------------------------------------------
// ReservedTime — hours that are spoken for. "Work, Monday to Friday, 06:15 to
// 13:30." (design-addendum-reserved-time.md, RT-1 to RT-8.)
//
// WHAT IT IS NOT: an Event. It is not a plan, it is never tracked, and it
// owns no Segments. The addendum counted who reads events to decide this
// (RT-1): missed::judge, Stats, the tracker, the alarms, the check-in and the
// three-column cap must NOT see a shift, and only the free-time askers must.
// As a kind of Event, each of the first six would have been wrong until
// someone remembered an `if`. As its own collection they are right with no
// edit, and the few readers that want it ask for it by name.
//
// WHAT IT KEEPS OUT (RT-3, the owner's ruling of 2026-12-14): the APP. The
// "+" hint, free runs, reschedule offers, free minutes and the assistant's
// proposals never use reserved time. The PERSON's hand is let through: a
// block may be planned, dragged or typed into these hours.
//
//   >> Nothing may assume a reserved span is empty. <<
//
// That is not a hope, it is a fact about the data: a sync merge works row by
// row across two collections, and hours can be reserved over blocks that
// were already there.
//
// WHY NOTHING IS MATERIALISED (RT-2), when Schedule.h chose the opposite.
// That header gives two reasons for making real Events: every reader would
// need a second code path, and a ghost block cannot be tracked. Both reverse
// here - few readers want the answer, and reserved time is never tracked. So
// one pure function answers per day (reserved::on), and an edited rule is
// right at the next paint with nothing to regenerate.
//
// Pure and header-only, like Recurrence.h and DayLayout.h: test_domain links
// no widgets, so every judgement here is pinned by microsecond tests.
// ---------------------------------------------------------------------------

#include "DayLayout.h"  // daylay::mergeSpans - one definition of "busy"
#include "Recurrence.h" // recur::occurrences - ONE walk, reused
#include "Schedule.h"

#include <QDate>
#include <QList>
#include <QObject> // QObject::tr - the sentences live with the rule
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>

// One task linked to ONE DAY of a reserved time (RT-8). "Come in Saturday"
// belongs to Saturday's shift, not to the rule.
struct ReservedLink
{
    QDate   date;
    QString taskId;
};

struct ReservedTime
{
    QString id;
    QString title; // "Work". Required: it is the only identity this has.

    // WHEN, in the Schedule vocabulary on purpose - same fields, same
    // meanings, so recur::occurrences can walk it (see rule() below).
    QDate startDate;
    QDate endDate;            // invalid = open-ended
    int   startMinutes = 0;   // minutes after midnight, any minute
    int   endMinutes   = 0;   // exclusive; 1440 == midnight
    Task::Repeat repeat = Task::Repeat::None; // None = one dated day
    QList<int>   weekdays;    // weekly only; 1 = Monday .. 7 = Sunday
    QStringList  skipDates;   // ISO dates freed by hand: "a day off"

    // Tasks linked to single days (RT-8). Stored HERE and nowhere else: one
    // record per link, so nothing can disagree. "Which shift is this task
    // linked to?" is a scan, the same call Event::movedToIds makes.
    //
    // A pair is only as true as its date: readers ask reserved::occursOn
    // first and never trust a pair alone, so a rule edited away from a date
    // simply stops covering the task. Nothing has to be pruned.
    QVector<ReservedLink> taskLinks;

    // The when-fields as a Schedule VALUE, so the one recurrence walk in the
    // codebase serves this too. An adapter, not an identity: this is not a
    // Schedule and makes no Events ("a Schedule's occurrences ARE Events").
    // Rejected instead: splitting Schedule into a shared When struct, which
    // would rename every `s.startDate` in the app to change no behaviour.
    Schedule rule() const
    {
        Schedule s;
        s.title        = title;
        s.startDate    = startDate;
        s.endDate      = endDate;
        s.startMinutes = startMinutes;
        s.endMinutes   = endMinutes;
        s.repeat       = repeat;
        s.weekdays     = weekdays;
        s.skipDates    = skipDates;
        return s;
    }
};

namespace reserved
{

// One reserved time's presence on one day.
struct Span
{
    QString reservedId;
    QString title;
    int     startMinutes = 0;
    int     endMinutes   = 0;
};

// "HH:mm", 24-hour, and 1440 reads "24:00". Its own tiny formatter rather
// than Widgets.h::timeLabel: this header is domain, and the sentences below
// must read the same in a toast, a dialog and a test.
inline QString clock(int minutes)
{
    return QStringLiteral("%1:%2")
        .arg(minutes / 60, 2, 10, QLatin1Char('0'))
        .arg(minutes % 60, 2, 10, QLatin1Char('0'));
}

// Does this rule put hours on `date`? The first date, the until date, the
// weekdays and the freed days are all recur::occurrences' business.
inline bool occursOn(const ReservedTime& r, QDate date)
{
    return !recur::occurrences(r.rule(), date, date).isEmpty();
}

// "What, if anything, is wrong with this?" - empty when it is fine. The
// SAME judgement a Schedule gets (first date, order, the 15-minute floor,
// the day's bounds, days that never come round, a name), because a reserved
// time IS a rule about a stretch of a day.
inline QString problemWith(const ReservedTime& r)
{
    return recur::problemWith(r.rule());
}

// Every reserved time present on `date`, earliest first. One entry per rule:
// two rules that overlap are two entries (the shading draws both names);
// spansOn() below is the merged answer for arithmetic.
inline QVector<Span> on(const QVector<ReservedTime>& all, QDate date)
{
    QVector<Span> out;
    for (const ReservedTime& r : all) {
        if (r.endMinutes <= r.startMinutes || !occursOn(r, date))
            continue; // a malformed row from a file reserves nothing
        out.append(Span{r.id, r.title, r.startMinutes, r.endMinutes});
    }
    std::sort(out.begin(), out.end(), [](const Span& a, const Span& b) {
        if (a.startMinutes != b.startMinutes)
            return a.startMinutes < b.startMinutes;
        return a.reservedId < b.reservedId; // stable across devices
    });
    return out;
}

// The day's reserved minutes as merged [start, end) ranges - what the three
// free-time readers add to their busy lists (RT-4).
inline QVector<QPair<int, int>> spansOn(const QVector<ReservedTime>& all,
                                        QDate date)
{
    QVector<QPair<int, int>> spans;
    for (const Span& s : on(all, date))
        spans.append({s.startMinutes, s.endMinutes});
    return daylay::mergeSpans(std::move(spans));
}

// The first reserved time on `date` that [startMin, endMin) touches, or an
// empty Span (reservedId empty). The question behind the one-line notice,
// the tap test and the assistant's apply() check.
inline Span touching(const QVector<ReservedTime>& all, QDate date,
                     int startMin, int endMin)
{
    for (const Span& s : on(all, date))
        if (startMin < s.endMinutes && endMin > s.startMinutes)
            return s;
    return {};
}

// The NOTICE the person sees when their own block lands in reserved time
// (UI_SPEC C28). It informs; nothing is refused.
inline QString noticeFor(const Span& s)
{
    if (s.reservedId.isEmpty())
        return {};
    return QObject::tr("Inside %1, %2 to %3")
        .arg(s.title, clock(s.startMinutes), clock(s.endMinutes));
}

// The REFUSAL the app's own suggestions get (RT-3, RT-7): the assistant's
// apply() quotes it. Never said to the person's hand.
inline QString refusalFor(const Span& s)
{
    if (s.reservedId.isEmpty())
        return {};
    return QObject::tr("%1 to %2 is reserved for %3.")
        .arg(clock(s.startMinutes), clock(s.endMinutes), s.title);
}

// One line for a list row: "Weekly  ·  Mon, Tue  ·  06:15-13:30". The
// Schedule's own sentence, so the two kinds of rule read alike.
inline QString summary(const ReservedTime& r)
{
    return recur::summaryLines(r.rule()).value(0);
}

// Is this pair still true? A link counts only while its rule still puts
// hours on its date (RT-8, "never trust the pair alone").
inline bool linkHolds(const ReservedTime& r, const ReservedLink& l)
{
    return l.date.isValid() && !l.taskId.isEmpty() && occursOn(r, l.date);
}

} // namespace reserved
