#include "core/StoryCalendar.h"

#include <QCoreApplication>
#include <QDate>
#include <QJsonArray>
#include <QLocale>
#include <QRegularExpression>

namespace qb {
namespace story {

namespace {

struct S {
    Q_DECLARE_TR_FUNCTIONS(Story)
};

qint64 floorDiv(qint64 a, qint64 b)
{
    const qint64 q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

// the years before `year` (from year 0 on, or counted down from it) that have one day more
qint64 leapsBefore(qint64 year, int every)
{
    if (every <= 0)
        return 0;
    return year >= 0 ? (year + every - 1) / every : -((-year) / every);
}

int toInt(const QJsonValue &v, int min, int max, int def)
{
    const double d = v.toDouble(def);
    return d >= min && d <= max ? int(d) : def;
}

} // namespace

QJsonObject When::toJson() const
{
    QJsonObject o;
    if (!set)
        return o;
    if (year || month) {
        o.insert(QStringLiteral("year"), year);
        o.insert(QStringLiteral("month"), month);
    }
    o.insert(QStringLiteral("day"), day);
    if (minute >= 0)
        o.insert(QStringLiteral("minute"), minute);
    else if (!part.isEmpty())
        o.insert(QStringLiteral("part"), part);
    return o;
}

When When::fromJson(const QJsonObject &o)
{
    When w;
    w.set = o.contains(QStringLiteral("day"));
    if (!w.set)
        return w;
    w.year = toInt(o.value(QStringLiteral("year")), -999999, 999999, 0);
    w.month = toInt(o.value(QStringLiteral("month")), 0, 999, 0);
    w.day = toInt(o.value(QStringLiteral("day")), -9999999, 9999999, 1);
    w.minute = toInt(o.value(QStringLiteral("minute")), 0, 100 * 60, -1);
    if (w.minute < 0)
        w.part = o.value(QStringLiteral("part")).toString();
    return w;
}

const QList<DayPart> &dayParts()
{
    // (made anew when the language changes: only the names are words)
    static QList<DayPart> parts;
    static QString language;
    const QString now = S::tr("Morning");
    if (parts.isEmpty() || language != now) {
        language = now;
        parts = {{"early", S::tr("Before dawn"), 3, 6},      {"morning", now, 6, 11},
                 {"noon", S::tr("Noon"), 11, 14},            {"afternoon", S::tr("Afternoon"), 14, 18},
                 {"evening", S::tr("Evening"), 18, 22},      {"night", S::tr("Night"), 22, 27}};
    }
    return parts;
}

QString partName(const QString &key)
{
    for (const DayPart &p : dayParts())
        if (key == QLatin1String(p.key))
            return p.name;
    return QString();
}

bool Calendar::operator==(const Calendar &o) const
{
    return kind == o.kind && months == o.months && weekdays == o.weekdays && firstWeekday == o.firstWeekday && hours == o.hours && era == o.era
        && leapEvery == o.leapEvery && leapMonth == o.leapMonth;
}

Calendar Calendar::ownStandard()
{
    Calendar c;
    c.kind = Own;
    for (int i = 1; i <= 12; ++i)
        c.months << Month{S::tr("Month %1").arg(i), 30};
    return c;
}

QJsonObject Calendar::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("format"), 1);
    o.insert(QStringLiteral("kind"), kind == Days ? QStringLiteral("days") : kind == Real ? QStringLiteral("real") : QStringLiteral("own"));
    // (an own calendar stays in the file while another one is used: coming back to it brings its months again)
    if (!months.isEmpty()) {
        QJsonArray ms;
        for (const Month &m : months)
            ms.append(QJsonObject{{QStringLiteral("name"), m.name}, {QStringLiteral("days"), m.days}});
        o.insert(QStringLiteral("months"), ms);
        o.insert(QStringLiteral("weekdays"), QJsonArray::fromStringList(weekdays));
        o.insert(QStringLiteral("firstWeekday"), firstWeekday);
        o.insert(QStringLiteral("hours"), hours);
        o.insert(QStringLiteral("era"), era);
        o.insert(QStringLiteral("leapEvery"), leapEvery);
        o.insert(QStringLiteral("leapMonth"), leapMonth);
    }
    return o;
}

Calendar Calendar::fromJson(const QJsonObject &o)
{
    Calendar c;
    const QString kind = o.value(QStringLiteral("kind")).toString();
    c.kind = kind == QLatin1String("real") ? Real : kind == QLatin1String("own") ? Own : Days;
    for (const QJsonValue &v : o.value(QStringLiteral("months")).toArray()) {
        const QJsonObject m = v.toObject();
        if (c.months.size() < 99)
            c.months << Month{m.value(QStringLiteral("name")).toString(), toInt(m.value(QStringLiteral("days")), 1, 999, 30)};
    }
    for (const QJsonValue &v : o.value(QStringLiteral("weekdays")).toArray())
        if (!v.toString().isEmpty() && c.weekdays.size() < 99)
            c.weekdays << v.toString();
    c.firstWeekday = toInt(o.value(QStringLiteral("firstWeekday")), 0, 98, 0);
    c.hours = toInt(o.value(QStringLiteral("hours")), 1, 99, 24);
    c.era = o.value(QStringLiteral("era")).toString();
    c.leapEvery = toInt(o.value(QStringLiteral("leapEvery")), 0, 9999, 0);
    c.leapMonth = toInt(o.value(QStringLiteral("leapMonth")), 1, 99, 1);
    if (c.kind == Own && c.months.isEmpty())
        c.months = ownStandard().months;
    return c;
}

int Calendar::monthCount() const { return kind == Real ? 12 : kind == Own ? int(months.size()) : 0; }

QString Calendar::monthName(int month, bool brief) const
{
    if (month < 1 || month > monthCount())
        return QString();
    if (kind == Own)
        return months.at(month - 1).name;
    return QLocale().standaloneMonthName(month, brief ? QLocale::ShortFormat : QLocale::LongFormat);
}

int Calendar::daysInMonth(int year, int month) const
{
    if (kind == Real)
        return month >= 1 && month <= 12 ? QDate(year == 0 ? -1 : year, month, 1).daysInMonth() : 31;
    if (kind != Own || months.isEmpty())
        return 0;
    const int m = qBound(1, month, int(months.size()));
    const bool longer = leapEvery > 0 && m == qMin(leapMonth, int(months.size())) && year % leapEvery == 0;
    return months.at(m - 1).days + (longer ? 1 : 0);
}

qint64 Calendar::toDay(const When &w) const
{
    if (kind == Days)
        return w.day;
    if (kind == Real) {
        const int y = w.year == 0 ? -1 : w.year, m = qBound(1, w.month, 12); // (the real calendar has no year 0)
        return QDate(y, m, qBound(1, w.day, QDate(y, m, 1).daysInMonth())).toJulianDay();
    }
    qint64 length = 0, before = 0;
    const int m = qBound(1, w.month, qMax(1, int(months.size())));
    for (int i = 0; i < months.size(); ++i) {
        if (i < m - 1)
            before += daysInMonth(w.year, i + 1);
        length += months.at(i).days;
    }
    return qint64(w.year) * length + leapsBefore(w.year, leapEvery) + before + qBound(1, w.day, qMax(1, daysInMonth(w.year, m))) - 1;
}

void Calendar::fromDay(qint64 day, When *w) const
{
    w->year = w->month = 0;
    if (kind == Days) {
        w->day = int(qBound(qint64(-9999999), day, qint64(9999999)));
        return;
    }
    if (kind == Real) {
        const QDate d = QDate::fromJulianDay(day);
        w->year = d.year();
        w->month = d.month();
        w->day = d.day();
        return;
    }
    qint64 length = 0;
    for (const Month &m : months)
        length += m.days;
    length = qMax<qint64>(1, length);
    const auto start = [&](qint64 y) { return y * length + leapsBefore(y, leapEvery); };
    qint64 y = floorDiv(day, length);
    while (start(y) > day)
        --y;
    while (start(y + 1) <= day)
        ++y;
    qint64 rest = day - start(y);
    int m = 1;
    while (m < months.size() && rest >= daysInMonth(int(y), m))
        rest -= daysInMonth(int(y), m++);
    w->year = int(y);
    w->month = m;
    w->day = int(rest) + 1;
}

int Calendar::weekday(qint64 day) const
{
    if (kind == Real)
        return QDate::fromJulianDay(day).dayOfWeek() - 1;
    if (kind != Own || weekdays.isEmpty())
        return -1;
    When first;
    first.year = 1;
    first.month = first.day = 1;
    const qint64 n = weekdays.size(), d = day - toDay(first) + firstWeekday;
    return int(d - floorDiv(d, n) * n);
}

QString Calendar::weekdayName(int weekday) const
{
    if (kind == Real)
        return weekday >= 0 && weekday < 7 ? QLocale().standaloneDayName(weekday + 1) : QString();
    return kind == Own ? weekdays.value(weekday) : QString();
}

QString Calendar::dateText(const When &w, bool full) const
{
    if (!w.set)
        return QString();
    if (kind == Days)
        return S::tr("Day %1").arg(w.day < 0 ? QString(QChar(0x2212)) + QString::number(-w.day) : QString::number(w.day));
    const QString year = w.year < 0 ? QString(QChar(0x2212)) + QString::number(-w.year) : QString::number(w.year);
    QString text = S::tr("%1 %2 %3", "a date: day, month, year").arg(QString::number(w.day), monthName(qBound(1, w.month, qMax(1, monthCount())), !full), year);
    if (!full)
        return text;
    if (kind == Own && !era.isEmpty())
        text += QLatin1Char(' ') + era;
    if (const QString name = weekdayName(weekday(toDay(w))); !name.isEmpty())
        text = S::tr("%1, %2", "a weekday and a date").arg(name, text);
    return text;
}

QString Calendar::timeText(const When &w) const
{
    if (!w.set)
        return QString();
    if (w.minute >= 0)
        return QStringLiteral("%1:%2").arg(w.minute / 60, 2, 10, QLatin1Char('0')).arg(w.minute % 60, 2, 10, QLatin1Char('0'));
    return partName(w.part);
}

bool Calendar::readTime(const QString &text, When *w) const
{
    const QString t = text.trimmed();
    if (t.isEmpty()) {
        w->minute = -1;
        w->part.clear();
        return true;
    }
    for (const DayPart &p : dayParts())
        if (t.compare(p.name, Qt::CaseInsensitive) == 0) {
            w->minute = -1;
            w->part = QLatin1String(p.key);
            return true;
        }
    // ("14:30"; "9"; "1430")
    static const QRegularExpression forms[] = {QRegularExpression(QStringLiteral("^(\\d{1,3})\\s*[:.h]\\s*(\\d{1,2})$")), QRegularExpression(QStringLiteral("^(\\d{1,2})$")),
                                               QRegularExpression(QStringLiteral("^(\\d{1,2})(\\d{2})$"))};
    QRegularExpressionMatch m;
    for (const QRegularExpression &form : forms)
        if (m = form.match(t); m.hasMatch())
            break;
    if (!m.hasMatch())
        return false;
    const int h = m.captured(1).toInt(), min = m.captured(2).toInt();
    if (min > 59 || h * 60 + min >= minutesOfDay())
        return false;
    w->minute = h * 60 + min;
    w->part.clear();
    return true;
}

QString Calendar::gapText(qint64 days) const
{
    qint64 year = 365, month = 30, week = 7;
    if (kind == Own && !months.isEmpty()) {
        year = 0;
        for (const Month &m : months)
            year += m.days;
        month = qMax<qint64>(1, year / months.size());
        week = weekdays.size() > 1 ? weekdays.size() : 7;
    }
    const auto n = [&](qint64 unit) { return int(qMin<qint64>(999999, (days + unit / 2) / unit)); };
    if (days >= 2 * year || (year >= 300 && days >= year - 2 && days <= year + 2))
        return S::tr("%n year(s)", nullptr, n(year));
    if (days >= 2 * month && month > week)
        return S::tr("%n month(s)", nullptr, n(month));
    if (days >= 2 * week)
        return S::tr("%n week(s)", nullptr, n(week));
    return S::tr("%n day(s)", nullptr, int(days));
}

void Calendar::partSpan(const QString &key, int *from, int *to) const
{
    *from = *to = 0;
    for (const DayPart &p : dayParts())
        if (key == QLatin1String(p.key)) {
            *from = int(qint64(p.from) * minutesOfDay() / 24);
            *to = int(qint64(p.to) * minutesOfDay() / 24);
        }
}

} // namespace story
} // namespace qb
