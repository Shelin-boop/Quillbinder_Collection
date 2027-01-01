#pragma once
// The calendar of a story (0.116.0, the story timeline): the days of the story counted from one ("Day 2"), real dates, or a calendar of the
// writer's own with its own months, weekdays, and length of the day. A date is kept as the writer gave it (year, month, day), never as a count
// of days: when a month of an own calendar gets another length, the third of a month stays the third of that month.
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace story {

// When a scene happens. `minute`: the time of the day, -1 = none; `part`: a part of the day in place of a time ("morning" ...), "" = none.
struct When {
    bool set = false;
    int year = 0, month = 0, day = 0; // (days of the story: only `day`; day 0 is the day before day 1)
    int minute = -1;
    QString part;
    bool operator==(const When &o) const
    {
        return set == o.set && (!set || (year == o.year && month == o.month && day == o.day && minute == o.minute && part == o.part));
    }
    bool operator!=(const When &o) const { return !(*this == o); }
    QJsonObject toJson() const;
    static When fromJson(const QJsonObject &o);
};

// A part of the day: its key in the files, its name, and where it lies in a day of 24 hours (a longer or shorter day stretches it)
struct DayPart {
    const char *key;
    QString name;
    int from, to; // hours
};
const QList<DayPart> &dayParts();
QString partName(const QString &key);

struct Calendar {
    enum Kind { Days, Real, Own };
    struct Month {
        QString name;
        int days = 30;
        bool operator==(const Month &o) const { return name == o.name && days == o.days; }
    };
    Kind kind = Days;
    // Own:
    QList<Month> months;
    QStringList weekdays;  // may be empty
    int firstWeekday = 0;  // the weekday of the first day of year 1
    int hours = 24;        // of a day
    QString era;           // written after the year
    int leapEvery = 0;     // 0: never; n: in every year that can be divided by n, one month has one day more
    int leapMonth = 1;
    bool operator==(const Calendar &o) const;
    bool operator!=(const Calendar &o) const { return !(*this == o); }

    static Calendar ownStandard(); // twelve months of 30 days, to start with
    QJsonObject toJson() const;
    static Calendar fromJson(const QJsonObject &o);

    bool hasMonths() const { return kind != Days; }
    int monthCount() const;
    QString monthName(int month, bool brief = false) const; // 1 ...
    int daysInMonth(int year, int month) const;
    int minutesOfDay() const { return (kind == Own ? hours : 24) * 60; }
    // the day as a number, for the order and the distances; a day that the month does not have counts as its last one
    qint64 toDay(const When &w) const;
    void fromDay(qint64 day, When *w) const; // sets year, month, day
    int weekday(qint64 day) const; // 0 ..., -1 = the calendar has none
    QString weekdayName(int weekday) const;
    // "Day 2", "4 Mar 1923", "3 Frostmoon 412"; `full`: with the weekday and the era
    QString dateText(const When &w, bool full = false) const;
    // "14:30", "Evening", or ""
    QString timeText(const When &w) const;
    // reads what was typed as a time: "14:30", "9", "1430", or the name of a part of the day; false when it is none
    bool readTime(const QString &text, When *w) const;
    // a distance in words: "3 days", "2 weeks", "10 years"
    QString gapText(qint64 days) const;
    // the span of a part of the day in minutes of this calendar's day
    void partSpan(const QString &key, int *from, int *to) const;
};

} // namespace story
} // namespace qb
