#include "core/ReadAloudPresets.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace qb {
namespace readaloud {
namespace presets {

namespace {
const char *kGroup = "readaloud/presets";

QString ptr(const char *s) { return QCoreApplication::translate("readaloud::presets", s); }

QJsonObject toJson(const Preset &p)
{
    return QJsonObject{{QStringLiteral("id"), p.id},
                       {QStringLiteral("name"), p.name},
                       {QStringLiteral("language"), p.language},
                       {QStringLiteral("voice"), p.voice},
                       {QStringLiteral("emotion"), p.emotion},
                       {QStringLiteral("expression"), p.expression},
                       {QStringLiteral("speed"), p.speed},
                       {QStringLiteral("pitch"), p.pitch},
                       {QStringLiteral("temperature"), p.temperature},
                       {QStringLiteral("seed"), double(p.seed)},
                       {QStringLiteral("sentencePauseMs"), p.sentencePauseMs},
                       {QStringLiteral("paragraphPauseMs"), p.paragraphPauseMs},
                       {QStringLiteral("innerPauseFactor"), p.innerPauseFactor},
                       {QStringLiteral("toolbar"), p.toolbar}};
}

void clampPreset(Preset &p)
{
    p.emotion = qBound(1, p.emotion, 5);
    p.expression = qBound(1, p.expression, 5);
    p.speed = qBound(0.7, p.speed, 1.4);
    p.pitch = qBound(0.5, p.pitch, 2.0);
    p.temperature = p.temperature > 0 ? qBound(0.1, p.temperature, 2.0) : 0.0;
    p.seed = p.seed >= 0 ? qMin<qint64>(p.seed, 2147483647) : -1;
    p.sentencePauseMs = qBound(0, p.sentencePauseMs, 5000);
    p.paragraphPauseMs = qBound(0, p.paragraphPauseMs, 5000);
    p.innerPauseFactor = qBound(0.25, p.innerPauseFactor, 4.0);
    if (!voiceIds().contains(p.voice))
        p.voice = QStringLiteral("female1");
}

Preset fromJson(const QJsonObject &o)
{
    Preset p;
    p.id = o.value(QStringLiteral("id")).toString();
    p.name = o.value(QStringLiteral("name")).toString();
    p.language = o.value(QStringLiteral("language")).toString();
    p.voice = o.value(QStringLiteral("voice")).toString(p.voice);
    p.emotion = o.value(QStringLiteral("emotion")).toInt(p.emotion);
    p.expression = o.value(QStringLiteral("expression")).toInt(p.expression);
    p.speed = o.value(QStringLiteral("speed")).toDouble(p.speed);
    p.pitch = o.value(QStringLiteral("pitch")).toDouble(p.pitch);
    p.temperature = o.value(QStringLiteral("temperature")).toDouble(p.temperature);
    p.seed = qint64(o.value(QStringLiteral("seed")).toDouble(-1));
    p.sentencePauseMs = o.value(QStringLiteral("sentencePauseMs")).toInt(p.sentencePauseMs);
    p.paragraphPauseMs = o.value(QStringLiteral("paragraphPauseMs")).toInt(p.paragraphPauseMs);
    p.innerPauseFactor = o.value(QStringLiteral("innerPauseFactor")).toDouble(p.innerPauseFactor);
    p.toolbar = o.value(QStringLiteral("toolbar")).toBool(true);
    clampPreset(p);
    return p;
}

QList<Preset> loadOwn()
{
    QSettings q;
    q.beginGroup(QLatin1String(kGroup));
    const QJsonArray a = QJsonDocument::fromJson(q.value(QStringLiteral("own")).toString().toUtf8()).array();
    QList<Preset> out;
    for (const QJsonValue &v : a) {
        Preset p = fromJson(v.toObject());
        if (p.id.startsWith(QLatin1String("own:")) && !p.language.isEmpty())
            out << p;
    }
    return out;
}

void saveOwn(const QList<Preset> &list)
{
    QJsonArray a;
    for (const Preset &p : list)
        a.append(toJson(p));
    QSettings q;
    q.beginGroup(QLatin1String(kGroup));
    q.setValue(QStringLiteral("own"), QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact)));
}

// the writer's marks of the built-in presets: id -> tick; the hidden ones
QJsonObject loadTicks()
{
    QSettings q;
    q.beginGroup(QLatin1String(kGroup));
    return QJsonDocument::fromJson(q.value(QStringLiteral("ticks")).toString().toUtf8()).object();
}
void saveTicks(const QJsonObject &o)
{
    QSettings q;
    q.beginGroup(QLatin1String(kGroup));
    q.setValue(QStringLiteral("ticks"), QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}
QStringList loadHidden()
{
    QSettings q;
    q.beginGroup(QLatin1String(kGroup));
    return q.value(QStringLiteral("hidden")).toStringList();
}
void saveHidden(const QStringList &l)
{
    QSettings q;
    q.beginGroup(QLatin1String(kGroup));
    q.setValue(QStringLiteral("hidden"), l);
}

Preset makeBuiltIn(const QString &language, const QString &voice, const QString &style, const QJsonObject &ticks, const QStringList &hidden)
{
    Preset p;
    p.id = builtInId(language, voice, style);
    p.name = QStringLiteral("%1 · %2").arg(voiceLabel(voice), styleLabel(style));
    p.language = language;
    p.voice = voice;
    const StylePoint pt = stylePoint(style);
    p.emotion = pt.emotion;
    p.expression = pt.expression;
    p.builtIn = true;
    p.toolbar = ticks.contains(p.id) ? ticks.value(p.id).toBool() : style == QLatin1String("neutral");
    p.hidden = hidden.contains(p.id);
    return p;
}

int nextOwnNumber(const QList<Preset> &own)
{
    int n = 0;
    for (const Preset &p : own)
        n = qMax(n, p.id.mid(4).toInt());
    return n + 1;
}

QString uniqueName(const QString &want, const QString &language, const QList<Preset> &own, const QString &exceptId)
{
    auto taken = [&](const QString &name) {
        for (const Preset &p : own)
            if (p.id != exceptId && p.language == language && p.name.compare(name, Qt::CaseInsensitive) == 0)
                return true;
        for (const Preset &p : builtIns(language))
            if (p.name.compare(name, Qt::CaseInsensitive) == 0)
                return true;
        return false;
    };
    QString base = want.trimmed();
    if (base.isEmpty())
        base = ptr(QT_TRANSLATE_NOOP("readaloud::presets", "My Voice"));
    QString name = base;
    for (int i = 2; taken(name); ++i)
        name = QStringLiteral("%1 %2").arg(base).arg(i);
    return name;
}
} // namespace

QString builtInId(const QString &language, const QString &voice, const QString &style)
{
    return QStringLiteral("builtin:%1:%2:%3").arg(language, voice, style);
}

QList<Preset> builtIns(const QString &language)
{
    const QJsonObject ticks = loadTicks();
    const QStringList hidden = loadHidden();
    QList<Preset> out;
    for (const QString &style : styleIds())
        for (const QString &voice : voiceIds())
            out << makeBuiltIn(language, voice, style, ticks, hidden);
    return out;
}

QList<Preset> all(const QString &language, bool withHidden)
{
    QList<Preset> out;
    for (const Preset &p : builtIns(language))
        if (withHidden || !p.hidden)
            out << p;
    for (const Preset &p : loadOwn())
        if (p.language == language)
            out << p;
    return out;
}

QList<Preset> toolbarList(const QString &language)
{
    QList<Preset> out;
    for (const Preset &p : all(language, false))
        if (p.toolbar)
            out << p;
    return out;
}

Preset byId(const QString &id)
{
    if (id.startsWith(QLatin1String("builtin:"))) {
        const QStringList parts = id.split(QLatin1Char(':'));
        if (parts.size() != 4 || !voiceIds().contains(parts[2]) || !styleIds().contains(parts[3]))
            return Preset();
        return makeBuiltIn(parts[1], parts[2], parts[3], loadTicks(), loadHidden());
    }
    for (const Preset &p : loadOwn())
        if (p.id == id)
            return p;
    return Preset();
}

QString add(const Preset &in)
{
    if (in.language.isEmpty())
        return QString();
    QList<Preset> own = loadOwn();
    Preset p = in;
    clampPreset(p);
    p.builtIn = false;
    p.hidden = false;
    p.id = QStringLiteral("own:%1").arg(nextOwnNumber(own));
    p.name = uniqueName(p.name, p.language, own, QString());
    own << p;
    saveOwn(own);
    return p.id;
}

bool change(const Preset &in)
{
    if (!in.id.startsWith(QLatin1String("own:")))
        return false;
    QList<Preset> own = loadOwn();
    for (Preset &p : own) {
        if (p.id != in.id)
            continue;
        Preset n = in;
        clampPreset(n);
        n.builtIn = false;
        n.hidden = false;
        if (n.language.isEmpty())
            n.language = p.language;
        n.name = uniqueName(n.name, n.language, own, n.id);
        p = n;
        saveOwn(own);
        return true;
    }
    return false;
}

bool remove(const QString &id)
{
    if (!id.startsWith(QLatin1String("own:")))
        return false;
    QList<Preset> own = loadOwn();
    for (int i = 0; i < own.size(); ++i) {
        if (own[i].id == id) {
            own.removeAt(i);
            saveOwn(own);
            return true;
        }
    }
    return false;
}

QString copy(const QString &id)
{
    Preset p = byId(id);
    if (!p.isValid())
        return QString();
    p.name = ptr(QT_TRANSLATE_NOOP("readaloud::presets", "%1 copy")).arg(p.name);
    p.toolbar = true;
    return add(p);
}

bool setToolbar(const QString &id, bool on)
{
    if (id.startsWith(QLatin1String("builtin:"))) {
        if (!byId(id).isValid())
            return false;
        QJsonObject t = loadTicks();
        t.insert(id, on);
        saveTicks(t);
        return true;
    }
    QList<Preset> own = loadOwn();
    for (Preset &p : own) {
        if (p.id == id) {
            p.toolbar = on;
            saveOwn(own);
            return true;
        }
    }
    return false;
}

bool setHidden(const QString &id, bool hidden)
{
    if (!id.startsWith(QLatin1String("builtin:")) || !byId(id).isValid())
        return false;
    QStringList l = loadHidden();
    l.removeAll(id);
    if (hidden)
        l << id;
    saveHidden(l);
    return true;
}

void apply(Settings &s, const Preset &p, bool withLanguage)
{
    if (!p.isValid())
        return;
    if (withLanguage)
        s.language = p.language;
    s.voice = p.voice;
    s.emotion = p.emotion;
    s.expression = p.expression;
    s.speedRate = p.speed;
    s.pitch = p.pitch;
    s.temperature = p.temperature;
    s.seed = p.seed;
    s.sentencePauseMs = p.sentencePauseMs;
    s.paragraphPauseMs = p.paragraphPauseMs;
    s.innerPauseFactor = p.innerPauseFactor;
    s.presetId = p.id;
    s.clamp();
}

Preset fromSettings(const Settings &s)
{
    Preset p;
    p.voice = s.voice;
    p.emotion = s.point().emotion;
    p.expression = s.point().expression;
    p.speed = s.speedValue();
    p.pitch = s.pitch;
    p.temperature = s.temperature;
    p.seed = s.seed;
    p.sentencePauseMs = s.sentencePauseMs;
    p.paragraphPauseMs = s.paragraphPauseMs;
    p.innerPauseFactor = s.innerPauseFactor;
    clampPreset(p);
    return p;
}

QString counterpart(const QString &id, const QString &language)
{
    const Preset p = byId(id);
    if (!p.isValid() || p.language == language)
        return id;
    const QString voice = p.voice;
    if (p.builtIn) {
        const QStringList parts = id.split(QLatin1Char(':'));
        return builtInId(language, voice, parts.value(3));
    }
    for (const Preset &q : toolbarList(language))
        if (q.voice == voice)
            return q.id;
    return builtInId(language, voice, QStringLiteral("neutral"));
}

void resetAll()
{
    QSettings q;
    q.remove(QLatin1String(kGroup));
}

} // namespace presets
} // namespace readaloud
} // namespace qb
