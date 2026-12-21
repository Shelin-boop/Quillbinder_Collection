// Scripted run for version 0.95.0, item 102 (Quillbinder in eleven languages), part 1: the language list and its marks, the
// language of a first start, the interface texts of every language (the .ts complete, the .qm of the .ts, the placeholders
// kept), the manuals, quick start guides and welcome projects as files (the manual's headings in the English order), the
// object lists' Choice values, the plural forms, the first-start page's and Options' drop-down lists.
//
//   xvfb-run -a ./qb_v0950f_tests /tmp/shots
#include "AppInfo.h"
#include "core/Objects.h"
#include "text/TextUtil.h"
#include "ui/AppSettings.h"
#include "ui/FirstStartDialog.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>
#include <QXmlStreamReader>

#include <cstdio>

using namespace qb;

static int failures = 0;
static QString outDir;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}

static void shot(QWidget *w, const QString &name)
{
    settle(300);
    w->grab().save(outDir + QLatin1Char('/') + name + QLatin1String(".png"));
}

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// 0.108.0 (the user, 2026-12-17): the program speaks English and German; the nine other languages are gone
static const QStringList kCodes = {QStringLiteral("en"), QStringLiteral("de")};
static const QStringList kGone = {QStringLiteral("es"), QStringLiteral("fr"), QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("ru"),
                                  QStringLiteral("id"), QStringLiteral("tr"), QStringLiteral("pl"), QStringLiteral("nl")};

// ------------------------------------------------------------------ the list

static void listAndMarks()
{
    std::printf("== the language list\n");
    check(language::available() == kCodes, QStringLiteral("two languages: en de"), language::available().join(QLatin1Char(' ')));
    check(language::displayName(QStringLiteral("en")) == QLatin1String("English") && language::displayName(QStringLiteral("de")) == QLatin1String("Deutsch"),
          QStringLiteral("each language is shown by its own name"));
    QStringList known;
    for (const QString &c : kGone)
        if (language::available().contains(c) || language::localeFor(c).language() != QLocale::system().language())
            known << c;
    check(known.isEmpty(), QStringLiteral("the nine languages of earlier versions are unknown (their numbers: the system's, as English)"), known.join(QLatin1Char(' ')));
    check(language::localeFor(QStringLiteral("de")).language() == QLocale::German, QStringLiteral("German numbers, dates and units for German"));
}

// ------------------------------------------------------------------ the first start

static QString runChild(const QString &home, const QStringList &args, const QProcessEnvironment &extra, const QString &key)
{
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("HOME"), home);
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), home + QStringLiteral("/config"));
    env.insert(QStringLiteral("XDG_DATA_HOME"), home + QStringLiteral("/data"));
    env.remove(QStringLiteral("QB_LANGUAGE"));
    env.remove(QStringLiteral("QB_SYSTEM_LANGUAGE"));
    for (const QString &k : extra.keys())
        env.insert(k, extra.value(k));
    p.setProcessEnvironment(env);
    p.start(QCoreApplication::applicationFilePath(), args);
    if (!p.waitForFinished(60000))
        p.kill();
    const QStringList lines = QString::fromUtf8(p.readAllStandardOutput()).split(QLatin1Char('\n'));
    for (const QString &l : lines)
        if (l.startsWith(key + QLatin1Char('=')))
            return l.mid(key.size() + 1).trimmed();
    return QStringLiteral("(no answer)");
}

static void firstStart()
{
    std::printf("== the language of a first start\n");
    QSettings s;
    s.clear();
    s.sync();
    QStringList wrong;
    const QList<QPair<QString, QString>> systems = {{QStringLiteral("de_DE.UTF-8"), QStringLiteral("de")}, {QStringLiteral("de_AT"), QStringLiteral("de")},
                                                    {QStringLiteral("de-CH"), QStringLiteral("de")}, {QStringLiteral("DE"), QStringLiteral("de")},
                                                    {QStringLiteral("en_GB"), QStringLiteral("en")}, {QStringLiteral("es-ES"), QStringLiteral("en")},
                                                    {QStringLiteral("fr_CA"), QStringLiteral("en")}, {QStringLiteral("pt_BR"), QStringLiteral("en")},
                                                    {QStringLiteral("ru_RU"), QStringLiteral("en")}, {QStringLiteral("nl-NL"), QStringLiteral("en")},
                                                    {QStringLiteral("ja_JP"), QStringLiteral("en")}, {QStringLiteral("C"), QStringLiteral("en")}};
    for (const auto &sys : systems) {
        qputenv("QB_SYSTEM_LANGUAGE", sys.first.toUtf8());
        const QString expected = kCodes.contains(sys.second) ? sys.second : QStringLiteral("en");
        if (language::fromSystem() != expected || language::configured() != expected)
            wrong << sys.first + QStringLiteral("->") + language::fromSystem() + QLatin1Char('/') + language::configured();
    }
    check(wrong.isEmpty(), QStringLiteral("a true first start takes the system's language when it is German, else English (%1 systems)").arg(systems.size()),
          wrong.join(QStringLiteral("; ")));
    qputenv("QB_SYSTEM_LANGUAGE", "de_DE");
    check(language::isFirstStart() && language::configured() == QLatin1String("de"), QStringLiteral("... no settings at all: a first start"));
    // an installation that updates has settings of an earlier version: it keeps English
    QStringList early;
    for (const char *k : {"app/firstStartDone", "app/welcomeShown", "app/recent", "app/forename", "app/authorAsked", "app/language"}) {
        s.clear();
        s.setValue(QLatin1String(k), k == QLatin1String("app/recent") ? QVariant(QStringList({QStringLiteral("/x")})) : QVariant(true));
        s.sync();
        if (language::isFirstStart() || (k != QLatin1String("app/language") && language::configured() != QLatin1String("en")))
            early << QLatin1String(k);
    }
    check(early.isEmpty(), QStringLiteral("an installation that updates (settings from an earlier version) is no first start and keeps English"), early.join(QLatin1Char(' ')));
    s.clear();
    s.setValue(QStringLiteral("app/language"), QStringLiteral("de"));
    s.sync();
    qputenv("QB_SYSTEM_LANGUAGE", "en_US");
    check(language::configured() == QLatin1String("de"), QStringLiteral("a stored language wins over the system's"));
    s.setValue(QStringLiteral("app/language"), QStringLiteral("fr"));
    s.sync();
    check(language::configured() == QLatin1String("en"), QStringLiteral("a language that an earlier version stored and the program no longer speaks: English"),
          language::configured());
    s.setValue(QStringLiteral("app/language"), QStringLiteral("xx"));
    s.sync();
    check(language::configured() == QLatin1String("en"), QStringLiteral("... and an unknown stored one is English"));
    qputenv("QB_LANGUAGE", "de");
    check(language::configured() == QLatin1String("de"), QStringLiteral("QB_LANGUAGE (the checks) wins over both"));
    qunsetenv("QB_LANGUAGE");
    qunsetenv("QB_SYSTEM_LANGUAGE");
    s.clear();
    s.sync();
    // AppSettings keeps each of the two
    AppSettings &as = AppSettings::instance();
    QStringList lost;
    for (const QString &c : kCodes) {
        as.language = c;
        as.save();
        as.language = QStringLiteral("en");
        as.load();
        if (as.language != c)
            lost << c;
    }
    check(lost.isEmpty(), QStringLiteral("the settings keep each of the two languages"), lost.join(QLatin1Char(' ')));
    s.clear();
    s.sync();

    // whole starts: a child with no settings on a German system, on a Spanish one; one that was used before
    QTemporaryDir root;
    QProcessEnvironment de;
    de.insert(QStringLiteral("QB_SYSTEM_LANGUAGE"), QStringLiteral("de_DE.UTF-8"));
    const QString fresh = runChild(root.path() + QStringLiteral("/a"), {QStringLiteral("--child-first")}, de, QStringLiteral("menu"));
    const QString freshLang = runChild(root.path() + QStringLiteral("/a"), {QStringLiteral("--child-first")}, de, QStringLiteral("language"));
    check(freshLang == QLatin1String("de") && fresh == QLatin1String("&Datei"),
          QStringLiteral("first start on a German system: the program speaks German (File menu: %1)").arg(fresh), freshLang);
    const QString used = runChild(root.path() + QStringLiteral("/b"), {QStringLiteral("--child-first"), QStringLiteral("used")}, de, QStringLiteral("language"));
    check(used == QLatin1String("en"), QStringLiteral("an installation that was used before keeps English"), used);
    QProcessEnvironment es;
    es.insert(QStringLiteral("QB_SYSTEM_LANGUAGE"), QStringLiteral("es_ES.UTF-8"));
    const QString spanish = runChild(root.path() + QStringLiteral("/c"), {QStringLiteral("--child-first")}, es, QStringLiteral("menu"));
    const QString spanishLang = runChild(root.path() + QStringLiteral("/c"), {QStringLiteral("--child-first")}, es, QStringLiteral("language"));
    check(spanishLang == QLatin1String("en") && spanish == QLatin1String("&File"),
          QStringLiteral("first start on a Spanish system (a language the program does not speak): English"), spanishLang + QLatin1Char(' ') + spanish);
}

// ------------------------------------------------------------------ the interface texts

struct TsMessage {
    QString context, source, comment, translation;
    bool numerus = false, unfinished = false, vanished = false;
};

static QList<TsMessage> readTs(const QString &path)
{
    QList<TsMessage> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return out;
    QXmlStreamReader x(&f);
    QString ctx;
    TsMessage cur;
    bool inMsg = false;
    while (!x.atEnd()) {
        x.readNext();
        if (x.isStartElement()) {
            const QString n = x.name().toString();
            if (n == QLatin1String("context")) {
                ctx.clear();
            } else if (n == QLatin1String("name") && !inMsg) {
                ctx = x.readElementText();
            } else if (n == QLatin1String("message")) {
                cur = TsMessage();
                cur.context = ctx;
                cur.numerus = x.attributes().value(QLatin1String("numerus")) == QLatin1String("yes");
                inMsg = true;
            } else if (n == QLatin1String("source") && inMsg) {
                cur.source = x.readElementText(QXmlStreamReader::IncludeChildElements);
            } else if (n == QLatin1String("comment") && inMsg) {
                cur.comment = x.readElementText();
            } else if (n == QLatin1String("translation") && inMsg) {
                const QString type = x.attributes().value(QLatin1String("type")).toString();
                cur.unfinished = type == QLatin1String("unfinished");
                cur.vanished = type == QLatin1String("vanished") || type == QLatin1String("obsolete");
                if (!cur.numerus)
                    cur.translation = x.readElementText(QXmlStreamReader::IncludeChildElements);
                else
                    cur.translation = QStringLiteral("(numerus)");
            }
        } else if (x.isEndElement() && x.name() == QLatin1String("message")) {
            out << cur;
            inMsg = false;
        }
    }
    return out;
}

static QStringList placeholders(const QString &t)
{
    static const QRegularExpression re(QStringLiteral("%(L?[1-9]|n)"));
    QStringList l;
    auto it = re.globalMatch(t);
    while (it.hasNext())
        l << it.next().captured(0);
    l.sort();
    return l;
}

static void interfaceTexts(const QString &src)
{
    std::printf("== the German interface: complete, compiled from its .ts, placeholders kept; no other language\n");
    QStringList other;
    for (const QString &f : QDir(src + QStringLiteral("/translations")).entryList({QStringLiteral("*.ts"), QStringLiteral("*.qm")}, QDir::Files))
        if (!f.endsWith(QLatin1String("_de.ts")) && !f.endsWith(QLatin1String("_de.qm")))
            other << f;
    for (const QString &c : kGone)
        if (QFile::exists(QStringLiteral(":/translations/quillbinder_%1.qm").arg(c)) || QFile::exists(QStringLiteral(":/translations/qt_%1.qm").arg(c)))
            other << QStringLiteral(":/translations/*_") + c;
    check(other.isEmpty(), QStringLiteral("translations/ and the program hold the German texts only"), other.join(QLatin1Char(' ')));
    for (const QString &code : kCodes) {
        if (code == QLatin1String("en"))
            continue;
        const QString path = src + QStringLiteral("/translations/quillbinder_%1.ts").arg(code);
        const QList<TsMessage> ts = readTs(path);
        int unfinished = 0, empty = 0;
        QStringList badHolders, firstUnfinished;
        for (const TsMessage &m : ts) {
            if (m.vanished)
                continue;
            if (m.unfinished) {
                ++unfinished;
                if (firstUnfinished.size() < 6)
                    firstUnfinished << m.source.left(60);
            } else if (m.translation.trimmed().isEmpty() && !m.numerus)
                ++empty;
            if (!m.numerus && !m.unfinished && !m.translation.isEmpty() && placeholders(m.source) != placeholders(m.translation)
                && badHolders.size() < 8)
                badHolders << m.source.left(60) + QStringLiteral(" => ") + m.translation.left(60);
        }
        check(ts.size() > 4000 && unfinished == 0 && empty == 0,
              QStringLiteral("%1: %2 texts, all translated").arg(code).arg(ts.size()),
              QStringLiteral("%1 unfinished, %2 empty (first: %3)").arg(unfinished).arg(empty).arg(firstUnfinished.join(QStringLiteral(" | "))));
        check(badHolders.isEmpty(), QStringLiteral("%1: every placeholder (%%1, %%n ...) of a text is in its translation").arg(code),
              badHolders.join(QStringLiteral("; ")));
        // the compiled file is the one of the .ts
        QTranslator t;
        const bool loaded = t.load(QStringLiteral(":/translations/quillbinder_%1.qm").arg(code));
        int differ = 0, tested = 0;
        QString firstDiff;
        for (const TsMessage &m : ts) {
            if (m.vanished || m.unfinished || m.numerus || m.translation.isEmpty())
                continue;
            ++tested;
            const QString got = t.translate(m.context.toUtf8().constData(), m.source.toUtf8().constData(), m.comment.isEmpty() ? nullptr : m.comment.toUtf8().constData());
            if (got != m.translation) {
                if (!differ)
                    firstDiff = m.source.left(60) + QStringLiteral(" => ") + got.left(60) + QStringLiteral(" | ") + m.translation.left(60);
                ++differ;
            }
        }
        check(loaded && tested > 4000 && differ == 0, QStringLiteral("%1: quillbinder_%1.qm holds the %2 texts of the .ts").arg(code).arg(tested),
              QStringLiteral("%1 differ (first: %2)").arg(differ).arg(firstDiff));
        // Qt's own texts
        const QList<TsMessage> qts = readTs(src + QStringLiteral("/translations/qt_%1.ts").arg(code));
        QTranslator q;
        const bool qloaded = q.load(QStringLiteral(":/translations/qt_%1.qm").arg(code));
        int qdiffer = 0, qunfinished = 0, qtested = 0;
        for (const TsMessage &m : qts) {
            if (m.vanished || m.numerus)
                continue;
            if (m.unfinished || m.translation.isEmpty()) {
                ++qunfinished;
                continue;
            }
            ++qtested;
            if (q.translate(m.context.toUtf8().constData(), m.source.toUtf8().constData(), m.comment.isEmpty() ? nullptr : m.comment.toUtf8().constData())
                != m.translation)
                ++qdiffer;
        }
        check(qloaded && qtested > 10 && qdiffer == 0 && qunfinished == 0, QStringLiteral("%1: qt_%1.qm holds the %2 texts of Qt's own windows").arg(code).arg(qtested),
              QStringLiteral("%1 differ, %2 unfinished").arg(qdiffer).arg(qunfinished));
    }
}

// ------------------------------------------------------------------ manuals, quick start guides, welcome projects as files

struct Heading {
    int level;
    QString number;
};

static QList<Heading> headingsOfFile(const QByteArray &md)
{
    QList<Heading> out;
    bool fence = false;
    for (const QByteArray &raw : md.split('\n')) {
        const QString line = QString::fromUtf8(raw);
        if (line.startsWith(QLatin1String("```")) || line.startsWith(QLatin1String("~~~"))) {
            fence = !fence;
            continue;
        }
        if (fence || !line.startsWith(QLatin1Char('#')))
            continue;
        int n = 0;
        while (n < line.size() && line.at(n) == QLatin1Char('#'))
            ++n;
        if (n > 6 || n >= line.size() || line.at(n) != QLatin1Char(' '))
            continue;
        const QRegularExpression num(QStringLiteral("^([0-9]+(?:\\.[0-9]+)*)\\.?\\s"));
        const auto m = num.match(line.mid(n + 1));
        out << Heading{n, m.hasMatch() ? m.captured(1) : QString()};
    }
    return out;
}

static void documents(const QString &src)
{
    std::printf("== the German manual, quick start guide and welcome project; no other language\n");
    const QStringList docLangs = QDir(src + QStringLiteral("/docs/i18n")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const QStringList welcomeLangs = QDir(src + QStringLiteral("/resources/welcome/i18n")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    check(docLangs == QStringList{QStringLiteral("de")} && welcomeLangs == QStringList{QStringLiteral("de")},
          QStringLiteral("docs/i18n and resources/welcome/i18n hold German only"), docLangs.join(QLatin1Char(' ')) + QStringLiteral(" / ") + welcomeLangs.join(QLatin1Char(' ')));
    const QList<Heading> english = headingsOfFile(readAll(src + QStringLiteral("/docs/manual.md")));
    const QList<Heading> englishQuick = headingsOfFile(readAll(src + QStringLiteral("/docs/quick-start.md")));
    check(english.size() > 100, QStringLiteral("the English manual has %1 headings").arg(english.size()));
    QDir en(src + QStringLiteral("/resources/welcome/docs"));
    const QStringList enDocs = en.entryList({QStringLiteral("*.md")}, QDir::Files, QDir::Name);
    const QJsonObject enOutline = QJsonDocument::fromJson(readAll(src + QStringLiteral("/resources/welcome/outline.json"))).object();
    for (const QString &code : kCodes) {
        if (code == QLatin1String("en"))
            continue;
        const QByteArray manual = readAll(src + QStringLiteral("/docs/i18n/%1/manual.md").arg(code));
        const QList<Heading> h = headingsOfFile(manual);
        QString diff;
        if (h.size() != english.size())
            diff = QStringLiteral("%1 headings, English has %2").arg(h.size()).arg(english.size());
        else
            for (int i = 0; i < h.size(); ++i)
                if (h[i].level != english[i].level || h[i].number != english[i].number) {
                    diff = QStringLiteral("heading %1: level %2 number \"%3\", English level %4 number \"%5\"")
                               .arg(i + 1).arg(h[i].level).arg(h[i].number).arg(english[i].level).arg(english[i].number);
                    break;
                }
        check(manual.size() > 100000 && diff.isEmpty(), QStringLiteral("%1: docs/i18n/%1/manual.md has the English headings (count, level, order, numbers)").arg(code), diff);
        check(QByteArray(readAll(QStringLiteral(":/docs/i18n/%1/manual.md").arg(code))) == manual && !manual.isEmpty(),
              QStringLiteral("%1: the program carries the manual as a resource").arg(code));
        const QByteArray quick = readAll(QStringLiteral(":/docs/i18n/%1/quick-start.md").arg(code));
        const QList<Heading> qh = headingsOfFile(quick);
        check(quick.size() > 2000 && qh.size() == englishQuick.size() && quick.contains("{{APP}}"),
              QStringLiteral("%1: the quick start guide (%2 headings, as in English)").arg(code).arg(qh.size()), QStringLiteral("%1 headings, English %2").arg(qh.size()).arg(englishQuick.size()));
        // the welcome project: the outline and the same documents as the English one
        const QString root = QStringLiteral(":/welcome/i18n/%1").arg(code);
        const QJsonObject o = QJsonDocument::fromJson(readAll(root + QStringLiteral("/outline.json"))).object();
        QStringList docs;
        for (const QString &d : enDocs)
            if (!QFile::exists(root + QStringLiteral("/docs/") + d))
                docs << d;
        check(!o.isEmpty() && docs.isEmpty() && o.value(QStringLiteral("draft")).toArray().size() == enOutline.value(QStringLiteral("draft")).toArray().size()
                  && o.value(QStringLiteral("objects")).toArray().size() == enOutline.value(QStringLiteral("objects")).toArray().size(),
              QStringLiteral("%1: the welcome project has the outline and every document of the English one").arg(code), QStringLiteral("missing: ") + docs.join(QLatin1Char(' ')));
        check(language::docResource(QStringLiteral("manual.md"), code) == QStringLiteral(":/docs/i18n/%1/manual.md").arg(code)
                  && language::welcomeRoot(code) == root,
              QStringLiteral("%1: the program asks for these files").arg(code));
    }
    check(language::docResource(QStringLiteral("manual.md"), QStringLiteral("en")) == QLatin1String(":/docs/manual.md")
              && language::welcomeRoot(QStringLiteral("en")) == QLatin1String(":/welcome")
              && language::docResource(QStringLiteral("manual.md"), QStringLiteral("xx")) == QLatin1String(":/docs/manual.md")
              && language::docResource(QStringLiteral("manual.md"), QStringLiteral("fr")) == QLatin1String(":/docs/manual.md")
              && language::welcomeRoot(QStringLiteral("fr")) == QLatin1String(":/welcome"),
          QStringLiteral("English (and a language without files, such as French now) gets the English ones"));
}

// ------------------------------------------------------------------ the Choice values of the object lists

static void objectChoices(const QString &src)
{
    std::printf("== the objects' Choice values: the list and the welcome project agree in every language\n");
    const QJsonObject enOutline = QJsonDocument::fromJson(readAll(src + QStringLiteral("/resources/welcome/outline.json"))).object();
    for (const QString &code : kCodes) {
        QTranslator t;
        if (code != QLatin1String("en"))
            t.load(QStringLiteral(":/translations/quillbinder_%1.qm").arg(code));
        QCoreApplication::installTranslator(&t);
        const objects::Schema schema = objects::builtInSchema();
        const QString file = code == QLatin1String("en") ? src + QStringLiteral("/resources/welcome/outline.json")
                                                         : src + QStringLiteral("/resources/welcome/i18n/%1/outline.json").arg(code);
        const QJsonObject o = QJsonDocument::fromJson(readAll(file)).object();
        QStringList bad;
        int n = 0;
        for (const QJsonValue &v : o.value(QStringLiteral("objects")).toArray()) {
            const QJsonObject ob = v.toObject();
            const objects::Category *c = schema.category(ob.value(QStringLiteral("category")).toString());
            const QJsonObject values = ob.value(QStringLiteral("values")).toObject();
            for (auto it = values.begin(); it != values.end(); ++it) {
                const objects::FieldDef *f = c ? c->field(it.key()) : nullptr;
                if (!f || f->type != objects::FieldType::Choice)
                    continue;
                ++n;
                if (!f->choices.contains(it.value().toString()))
                    bad << QStringLiteral("%1.%2 = %3").arg(c->id, it.key(), it.value().toString());
            }
        }
        QCoreApplication::removeTranslator(&t);
        check(n >= 6 && bad.isEmpty(), QStringLiteral("%1: the welcome project's %2 Choice values are in the program's lists").arg(code).arg(n), bad.join(QStringLiteral("; ")));
    }
    (void)enOutline;
}

// ------------------------------------------------------------------ plural forms

static void pluralForms()
{
    std::printf("== plural forms: English and German call only 1 singular\n");
    check(text::pluralForm(0, QStringLiteral("page"), QStringLiteral("pages")) == QLatin1String("pages")
              && text::pluralForm(1, QStringLiteral("page"), QStringLiteral("pages")) == QLatin1String("page")
              && text::pluralForm(2, QStringLiteral("Seite"), QStringLiteral("Seiten")) == QLatin1String("Seiten")
              && text::pluralForm(-1, QStringLiteral("Seite"), QStringLiteral("Seiten")) == QLatin1String("Seiten"),
          QStringLiteral("0, 2 and -1 plural, 1 singular"));
    check(text::pluralForm(5, QStringLiteral("page"), QStringLiteral("few|many")) == QLatin1String("many"),
          QStringLiteral("a plural word with forms of an earlier version: the last one"));
    const QString full = text::plural(3, QStringLiteral("Seite"), QStringLiteral("Seiten"));
    check(full == QLocale().toString(3) + QStringLiteral(" Seiten"), QStringLiteral("plural() writes the number and the form"), full);
}

// ------------------------------------------------------------------ the drop-down lists

static void dropDowns()
{
    std::printf("== the first-start page and File > Options offer English and German\n");
    AppSettings &as = AppSettings::instance();
    as.language = QStringLiteral("de");
    {
        FirstStartDialog d;
        d.show();
        settle(200);
        auto *box = d.findChild<QComboBox *>(QStringLiteral("firstLanguage"));
        QStringList codes, texts;
        for (int i = 0; box && i < box->count(); ++i) {
            codes << box->itemData(i).toString();
            texts << box->itemText(i);
        }
        int marked = 0;
        for (const QString &t : texts)
            marked += t.contains(QLatin1String("(machine translation)")) ? 1 : 0;
        check(box && codes == kCodes && marked == 0 && box->currentData().toString() == QLatin1String("de"),
              QStringLiteral("the first-start page has the list: English and German, the language now in use chosen"), texts.join(QStringLiteral(" | ")));
        auto *hint = d.findChild<QLabel *>(QStringLiteral("firstLanguageHint"));
        check(hint && hint->text().contains(QLatin1String("next start")), QStringLiteral("... and says that a new language is used from the next start"));
        shot(&d, QStringLiteral("v0950f-first-start-language"));
        if (box)
            box->setCurrentIndex(box->findData(QStringLiteral("en")));
        d.take();
        QSettings s;
        check(as.language == QLatin1String("en") && s.value(QStringLiteral("app/language")).toString() == QLatin1String("en"),
              QStringLiteral("OK keeps the choice (English) in the settings"));
    }
    {
        MainWindow w;
        w.show();
        settle(300);
        OptionsDialog dlg(&w);
        dlg.show();
        settle(200);
        auto *box = dlg.findChild<QComboBox *>(QStringLiteral("optLanguage"));
        QStringList codes;
        int marked = 0;
        for (int i = 0; box && i < box->count(); ++i) {
            codes << box->itemData(i).toString();
            marked += box->itemText(i).contains(QLatin1String("(machine translation)")) ? 1 : 0;
        }
        check(box && codes == kCodes && marked == 0 && box->currentData().toString() == QLatin1String("en"),
              QStringLiteral("File > Options > General > Startup: the same list, with the language now chosen"), codes.join(QLatin1Char(' ')));
        dlg.showSection(OptionsDialog::SGeneral);
        shot(&dlg, QStringLiteral("v0950f-options-language"));
        QString hintText;
        for (QLabel *l : dlg.findChildren<QLabel *>())
            if (l->text().startsWith(QLatin1String("The language of menus")))
                hintText = l->text();
        check(hintText.contains(QLatin1String("manual")) && hintText.contains(QLatin1String("next start")) && !hintText.contains(QLatin1String("stay in English")),
              QStringLiteral("... its note no longer says that the manual and the welcome project stay in English"), hintText);
        if (box)
            box->setCurrentIndex(box->findData(QStringLiteral("de")));
        dlg.accept();
        settle(100);
        check(as.language == QLatin1String("de"), QStringLiteral("OK takes the choice (German), for the next start"));
    }
    as.language = QStringLiteral("en");
    as.save();
}

// ------------------------------------------------------------------ main

int main(int argc, char **argv)
{
    const bool childFirst = argc > 1 && QByteArray(argv[1]) == "--child-first";
    QTemporaryDir home;
    if (!childFirst) {
        qputenv("HOME", (home.path() + QLatin1String("/h")).toUtf8());
        qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
        QDir().mkpath(home.path() + QLatin1String("/h"));
        qunsetenv("QB_LANGUAGE");
        qunsetenv("QB_SYSTEM_LANGUAGE");
    }
#ifdef Q_OS_WIN
    // (Windows 0.95.0) Qt keeps the settings file in the user's roaming application data, whatever XDG_CONFIG_HOME says;
    // here it follows XDG_CONFIG_HOME as on Linux, so that every child start has settings of its own (as in v0940c)
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, qEnvironmentVariable("XDG_CONFIG_HOME"));
#endif
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0950fTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0950fTest"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    if (childFirst) {
        // a start of the program with the settings of this folder: the language it takes
        if (argc > 2 && QByteArray(argv[2]) == "used")
            QSettings().setValue(QStringLiteral("app/firstStartDone"), true);
        language::install();
        AppSettings::instance().load();
        std::printf("language=%s\nsetting=%s\nmenu=%s\n", qPrintable(language::active()), qPrintable(AppSettings::instance().language),
                    qPrintable(QCoreApplication::translate("qb::MainWindow", "&File")));
        return 0;
    }
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR);
    AppSettings::instance().load();
    AppSettings::instance().welcomeShown = true;
    AppSettings::instance().spellCheck = false;
    AppSettings::instance().backupOnClose = false;
    AppSettings::instance().backupOnOpen = false;

    listAndMarks();
    firstStart();
    interfaceTexts(src);
    documents(src);
    objectChoices(src);
    pluralForms();
    dropDowns();

    std::printf("\n%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
