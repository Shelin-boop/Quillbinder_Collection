// 0.114.0, Project > Check and Clean Up...: the part that only looks (core/ProjectCheck.h), and the part that puts files aside (core/ProjectCleanup.h).
//
//   sentences  how texts are cut into sentences and compared, what a file of a project says, the names of sync programs' copies, the rule for backups
//   hidden     a project with a history by chance: passages were taken out, moved, reworded, documents deleted, and its backups, snapshots, and copies lie
//              around. Everything that is gone has to be found, and nothing else. In Markdown, in RTF, and encrypted
//   untouched  not one byte, date, or name of the project, its backups, and the other folders is another one after the look, and nothing new lies anywhere
//   copies     backups of other projects, of an earlier title, without a key, damaged, cut off, made by a sync program; other copies of the folder
//   trial      a copy of a project that was encrypted before 0.113, changed over, and shared, on a device that has no access: the six words, the old key file
//   rubbish    pictures, fonts, layouts, and leftovers that nothing uses, and those that something does; files that are not in order
//   window     the window, in English and German: looking, choosing, cleaning up, the way back, deleting for good, what the program asks when it opens a project;
//              and started without an open project: the project is chosen, and an encrypted one asks for the six words
//   later      the project was encrypted, decrypted, given other keys, or shared between the cleanup and its undo; no title can be read beside the backups
//   trouble    a cleanup of a small project, plain and encrypted; Stop at many moments, a full disk, files that change or go meanwhile: everything goes back
//   limits     what must not go: the last copy of a picture, what nobody can read, a missing text, what is shared with other devices
//   names      a backup folder that a link leads to, and one folder under two names: one list, and nothing left behind after Undo
//   fonts      a font beside the backups stays as long as a backup that lies aside needs it
//   crash      the program ends without a word at many moments; the next opening brings the files back
//   held       (Windows) files that another program has open, paths of more than 260 characters, a backup folder with two names, the root of a drive
//   xvfb-run -a ./qb_v0114c_tests /tmp/shots       (QB_V0114C_PART=...: one part; QB_V0114C_SEED=<n>: the same project once more)
// Exit code = number of failed checks.
static const char *kSuite = "v0114c";
#include "keys_window_fixture.h"

#include "core/DecryptCopy.h"
#include "core/BackupFonts.h"
#include "core/FontFile.h"
#include "core/OldPassages.h"
#include "core/OldVersion.h"
#include "core/Paths.h"
#include "core/ProjectCheck.h"
#include "core/ProjectCleanup.h"
#include "core/SafeSave.h"
#include "core/Snapshots.h"
#include "core/Zip.h"
#include "text/MarkdownIO.h"
#include "text/RtfIO.h"
#include "text/TextUtil.h"
#include "ui/Language.h"
#include "ui/ProjectCheckDialog.h"

#include <QAction>
#include <QClipboard>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QRandomGenerator>
#include <QTabWidget>
#include <QTextBrowser>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#undef far
#undef small
#endif

namespace check_ = qb::projectcheck;
namespace clean_ = qb::cleanup;
using check_::Area;
using check_::What;

static QByteArray bytes(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static bool put(const QString &path, const QByteArray &b)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(b) == b.size();
}

// the folder of the program's own data in this run (Windows does not go by HOME)
static QString ownHome;

// Hears of every file that comes, goes, or gets another name in these folders, also of one that is there only for a moment (a lock, a file in the making)
class Watch
{
public:
    explicit Watch(const QStringList &folders)
    {
        QStringList l = folders;
        for (const QString &f : folders) {
            QDirIterator it(f, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext())
                l << it.next();
        }
        m_failed = m_w.addPaths(l);
        QObject::connect(&m_w, &QFileSystemWatcher::directoryChanged, &m_w, [this](const QString &d) { m_heard << d; });
    }
    QStringList heard()
    {
        QTest::qWait(60);
        return m_heard + m_failed;
    }

private:
    QFileSystemWatcher m_w;
    QStringList m_heard, m_failed;
};

static int count(const check_::Result &r, Area a)
{
    const check_::AreaSum *s = r.area(a);
    return s ? s->files : 0;
}

// ---------------------------------------------------------------------------------------------------------------------

static void sentences(const QString &)
{
    const auto cut = [](const QString &t) { return check_::sentencesOf(t).join(QLatin1Char('|')); };
    check(cut(QS("One. Two! Three?\nFour")) == QS("One. |Two! |Three?|\n|Four"), QS("a text is cut into its sentences"), cut(QS("One. Two! Three?\nFour")));
    check(cut(QS("\"Come in,\" she said. \"Now!\" He went.")) == QS("\"Come in,\" she said. |\"Now!\" |He went."), QS("... the closing marks belong to the sentence"));
    check(cut(QS("It was 3.5 km to www.example.org... He sighed.")) == QS("It was 3.5 km to www.example.org... |He sighed."), QS("... a point in a number or an address ends nothing"));
    check(cut(QString::fromUtf8("他来了。她走了。")).count(QLatin1Char('|')) == 1, QS("... Chinese, which has no spaces"));
    QRandomGenerator g(7);
    bool same = true;
    for (int n = 0; n < 2000; ++n) {
        static const QString signs = QString::fromUtf8("ab ..!?\n\"“”’) 1.,…\u2028。");
        QString t;
        for (int i = g.bounded(40); i > 0; --i)
            t += signs.at(g.bounded(int(signs.size())));
        same = same && check_::sentencesOf(t).join(QString()) == t;
    }
    check(same, QS("put together again, the sentences are the text (2,000 by chance)"));
    using check_::compared;
    check(compared(QString::fromUtf8("  “Don’t  go,”\u00A0she said… ")) == compared(QS("\"Don't go,\" she said...")), QS("spaces and the form of the marks do not count"));
    check(compared(QS("Come, here.")) != compared(QS("Come here.")) && compared(QS("He went")) != compared(QS("he went")), QS("... a comma and a capital letter do"));
    check(compared(QS(" -- * * * ")).isEmpty() && !compared(QS("7")).isEmpty(), QS("... and a line without a letter or a digit is no sentence"));
    check(compared(QString::fromUtf8("Cafe\u0301")) == compared(QString::fromUtf8("Café")), QS("... two ways to write an accent are one"));

    // what a file says
    const auto all = [](const QList<check_::Piece> &l) {
        QStringList out;
        for (const check_::Piece &p : l)
            out << QString::number(int(p.what)) + QLatin1Char(':') + p.id + QLatin1Char(':') + p.text;
        return out.join(QLatin1Char('|'));
    };
    const QString md = all(check_::piecesOf(QS("content/a1/text.md"), "# Dawn\nThe **heron** {>>is it one?<<}waited at {==the weir==}{>>which one<<}.\n"));
    check(md.contains(QS("0:a1:Dawn\nThe heron waited at the weir.")) && md.contains(QS("2:a1:is it one?")) && md.contains(QS("2:a1:which one")), QS("Markdown: the text without its marks, the comments apart"), md);
    QTextDocument doc;
    md::read(QS("The *heron* {==waited==}{>>which one<<} there."), &doc, Formatting());
    const QString rtf = all(check_::piecesOf(QS("content/a1/notes.rtf"), rtf::write(&doc, Formatting())));
    check(rtf.contains(QS("1:a1:The heron waited there.")) && rtf.contains(QS("which one")), QS("RTF: the same"), rtf);
    const QString json = all(check_::piecesOf(QS("objects/characters/o1.json"), R"({"id":"o1","category":"characters","name":"Marta","modified":"2026-12-30T10:00:00","fields":{"history":"Grew up by the river.","friends":["x"]}})"));
    check(json.contains(QS("Grew up by the river.")) && json.contains(QS("Marta")) && !json.contains(QS("2026")), QS("an object: its name and its fields, no dates"), json);

    // names of sync programs
    const QList<QPair<QString, QString>> names{
        {QS("settings/spare-copy-Workshop-safeBackup-0001.qbx"), QS("settings/spare-copy.qbx")},
        {QS("settings/spare-copy-2-laptop.example-safeBackup-0002.qbx"), QS("settings/spare-copy-2.qbx")},
        {QS("settings/lock-Workshop-safeBackup-0001"), QS("settings/lock")},
        {QS("settings/ui-0123456789abcdef-old-pc-safeBackup-0001.json"), QS("settings/ui-0123456789abcdef.json")},
        {QS("content/1a2b/text-Workshop-safeBackup-0001.md"), QS("content/1a2b/text.md")},
        {QS("content/1a2b/notes-my-pc-safeBackup-0012.rtf"), QS("content/1a2b/notes.rtf")},
        {QS("content/1a2b/text.sync-conflict-20261230-153502-ABCDEFG.md"), QS("content/1a2b/text.md")},
        {QS("content/1a2b/text (conflicted copy 2026-12-30 153502).md"), QS("content/1a2b/text.md")},
        {QS("content/1a2b/text (Marta's conflicted copy 2026-12-30).md"), QS("content/1a2b/text.md")},
        {QS("content/1a2b/text-LAPTOP7.md"), QS("content/1a2b/text.md")},
        {QS("content/1a2b/text (1).md"), QS("content/1a2b/text.md")},
        {QS("The Weir-Workshop-safeBackup-0001.qbx"), QS("The Weir.qbx")},
        {QS("content/1a2b/text.md"), QString()}, {QS("content/1a2b/images/a-b.png"), QString()}, {QS("snapshots/1a2b/20261230-153502.md"), QString()}, {QS("settings/spare-copy-2.qbx"), QString()},
        {QS("settings/conflicts/content-1a2b-text (other version 2026-12-30 15-35-02).md"), QString()}, {QS("The Conflict (Part One).qbx"), QString()}, {QS("settings/ui-0123456789abcdef.json"), QString()}};
    QStringList wrong;
    for (const auto &[name, want] : names)
        if (check_::originalOf(name) != want)
            wrong << name + QS(" -> ") + check_::originalOf(name);
    check(wrong.isEmpty(), QS("copies by OneDrive, Syncthing, Dropbox, Nextcloud, and Google Drive are known by their names, and nothing else is taken for one"), wrong.join(QLatin1Char('\n')));

    check(check_::relativeTo(QS("Z:/"), QS("Z:/content/a1/text.md")) == QLatin1String("content/a1/text.md") && check_::relativeTo(QS("/"), QS("/content/a1/text.md")) == QLatin1String("content/a1/text.md")
              && check_::relativeTo(QS("C:/The Weir.quillbinder"), QS("C:/The Weir.quillbinder/content/a1/text.md")) == QLatin1String("content/a1/text.md"),
          QS("a file's path in a folder, also at the root of a drive"));

    // which backups stay
    const QDate today(2026, 12, 30);
    QList<QDateTime> when;
    for (int d = 0; d < 1200; ++d)
        for (int h : {21, 15, 9})
            when << QDateTime(today.addDays(-d), QTime(h, 0));
    const QList<bool> stays = check_::keptByRule(when, today);
    QSet<QString> days, months, years;
    int n = 0, newest = 0;
    for (int i = 0; i < when.size(); ++i) {
        n += stays.at(i) ? 1 : 0;
        newest += i < 10 && stays.at(i) ? 1 : 0;
        if (stays.at(i) && when.at(i).time().hour() == 21) {
            days << when.at(i).toString(QS("yyyy-MM-dd"));
            months << when.at(i).toString(QS("yyyy-MM"));
            years << when.at(i).toString(QS("yyyy"));
        }
    }
    bool everyDay = true, everyMonth = true;
    for (int d = 0; d <= 30; ++d)
        everyDay = everyDay && days.contains(today.addDays(-d).toString(QS("yyyy-MM-dd")));
    for (int m = 0; m < 12; ++m)
        everyMonth = everyMonth && months.contains(today.addMonths(-m).toString(QS("yyyy-MM")));
    check(newest == 10 && everyDay && everyMonth && years.size() == 4 && n < 70, QS("of 3,600 backups the rule keeps the newest ten and the last of each day, month, and year (%1)").arg(n));
}

// ---------------------------------------------------------------------------------------------------------------------
// a history by chance

static QRandomGenerator *dice = nullptr;

static QString sentence(int words = 0)
{
    static const QStringList syllables = QS("ba be bi bo bu da de di do du fa fe fi ga ge go ha he hi ka ke ko la le li lo lu ma me mi mo mu na ne ni no pa pe po ra re ri ro sa se si so ta te ti to va ve vi wa we wi").split(QLatin1Char(' '));
    static QStringList vocabulary;
    if (vocabulary.isEmpty()) {
        QRandomGenerator g(1);
        for (int i = 0; i < 1500; ++i) {
            QString w;
            for (int k = 2 + g.bounded(3); k > 0; --k)
                w += syllables.at(g.bounded(int(syllables.size())));
            vocabulary << w;
        }
    }
    QStringList l;
    for (int n = words > 0 ? words : 6 + dice->bounded(12); n > 0; --n)
        l << vocabulary.at(dice->bounded(int(vocabulary.size())));
    l.first()[0] = l.first().at(0).toUpper();
    if (l.size() > 5 && dice->bounded(3) == 0)
        l[2] += QLatin1Char(',');
    return l.join(QLatin1Char(' ')) + (dice->bounded(8) == 0 ? QS("?") : QS("."));
}

static QString paragraph() { QStringList l; for (int n = 3 + dice->bounded(4); n > 0; --n) l << sentence(); return l.join(QLatin1Char(' ')); }

struct Story { // what the test knows of the project, apart from the program
    QMap<QString, QStringList> texts, notes; // document -> paragraphs
    QMap<QString, QString> synopses, titles;
    QStringList ids; // in the order in which they were made (the ids themselves are others in every run)
    QStringList everything() const
    {
        QStringList l;
        for (const auto *m : {&texts, &notes})
            for (const QStringList &t : *m)
                l << t;
        l << synopses.values() << titles.values();
        return l;
    }
    QSet<QString> sentences() const
    {
        QSet<QString> s;
        for (const QString &t : everything())
            for (const QString &x : check_::sentencesOf(t))
                s << check_::compared(x);
        s.remove(QString());
        return s;
    }
};

static void setText(Project *p, const QString &id, bool notes, const QStringList &paragraphs)
{
    QTextDocument *d = notes ? p->docs()->notes(id) : p->docs()->text(id);
    QTextCursor c(d);
    c.select(QTextCursor::Document);
    c.insertText(paragraphs.join(QLatin1Char('\n')));
}

static QString backUpAs(Project *p, const QString &dir, const QDateTime &when)
{
    QString err, zip;
    QDir().mkpath(dir);
    if (!backup::backupProject(p, dir, 0, &zip, &err)) {
        check(false, QS("(a backup)"), err);
        return QString();
    }
    // (made in this second, for the test on an earlier day)
    QString name = QFileInfo(zip).fileName();
    name.replace(QRegularExpression(QS("\\d{4}-\\d{2}-\\d{2} \\d{2}-\\d{2}-\\d{2}( \\(\\d+\\))?")), when.toString(QS("yyyy-MM-dd HH-mm-ss")));
    const QString to = dir + QLatin1Char('/') + name;
    QFile::rename(zip, to);
    return to;
}

static check_::Options optionsOf(Project *p, const QString &backups)
{
    check_::Options o = check_::optionsFor(p, backups);
    o.unlock = [](const QStringList &ids) { return unlockForKeyIds(ids) || pk::openForKeyIds(ids); };
    return o;
}

static QSet<QString> sentencesIn(const check_::Result &r)
{
    QSet<QString> s;
    for (const check_::Finding &f : r.findings)
        for (const check_::Passage &p : f.passages)
            for (const QString &x : check_::sentencesOf(p.text))
                s << check_::compared(x);
    s.remove(QString());
    return s;
}

// the bytes of every file below a folder, by their names there
static QMap<QString, QByteArray> contentsBelow(const QString &folder)
{
    QMap<QString, QByteArray> m;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        m.insert(f.mid(folder.size() + 1), bytes(f));
    }
    return m;
}
static QMap<QString, QByteArray> bytesBelow(const QString &folder) // (their checksums)
{
    QMap<QString, QByteArray> m = contentsBelow(folder);
    for (QByteArray &b : m)
        b = QCryptographicHash::hash(b, QCryptographicHash::Sha256);
    return m;
}

// The sentences of the collection "Old Passages", read without the program's own code for it
static QSet<QString> collected(const QString &projectFolder)
{
    QSet<QString> s;
    const QDir d(projectFolder + QS("/tooldata/old-passages"));
    for (const QString &n : d.entryList({QS("*.json")}, QDir::Files)) {
        QByteArray data;
        QString why;
        if (!vault::readFile(d.filePath(n), &data, &why))
            continue;
        const QJsonObject o = QJsonDocument::fromJson(data).object();
        for (const QJsonValue &p : o.value(QS("passages")).toArray())
            for (const QJsonValue &t : p.toObject().value(QS("texts")).toArray())
                for (const QJsonValue &x : t.toObject().value(QS("sentences")).toArray())
                    s << check_::compared(x.toString());
    }
    return s;
}

// what differs between two states of a folder: "+" new, "-" gone, "*" another content
static QStringList differs(const QMap<QString, QByteArray> &a, const QMap<QString, QByteArray> &b, const QStringList &but = {})
{
    QStringList l;
    const auto left = [&](const QString &f) { return std::any_of(but.begin(), but.end(), [&](const QString &x) { return f.contains(x); }); };
    for (auto it = a.cbegin(); it != a.cend(); ++it)
        if (!b.contains(it.key()) && !left(it.key()))
            l << QS("-") + it.key();
        else if (b.value(it.key()) != it.value() && !left(it.key()))
            l << QS("*") + it.key();
    for (auto it = b.cbegin(); it != b.cend(); ++it)
        if (!a.contains(it.key()) && !left(it.key()))
            l << QS("+") + it.key();
    return l;
}

// Whether each text of the project is what the test knows of it. "" when it is
static QString textsDiffer(Project *p, const Story &now)
{
    for (const QString &id : now.ids) {
        QByteArray text, notes;
        QString why;
        if (!vault::readFile(p->docs()->textPath(id), &text, &why) || !vault::readFile(p->docs()->notesPath(id), &notes, &why))
            return id + QS(": ") + why;
        const auto plain = [&](const QByteArray &data, const QString &file) {
            QString s;
            for (const check_::Piece &x : check_::piecesOf(file, data))
                s += x.text;
            return s.simplified();
        };
        for (const auto &[is, has] : {qMakePair(plain(text, QS("content/%1/text.md").arg(id)), now.texts.value(id).join(QLatin1Char(' ')).simplified()), qMakePair(plain(notes, QS("content/%1/notes.md").arg(id)), now.notes.value(id).join(QLatin1Char(' ')).simplified())}) {
            int at = 0;
            while (at < is.size() && at < has.size() && is.at(at) == has.at(at))
                ++at;
            if (is != has)
                return QS("%1: %2 | %3").arg(id, is.mid(qMax(0, at - 30), 90), has.mid(qMax(0, at - 30), 90));
        }
        if (!p->item(id) || p->item(id)->title != now.titles.value(id) || p->item(id)->synopsis != now.synopses.value(id))
            return id + QS(": another title or synopsis");
    }
    return QString();
}

// The cleanup of a project with such a history: everything that can go goes. Then the way back, or for good
static void tidy(Project *p, const QString &under, const QString &backups, Story &now, const QSet<QString> &gone, const QSet<QString> &ever)
{
    const check_::Options o = optionsOf(p, backups);
    const check_::Result before = check_::look(o);
    clean_::Wanted w = clean_::suggested(p, before);
    w.snapshots = clean_::Wanted::None;
    // (harder than the rule: every backup goes, those of the last days as well)
    w.backups.clear();
    for (const check_::Copy &c : before.copies)
        if (c.backup)
            w.backups << c.path;
    const QMap<QString, QByteArray> was = bytesBelow(under);
    const QList<clean_::Thing> things = clean_::thingsOf(p, before, w);
    const clean_::Outcome out = clean_::cleanUp(p, o, before, w);
    check(out.ok && out.error.isEmpty() && out.moved.left.isEmpty() && out.moved.files == things.size() && things.size() >= 8, QS("... cleaned up: %1 files put aside").arg(things.size()), out.error + out.moved.left.join(QLatin1Char('\n')));
    QSet<QString> has = collected(p->folderPath());
    QSet<QString> missed = gone - has;
    check(missed.isEmpty() && out.after.findings.isEmpty(), QS("... every sentence that only an old copy had is in the collection (%1)").arg(has.size()), QStringList(missed.values()).mid(0, 5).join(QLatin1Char('\n')));
    check((has & now.sentences()).isEmpty(), QS("... and none that is in the project"));
    QString wrong = textsDiffer(p, now);
    check(wrong.isEmpty(), QS("... the project's own texts, titles, and synopses are what they were"), wrong);
    QMap<QString, QByteArray> is = bytesBelow(under);
    QStringList l;
    for (const clean_::Thing &t : things) {
        const QString rel = t.path.mid(under.size() + 1);
        if (is.contains(rel))
            l << rel;
        else if (std::none_of(is.keyBegin(), is.keyEnd(), [&](const QString &f) { return f.contains(QS("Quillbinder put aside #")) && f.endsWith(QLatin1Char('/') + t.rel) && is.value(f) == was.value(rel); }))
            l << QS("not aside: ") + rel;
    }
    check(l.isEmpty(), QS("... each of them lies aside, byte for byte, and nowhere else"), l.join(QLatin1Char('\n')));
    const check_::Result again = check_::look(o);
    check(again.ok && again.findings.isEmpty() && again.kept.size() == out.passages && std::none_of(again.copies.begin(), again.copies.end(), [](const check_::Copy &c) { return c.aside; }),
          QS("... looked at once more, nothing is missing, and what was put aside is no backup any more"), QS("%1 %2").arg(again.kept.size()).arg(out.passages));
    if (dice->bounded(2) == 0) {
        const clean_::Report back = clean_::undo(p, out.first);
        const QStringList d = differs(was, bytesBelow(under), {QS("/tooldata/old-passages/"), QFileInfo(out.backup).fileName(), QS("/index.json"), QS(".quillbinder/The Weir.qbx"), QS("/settings/")});
        QStringList settings;
        for (auto it = was.cbegin(); it != was.cend(); ++it)
            if (it.key().contains(QS("/settings/conflicts/")) && bytesBelow(under).value(it.key()) != it.value())
                settings << it.key();
        check(back.ok && back.files == things.size() && d.isEmpty() && settings.isEmpty(), QS("Undo: everything is where it was, byte for byte"), back.left.join(QLatin1Char('\n')) + (d + settings).join(QLatin1Char('\n')));
        check(QDir(backups).entryList({QS("Quillbinder put aside*")}, QDir::Dirs).isEmpty() && clean_::noted(p->folderPath()).isEmpty(), QS("... and the folder where it lay is gone"));
        const check_::Result r = check_::look(o);
        QStringList titles = r.snapshotTitles.values();
        titles.removeAll(QS("Before the storm"));
        check(r.snapshots == before.snapshots && titles.isEmpty(), QS("... the snapshots have their titles again (%1)").arg(r.snapshots));
        return;
    }
    // a passage that was in the project goes now: only what lies aside has it (the newest backup is taken away for the test). It is one that an
    // old copy has: what was written after the last of them lies in no file that was put aside, and nothing can keep it
    QString id, last;
    for (const QString &d : std::as_const(now.ids)) {
        for (int i = int(now.texts[d].size()) - 1; i >= 0 && id.isEmpty() && now.texts[d].size() > 1; --i) {
            const QStringList l = check_::sentencesOf(now.texts[d].at(i));
            if (std::all_of(l.begin(), l.end(), [&](const QString &x) { const QString c = check_::compared(x); return c.isEmpty() || ever.contains(c); })) {
                id = d;
                last = now.texts[d].takeAt(i);
            }
        }
        if (!id.isEmpty())
            break;
    }
    if (id.isEmpty()) {
        check(false, QS("(a passage that an old copy has, too)"));
        return;
    }
    setText(p, id, false, now.texts[id]);
    QString err;
    p->save(&err);
    QFile::remove(out.backup);
    const clean_::Outcome end = clean_::deleteAside(p, o, out.first);
    has = collected(p->folderPath());
    QStringList lost;
    for (const QString &s : check_::sentencesOf(last))
        if (const QString c = check_::compared(s); !has.contains(c) && !now.sentences().contains(c))
            lost << c;
    check(end.ok && end.moved.files == things.size() && lost.isEmpty(), QS("Delete for good: a passage that went out of the project since then is kept before"), end.error + lost.join(QLatin1Char('\n')));
    missed = gone - has;
    check(missed.isEmpty() && QDir(backups).entryList({QS("Quillbinder put aside*")}, QDir::Dirs).isEmpty(), QS("... and everything that was put aside is gone, and every sentence of it is kept"));
    wrong = textsDiffer(p, now);
    check(wrong.isEmpty(), QS("... the project's texts are what they were"), wrong);
}

static void history(const QString &under, const QString &name, StorageFormat format, bool sealed)
{
    const QString backups = under + QS("/backups");
    QDir().mkpath(under);
    QString err;
    auto p = Project::create(under, QS("The Weir"), &err);
    if (!p) {
        check(false, QS("(a project)"), err);
        return;
    }
    if (format == StorageFormat::Rtf)
        p->docs()->convertStorage(format, &err);
    Story now;
    const auto add = [&] {
        BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, sentence(3));
        now.ids << t->id;
        now.titles[t->id] = t->title;
        for (int i = 4 + dice->bounded(6); i > 0; --i)
            now.texts[t->id] << paragraph();
        now.notes[t->id] << paragraph();
        now.synopses[t->id] = t->synopsis = sentence();
        setText(p.get(), t->id, false, now.texts[t->id]);
        setText(p.get(), t->id, true, now.notes[t->id]);
        return t->id;
    };
    for (int i = 0; i < 12; ++i)
        add();
    p->save(&err);
    QString index = p->indexPath();
    if (sealed) {
        p.reset();
        const pk::Created made = pk::create(QS("K7T2M"), QS("The Weir"));
        const QString folder = QFileInfo(index).absolutePath();
        const bool ok = made.ok && pk::writeFiles(folder, made.files, &err) && encryptFolder(folder, made.recipients, {}, &err, made.set);
        check(ok, QS("(it is encrypted)"), made.error + err);
        for (const QString &q : QDir(folder).entryList({QS("*.qbx")}, QDir::Files))
            index = folder + QLatin1Char('/') + q;
        p = Project::open(index, &err);
        if (!p) {
            check(false, QS("(it opens)"), err);
            return;
        }
    }
    QSet<QString> ever;      // every sentence that lies in an old copy
    QMap<QString, QSet<QString>> beside; // ... in the snapshots and sync copies of a document: they go with it when the Trash is emptied
    QSet<QString> removed;   // passages taken out as a whole: they have to be shown as new
    QDateTime day = QDateTime::currentDateTime().addDays(-40);
    for (int step = 0; step < 14; ++step) {
        day = day.addDays(2).addSecs(dice->bounded(3000));
        const QStringList ids = now.ids;
        const QString a = ids.at(dice->bounded(int(ids.size()))), b = ids.at(dice->bounded(int(ids.size())));
        // where the state of now goes: a backup, a snapshot, a copy that a sync program or a save put aside, or a copy of the folder
        const QString ending = p->docs()->extension();
        const QString file = p->docs()->textPath(a);
        p->save(&err);
        switch (step % 7) {
        case 0: case 2: case 5:
            backUpAs(p.get(), backups, day);
            ever |= now.sentences();
            for (const QSet<QString> &s : std::as_const(beside)) // (a backup has the snapshots and everything that lies beside a text, too)
                ever |= s;
            break;
        case 1:
            if (snapshots::take(p.get(), a, QS("Before the storm"), &err)) {
                for (const QString &t : std::as_const(now.texts[a]))
                    for (const QString &s : check_::sentencesOf(t))
                        beside[a] << check_::compared(s);
            }
            break;
        case 3:
            put(p->contentDir(a) + QS("/text-Workshop-safeBackup-0001") + QS(".") + QFileInfo(file).suffix(), bytes(file));
            for (const QString &t : std::as_const(now.texts[a]))
                for (const QString &s : check_::sentencesOf(t))
                    beside[a] << check_::compared(s);
            break;
        case 4: {
            const QString nf = p->docs()->notesPath(a);
            put(p->settingsDir() + QS("/conflicts/content-%1-notes (other version %2).%3").arg(a, day.toString(QS("yyyy-MM-dd HH-mm-ss")), QFileInfo(nf).suffix()), bytes(nf));
            for (const QString &t : std::as_const(now.notes[a]))
                for (const QString &s : check_::sentencesOf(t))
                    ever << check_::compared(s);
            break;
        }
        case 6: {
            const QString copy = under + QS("/The Weir (old version %1).quillbinder").arg(step);
            if (!oldversion::putAside(p->folderPath(), copy, {}, &err))
                check(false, QS("(a copy beside it)"), err);
            ever |= now.sentences();
            for (const QSet<QString> &s : std::as_const(beside))
                ever |= s;
            break;
        }
        }
        // ... and what the writer does then
        switch (dice->bounded(6)) {
        case 0: case 1: { // a passage goes for good
            const int at = dice->bounded(int(now.texts[a].size()));
            const QString gone = now.texts[a].takeAt(at);
            for (const QString &s : check_::sentencesOf(gone))
                removed << check_::compared(s);
            setText(p.get(), a, false, now.texts[a]);
            break;
        }
        case 2: { // a passage moves to another document, or from the text to the notes
            if (now.texts[a].size() < 2)
                break;
            const QString moved = now.texts[a].takeFirst();
            now.notes[b] << moved;
            setText(p.get(), a, false, now.texts[a]);
            setText(p.get(), b, true, now.notes[b]);
            break;
        }
        case 3: { // a sentence is worded in another way
            QStringList words = now.texts[a].first().split(QLatin1Char(' '));
            words[words.size() / 2] = QS("another");
            now.texts[a].first() = words.join(QLatin1Char(' '));
            setText(p.get(), a, false, now.texts[a]);
            break;
        }
        case 4: // new text, a new synopsis
            now.texts[a] << paragraph();
            setText(p.get(), a, false, now.texts[a]);
            now.synopses[b] = p->item(b)->synopsis = sentence();
            p->markIndexDirty();
            break;
        case 5: { // a document goes, and the Trash is emptied
            if (now.texts.size() < 6)
                break;
            p->model()->moveToTrash({p->item(a)});
            p->model()->emptyTrash(&err);
            now.texts.remove(a);
            now.notes.remove(a);
            now.synopses.remove(a);
            now.titles.remove(a);
            now.ids.removeAll(a);
            beside.remove(a);
            add();
            break;
        }
        }
    }
    p->save(&err);
    const check_::Result r = check_::look(optionsOf(p.get(), backups));
    check(r.ok && r.problems.isEmpty(), QS("%1: the look goes through, and every file can be read").arg(name), r.error + (r.problems.isEmpty() ? QString() : r.problems.first().file + r.problems.first().reason));
    int read = 0;
    for (const check_::Copy &c : r.copies)
        read += c.state == check_::Copy::Compared ? 1 : 0;
    check(read == r.copies.size() && read == 8, QS("... all of its %1 backups and copies were compared").arg(r.copies.size()));
    const QSet<QString> have = now.sentences(), found = sentencesIn(r);
    for (const QSet<QString> &s : std::as_const(beside))
        ever |= s;
    ever.remove(QString());
    const QSet<QString> gone = ever - have;
    const QSet<QString> missed = gone - found, tooMuch = found - gone;
    check(gone.size() > 10 && missed.isEmpty(), QS("... each of the %1 sentences that only an old copy has was found").arg(gone.size()), QStringList(missed.values()).mid(0, 5).join(QLatin1Char('\n')));
    check(tooMuch.isEmpty(), QS("... and nothing that is still in the project"), QStringList(tooMuch.values()).mid(0, 5).join(QLatin1Char('\n')));
    // the passages that were taken out are not taken for earlier wordings
    QSet<QString> asNew;
    for (const check_::Finding &f : r.findings)
        for (const check_::Passage &x : f.passages)
            if (!x.similar)
                for (const QString &s : check_::sentencesOf(x.text))
                    asNew << check_::compared(s);
    const QSet<QString> hidden = ((removed & gone) - asNew);
    check(hidden.isEmpty(), QS("... none of the passages that were taken out is hidden as an earlier wording (%1 sentences)").arg((removed & gone).size()), QStringList(hidden.values()).mid(0, 5).join(QLatin1Char('\n')));
    int words = 0;
    for (const QStringList &t : std::as_const(now.texts))
        for (const QString &x : t)
            words += int(x.split(QLatin1Char(' '), Qt::SkipEmptyParts).size());
    check(r.documents >= now.texts.size() && qAbs(r.words - words) <= words / 100, QS("... it counts the words of the texts (%1)").arg(r.words), QString::number(words));
    tidy(p.get(), under, backups, now, gone, ever);
}

static void hidden(const QString &w)
{
    const quint32 seed = qEnvironmentVariableIsSet("QB_V0114C_SEED") ? qEnvironmentVariableIntValue("QB_V0114C_SEED") : QRandomGenerator::global()->generate() % 1000000;
    std::printf("      seed %u\n", seed);
    QRandomGenerator g(seed);
    dice = &g;
    history(w + QS("/md"), QS("Markdown"), StorageFormat::Markdown, false);
    history(w + QS("/md2"), QS("Markdown, once more"), StorageFormat::Markdown, false);
    history(w + QS("/rtf"), QS("RTF"), StorageFormat::Rtf, false);
    history(w + QS("/sealed"), QS("encrypted"), StorageFormat::Markdown, true);
}

// ---------------------------------------------------------------------------------------------------------------------

struct Seen {
    qint64 size = 0;
    QDateTime changed;
    QByteArray sha;
    bool operator==(const Seen &o) const { return size == o.size && changed == o.changed && sha == o.sha; }
};
static QMap<QString, Seen> everyFile(const QString &folder)
{
    QMap<QString, Seen> m;
    QDirIterator it(folder, QDir::Files | QDir::Dirs | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        const QFileInfo fi = it.fileInfo();
        m.insert(f, fi.isDir() ? Seen() : Seen{fi.size(), fi.lastModified(), QCryptographicHash::hash(bytes(f), QCryptographicHash::Sha256)});
    }
    return m;
}
static QStringList changes(const QMap<QString, Seen> &before, const QMap<QString, Seen> &after)
{
    QStringList l;
    for (auto it = before.begin(); it != before.end(); ++it)
        if (!after.contains(it.key()))
            l << QS("gone: ") + it.key();
        else if (!(after.value(it.key()) == it.value()))
            l << QS("changed: ") + it.key();
    for (auto it = after.begin(); it != after.end(); ++it)
        if (!before.contains(it.key()))
            l << QS("new: ") + it.key();
    return l;
}

static void untouched(const QString &w)
{
    QRandomGenerator g(3);
    dice = &g;
    {
        // (the watch itself: it hears of a file that is there for a moment only)
        QDir().mkpath(w + QS("/watched/below"));
        Watch x({w + QS("/watched")});
        QTest::qWait(30); // (a folder's date in whole milliseconds)
        put(w + QS("/watched/below/a.lock"), "x");
        QFile::remove(w + QS("/watched/below/a.lock"));
        check(!x.heard().isEmpty(), QS("(a lock file that comes and goes would be noticed)"));
    }
    for (const bool sealed : {false, true}) {
        const QString at = w + (sealed ? QS("/sealed") : QS("/plain")), backups = at + QS("/backups"), drive = at + QS("/a drive");
        QString index = make(at, QS("The Weir"), QS("The heron waited. The water rose."));
        QString err;
        const QString folder = QFileInfo(index).absolutePath();
        put(folder + QS("/content/gone/images/old.png"), "\x89PNG\r\n\x1a\nabc");
        // as a copy of a shared project has it: the folder of the sharing, its state, and a text that was kept
        put(folder + QS("/livesync/authority.json"), R"({"host":"another-device","uuid":"0b0e2f0e-7a0f-4a0c-9f53-6d8f3b6a2f11","name":"The Weir"})");
        put(folder + QS("/livesync/state.json"), "{}");
        put(folder + QS("/livesync/protective/%1/1798620000000-7/text.md").arg(QS("someid")), "Only Live Sync has this one.");
        // ... and what the repair of a sharing that is not there any more put aside, and a recovery draft
        put(folder + QS("/livesync-local/earlier/2026-12-30-181500/authority.json"), "{}");
        put(folder + QS("/livesync-local/earlier/2026-12-30-181500/protective/%1/1798610000000-3/text.md").arg(QS("someid")), "Only the earlier sharing has this one.");
        put(folder + QS("/livesync-local/recovery/d1/draft.json"), "{}");
        put(folder + QS("/livesync-local/recovery/d1/text"), "Only the draft has this one.");
        if (sealed) {
            const pk::Created made = pk::create(QS("K7T2M"), QS("The Weir"));
            check(made.ok && pk::writeFiles(folder, made.files, &err) && encryptFolder(folder, made.recipients, {}, &err, made.set), QS("(it is encrypted)"), made.error + err);
            index = folder + QLatin1Char('/') + QDir(folder).entryList({QS("*.qbx")}, QDir::Files).value(0);
        }
        auto p = Project::open(index, &err);
        if (!p) {
            check(false, QS("(it opens)"), err);
            continue;
        }
        backUpAs(p.get(), backups, QDateTime::currentDateTime().addDays(-3));
        backUpAs(p.get(), drive + QS("/very old"), QDateTime::currentDateTime().addDays(-300));
        BinderItem *t = p->draft()->children.last();
        QTextCursor c(p->docs()->text(t->id));
        c.select(QTextCursor::Document);
        c.insertText(QS("The heron waited. It left."));
        p->save(&err);
        // (dates that cannot be the ones of today)
        for (const auto &e : everyFile(at).keys())
            if (QFile f(e); QFileInfo(e).isFile() && f.open(QIODevice::ReadWrite))
                f.setFileTime(QDateTime::currentDateTime().addDays(-2).addMSecs(-qint64(g.bounded(1000000))), QFileDevice::FileModificationTime);
        const QMap<QString, Seen> before = everyFile(at), homeBefore = everyFile(ownHome);
        check_::Options o = optionsOf(p.get(), backups);
        o.others = {drive};
        Watch watch({at});
        const check_::Result r = check_::look(o);
        const QStringList heard = watch.heard();
        const QStringList l = changes(before, everyFile(at)), home = changes(homeBefore, everyFile(ownHome));
        const QSet<QString> found = sentencesIn(r);
        check(r.ok && r.copies.size() == 2 && found.contains(QS("The water rose.")) && found.contains(QS("Only Live Sync has this one.")), QS("%1: the project, its backups, and another folder were read").arg(sealed ? QS("encrypted") : QS("plain")),
              r.error + QStringList(found.values()).join(QLatin1Char('|')));
        check(l.isEmpty() && before.size() > 15, QS("... and not one of their %1 files and folders has another size, date, content, or name").arg(before.size()), l.join(QLatin1Char('\n')));
        check(heard.isEmpty(), QS("... no lock and no other file was there even for a moment"), heard.join(QLatin1Char('\n')));
        check(home.isEmpty(), QS("... nothing new lies in the folders of the program either"), home.join(QLatin1Char('\n')));
        const check_::AreaSum *kept = r.area(Area::LiveSyncKept), *state = r.area(Area::LiveSync);
        check(kept && kept->files == 2 && state && state->files >= 5 && !check_::couldGo(Area::LiveSync), QS("... the state of Live Sync stays, the texts that it kept are listed, also those of an earlier sharing"));
        const auto whenOf = [&](const QString &sentence) {
            for (const check_::Finding &f : r.findings)
                for (const check_::Passage &x : f.passages)
                    if (x.text == sentence)
                        return f.when.toMSecsSinceEpoch();
            return qint64(-1);
        };
        check(whenOf(QS("Only Live Sync has this one.")) == 1798620000000 && whenOf(QS("Only the earlier sharing has this one.")) == 1798610000000 && whenOf(QS("Only the draft has this one.")) > 0,
              QS("... with their time, and so is the text of a recovery draft"), QS("%1 %2 %3").arg(whenOf(QS("Only Live Sync has this one."))).arg(whenOf(QS("Only the earlier sharing has this one."))).arg(whenOf(QS("Only the draft has this one."))));
        // stopped in the middle
        int steps = 0;
        const check_::Result cut = check_::look(o, [&](check_::Step, int, int, const QString &) { return ++steps < 5; });
        check(cut.stopped && !cut.ok && changes(before, everyFile(at)).isEmpty(), QS("... stopped in the middle: the same"));
    }
}

// ---------------------------------------------------------------------------------------------------------------------

static const check_::Copy *copyOf(const check_::Result &r, const QString &path)
{
    for (const check_::Copy &c : r.copies)
        if (c.path == path)
            return &c;
    return nullptr;
}

// a second name for a folder: a link, on Windows a junction (QFile::link would make a shortcut there)
static bool secondName(const QString &folder, const QString &name)
{
#ifdef Q_OS_WIN
    return QProcess::execute(QS("cmd"), {QS("/c"), QS("mklink"), QS("/J"), QDir::toNativeSeparators(name), QDir::toNativeSeparators(folder)}) == 0;
#else
    return QFile::link(folder, name);
#endif
}

static void copies(const QString &w)
{
    {
        // what is hidden at first as an earlier wording, and what is not
        QString err;
        auto p = Project::open(make(w + QS("/words"), QS("Words"), QS("There were eleven letters in the box, and one of them was for her. Mara lit the lamp at five, as every evening. The box was made of oak, and somebody had burned a ship into its lid.")), &err);
        backUpAs(p.get(), w + QS("/words/backups"), QDateTime::currentDateTime().addDays(-2));
        setText(p.get(), p->draft()->children.last()->id, false, {QS("There were eleven letters in the box. Mara lit the lamp at five, as she did every evening.")});
        p->save(&err);
        QStringList shown, hidden;
        for (const check_::Finding &f : check_::look(optionsOf(p.get(), w + QS("/words/backups"))).findings)
            for (const check_::Passage &x : f.passages)
                (x.similar ? hidden : shown) << x.text;
        check(shown.join(QLatin1Char('|')).contains(QS("one of them was for her")) && shown.join(QLatin1Char('|')).contains(QS("burned a ship")), QS("a sentence that lost its second half is shown, not hidden as an earlier wording"), hidden.join(QLatin1Char('|')));
        setText(p.get(), p->draft()->children.last()->id, false, {QS("There were eleven letters in the box, and one of them was for her. Mara lit the lamp at five, as she did every evening. The box was made of oak, and somebody had burned a ship into its lid.")});
        p->save(&err);
        const check_::Result r = check_::look(optionsOf(p.get(), w + QS("/words/backups")));
        check(r.findings.size() == 1 && r.findings.first().newWords == 0 && r.findings.first().passages.size() == 1, QS("... one that only got two more words is an earlier wording"), QStringList(sentencesIn(r).values()).join(QLatin1Char('|')));
    }
    const QDateTime now = QDateTime::currentDateTime();
    const QString backups = w + QS("/backups");
    QString err;
    const QString index = make(w + QS("/projects"), QS("The Weir"), QS("The heron waited."));
    auto p = Project::open(index, &err);
    const QString plain = backUpAs(p.get(), backups, now.addDays(-20));
    // an earlier title
    p->setTitle(QS("The Heron"));
    p->save(&err);
    const QString early = backUpAs(p.get(), backups, now.addDays(-90));
    p->setTitle(QS("The Weir"));
    p->save(&err);
    // a sync program's copy, one that is cut off, one without a project, a name without an ID (before 0.92)
    const QString name = QFileInfo(plain).completeBaseName();
    const QString synced = backups + QLatin1Char('/') + name + QS("-Workshop-safeBackup-0001.zip"), cut = backups + QLatin1Char('/') + QString(name).replace(QS(" bak "), QS(" bak 2020-01-01 00-00-00 ")).section(QS(" bak "), 0, 0) + QS(" bak 2026-11-01 10-00-00.zip");
    QFile::copy(plain, synced);
    put(cut, bytes(plain).left(int(QFileInfo(plain).size() / 2)));
    const QString noId = backups + QS("/The Weir bak 2025-05-01 10-00-00.zip");
    QFile::copy(plain, noId);
    const QString foreign = backups + QS("/holiday pictures.zip");
    {
        ZipWriter z(foreign);
        z.addFile(QS("a.txt"), "The sea. The sun.");
        z.close();
    }
    // another project, and one that was made from the same template (the same Draft)
    const QString other = make(w + QS("/projects"), QS("Another Book"), QS("Nothing of the heron in here. Its secrets are its own."));
    QString otherZip;
    {
        auto q = Project::open(other, &err);
        for (int i = 0; i < 12; ++i)
            q->model()->createItem(q->draft(), -1, ItemType::Text, QS("Chapter %1").arg(i));
        otherZip = backUpAs(q.get(), backups, now.addDays(-5));
    }
    const QString twin = w + QS("/projects/Twin.quillbinder/Twin.qbx");
    {
        QByteArray x = bytes(other);
        const QByteArray draft = p->draft()->id.toUtf8();
        QRegularExpression id(QS("type=\"Draft\"[^>]*id=\"([^\"]+)\"|id=\"([^\"]+)\"[^>]*type=\"Draft\""));
        const QRegularExpressionMatch m = id.match(QString::fromUtf8(x));
        x.replace((m.captured(1) + m.captured(2)).toUtf8(), draft);
        put(twin, x);
        put(w + QS("/projects/Twin.quillbinder/content/t1/text.md"), "A twin's text that is its own.");
    }
    // the backups of a key that this device does not have, of this project and of another one
    const QString sealedFolder = w + QS("/elsewhere/The Weir.quillbinder");
    QString words, locked;
    {
        QDir().mkpath(w + QS("/elsewhere"));
        check(oldversion::putAside(p->folderPath(), sealedFolder, {}, &err), QS("(a copy that is encrypted elsewhere)"), err);
        const pk::Created made = pk::create(backup::projectId(p.get()), QS("The Weir"));
        words = made.words;
        check(made.ok && pk::writeFiles(sealedFolder, made.files, &err) && encryptFolder(sealedFolder, made.recipients, {}, &err, made.set), QS("(... it is)"), made.error + err);
        auto q = Project::open(sealedFolder + QLatin1Char('/') + QDir(sealedFolder).entryList({QS("*.qbx")}, QDir::Files).value(0), &err);
        if (q) {
            setText(q.get(), q->draft()->children.last()->id, false, {QS("The heron waited. Only the locked backup has this.")});
            q->save(&err);
            locked = backUpAs(q.get(), backups, now.addDays(-2));
        }
        check(!locked.isEmpty(), QS("(... its backup)"), err);
        q.reset();
        KeyRing::device().lockAll();
        for (const pk::Kept &k : pk::kept())
            pk::forget(k.set);
        for (const KeyInfo &k : KeyRing::device().keys())
            KeyRing::device().removeKey(k.fingerprint);
    }
    const QString before = p->folderPath() + QS(" (restored 2026-10-01 10-00)");
    check_::Options o = optionsOf(p.get(), backups);
    check_::Result r = check_::look(o);
    const auto is = [&](const QString &path, check_::Copy::State s) {
        const check_::Copy *c = copyOf(r, path);
        return c && c->state == s;
    };
    const auto detail = [&](const QString &path) {
        const check_::Copy *c = copyOf(r, path);
        return c ? QString::number(int(c->state)) + QLatin1Char(' ') + c->reason : QS("not listed: ") + path;
    };
    check(r.ok && is(plain, check_::Copy::Compared) && is(early, check_::Copy::Compared) && copyOf(r, early)->ofOld && !copyOf(r, plain)->ofOld, QS("a backup under an earlier title is one of this project, and nothing clears it away"), detail(early));
    check(is(noId, check_::Copy::Compared) && copyOf(r, noId)->ofOld, QS("... one without an ID, too"), detail(noId));
    check(is(synced, check_::Copy::Compared) && copyOf(r, synced)->synced && copyOf(r, synced)->rule == check_::Copy::CouldGo, QS("a sync program's copy of a backup is read, and it could go"), detail(synced));
    check(is(cut, check_::Copy::Damaged) && copyOf(r, cut)->rule == check_::Copy::Unread, QS("a backup that is cut off is named with the reason, and it stays"), detail(cut));
    check(is(foreign, check_::Copy::NoProject) && copyOf(r, foreign)->rule == check_::Copy::Unread, QS("another ZIP file is no backup"), detail(foreign));
    check(is(otherZip, check_::Copy::Other), QS("the backup of another project is not compared"), detail(otherZip));
    check(!copyOf(r, w + QS("/projects/Twin.quillbinder")) || is(w + QS("/projects/Twin.quillbinder"), check_::Copy::Other), QS("... nor a project that was made from the same template"), detail(w + QS("/projects/Twin.quillbinder")));
    {
        // the same backup from a device on which the project had another ID: nobody can say whose it is, so it is named and can be opened
        const QString far = QFileInfo(locked).absolutePath() + QLatin1Char('/') + QFileInfo(locked).fileName().replace(QRegularExpression(QS("#[0-9A-Z]{5}")), QS("#ZZ9ZZ"));
        QFile::copy(locked, far);
        const check_::Result x = check_::look(o);
        const check_::Copy *c = copyOf(x, far);
        check(c && c->state == check_::Copy::NoKey && c->otherId && c->rule == check_::Copy::Unread && !copyOf(x, locked)->otherId, QS("a backup with another ID that cannot be opened is not said to be of another project"), c ? QString::number(int(c->state)) : far);
        QFile::remove(far);
    }
    check(is(locked, check_::Copy::NoKey) && !copyOf(r, locked)->reason.isEmpty() && copyOf(r, locked)->rule == check_::Copy::Unread, QS("a backup whose key is not here is named with the reason, and it stays"), detail(locked));
    check(!sentencesIn(r).contains(QS("Its secrets are its own.")) && !sentencesIn(r).contains(QS("A twin's text that is its own.")) && sentencesIn(r).isEmpty(), QS("... and no sentence of another project is in the list"), QStringList(sentencesIn(r).values()).join(QLatin1Char('|')));
    // the six words open it
    ProjectCheckDialog dlg(p.get(), backups);
    check(dlg.run() && dlg.findChild<QPushButton *>(QS("checkMore"))->isEnabled(), QS("the window offers to open it"));
    QString why;
    check(!dlg.openMore(QS("abacus abacus abacus abacus abacus abacus"), &why) && !why.isEmpty(), QS("... other words do not"), why);
    const bool opened = dlg.openMore(words, &why) && dlg.run();
    r = dlg.result();
    check(opened && is(locked, check_::Copy::Compared) && sentencesIn(r).contains(QS("Only the locked backup has this.")), QS("... the six words of its sheet do, and its sentence is found"), why + detail(locked));
    // a sentence that only the folder itself could have added twice: the project and the backups under a second name (a link; on Windows a mapped drive)
    {
        check(secondName(w + QS("/projects"), w + QS("/another name")) && secondName(backups, w + QS("/another name for the backups")), QS("(a second name for the project's folder and for the backups)"));
        check_::Options two = optionsOf(p.get(), backups);
        two.others = {w + QS("/another name"), w + QS("/another name for the backups")};
        const check_::Result x = check_::look(two);
        QStringList twice;
        for (const check_::Copy &c : x.copies)
            if (c.path.contains(QS("another name")) && (c.backup || QFileInfo(c.path).fileName() == QFileInfo(p->folderPath()).fileName()))
                twice << c.path;
        check(x.ok && twice.isEmpty() && x.copies.size() >= r.copies.size(), QS("the project and its backups under a second name are not copies of themselves"), twice.join(QLatin1Char('\n')));
#ifdef Q_OS_WIN
        // a folder that is the root of a drive (subst; the letter of a network drive is the same for the program)
        QString drive;
        for (char l = 'Q'; l <= 'Y' && drive.isEmpty(); ++l)
            if (!QFileInfo::exists(QLatin1Char(l) + QS(":/")))
                drive = QLatin1Char(l) + QS(":");
        const auto asDrive = [&](const QString &folder) {
            const bool made = QProcess::execute(QS("subst"), {drive, QDir::toNativeSeparators(folder)}) == 0;
            two.others = {drive + QLatin1Char('/')};
            const check_::Result z = check_::look(two);
            QProcess::execute(QS("subst"), {drive, QS("/D")});
            check(made && z.ok, QS("(a drive %1 for a folder)").arg(drive), folder);
            return z;
        };
        // (its key is not this device's: the six words open it)
        const QList<decryptcopy::Source> closed = decryptcopy::find(locked, &why);
        const auto ring = std::make_shared<crypto::KeyRing>();
        check(!closed.isEmpty() && decryptcopy::openWithWords(*ring, closed.first(), words, &why), QS("(the key of the copy that is encrypted elsewhere)"), why);
        two.rings = {ring};
        const check_::Result root = asDrive(sealedFolder);
        two.rings.clear();
        const check_::Result its = asDrive(backups), own = asDrive(p->folderPath());
        const check_::Copy *at = copyOf(root, drive + QLatin1Char('/'));
        check(at && at->state == check_::Copy::Compared && at->texts > 0, QS("a copy of the project that is the root of a drive is compared"), at ? at->reason : QS("not listed"));
        check(its.copies.size() == r.copies.size() && own.copies.size() == r.copies.size(), QS("the backups and the project itself under the letter of a drive are not listed twice"),
              QS("%1 %2 %3").arg(r.copies.size()).arg(its.copies.size()).arg(own.copies.size()));
#endif
        // the same where no path tells it (one network folder, reached in two ways): the project that this run of the program has open
        const QString mirror = w + QS("/mirror/The Weir.quillbinder");
        check(oldversion::putAside(p->folderPath(), mirror, {}, &err), QS("(the project's folder once more)"), err);
        put(p->folderPath() + QS("/settings/lock"), "x 1\ninstance=abc-1\n");
        put(mirror + QS("/settings/lock"), "x 1\ninstance=abc-1\nalive=later\n");
        const QString mirrored = mirror + QLatin1Char('/') + QDir(mirror).entryList({QS("*.qbx")}, QDir::Files).value(0);
        put(mirrored, bytes(p->indexPath()));
        two.others = {w + QS("/mirror")};
        const check_::Result same = check_::look(two);
        put(mirror + QS("/settings/lock"), "x 1\ninstance=abc-2\nalive=later\n");
        const check_::Result copy = check_::look(two);
        QFile::remove(p->folderPath() + QS("/settings/lock"));
        check(same.ok && !copyOf(same, mirror) && copyOf(copy, mirror) && copyOf(copy, mirror)->state == check_::Copy::Compared, QS("... also when only its lock tells that it is the open project; a real copy is one"),
              QString::number(same.copies.size()) + QLatin1Char(' ') + QString::number(copy.copies.size()));
        // nothing in it is where a project has it
        QDir().rename(mirror + QS("/content"), mirror + QS("/ontent"));
        const check_::Result odd = check_::look(two);
        const check_::Copy *c = copyOf(odd, mirror);
        check(c && c->state == check_::Copy::Damaged && c->rule == check_::Copy::Unread && !c->reason.isEmpty(), QS("a copy in which not one text is recognized is not \"compared\", and it stays"), c ? c->reason : QS("not listed"));
    }
    // a folder that the writer adds: backups and copies of the project, some levels down
    dlg.addPlace(w + QS("/elsewhere"));
    const bool more = dlg.run();
    r = dlg.result();
    check(more && dlg.places().size() == 1 && AppSettings::instance().backupDir != w + QS("/elsewhere") && is(sealedFolder, check_::Copy::Compared), QS("another folder is looked into as well, and it does not become the one for backups"), detail(sealedFolder));
}

// ---------------------------------------------------------------------------------------------------------------------

// The trial: a copy of a project that was encrypted before 0.113, changed over, and shared, on a device that has no access to it. The six words open the
// copy; its backups are where they always are
static void trial(const QString &w)
{
    {
        // a project in Scrivener format: its working copy is read, and the backups that hold one
        QString err;
        auto p = Project::open(make(w + QS("/scriv"), QS("The Weir"), QS("The heron waited. A line from the first year.")), &err);
        auto s = scrivener::convertToScrivener(p.get(), w + QS("/scriv/The Weir.scriv"), &err);
        check(s && !s->scrivenerPath.isEmpty(), QS("(a project in Scrivener format)"), err);
        if (s) {
            const QString zip = backUpAs(s.get(), w + QS("/scriv/backups"), QDateTime::currentDateTime().addDays(-4));
            for (BinderItem *t : s->draft()->children)
                setText(s.get(), t->id, false, {QS("The heron waited.")});
            s->save(&err);
            const QMap<QString, Seen> before = everyFile(w + QS("/scriv"));
            const check_::Result r = check_::look(optionsOf(s.get(), w + QS("/scriv/backups")));
            const check_::Copy *c = copyOf(r, zip);
            check(r.ok && c && c->state == check_::Copy::Compared && sentencesIn(r).contains(QS("A line from the first year.")), QS("Scrivener format: the working copy and the backup are compared"), r.error + (c ? QString::number(int(c->state)) + c->reason : zip));
            check(changes(before, everyFile(w + QS("/scriv"))).isEmpty() && r.problems.isEmpty() && count(r, Area::Unknown) == 0, QS("... the .scriv is not touched"));
        }
    }
    QString err;
    KeyRing &ring = KeyRing::device();
    const QString backups = w + QS("/real/backups"), folder = w + QS("/real/The Weir.quillbinder"), keyFile = w + QS("/keys/my-key-secret.asc");
    const Recipients old{ring.createKey(QS("Quillbinder key"), "the writer's passphrase"), ring.createKey(QS("Quillbinder recovery key"), "the recovery words"), {}};
    put(keyFile, ring.exportSecretKey(old.writer));
    ring.unlock(old.writer, "the writer's passphrase");
    QString index = make(w + QS("/real"), QS("The Weir"), QS("The heron waited. A line from the first year."));
    check(QFileInfo(index).absolutePath() == folder && encryptFolder(folder, old, {}, &err), QS("(a project that was encrypted before 0.113)"), err + index);
    const auto open = [&](const QString &in) { return Project::open(in + QLatin1Char('/') + QDir(in).entryList({QS("*.qbx")}, QDir::Files).value(0), &err); };
    const QDateTime now = QDateTime::currentDateTime();
    QString first, second, third, words;
    {
        auto p = open(folder);
        first = backUpAs(p.get(), backups, now.addDays(-70));
        setText(p.get(), p->draft()->children.last()->id, false, {QS("The heron waited. A line from the second year.")});
        p->save(&err);
    }
    {
        ring.unlockToSign(old.writer, "the writer's passphrase");
        const pk::Created made = pk::createFrom(old.writer, QS("K7T2M"), QS("The Weir"));
        words = made.words;
        check(made.ok && changeKeys(folder, made.recipients, made.files, {}, &err, made.set), QS("(... changed over to a key of its own)"), made.error + err);
        auto p = open(folder);
        second = backUpAs(p.get(), backups, now.addDays(-20));
        setText(p.get(), p->draft()->children.last()->id, false, {QS("The heron waited. A line from the third year.")});
        p->save(&err);
        // new words: another project key
        const pk::Changed changed = pk::newWords(folder, &err);
        check(changed.ok && changeKeys(folder, changed.recipients, changed.files, {}, &err), QS("(... with new recovery words)"), changed.error + err);
        words = changed.words;
        p = open(folder);
        third = backUpAs(p.get(), backups, now.addDays(-2));
        setText(p.get(), p->draft()->children.last()->id, false, {QS("The heron waited. This is the end.")});
        p->save(&err);
        const vault::Scope scope(folder);
        QDir().mkpath(folder + QS("/livesync"));
        QString why;
        check(safesave::writeFile(folder + QS("/livesync/authority.json"), R"({"host":"another-device","uuid":"0b0e2f0e-7a0f-4a0c-9f53-6d8f3b6a2f11"})", &why), QS("(... and shared by another device)"), why);
        put(folder + QS("/livesync/state.json"), R"({"v":1,"epoch":3,"seq":120})");
        put(folder + QS("/livesync/log/000001.json"), "[]");
        put(folder + QS("/livesync-local/outbox.json"), "[]");
    }
    for (const bool joined : {false, true}) {
        // another device, or the program unpacked beside the one that is installed: a key store of its own
        ring.lockAll();
        for (const pk::Kept &k : pk::kept())
            pk::forget(k.set);
        for (const KeyInfo &k : ring.keys())
            ring.removeKey(k.fingerprint, true);
        // (the copy that a joined device has lies in the program's data and has one file more)
        const QString copy = joined ? w + QS("/data/replicas/0b0e2f0e/The Weir.quillbinder") : w + QS("/trial/The Weir.quillbinder");
        check(oldversion::putAside(folder, copy, {}, &err), QS("== a copy of the folder%1").arg(joined ? QS(", as a device has it that joined the project") : QString()), err);
        for (const char *f : {"livesync/authority.json", "livesync/state.json", "livesync/log/000001.json", "livesync-local/outbox.json"})
            put(copy + QLatin1Char('/') + QLatin1String(f), bytes(folder + QLatin1Char('/') + QLatin1String(f)));
        if (joined)
            put(copy + QS("/livesync-replica.json"), R"({"p":"0b0e2f0e-7a0f-4a0c-9f53-6d8f3b6a2f11","epoch":3,"seq":120,"ready":true})");
        check(!open(copy), QS("... it does not open here by itself"));
        const pk::Opened o = pk::openWithWords(copy, words, QS("The Weir"));
        check(o.ok && pk::writeFiles(copy, o.files, &err), QS("... the six words open it"), o.error + err);
        auto p = open(copy);
        if (!p) {
            check(false, QS("... and it opens"), err);
            continue;
        }
        const QMap<QString, Seen> before = everyFile(w + QS("/real")), here = everyFile(copy);
        Watch watch({w + QS("/real"), copy});
        ProjectCheckDialog dlg(p.get(), QString());
        dlg.addPlace(backups);
        check(dlg.run(), QS("... the look goes through"));
        check_::Result r = dlg.result();
        const auto state = [&](const QString &f) { return copyOf(r, f) ? int(copyOf(r, f)->state) : -1; };
        check(state(second) == check_::Copy::Compared && state(third) == check_::Copy::Compared, QS("... the backups since the change-over open with it, also those from before the new words"), QS("%1 %2").arg(state(second)).arg(state(third)));
        check(state(first) == check_::Copy::NoKey && !copyOf(r, first)->reason.isEmpty() && dlg.findChild<QPushButton *>(QS("checkMore"))->isEnabled(), QS("... the one from before it is named as not opened, with the reason"), QString::number(state(first)));
        QString why;
        check(!dlg.openMore(keyFile, QS("something else"), &why) && !why.isEmpty(), QS("... another passphrase does not open it"), why);
        const bool opened = dlg.openMore(keyFile, QS("the writer's passphrase"), &why) && dlg.run();
        r = dlg.result();
        const QSet<QString> found = sentencesIn(r);
        check(opened && state(first) == check_::Copy::Compared && found.contains(check_::compared(QS("A line from the first year."))) && found.contains(check_::compared(QS("A line from the second year."))) && found.contains(check_::compared(QS("A line from the third year."))),
              QS("... the old key file and its passphrase do, and all three old lines are found"), why + QStringList(found.values()).join(QLatin1Char('|')));
        check(count(r, Area::LiveSync) >= 3 && count(r, Area::Unknown) == 0 && r.problems.isEmpty(), QS("... the files of the sharing are known, and stay"), QS("%1 %2 %3").arg(count(r, Area::LiveSync)).arg(count(r, Area::Unknown)).arg(r.problems.size()));
        const QStringList heard = watch.heard(), l = changes(before, everyFile(w + QS("/real"))) + changes(here, everyFile(copy));
        check(l.isEmpty() && heard.isEmpty(), QS("... and nothing was written, neither beside the backups nor in the copy"), (l + heard).join(QLatin1Char('\n')));
        // the whole program with it: Live Sync is off there, and the files of the sharing stay as they were
        p.reset();
        const auto sharing = [&] {
            QMap<QString, Seen> m = everyFile(copy + QS("/livesync"));
            m.insert(everyFile(copy + QS("/livesync-local")));
            return m;
        };
        const QMap<QString, Seen> shared = sharing();
        {
            Window win;
            // (the second copy that this device opens gets an ID of its own, and the program says so)
            if (joined)
                next(QS("openNotice"), [](QWidget *x) { x->close(); });
            const bool opens = win.openProject(copy + QLatin1Char('/') + QDir(copy).entryList({QS("*.qbx")}, QDir::Files).value(0)) && win.project();
            QAction *a = win.findChild<QAction *>(QS("checkProject"));
            bool looked = false;
            next(QS("projectCheckDialog"), [&](QWidget *x) {
                auto *d = static_cast<ProjectCheckDialog *>(x);
                d->addPlace(backups);
                looked = d->run() && d->result().copies.size() >= 3;
                d->close();
            });
            if (opens && a && a->isEnabled())
                a->trigger();
            check(opens && looked, QS("... in the program's window, too, it opens and is looked through"));
            win.closeProject();
        }
        const QStringList other = changes(shared, sharing());
        check(other.isEmpty(), QS("... and the files of the sharing are the same after that"), other.join(QLatin1Char('\n')));
        check(changes(before, everyFile(w + QS("/real"))).isEmpty(), QS("... and so are the real project and its backups"));
    }
}

// ---------------------------------------------------------------------------------------------------------------------

static void rubbish(const QString &w)
{
    QString err;
    const QString index = make(w, QS("The Weir"), QS("The heron waited."));
    auto p = Project::open(index, &err);
    const QString folder = p->folderPath();
    BinderItem *t = p->draft()->children.last();
    QImage img(40, 30, QImage::Format_RGB32);
    img.fill(Qt::darkCyan);
    const QString used = p->docs()->importImage(t->id, img), unused = p->docs()->importImage(t->id, img), snapped = p->docs()->importImage(t->id, img);
    const QByteArray old = "The heron, seen once ![](" + snapped.toUtf8() + ").";
    p->save(&err);
    p.reset();
    const QString content = folder + QS("/content/") + QDir(folder + QS("/content")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).value(0);
    const QString id = QFileInfo(content).fileName();
    put(content + QS("/text.md"), "The heron waited. ![](" + used.toUtf8() + "){width=300}");
    for (int i = 0; i < 6; ++i)
        put(folder + QS("/snapshots/%1/202601%2-100000.md").arg(id).arg(10 + i), old);
    put(folder + QS("/snapshots/%1/index.json").arg(id), R"({"20260111-100000.md":"The version for my sister"})");
    const QByteArray layout = "{}";
    put(folder + QS("/settings/ui-0000000000000001.json"), layout);
    {
        QFile f(folder + QS("/settings/ui-0000000000000001.json"));
        if (f.open(QIODevice::ReadWrite))
            f.setFileTime(QDateTime::currentDateTime().addDays(-500), QFileDevice::FileModificationTime);
    }
    put(folder + QS("/The Weir.qbx.damaged-20260101-100000"), "<QuillbinderProject><Binder><Item id=\"x\" type=\"Text\"><Title>Lost in the storm of that day</Title></Item></Binder></QuillbinderProject>");
    put(folder + QS("/content/lost1/text.md"), "Nobody lists me, but I am here.");
    put(folder + QS("/thumbs.db"), "x");
    put(folder + QS("/settings/lock-Workshop-safeBackup-0001"), "x");
    put(folder + QS("/objects/characters/empty1.json"), R"({"format":1,"id":"empty1","category":"characters","name":"","created":"2026-01-01T10:00:00","modified":"2026-01-01T10:00:00","fields":{}})");
    put(folder + QS("/objects/characters/full1.json"), R"({"format":1,"id":"full1","category":"characters","name":"Marta","created":"2026-01-01T10:00:00","modified":"2026-01-01T10:00:00","fields":{}})");
    p = Project::open(index, &err);
    if (!p) {
        check(false, QS("(it opens)"), err);
        return;
    }
    const check_::Result r = check_::look(optionsOf(p.get(), QString()));
    check(r.ok && count(r, Area::Pictures) == 2 && count(r, Area::PicturesUnused) == 1 && r.area(Area::PicturesUnused)->list.first().endsWith(QFileInfo(unused).fileName()),
          QS("the picture that nothing names could go; the ones of a text and of a snapshot stay"), QS("%1 %2").arg(count(r, Area::Pictures)).arg(count(r, Area::PicturesUnused)));
    check(r.snapshots == 6 && r.thinSnapshots == 2, QS("of six snapshots two could go: the newest three stay, and the one with a title of its own"), QS("%1 %2").arg(r.snapshots).arg(r.thinSnapshots));
    check(count(r, Area::LayoutsOld) == 1 && count(r, Area::Leftovers) == 1 && count(r, Area::SyncCopies) == 1 && count(r, Area::ObjectsEmpty) == 1 && count(r, Area::Unknown) == 1,
          QS("an old layout, a damaged project file, a sync program's copy, an empty object, and a file of something else are told apart"),
          QS("%1 %2 %3 %4 %5").arg(count(r, Area::LayoutsOld)).arg(count(r, Area::Leftovers)).arg(count(r, Area::SyncCopies)).arg(count(r, Area::ObjectsEmpty)).arg(count(r, Area::Unknown)));
    check(!check_::couldGo(Area::Unknown) && !check_::couldGo(Area::Texts) && !check_::couldGo(Area::Snapshots) && !check_::couldGo(Area::Questions) && !check_::couldGo(Area::Unlisted), QS("... what is not Quillbinder's stays, and so does every text"));
    check(sentencesIn(r).contains(QS("Lost in the storm of that day")), QS("a title that only the damaged project file has is in the list"));
    bool unlisted = std::any_of(r.problems.begin(), r.problems.end(), [](const check_::Problem &x) { return x.kind == check_::Problem::Unlisted; });
    check(unlisted || p->item(QS("lost1")), QS("a text that no document has is named (or came back when the project was opened)"));
    qint64 sum = 0;
    for (const check_::AreaSum &s : r.areas)
        sum += s.bytes;
    check(sum == r.bytes && r.bytes == oldversion::sizeOf(folder), QS("the sizes are together those of the folder"), QS("%1 %2 %3").arg(sum).arg(r.bytes).arg(oldversion::sizeOf(folder)));
    // a text that cannot be read, and one that is not there
    p.reset();
    QFile::remove(content + QS("/text.md"));
    p = Project::open(index, &err);
    if (p) {
        const check_::Result bad = check_::look(optionsOf(p.get(), QString()));
        check(std::any_of(bad.problems.begin(), bad.problems.end(), [&](const check_::Problem &x) { return x.kind == check_::Problem::TextMissing && x.title == QS("Chapter One"); }), QS("a text that is not there is named with its document"));
    }
}

// ---------------------------------------------------------------------------------------------------------------------

// every label, button, and tab whose text does not fit into it
static QStringList cutTexts(QWidget *w)
{
    QStringList l;
    for (QLabel *x : w->findChildren<QLabel *>())
        if (x->isVisible() && !x->text().isEmpty() && x->heightForWidth(x->width()) > x->height() + 1)
            l << x->objectName() + QS(": ") + x->text().left(60);
    for (QAbstractButton *x : w->findChildren<QAbstractButton *>())
        if (x->isVisible() && !x->text().isEmpty() && x->sizeHint().width() > x->width() + 1)
            l << x->objectName() + QS(": ") + x->text();
    return l;
}

// By hand only (QB_V0114C_PART=large): how long it takes with a book of half a million words, encrypted, and 25 backups of it
static void large(const QString &w)
{
    QRandomGenerator g(5);
    dice = &g;
    QString err;
    const QString index = make(w, QS("The Weir"), QS("The heron waited.")), folder = QFileInfo(index).absolutePath();
    {
        auto p = Project::open(index, &err);
        for (int i = 0; i < 900; ++i) {
            BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Scene %1").arg(i));
            QStringList l;
            int words = 0;
            while (words < 560) {
                l << paragraph();
                words += int(l.last().count(QLatin1Char(' '))) + 1;
            }
            setText(p.get(), t->id, false, l);
        }
        p->save(&err);
    }
    const pk::Created made = pk::create(QS("K7T2M"), QS("The Weir"));
    check(made.ok && pk::writeFiles(folder, made.files, &err) && encryptFolder(folder, made.recipients, {}, &err, made.set), QS("(it is encrypted)"), err);
    auto p = Project::open(folder + QLatin1Char('/') + QDir(folder).entryList({QS("*.qbx")}, QDir::Files).value(0), &err);
    for (int i = 25; i > 0; --i) {
        for (int k = 0; k < 10; ++k)
            setText(p.get(), p->draft()->children.at(g.bounded(int(p->draft()->children.size())))->id, false, {paragraph(), paragraph(), paragraph()});
        p->save(&err);
        backUpAs(p.get(), w + QS("/backups"), QDateTime::currentDateTime().addDays(-3 * i));
    }
    QElapsedTimer t;
    t.start();
    const check_::Result r = check_::look(optionsOf(p.get(), w + QS("/backups")));
    std::printf("      %d words, %d files, %lld kB; %lld backups; %lld ms; %lld old texts\n", r.words, r.files, (long long)r.bytes / 1000, (long long)r.copies.size(), (long long)t.elapsed(), (long long)r.findings.size());
    check(r.ok && r.words > 400000 && r.copies.size() == 25, QS("a large book"));
}

struct Small { // a small project with a little of everything that can go
    QString index, folder, backups, id, words; // id: the document; words: of its recovery sheet
    std::unique_ptr<Project> p;
};

static Small small(const QString &w, bool sealed = false)
{
    Small s;
    QString err;
    s.backups = w + QS("/backups");
    s.index = make(w + QS("/projects"), QS("The Weir"), QS("The heron waited. The water rose. Nobody came."));
    s.folder = QFileInfo(s.index).absolutePath();
    if (sealed) {
        const pk::Created made = pk::create(QS("K7T2M"), QS("The Weir"));
        check(made.ok && pk::writeFiles(s.folder, made.files, &err) && encryptFolder(s.folder, made.recipients, {}, &err, made.set), QS("(it is encrypted)"), made.error + err);
        s.index = s.folder + QLatin1Char('/') + QDir(s.folder).entryList({QS("*.qbx")}, QDir::Files).value(0);
        s.words = made.words;
    }
    s.p = Project::open(s.index, &err);
    if (!s.p) {
        check(false, QS("(it opens)"), err);
        return s;
    }
    s.id = s.p->draft()->children.last()->id;
    const auto write = [&](const QString &text) {
        setText(s.p.get(), s.id, false, {text});
        s.p->save(&err);
    };
    const QDateTime now = QDateTime::currentDateTime();
    for (int i = 0; i < 5; ++i) {
        write(QS("The heron waited. Only the snapshot of day %1 has this.").arg(i));
        snapshots::take(s.p.get(), s.id, i == 1 ? QS("For my sister") : QS("Saved"), &err);
        write(QS("The heron waited. Only the backup of day %1 has this.").arg(i));
        backUpAs(s.p.get(), s.backups, now.addDays(-700 + 30 * i));
    }
    write(QS("The heron waited. It left."));
    const QString text = s.p->docs()->textPath(s.id), notes = s.p->docs()->notesPath(s.id);
    const auto kept = [&](const QString &rel, const QByteArray &data) { // (as the project's files are: encrypted when they are)
        QDir().mkpath(QFileInfo(s.folder + rel).absolutePath());
        QString why;
        check(safesave::writeFile(s.folder + rel, data, &why), QS("(a file)"), why);
    };
    kept(QS("/content/%1/text-Workshop-safeBackup-0001.md").arg(s.id), "Only the sync copy has this.");
    kept(QS("/settings/conflicts/content-%1-notes (other version 2026-12-01 10-00-00).md").arg(s.id), "Only what was kept aside has this.");
    // (a sync program's copies that the program moved there, 0.114.0: SyncSafety.cpp)
    kept(QS("/settings/conflicts/content-%1-text-OLD-LAPTOP.md").arg(s.id), "Only the copy with a computer's name has this.");
    kept(QS("/settings/conflicts/content-%1-notes-Workshop-safeBackup-0003.md").arg(s.id), "Only the moved safe backup has this.");
    kept(QS("/settings/spare-copy-Workshop-safeBackup-0001.qbx"), bytes(s.index).startsWith("<") ? bytes(s.index) : QByteArray("<QuillbinderProject/>"));
    kept(QS("/content/%1/images/unused.png").arg(s.id), "\x89PNG\r\n\x1a\nabc");
    return s;
}

static QStringList zips(const QString &folder) { return QDir(folder).entryList({QS("*.zip")}, QDir::Files); }

// the pages after the look, with the buttons
static void cleanInWindow(ProjectCheckDialog *d, MainWindow *win, const QString &lang, const QString &backups)
{
    const auto press = [&](const char *name) {
        auto *b = d->findChild<QPushButton *>(QString::fromLatin1(name));
        check(b && b->isVisible() && b->isEnabled(), QS("(the button %1 can be pressed)").arg(QString::fromLatin1(name)));
        if (b)
            b->click();
        QTest::qWait(80);
    };
    const auto whole = [&](const char *name, const QString &what) {
        shot(d, lang + QString::fromLatin1(name));
        check(cutTexts(d).isEmpty(), QS("%1: no text is cut off").arg(what), cutTexts(d).join(QLatin1Char('\n')));
    };
    const auto labelOf = [&](const char *name) { return d->findChild<QLabel *>(QString::fromLatin1(name))->text(); };
    const QStringList before = zips(backups);
    press("checkCleanUp");
    auto *tree = d->findChild<QTreeWidget *>(QS("cleanBackups"));
    const auto ticked = [&] {
        int n = 0;
        for (int i = 0; tree->topLevelItem(0) && i < tree->topLevelItem(0)->childCount(); ++i)
            n += tree->topLevelItem(0)->child(i)->checkState(0) == Qt::Checked ? 1 : 0;
        return n;
    };
    whole("6-choose", QS("the page with what goes"));
    if (lang.startsWith(QLatin1String("de-"))) { // (a program with an older translation file would show English here)
        QStringList english;
        for (const char *n : {"cleanStart", "cleanNewestThree", "cleanSuggested", "checkEarlier", "checkCleanUp"})
            if (auto *b = d->findChild<QPushButton *>(QString::fromLatin1(n)); !b || QRegularExpression(QS("Clean|Newest|Suggest|Earlier")).match(b->text().remove(QLatin1Char('&'))).hasMatch())
                english << QString::fromLatin1(n);
        for (const char *n : {"cleanSum", "cleanHead"})
            if (auto *l = d->findChild<QLabel *>(QString::fromLatin1(n)); !l || QRegularExpression(QS("\\b(Files|This|Before|sentence)\\b")).match(l->text()).hasMatch())
                english << QString::fromLatin1(n);
        check(english.isEmpty(), QS("the page is in German"), english.join(QLatin1Char('\n')));
    }
    const int suggested = ticked();
    const qint64 rule = std::count_if(d->result().copies.begin(), d->result().copies.end(), [](const check_::Copy &c) { return c.rule == check_::Copy::CouldGo; });
    check(tree->topLevelItemCount() == 1 && suggested == rule && suggested > 0, QS("the ticks are the suggestion (%1 of %2 backups)").arg(suggested).arg(before.size()));
    press("cleanNewestThree");
    check(ticked() == before.size() - 3, QS("... only the newest three stay"), QString::number(ticked()));
    press("cleanSuggested");
    check(ticked() == suggested, QS("... and the suggestion comes back"));
    // Cancel is what Enter does
    next(QS("cleanQuestion"), [&](QWidget *q) {
        shot(q, lang + QS("7-question"));
        QTest::keyClick(q, Qt::Key_Return);
    });
    press("cleanStart");
    check(zips(backups) == before && !QDir(backups).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), QS("the question is asked first, and Enter is Cancel: nothing happens"));
    press("cleanNewestThree");
    next(QS("cleanQuestion"), [&](QWidget *q) { q->findChild<QPushButton *>(QS("yes"))->click(); });
    press("cleanStart");
    const QStringList after = zips(backups);
    whole("8-done", QS("the page after the cleanup"));
    check(after.size() == 4 && d->findChild<QTreeWidget *>(QS("cleanList"))->topLevelItemCount() == 1, QS("the cleanup: the newest three backups and the one that was just made stay"), QString::number(after.size()) + labelOf("cleanReport"));
    const QSet<QString> has = collected(win->project()->folderPath());
    check(has.contains(QS("Marta counted the boats, and none came back.")), QS("... and what stood only in the old ones is in the project's collection"));
    // the collection in the window
    press("checkBack");
    d->findChild<QTabWidget *>(QS("checkTabs"))->setCurrentIndex(1);
    auto *findings = d->findChild<QTreeWidget *>(QS("checkFindings"));
    auto *search = d->findChild<QLineEdit *>(QS("checkSearch"));
    search->setText(QS("none came back"));
    check(findings->topLevelItemCount() == 1, QS("the window shows the passages of the collection"), QString::number(findings->topLevelItemCount()));
    whole("9-collection", QS("the page \"Old Passages\" after the cleanup"));
    const int documents = int(win->project()->research()->children.size());
    press("checkToNew");
    const BinderItem *made = win->project()->research()->children.isEmpty() ? nullptr : win->project()->research()->children.last();
    check(int(win->project()->research()->children.size()) == documents + 1 && made && win->project()->docs()->text(made->id)->toPlainText().contains(QS("Marta counted the boats, and none came back.")), QS("a passage goes into a document of its own"));
    next(QS("cleanDropQuestion"), [&](QWidget *q) { QTest::keyClick(q, Qt::Key_Return); });
    press("checkDrop");
    check(findings->topLevelItemCount() == 1, QS("deleting it from the collection asks first, and Enter is Cancel"));
    next(QS("cleanDropQuestion"), [&](QWidget *q) { q->findChild<QPushButton *>(QS("yes"))->click(); });
    press("checkDrop");
    check(findings->topLevelItemCount() == 0 && !collected(win->project()->folderPath()).contains(QS("Marta counted the boats, and none came back.")), QS("... then it is gone"));
    search->clear();
    // the way back
    press("checkEarlier");
    next(QS("cleanUndoQuestion"), [&](QWidget *q) {
        shot(q, lang + QS("10-undo"));
        q->findChild<QPushButton *>(QS("yes"))->click();
    });
    press("cleanUndo");
    whole("11-undone", QS("the page after the undo"));
    QStringList all = zips(backups);
    check(std::all_of(before.begin(), before.end(), [&](const QString &x) { return all.contains(x); }) && !d->findChild<QPushButton *>(QS("cleanUndo"))->isEnabled(), QS("Undo the Cleanup... brings every backup back"), labelOf("cleanReport"));
    // once more, and for good
    press("checkBack");
    press("checkLook");
    press("checkCleanUp");
    press("cleanNewestThree");
    next(QS("cleanQuestion"), [&](QWidget *q) { q->findChild<QPushButton *>(QS("yes"))->click(); });
    press("cleanStart");
    next(QS("cleanDeleteQuestion"), [&](QWidget *q) {
        shot(q, lang + QS("12-delete"));
        QTest::keyClick(q, Qt::Key_Return);
    });
    press("cleanDelete");
    check(d->findChild<QTreeWidget *>(QS("cleanList"))->topLevelItemCount() == 1, QS("deleting for good asks first, and Enter is Cancel"));
    next(QS("cleanDeleteQuestion"), [&](QWidget *q) { q->findChild<QPushButton *>(QS("yes"))->click(); });
    press("cleanDelete");
    check(d->findChild<QTreeWidget *>(QS("cleanList"))->topLevelItemCount() == 0 && QDir(backups).entryList(QDir::Dirs | QDir::NoDotAndDotDot).filter(QS("put aside")).isEmpty() && zips(backups).size() == 4, QS("... then the files are gone for good, and those that stay are there"), labelOf("cleanReport"));
}

// what the program does when a project opens: a cleanup that was cut off, and one that is older than 30 days
static void atOpening(const QString &index, const QString &backups, bool german)
{
    QString err;
    const QString lang = german ? QS("de-") : QS("en-");
    QStringList before;
    {
        auto p = Project::open(index, &err);
        const check_::Options o = optionsOf(p.get(), backups);
        const check_::Result r = check_::look(o);
        clean_::Wanted w;
        for (const check_::Copy &c : r.copies)
            w.backups << c.path;
        before = zips(backups);
        QString first;
        const clean_::Report moved = clean_::putAside(p->folderPath(), o.projectId, backups, clean_::thingsOf(p.get(), r, w), QDateTime::currentDateTime(), &first);
        check(moved.ok && zips(backups).isEmpty() && clean_::cutOff(p->folderPath()).first == first, QS("(a cleanup is cut off after its files were moved)"), moved.error);
    }
    {
        QString said;
        next(QS("openNotice"), [&](QWidget *x) {
            shot(x, lang + QS("13-cut-off"));
            said = static_cast<QMessageBox *>(x)->text();
            x->close();
        });
        Window win;
        win.openProject(index);
        until([&] { return !said.isEmpty() && !QApplication::activeModalWidget(); });
        check(zips(backups) == before && !said.isEmpty() && clean_::noted(QFileInfo(index).absolutePath()).isEmpty(), QS("the next start brings everything back, and says so"), said);
    }
    QString first;
    {
        auto p = Project::open(index, &err);
        const check_::Options o = optionsOf(p.get(), backups);
        const check_::Result r = check_::look(o);
        clean_::Wanted w;
        w.backups << r.copies.last().path;
        const clean_::Outcome out = clean_::cleanUp(p.get(), o, r, w);
        first = out.first;
        check(out.ok && clean_::keepLonger(first, QDateTime::currentDateTime().addDays(-31), &err), QS("(a cleanup that is 31 days old)"), out.error + err);
    }
    for (const bool look : {true, false}) {
        bool asked = false, shownThere = false;
        next(QS("oldCleanupQuestion"), [&](QWidget *x) {
            asked = true;
            if (look) {
                shot(x, lang + QS("14-old"));
                next(QS("projectCheckDialog"), [&](QWidget *y) {
                    shownThere = y->findChild<QTreeWidget *>(QS("cleanList"))->isVisible() && y->findChild<QTreeWidget *>(QS("cleanList"))->topLevelItemCount() == 1;
                    shot(y, lang + QS("15-earlier"));
                    static_cast<QDialog *>(y)->reject();
                });
                x->findChild<QPushButton *>(QS("oldCleanupLook"))->click();
            } else {
                QTest::keyClick(x, Qt::Key_Return);
            }
        });
        Window win;
        win.openProject(index);
        until([&] { return asked && !QApplication::activeModalWidget(); });
        if (look)
            check(asked && shownThere, QS("after 30 days the program asks, and leads to what was put aside"));
    }
    check(clean_::overdue(QFileInfo(index).absolutePath(), QDateTime::currentDateTime()).first.isEmpty() && clean_::overdue(QFileInfo(index).absolutePath(), QDateTime::currentDateTime().addDays(31)).first == first && clean_::readPlace(first).files.size() == 1,
          QS("Enter keeps it another 30 days, and nothing is deleted"));
}

static void windowIn(const QString &w, bool german)
{
    language::install();
    QRandomGenerator g(11);
    dice = &g;
    QString err;
    const QString backups = w + QS("/backups");
    const QString index = make(w, QS("The Weir"), QS("The heron waited at the weir. Marta counted the boats, and none came back."));
    AppSettings &as = AppSettings::instance();
    as.backupDir = backups;
    as.save();
    {
        auto p = Project::open(index, &err);
        for (int i = 2; i < 6; ++i) {
            BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Chapter %1").arg(i));
            setText(p.get(), t->id, false, {paragraph(), paragraph()});
        }
        for (int i = 0; i < 14; ++i)
            backUpAs(p.get(), backups, QDateTime::currentDateTime().addDays(-3 * i - 1));
        setText(p.get(), p->draft()->children.last()->id, false, {QS("A new beginning.")});
        BinderItem *one = p->draft()->children.first();
        snapshots::take(p.get(), one->id, QS("The first version"), &err);
        setText(p.get(), one->id, false, {QS("The heron waited at the old weir. Nobody counted the boats.")});
        p->save(&err);
    }
    {
        Window win;
        win.openProject(index);
        until([&] { return win.project() != nullptr; });
        QAction *a = win.findChild<QAction *>(QS("checkProject"));
        check(a && a->isEnabled(), QS("Project > Check and Clean Up... is there"));
        if (!a)
            return;
        next(QS("projectCheckDialog"), [&](QWidget *x) {
            auto *d = static_cast<ProjectCheckDialog *>(x);
            const QString lang = german ? QS("de-") : QS("en-");
            QTest::qWait(150);
            shot(d, lang + QS("1-start"));
            check(cutTexts(d).isEmpty(), QS("the first page: no text is cut off"), cutTexts(d).join(QLatin1Char('\n')));
            check(d->findChild<QListWidget *>(QS("checkWhere"))->count() == 2, QS("... it names the project and the folder for backups"));
            d->findChild<QPushButton *>(QS("checkLook"))->click();
            check(d->result().ok, QS("it goes through"), d->findChild<QLabel *>(QS("checkSaid"))->text());
            auto *tabs = d->findChild<QTabWidget *>(QS("checkTabs"));
            for (int i = 0; i < tabs->count(); ++i) {
                tabs->setCurrentIndex(i);
                QTest::qWait(120);
                shot(d, lang + QStringList{QS("2-overview"), QS("3-old"), QS("4-backups"), QS("5-files")}.value(i));
                check(cutTexts(d).isEmpty(), QS("the page \"%1\": no text is cut off").arg(tabs->tabText(i)), cutTexts(d).join(QLatin1Char('\n')));
            }
            auto *findings = d->findChild<QTreeWidget *>(QS("checkFindings"));
            auto *text = d->findChild<QTextBrowser *>(QS("checkText"));
            auto *search = d->findChild<QLineEdit *>(QS("checkSearch"));
            const int all = findings->topLevelItemCount();
            search->setText(QS("none came back"));
            check(all > 1 && findings->topLevelItemCount() == 1 && text->toPlainText().contains(QS("Marta counted the boats, and none came back.")), QS("the search finds a passage by its words"), text->toPlainText());
            check(text->toPlainText().contains(german ? QS("Momentaufnahme") : QS("snapshot")), QS("... and it says that a snapshot still has it"), text->toPlainText());
            d->findChild<QCheckBox *>(QS("checkSnapshotsToo"))->setChecked(false);
            check(findings->topLevelItemCount() == 0, QS("... without what a snapshot has it is not shown"));
            d->findChild<QCheckBox *>(QS("checkSnapshotsToo"))->setChecked(true);
            search->clear();
            d->findChild<QCheckBox *>(QS("checkOnlyNew"))->setChecked(false);
            check(findings->topLevelItemCount() >= all, QS("... the earlier wordings can be shown, too"));
            // the numbers hold nothing of the writer's
            d->findChild<QPushButton *>(QS("checkCopyNumbers"))->click();
            const QString numbers = QApplication::clipboard()->text();
            QStringList told;
            for (const QString &s : {QS("Weir"), QS("heron"), QS("Marta"), QS("Chapter"), QS("first version"), w, QDir::homePath()})
                if (numbers.contains(s, Qt::CaseInsensitive))
                    told << s;
            check(numbers.contains(QS("Old passages")) && numbers.contains(QS("Copies:")) && told.isEmpty(), QS("the numbers can be copied, without a title, a name, or a sentence"), told.join(QLatin1Char(',')) + numbers);
            const QString saved = outDir + QS("/v0114c-numbers.txt");
            QFile::remove(saved);
            QString why;
            check(d->saveNumbers(saved, &why) && QString::fromUtf8(bytes(saved)).section(QLatin1Char('\n'), 1) == numbers.section(QLatin1Char('\n'), 1), QS("... and saved as a text file"), why);
            check(!d->saveNumbers(w + QS("/not there/numbers.txt"), &why) && !why.isEmpty(), QS("... with the reason when that does not work"));
            cleanInWindow(d, &win, lang, backups);
            d->close();
        });
        a->trigger();
        win.closeProject();
        a = win.findChild<QAction *>(QS("checkProject"));
        check(a && !a->isEnabled(), QS("without a project the command is off"));
    }
    atOpening(index, backups, german);
}

// Without opening the project first (a writer's wish of 2026-12-31): the project is chosen, and the tool asks for what opens it
static void fromOutside(const QString &w, bool german)
{
    language::install();
    QString err;
    const QString lang = german ? QS("de-") : QS("en-");
    AppSettings &as = AppSettings::instance();
    Small s = small(w + QS("/sealed"), true);
    const QString sealed = s.index, folder = s.folder, words = s.words, id = s.id;
    s.p.reset();
    const QString plain = make(w + QS("/plain"), QS("The Attic"), QS("The stairs were steep."));
    as.backupDir = s.backups;
    as.recentProjects = QStringList{sealed, plain, w + QS("/gone/The Pier.quillbinder/The Pier.qbx")};
    as.save();
    Window win;
    QAction *a = win.findChild<QAction *>(QS("checkOtherProject")), *inProject = win.findChild<QAction *>(QS("checkProject"));
    check(a && a->isEnabled() && inProject && !inProject->isEnabled(), QS("File > Check and Clean Up a Project... is on without a project"));
    if (!a)
        return;
    QStringList seen; // the windows that came, in their order
    const auto choose = [&](const QString &path, const std::function<void(QWidget *)> &look = {}) {
        next(QS("startDialog"), [&, path, look](QWidget *d) {
            seen << QS("startDialog");
            QTest::qWait(100);
            for (auto *l : d->findChildren<QListWidget *>())
                for (int i = 0; l->isVisible() && i < l->count(); ++i)
                    if (l->item(i)->data(Qt::UserRole).toString() == path)
                        l->setCurrentRow(i);
            QTest::qWait(60);
            if (look)
                look(d);
            d->findChild<QPushButton *>(QS("startCreate"))->click();
        });
    };
    const auto tool = [&](const QString &shotName, const std::function<void(ProjectCheckDialog *)> &use = {}) {
        next(QS("projectCheckDialog"), [&, shotName, use](QWidget *x) {
            seen << QS("projectCheckDialog");
            auto *d = static_cast<ProjectCheckDialog *>(x);
            if (!shotName.isEmpty())
                shot(d, lang + shotName);
            if (use)
                use(d);
            d->reject();
        });
    };
    const auto what = [](QWidget *d) {
        QStringList l;
        for (auto *x : d->findChildren<QLabel *>())
            if (x->isVisible())
                l << x->text();
        return l.join(QLatin1Char('\n'));
    };
    const QString hasAccess = german ? QS("dieses Gerät hat Zugang") : QS("this device has access"), sixWords = german ? QS("sechs Wörter") : QS("six words");
    // a device with access: two steps, and nothing is asked
    QString said;
    bool rest = false, looked = false, cut = false;
    choose(sealed, [&](QWidget *d) {
        said = what(d);
        rest = d->findChild<QWidget *>(QS("projectName"))->isVisible() || d->findChild<QWidget *>(QS("projectPaper"))->isVisible() || d->findChild<QWidget *>(QS("startCheck"))->isVisible();
        cut = !cutTexts(d).isEmpty();
        shot(d, lang + QS("16-which"));
    });
    tool(QString(), [&](ProjectCheckDialog *d) { looked = d->run() && d->result().findings.size() > 0; });
    a->trigger();
    check(seen == QStringList({QS("startDialog"), QS("projectCheckDialog")}) && looked && win.project() && win.project()->folderPath() == folder, QS("the project is chosen, and the window for checking comes at once"), seen.join(QLatin1Char(' ')) + err);
    check(said.contains(hasAccess) && said.contains(german ? QS("Welches Projekt?") : QS("Which project?")) && !rest && !cut, QS("... the choice says what the project is, and shows nothing of new projects"), said);
    // the project that is open: no second opening
    seen.clear();
    const Project *was = win.project();
    choose(sealed);
    tool(QString());
    a->trigger();
    check(seen.size() == 2 && win.project() == was, QS("the project that is open already stays open"));
    // a device without access: the tool itself asks for the six words
    win.closeProject();
    const auto forgetKeys = [&] {
        KeyRing &ring = KeyRing::device();
        ring.lockAll();
        for (const pk::Kept &k : pk::kept())
            pk::forget(k.set);
        for (const KeyInfo &k : ring.keys())
            ring.removeKey(k.fingerprint, true);
    };
    forgetKeys();
    win.openProject(plain);
    was = win.project();
    check(was && !win.project()->isFollower(), QS("(another project is open)"));
    seen.clear();
    choose(sealed, [&](QWidget *d) {
        said = what(d);
        shot(d, lang + QS("17-which-words"));
    });
    next(QS("recoveryWords"), [&](QWidget *d) {
        seen << QS("recoveryWords");
        static_cast<QDialog *>(d)->reject();
    });
    a->trigger();
    check(said.contains(sixWords) && seen == QStringList({QS("startDialog"), QS("recoveryWords")}) && win.project() == was, QS("without access it asks for the six words; Cancel leaves the open project as it is"), said + seen.join(QLatin1Char(' ')));
    seen.clear();
    looked = false;
    choose(sealed);
    next(QS("recoveryWords"), [&](QWidget *d) {
        seen << QS("recoveryWords");
        d->findChild<QPlainTextEdit *>(QS("wordsEdit"))->setPlainText(words);
        shot(d, lang + QS("18-words"));
        d->findChild<QPushButton *>(QS("wordsGo"))->click();
    });
    tool(QS("19-then"), [&](ProjectCheckDialog *d) {
        looked = d->run() && std::any_of(d->result().findings.begin(), d->result().findings.end(), [&](const check_::Finding &f) { return f.id == id; });
    });
    a->trigger();
    check(seen == QStringList({QS("startDialog"), QS("recoveryWords"), QS("projectCheckDialog")}) && looked && win.project() && win.project()->folderPath() == folder, QS("the six words, and the window for checking comes; it reads the project and its backups"),
          seen.join(QLatin1Char(' ')));
    win.closeProject();
    // the start window has the same button beside Open, for recent projects only
    seen.clear();
    bool on = false, off = true, gone = true;
    next(QS("startDialog"), [&](QWidget *d) {
        seen << QS("startDialog");
        auto *b = d->findChild<QPushButton *>(QS("startCheck"));
        auto *kinds = d->findChildren<QListWidget *>().value(0), *list = d->findChildren<QListWidget *>().value(1);
        kinds->setCurrentRow(1);
        QTest::qWait(60);
        off = b->isVisible();
        kinds->setCurrentRow(0);
        list->setCurrentRow(2);
        gone = b->isEnabled();
        list->setCurrentRow(1);
        QTest::qWait(60);
        on = b->isVisible() && b->isEnabled();
        shot(d, lang + QS("20-start"));
        b->click();
    });
    tool(QString());
    win.showStartDialog(true);
    check(on && !off && !gone && seen.size() == 2 && win.project() && win.project()->title() == QS("The Attic"), QS("the start window has the button, too: for a recent project that is there, and not for a new one"), QS("%1 %2 %3 ").arg(on).arg(off).arg(gone) + seen.join(QLatin1Char(' ')));
    win.closeProject();
    // nothing in the list yet
    as.recentProjects.clear();
    seen.clear();
    bool can = true;
    next(QS("startDialog"), [&](QWidget *d) {
        said = what(d);
        can = d->findChild<QPushButton *>(QS("startCreate"))->isEnabled();
        static_cast<QDialog *>(d)->reject();
    });
    a->trigger();
    check(!can && said.contains(german ? QS("noch kein Projekt") : QS("no project in this list yet")) && !win.project(), QS("without recent projects it says what to do"), said);
}

static void outsideEnglish(const QString &w) { fromOutside(w, false); }
static void outsideGerman(const QString &w) { fromOutside(w, true); }

// (a program has one language as long as it runs)
static void window(const QString &)
{
    for (const QString &code : {QS("en"), QS("de")}) {
        QProcess p;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert(QS("QB_LANGUAGE"), code);
        e.insert(QS("QB_V0114C_PART"), QS("window-%1,outside-%1").arg(code));
        p.setProcessEnvironment(e);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QCoreApplication::applicationFilePath(), {outDir});
        const bool ended = p.waitForFinished(180000);
        const QString said = QString::fromUtf8(p.readAll());
        std::printf("== %s\n%s", qPrintable(code), qPrintable(QString(said).replace(QRegularExpression(QS("\n\\d+ failure\\(s\\)\\n$")), QS("\n"))));
        if (!ended || p.exitStatus() != QProcess::NormalExit)
            check(false, QS("the window's process ends by itself"));
        failures += ended ? p.exitCode() : 0;
    }
}
static void windowEnglish(const QString &w) { windowIn(w, false); }
static void windowGerman(const QString &w) { windowIn(w, true); }

// ---------------------------------------------------------------------------------------------------------------------
// putting files aside, when something goes wrong

static clean_::Wanted everything(const Small &s, const check_::Result &r)
{
    clean_::Wanted w;
    w.areas = clean_::areasThatMayGo(s.p.get());
    w.snapshots = clean_::Wanted::None;
    for (const check_::Copy &c : r.copies)
        if (c.backup)
            w.backups << c.path;
    return w;
}

static const QStringList &onlyOld() // the sentences that "small" has only in its old copies
{
    static QStringList l;
    if (l.isEmpty()) {
        l << QS("Only the sync copy has this.") << QS("Only what was kept aside has this.") << QS("Only the copy with a computer's name has this.") << QS("Only the moved safe backup has this.");
        for (int i = 0; i < 5; ++i)
            l << QS("Only the snapshot of day %1 has this.").arg(i) << QS("Only the backup of day %1 has this.").arg(i);
    }
    return l;
}

// the folder as it was, but for the collection and the backups that were made since
static QStringList changed(const QMap<QString, QByteArray> &was, const QString &w)
{
    QStringList l;
    for (const QString &x : differs(was, bytesBelow(w), {QS("/index.json"), QS("/settings/backup-id.txt"), QS("/settings/lock"), QS("/settings/look.json"), QS("/settings/spare-copy.qbx"), QS("/settings/spare-copy-2.qbx"), QS("/settings/spare-copy-3.qbx")}))
        if (!x.startsWith(QS("+")) || x.contains(QS("put aside")))
            if (!x.endsWith(QS(".quillbinder/The Weir.qbx")))
                l << x;
    return l;
}

static void trouble(const QString &w)
{
    {
        // some files cannot be moved: another program has them open, the network drive is read only
        Small s = small(w + QS("/cannot"));
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result before = check_::look(o);
        const QMap<QString, QByteArray> was = bytesBelow(w + QS("/cannot"));
        const QString name = QFileInfo(before.copies.last().path).fileName();
        qputenv("QB_TEST_CLEANUP_FAILS", name.toUtf8());
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
        qunsetenv("QB_TEST_CLEANUP_FAILS");
        check(out.ok && out.moved.left.size() == 1 && out.moved.left.first().contains(name) && QFileInfo::exists(before.copies.last().path), QS("a file that cannot be moved stays where it is and is named, the others go"), out.error + out.moved.left.join(QLatin1Char('\n')));
        const QSet<QString> has = collected(s.folder);
        check(std::all_of(onlyOld().begin(), onlyOld().end(), [&](const QString &x) { return has.contains(x); }), QS("... every sentence is in the collection"));
        // a second file with the old name stands in the way of the way back
        const QString inTheWay = QFileInfo(before.copies.first().path).absoluteFilePath();
        put(inTheWay, "something else");
        const clean_::Report back = clean_::undo(s.p.get(), out.first);
        check(!back.ok && back.left.size() == 1 && back.left.first().contains(QFileInfo(inTheWay).fileName()) && bytes(inTheWay) == "something else", QS("Undo writes over nothing: a file with the same name stays, and the one that was put aside, too"), back.left.join(QLatin1Char('\n')));
        const QList<clean_::Aside> l = clean_::asidesIn(s.backups, o.projectId);
        check(l.size() == 1 && l.first().files.size() == 1 && l.first().state == clean_::Aside::Done, QS("... and is still in the list of what lies aside"));
        QFile::remove(inTheWay);
        check(clean_::undo(s.p.get(), out.first).ok && changed(was, w + QS("/cannot")).isEmpty(), QS("... once it is out of the way, everything is back"), changed(was, w + QS("/cannot")).join(QLatin1Char('\n')));
    }
    {
        // the collection cannot be written: nothing moves
        Small s = small(w + QS("/collection"));
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result before = check_::look(o);
        const QMap<QString, QByteArray> was = bytesBelow(w + QS("/collection"));
        for (const char *what : {"1|No space left on device|old-passages", "1|No space left on device|list.json", "1|No space left on device|cleanups.json"}) {
            qputenv("QB_TEST_WRITE_FAILS", what);
            const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
            qunsetenv("QB_TEST_WRITE_FAILS");
            const QStringList l = changed(was, w + QS("/collection"));
            check(!out.ok && out.error.contains(QS("No space left")) && l.isEmpty(), QS("a full disk (%1): nothing was moved").arg(QString::fromLatin1(what).section(QLatin1Char('|'), 2)), out.error + l.join(QLatin1Char('\n')));
        }
    }
    {
        // what was put aside is damaged there, or a file of the project goes meanwhile: everything goes back
        Small s = small(w + QS("/damaged"));
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        for (const bool own : {false, true}) {
            const check_::Result before = check_::look(o);
            const QMap<QString, QByteArray> was = bytesBelow(w + QS("/damaged"));
            bool done = false;
            QString hit;
            QByteArray had;
            clean_::Steps steps;
            steps.progress = [&](clean_::Stage stage, int, int, const QString &) {
                if (stage == clean_::Stage::Count && !done) {
                    done = true;
                    const QString aside = clean_::asidesIn(s.backups, o.projectId).value(0).place;
                    hit = own ? s.folder + QS("/content/%1/keep.dat").arg(s.id) : aside + QS("/backups/") + QDir(aside + QS("/backups")).entryList(QDir::Files).value(0);
                    had = bytes(hit);
                    if (own)
                        QFile::remove(hit);
                    else
                        put(hit, had.left(had.size() / 2));
                }
                if (stage == clean_::Stage::Back && !had.isEmpty() && !own && !QFileInfo::exists(hit + QS(".x"))) { // (so that the bytes can be compared below)
                    put(hit, had);
                    had.clear();
                }
                return true;
            };
            if (own) {
                put(s.folder + QS("/content/%1/keep.dat").arg(s.id), "\x89PNG\r\n\x1a\nxyz");
                setText(s.p.get(), s.id, false, {QS("The heron waited. It left.")});
            }
            const check_::Result first = own ? check_::look(o) : before;
            const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, first, everything(s, first), steps);
            const QStringList l = changed(was, w + QS("/damaged"));
            check(done && !out.ok && out.back && !out.error.isEmpty() && l.isEmpty(), own ? QS("a file of the project is missing at the end: everything goes back") : QS("a backup that was put aside cannot be read there: everything goes back"), out.error + l.join(QLatin1Char('\n')));
        }
    }
    {
        // Stop, at every step
        Small s = small(w + QS("/stop"));
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        int bad = 0, stops = 0;
        QString why;
        QSet<int> stages;
        // (-5 to -1: at the first step of each stage, some have only one, and once the collection has everything, that stage does not come any more; then at
        // more and more steps of the whole)
        const int stageOf[] = {int(clean_::Stage::Backup), int(clean_::Stage::ReadBackup), int(clean_::Stage::Keep), int(clean_::Stage::Move), int(clean_::Stage::Count)};
        for (int at = -5; at < 400; at += at < 0 ? (at == -1 ? 2 : 1) : 1 + at / 6) {
            const check_::Result before = check_::look(o);
            const QMap<QString, QByteArray> was = bytesBelow(w + QS("/stop"));
            int n = 0;
            bool stopped = false;
            clean_::Stage last = clean_::Stage::Backup;
            clean_::Steps steps;
            steps.progress = [&](clean_::Stage stage, int, int, const QString &) {
                ++n;
                if (at < 0 ? int(stage) == stageOf[at + 5] : n == at)
                    last = stage, stopped = true;
                return !stopped;
            };
            const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before), steps);
            if (!stopped) { // (it went through)
                check(out.ok, QS("(the whole of it takes %1 steps)").arg(n), out.error);
                check(clean_::undo(s.p.get(), out.first).ok, QS("(... and back)"));
                break;
            }
            ++stops;
            stages << int(last);
            const QStringList l = changed(was, w + QS("/stop"));
            if (out.ok || !l.isEmpty() || !clean_::noted(s.folder).isEmpty() || !clean_::asidesIn(s.backups, o.projectId).isEmpty()) {
                ++bad;
                why = QS("at %1 (%2): ").arg(at).arg(int(last)) + out.error + QLatin1Char('\n') + l.join(QLatin1Char('\n'));
            }
        }
        check(bad == 0 && stops > 15 && stages.size() == 5, QS("Stop at %1 different moments, in the backup, the collection, the moving, and the counting: everything is where it was").arg(stops), why + QS(" %1 stages").arg(stages.size()));
    }
    {
        // on another drive the files are copied, compared, and only then do the originals go
        Small s = small(w + QS("/copied"), true);
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result before = check_::look(o);
        const QMap<QString, QByteArray> was = bytesBelow(w + QS("/copied"));
        qputenv("QB_TEST_CLEANUP_COPIES", "1");
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
        const clean_::Aside a = clean_::readPlace(out.first);
        const bool sealed = std::none_of(a.files.begin(), a.files.end(), [&](const clean_::Aside::File &f) { return bytes(out.first + (f.project ? QS("/project/") : QS("/backups/")) + f.rel).contains("Only "); });
        const clean_::Report back = clean_::undo(s.p.get(), out.first);
        qunsetenv("QB_TEST_CLEANUP_COPIES");
        check(out.ok && a.files.size() == out.moved.files && sealed && back.ok && changed(was, w + QS("/copied")).isEmpty(), QS("on another drive: copied there and back, byte for byte, and encrypted files stay encrypted"),
              out.error + back.left.join(QLatin1Char('\n')) + changed(was, w + QS("/copied")).join(QLatin1Char('\n')));
        const QSet<QString> has = collected(s.folder);
        const bool closed = !bytes(s.folder + QS("/") + oldpassages::folderName() + QS("/") + oldpassages::namesIn(s.folder).value(0)).contains("Only ");
        check(std::all_of(onlyOld().begin(), onlyOld().end(), [&](const QString &x) { return has.contains(x); }) && closed, QS("... the collection of an encrypted project is encrypted, and has every sentence"));
    }
}

// what never goes, and what is told
static void limits(const QString &w)
{
    QString err;
    {
        // a sync program's copies that were moved to settings/conflicts belong to their document
        Small s = small(w + QS("/moved"));
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result r = check_::look(o);
        QHash<QString, What> of;
        for (const check_::Finding &f : r.findings)
            for (const auto &x : f.passages)
                if (f.id == s.id)
                    of.insert(x.text.trimmed(), f.what);
        check(of.value(QS("Only the copy with a computer's name has this."), What::Title) == What::Text && of.value(QS("Only the moved safe backup has this."), What::Title) == What::Notes,
              QS("a sync program's copies in settings/conflicts belong to their document, as its text and its notes"), QStringList(of.keys()).join(QLatin1Char('\n')));
        // pictures and other files among them are no texts: one that the project has elsewhere may go, the others stay, and no old backup counts for them
        const QString there = s.p->settingsDir() + QS("/conflicts/content-%1-").arg(s.id);
        put(s.folder + QS("/content/%1/file.png").arg(s.id), "\x89PNG\r\n\x1a\nthe heron");
        put(there + QS("images-heron.png"), "\x89PNG\r\n\x1a\nthe heron");
        put(there + QS("images-weir.png"), "\x89PNG\r\n\x1a\nthe weir");
        put(there + QS("file-OLD-LAPTOP.pdf"), "%PDF-1.7\nThis sentence stands in a PDF and nowhere else.\n");
        put(there + QS("file.mp3"), QByteArray("ID3\x04\0\0 A sentence in a recording.", 33));
        const QString old = backUpAs(s.p.get(), s.backups, QDateTime::currentDateTime().addDays(-400));
        const check_::Result files = check_::look(o);
        const check_::AreaSum *stay = files.area(Area::KeptFiles), *go = files.area(Area::KeptAside);
        check(stay && stay->files == 3 && go && std::count_if(go->list.begin(), go->list.end(), [](const QString &f) { return f.endsWith(QS("images-heron.png")); }) == 1 && !check_::couldGo(Area::KeptFiles),
              QS("a picture, a PDF, and a recording that only settings/conflicts has are named and stay"), stay ? stay->list.join(QLatin1Char('\n')) : QString());
        check(std::none_of(files.findings.begin(), files.findings.end(), [](const check_::Finding &f) { return std::any_of(f.passages.begin(), f.passages.end(), [](const auto &x) { return x.text.contains(QS("PDF")) || x.text.contains(QS("recording")); }); }),
              QS("... and nobody reads them as texts"));
        const clean_::Outcome swept = clean_::cleanUp(s.p.get(), o, files, everything(s, files));
        check(swept.ok && !QFileInfo::exists(old) && !QFileInfo::exists(there + QS("images-heron.png")) && QFileInfo::exists(there + QS("images-weir.png")) && QFileInfo::exists(there + QS("file-OLD-LAPTOP.pdf")) && QFileInfo::exists(there + QS("file.mp3")),
              QS("... after a cleanup of everything, too"), swept.error);
        check(clean_::undo(s.p.get(), swept.first).ok, QS("(... and back)"));
        // files that went by hand after the look: the others go, and come back, and nothing is reported as missing
        QStringList mine;
        for (const check_::Copy &c : r.copies)
            if (c.backup)
                mine << c.path;
        clean_::Wanted one, two;
        one.backups = {mine.value(0)};
        two.backups = {mine.value(0), mine.value(1)};
        const QByteArray had = bytes(mine.value(0));
        QFile::remove(mine.value(0));
        const clean_::Outcome none = clean_::cleanUp(s.p.get(), o, r, one);
        const QStringList left = QDir(s.backups).entryList({QS("Quillbinder put aside*")});
        check(!none.ok && none.first.isEmpty() && none.error.count(QLatin1Char('\n')) == 0 && !none.error.isEmpty() && left.isEmpty() && clean_::noted(s.folder).isEmpty(), QS("the only file that was chosen is gone: it says so, and leaves no empty folder"), none.error + QLatin1Char('\n') + left.join(QLatin1Char('\n')));
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, r, two);
        check(out.ok && out.moved.files == 1 && out.moved.left.size() == 1 && clean_::readPlace(out.first).files.size() == 1, QS("one of two is gone: the other one goes, and the list names only that"), out.error);
        const clean_::Report back = clean_::undo(s.p.get(), out.first);
        check(back.ok && back.left.isEmpty() && QFileInfo::exists(mine.value(1)), QS("... and it comes back without a complaint"), back.error + back.left.join(QLatin1Char('\n')));
        put(mine.value(0), had);
    }
    {
        Small s = small(w + QS("/files"));
        const QString picture = s.folder + QS("/content/%1/images/heron.png").arg(s.id);
        put(picture, "\x89PNG\r\n\x1a\nthe heron");
        QStringList both;
        for (int i = 0; i < 2; ++i)
            both << backUpAs(s.p.get(), s.backups, QDateTime::currentDateTime().addDays(-500 + i));
        QFile::remove(picture);
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result r = check_::look(o);
        QHash<QString, int> keeps;
        const clean_::Wanted all = everything(s, r);
        const QHash<QString, int> only = clean_::onlyPlaceOfFiles(r, all.backups);
        qint64 size = 0;
        check(only == QHash<QString, int>{{both.last(), 1}} && clean_::lostWith(r, all.backups, &size) == 1 && size > 0, QS("of the backups with a picture that is nowhere else, the newest one should stay"), QStringList(only.keys()).join(QLatin1Char('\n')));
        check(clean_::onlyPlaceOfFiles(r, {both.first()}).isEmpty() && clean_::lostWith(r, {both.first()}) == 0, QS("... the older one can go"));
        const clean_::Wanted w2 = clean_::suggested(s.p.get(), r, &keeps);
        check(!w2.backups.contains(both.last()) && clean_::lostWith(r, w2.backups) == 0, QS("... and the suggestion never takes the last copy of a picture"));
        // the writer wants it all the same: it is told when it comes to deleting
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, r, all);
        check(out.ok && clean_::readPlace(out.first).lost == 1, QS("a cleanup that takes it knows of the picture"), out.error);
        // what cannot be read stays, and nothing is done while a text of the project is damaged
        const QString old = s.folder + QS("/content/%1/text-Attic-safeBackup-0002.rtf").arg(s.id);
        put(old, "{\\rtf1 cut off");
        const check_::Result again = check_::look(o);
        const QList<clean_::Thing> things = clean_::thingsOf(s.p.get(), again, everything(s, again));
        check(clean_::whyNot(s.p.get(), again).isEmpty() && std::none_of(things.begin(), things.end(), [&](const clean_::Thing &t) { return t.path == old; }), QS("a copy that cannot be read stays where it is"), clean_::whyNot(s.p.get(), again));
        QFile::remove(old);
        s.p->save(&err);
        const QString text = s.p->docs()->textPath(s.id);
        const QByteArray had = bytes(text);
        QFile::remove(text);
        const check_::Result bad = check_::look(o);
        const QMap<QString, QByteArray> was = bytesBelow(w + QS("/files"));
        const clean_::Outcome no = clean_::cleanUp(s.p.get(), o, bad, everything(s, bad));
        check(!no.ok && !no.error.isEmpty() && differs(was, bytesBelow(w + QS("/files")), {}).isEmpty(), QS("while a text of the project is missing nothing is cleaned up"), no.error);
        put(text, had);
    }
    {
        // shared with other devices: only what belongs to this device goes
        Small s = small(w + QS("/shared"));
        put(s.folder + QS("/livesync/authority.json"), "{}");
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result r = check_::look(o);
        clean_::Wanted all = everything(s, r);
        for (int i = 0; i < int(Area::Count); ++i)
            all.areas << Area(i);
        QStringList l;
        int backups = 0;
        for (const clean_::Thing &t : clean_::thingsOf(s.p.get(), r, all)) {
            backups += t.project ? 0 : 1;
            if (t.project && !t.rel.startsWith(QS("settings/")))
                l << t.rel;
        }
        check(l.isEmpty() && backups == 5 && !clean_::snapshotsMayGo(s.p.get()), QS("of a shared project no text, picture, or snapshot goes, only this device's own files and backups"), l.join(QLatin1Char('\n')));
        const QMap<QString, QByteArray> was = bytesBelow(w + QS("/shared"));
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, r, all);
        const QSet<QString> has = collected(s.folder);
        check(out.ok && has.contains(QS("Only the backup of day 3 has this.")) && has.contains(QS("Only what was kept aside has this.")), QS("... and the collection has every sentence first"), out.error);
        check(clean_::undo(s.p.get(), out.first).ok && changed(was, w + QS("/shared")).isEmpty(), QS("... and back"), changed(was, w + QS("/shared")).join(QLatin1Char('\n')));
    }
    {
        // deleted from the collection: it stays away, unless it was in the project again later
        Small s = small(w + QS("/dropped"));
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result r = check_::look(o);
        clean_::Wanted one;
        one.areas << Area::KeptAside;
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, r, one);
        const auto entry = [&](const check_::Result &x, const QList<check_::Finding> &l) {
            Q_UNUSED(x)
            return std::find_if(l.begin(), l.end(), [&](const check_::Finding &f) { return std::any_of(f.passages.begin(), f.passages.end(), [](const check_::Passage &p) { return p.text.contains(QS("backup of day 2")); }); });
        };
        const auto at = entry(out.after, out.after.kept);
        check(out.ok && at != out.after.kept.end() && oldpassages::drop(s.folder, *at, QDateTime::currentDateTime(), &err), QS("a passage is deleted from the collection"), out.error + err);
        const check_::Result next = check_::look(o);
        check(entry(next, next.kept) == next.kept.end() && entry(next, next.findings) == next.findings.end(), QS("... and does not come back from the backup that still has it"));
        QTest::qWait(1100);
        setText(s.p.get(), s.id, false, {QS("The heron waited. Only the backup of day 2 has this.")});
        s.p->save(&err);
        backUpAs(s.p.get(), s.backups, QDateTime::currentDateTime().addSecs(5));
        setText(s.p.get(), s.id, false, {QS("The heron waited. It left.")});
        s.p->save(&err);
        const check_::Result later = check_::look(o);
        check(entry(later, later.findings) != later.findings.end(), QS("... but when the writer wrote it once more, a later copy brings it back"));
    }
}

// A backup folder that has two names (0.114.0, found by reading): a link leads to it, and it may be put in the list by its own name, too
static void names(const QString &w)
{
    const auto notes = [](const QString &id) { // (the parts before this one leave entries of their own)
        const QJsonArray all = QJsonDocument::fromJson(bytes(dataDir() + QS("/cleanups.json"))).array();
        return std::count_if(all.begin(), all.end(), [&](const QJsonValue &v) { return v.toObject().value(QS("id")).toString() == id; });
    };
    QString err;
    for (const bool byLink : {true, false}) {
        const QString what = byLink ? QS("(the link in the list of cleanups) ") : QS("(the folder itself in the list) ");
        Small s = small(w + QS("/link-%1").arg(int(byLink)));
        const QString link = w + QS("/link-%1/to the backups").arg(int(byLink)), id = backup::projectId(s.p.get());
        check(secondName(s.backups, link), what + QS("(a link leads to the backups)"));
        const check_::Options o = optionsOf(s.p.get(), link);
        const check_::Result before = check_::look(o);
        const auto was = bytesBelow(s.backups);
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
        check(out.ok && out.first.startsWith(link + QLatin1Char('/')) && notes(id) == 1, what + QS("the cleanup, with the backup folder behind a link"), out.error);
        // as the window does it: the name comes from the list
        const QList<clean_::Aside> list = clean_::asidesOf(s.folder, id, {byLink ? link : s.backups});
        check(list.size() == 1 && list.first().place.startsWith((byLink ? link : s.backups) + QLatin1Char('/')), what + QS("it is in the list once, with the name that the writer knows"), list.isEmpty() ? QString() : list.first().place);
        check(clean_::keepLonger(list.value(0).place, QDateTime::currentDateTime(), &err) && notes(id) == 1, what + QS("thirty more days: still one entry in this device's list"), err);
        const clean_::Report back = clean_::undo(s.p.get(), list.value(0).place);
        const QStringList other = differs(was, bytesBelow(s.backups));
        check(back.ok && back.left.isEmpty() && std::none_of(other.begin(), other.end(), [](const QString &x) { return x.startsWith(QLatin1Char('-')) || x.contains(QS("put aside")); }), what + QS("every backup is back"), other.join(QLatin1Char('\n')));
        check(notes(id) == 0 && clean_::noted(s.folder).isEmpty() && clean_::overdue(s.folder, QDateTime::currentDateTime().addDays(100)).first.isEmpty(), what + QS("... and nothing is left in this device's list, so nobody is asked about it later"));
    }
    // the backups by the one name, what lies in the project (beside the backups) by the other one
    Small s = small(w + QS("/two"));
    const QString link = w + QS("/two/to the backups");
    secondName(s.backups, link);
    const check_::Result r = check_::look(optionsOf(s.p.get(), link));
    QList<clean_::Thing> things = clean_::thingsOf(s.p.get(), r, everything(s, r));
    int ofProject = 0, own = 0, linked = 0;
    for (clean_::Thing &t : things) {
        if (t.project) {
            ++ofProject;
        } else if (own <= linked) {
            t.folder = s.backups;
            ++own;
        } else {
            ++linked;
        }
    }
    const auto was = bytesBelow(w + QS("/two"));
    QString first;
    const clean_::Report out = clean_::putAside(s.folder, backup::projectId(s.p.get()), link, things, QDateTime::currentDateTime(), &first);
    check(out.ok && out.left.isEmpty() && out.files == things.size() && ofProject > 3 && own > 1 && linked > 1, QS("one folder under two names: everything goes (%1 of the project, %2 and %3 backups)").arg(ofProject).arg(own).arg(linked), out.error + out.left.join(QLatin1Char('\n')));
    check(clean_::placesOf(first).size() == 1 && clean_::readPlace(first).files.size() == things.size(), QS("... into one place, whose list names every file"), QS("%1 of %2").arg(clean_::readPlace(first).files.size()).arg(things.size()));
    const clean_::Report back = clean_::putBack(first, s.folder);
    const QStringList other = differs(was, bytesBelow(w + QS("/two")));
    check(back.ok && back.files == things.size() && other.isEmpty(), QS("... and every one of them comes back, byte for byte"), QS("%1\n").arg(back.files) + other.join(QLatin1Char('\n')));
}

// The project is not what it was when it is undone: encrypted, decrypted, with other keys, shared (found by reading, 2026-12-31)
static void later(const QString &w)
{
    enum { Same, Decrypted, Encrypted, NewKeys };
    const char *const names[] = {"as it was", "decrypted since", "encrypted since", "with other keys since"};
    for (const int how : {int(Same), int(Decrypted), int(Encrypted), int(NewKeys)}) {
        const QString what = QS("(%1) ").arg(QString::fromLatin1(names[how]));
        const QString dir = w + QS("/%1").arg(how);
        const bool sealed = how != Encrypted;
        QString err;
        Small s = small(dir, sealed);
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result before = check_::look(o);
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
        check(out.ok && before.snapshots == 5, what + QS("the cleanup"), out.error);
        if (sealed) {
            // (the writer's own words: the titles of the snapshots, and what stands in the files; the README and the folder's name are the program's)
            QStringList told;
            const QMap<QString, QByteArray> aside = contentsBelow(s.backups);
            int lists = 0;
            for (auto it = aside.cbegin(); it != aside.cend(); ++it) {
                lists += it.key().endsWith(QS("/list.json")) ? 1 : 0;
                const QByteArray titles = QByteArray::fromBase64(QJsonDocument::fromJson(it.value()).object().value(QS("titles")).toString().toLatin1());
                for (const char *word : {"For my sister", "Saved", "Only ", "heron"})
                    if (it.value().contains(word) || titles.contains(word))
                        told << it.key() + QS(": ") + QLatin1String(word);
            }
            const QByteArray own = bytes(dataDir() + QS("/cleanups.json"));
            check(lists == 1 && aside.size() > 12 && told.isEmpty() && !own.isEmpty() && !own.contains("For my sister"), what + QS("no title of a snapshot and no sentence can be read beside the backups"), told.join(QLatin1Char('\n')));
        }
        // the project is closed, and something happens to it
        s.p.reset();
        if (how == Decrypted) {
            check(crypto::decryptFolder(s.folder, {}, &err), what + QS("(the project is decrypted)"), err);
            KeyRing::device().lockAll(); // (as in the next run of the program: nothing opens this project's key by itself any more)
        } else if (how == Encrypted) {
            const pk::Created made = pk::create(QS("M3XQ8"), QS("The Weir"));
            check(made.ok && pk::writeFiles(s.folder, made.files, &err) && encryptFolder(s.folder, made.recipients, {}, &err, made.set), what + QS("(the project is encrypted)"), made.error + err);
        } else if (how == NewKeys) {
            const pk::Changed c = pk::newWords(s.folder, &err);
            check(c.ok && crypto::changeKeys(s.folder, c.recipients, c.files, {}, &err), what + QS("(it gets a new sheet)"), c.error + err);
        }
        s.index = s.folder + QLatin1Char('/') + QDir(s.folder).entryList({QS("*.qbx")}, QDir::Files).value(0);
        s.p = Project::open(s.index, &err);
        if (!s.p) {
            check(false, what + QS("(it opens)"), err);
            continue;
        }
        const clean_::Report back = clean_::undo(s.p.get(), out.first);
        check(back.ok && back.waiting == 0 && back.files == out.moved.files && !QFileInfo::exists(out.first), what + QS("Undo brings every file back"), back.error + back.left.join(QLatin1Char('\n')));
        const check_::Result after = check_::look(optionsOf(s.p.get(), s.backups));
        check(after.ok && after.problems.isEmpty() && after.snapshots == 5 && after.snapshotTitles.values().contains(QS("For my sister")), what + QS("... the snapshots can be read, with their titles"),
              after.error + QString::number(after.snapshots) + (after.problems.isEmpty() ? QString() : after.problems.first().file));
        QStringList read;
        for (const auto &x : snapshots::list(s.p.get(), s.id)) {
            QTextDocument d;
            if (snapshots::load(s.p.get(), x, &d, &err))
                read << d.toPlainText();
        }
        check(read.size() == 5 && read.join(QLatin1Char(' ')).count(QS("Only the snapshot of day")) == 5, what + QS("... and opened"), read.join(QLatin1Char('|')) + err);
        // each file is as the project's files are now
        QStringList other;
        const QStringList now = crypto::messageKeyIds(s.p->docs()->textPath(s.id));
        const QMap<QString, QByteArray> files = contentsBelow(s.folder);
        for (auto it = files.cbegin(); it != files.cend(); ++it) {
            const QString rel = it.key().mid(it.key().indexOf(QLatin1String("content/")));
            if (!(it.key().contains(QLatin1String("content/")) || it.key().contains(QLatin1String("snapshots/")) || it.key().contains(QLatin1String("conflicts/"))))
                continue;
            if (crypto::messageKeyIdsIn(it.value().left(16 * 1024)) != now || vault::isSealedData(it.value()) != (how != Decrypted))
                other << rel;
        }
        if (how == Same) { // (what the program writes when it cannot save says what opens it, and what a "password" is)
            s.p->markIndexDirty();
            const auto rep = s.p->makeEmergencyCopy(dir + QS("/elsewhere"));
            const QString note = QString::fromUtf8(bytes(rep.dir + QS("/README.txt")));
            check(note.contains(QLatin1String("recovery-key-locked.asc")) && note.contains(QLatin1String("asks for a password or a passphrase, type the six words")), QS("a copy of what could not be saved: its note says that the six words are the password"), note);
        }
        check(other.isEmpty() && now.isEmpty() == (how == Decrypted), what + (how == Decrypted ? QS("... every file is plain, as the project is") : QS("... every file is encrypted, to the keys that the project has now")), other.join(QLatin1Char('\n')));
    }
    {
        // cleaned up alone, and shared since: what all devices have in common does not turn up in the folder; what is this device's own comes back
        Small s = small(w + QS("/shared"), true);
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result before = check_::look(o);
        const QMap<QString, QByteArray> was = bytesBelow(w + QS("/shared"));
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
        const auto common = [](const QString &rel) { return rel.startsWith(QS("content/")) || rel.startsWith(QS("snapshots/")) || rel.startsWith(QS("fonts/")); };
        const QList<clean_::Aside::File> aside = clean_::readPlace(out.first).files;
        const qint64 of = std::count_if(aside.begin(), aside.end(), [&](const clean_::Aside::File &f) { return f.project && common(f.rel); });
        check(out.ok && of >= 7 && of < aside.size() && clean_::waitsForSharing(s.p.get(), out.first) == 0, QS("a cleanup before the project is shared takes snapshots and pictures, too"), out.error + QString::number(of));
        put(s.folder + QS("/livesync/authority.json"), "{}");
        const QMap<QString, QByteArray> shared = bytesBelow(s.folder);
        check(clean_::waitsForSharing(s.p.get(), out.first) == of, QS("shared since: these wait"));
        const clean_::Report half = clean_::undo(s.p.get(), out.first);
        QStringList came;
        const QMap<QString, QByteArray> then = bytesBelow(s.folder);
        for (auto it = then.cbegin(); it != then.cend(); ++it)
            if (shared.value(it.key()) != it.value() && (it.key().contains(QS("/content/")) || it.key().startsWith(QS("content/")) || it.key().contains(QS("snapshots/"))))
                came << it.key();
        const clean_::Aside rest = clean_::readPlace(out.first);
        check(half.ok && half.waiting == of && half.left.isEmpty() && half.files == aside.size() - of && came.isEmpty() && zips(s.backups).size() == 6, QS("Undo: the backups and this device's own files are back, and nothing turns up among the files of all devices"),
              half.error + half.left.join(QLatin1Char('\n')) + came.join(QLatin1Char('\n')));
        check(rest.isValid() && rest.state == clean_::Aside::Done && rest.files.size() == of && clean_::cutOff(s.folder).first.isEmpty() && clean_::noted(s.folder).size() == 1, QS("... the others are still aside, in good order"), QString::number(rest.files.size()));
        const clean_::Report again = clean_::undo(s.p.get(), out.first);
        check(again.ok && again.files == 0 && again.waiting == of, QS("... once more changes nothing"));
        QFile::remove(s.folder + QS("/livesync/authority.json"));
        QDir().rmdir(s.folder + QS("/livesync"));
        const clean_::Report whole = clean_::undo(s.p.get(), out.first);
        const check_::Result after = check_::look(o);
        check(whole.ok && whole.waiting == 0 && whole.files == of && changed(was, w + QS("/shared")).isEmpty() && after.snapshotTitles.values().contains(QS("For my sister")), QS("not shared any more: Undo brings them back as well, with their titles"),
              whole.error + changed(was, w + QS("/shared")).join(QLatin1Char('\n')));
    }
}

// the fonts beside the backups (core/BackupFonts.h)
static void fonts(const QString &w)
{
    namespace bf = backup::fonts;
    Small s = small(w);
    const auto age = [](const QString &file) {
        QFile f(file);
        return f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime::currentDateTime().addDays(-60), QFileDevice::FileModificationTime);
    };
    const auto font = [&](const char *name) {
        const QByteArray b = bytes(QStringLiteral(QB_TEST_SOURCE_DIR) + QS("/tests/fonts/source-serif-4/") + QLatin1String(name));
        const QString file = s.folder + QS("/fonts/") + fontfile::nameFor(b);
        QDir().mkpath(s.folder + QS("/fonts"));
        put(file, b);
        return file;
    };
    const QString id = backup::projectId(s.p.get()), home = s.backups + QLatin1Char('/') + bf::folderName(id);
    const auto stored = [&] { return QDir(home).entryList({QS("*.ttf")}, QDir::Files); };
    const QString roman = font("SourceSerif4Variable-Roman.ttf");
    const QString old = backUpAs(s.p.get(), s.backups, QDateTime::currentDateTime().addDays(-90));
    QFile::remove(roman);
    font("SourceSerif4Variable-Italic.ttf");
    backUpAs(s.p.get(), s.backups, QDateTime::currentDateTime().addDays(-2));
    for (const QString &f : stored())
        age(home + QLatin1Char('/') + f);
    const QByteArray oldBytes = bytes(old);
    check(stored().size() == 2 && bf::listOf(old).state == bf::List::State::Beside, QS("(two fonts beside the backups, one of them only for an old backup)"), stored().join(QLatin1Char(' ')));
    const check_::Options o = optionsOf(s.p.get(), s.backups);
    for (const bool good : {false, true}) {
        const check_::Result r = check_::look(o);
        clean_::Wanted one;
        one.backups << old;
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, r, one);
        check(out.ok && !QFileInfo::exists(old), QS("a backup whose fonts lie beside it goes aside; the new one is compared with the project, with its fonts"), out.error);
        check(bf::unneeded(s.backups, id).isEmpty() && bf::cleanUp(s.backups, id) == 0 && stored().size() == 2, QS("... its font stays as long as it can come back"));
        if (!good) {
            const clean_::Report back = clean_::undo(s.p.get(), out.first);
            check(back.ok && bytes(old) == oldBytes && bf::allThere(s.backups, bf::listOf(old)), QS("... it comes back whole, with its font"), back.left.join(QLatin1Char('\n')));
        } else {
            const clean_::Outcome gone = clean_::deleteAside(s.p.get(), o, out.first);
            check(gone.ok && stored().size() == 1, QS("... and the font goes when the backup is deleted for good; the other one stays"), gone.error + stored().join(QLatin1Char(' ')));
        }
    }
}

// (the program that crashes: started by the part below, in the same home)
// The program ends without a word (Windows: _exit() still lets every DLL say goodbye)
[[noreturn]] static void endNow(int code)
{
#ifdef Q_OS_WIN
    ::TerminateProcess(::GetCurrentProcess(), UINT(code));
#endif
    _exit(code);
}

static void crashChild(const QString &)
{
    const QStringList a = qEnvironmentVariable("QB_V0114C_CHILD").split(QLatin1Char('|'));
    QString err;
    Small s;
    s.index = a.value(0);
    s.backups = a.value(1);
    s.folder = QFileInfo(s.index).absolutePath();
    s.p = Project::open(s.index, &err);
    if (!s.p)
        endNow(3);
    const check_::Options o = optionsOf(s.p.get(), s.backups);
    const check_::Result before = check_::look(o);
    const int at = a.value(2).toInt();
    int n = 0;
    clean_::Steps steps;
    steps.progress = [&](clean_::Stage stage, int, int, const QString &) {
        if (stage != clean_::Stage::Backup && stage != clean_::Stage::ReadBackup && ++n == at)
            endNow(77);
        return true;
    };
    const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before), steps);
    endNow(out.ok ? 0 : 4);
}

static void crash(const QString &w)
{
    Small s = small(w);
    const QString id = backup::projectId(s.p.get());
    int crashes = 0, bad = 0, moving = 0;
    QString why;
    for (int at = 1; at < 400; at += 1 + at / 5) {
        s.p->save(&why);
        s.p.reset(); // (the other program opens it)
        const QMap<QString, QByteArray> was = bytesBelow(w);
        QProcess c;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert(QS("QB_V0114C_PART"), QS("crash-child"));
        e.insert(QS("QB_V0114C_HOME"), ownHome);
        e.insert(QS("QB_V0114C_CHILD"), QStringList{s.index, s.backups, QString::number(at)}.join(QLatin1Char('|')));
        c.setProcessEnvironment(e);
        c.start(QCoreApplication::applicationFilePath(), {outDir});
        c.waitForFinished(60000);
        QFile::remove(s.folder + QS("/settings/lock"));
        s.p = Project::open(s.index, &why);
        if (!s.p) {
            check(false, QS("(it opens after the crash)"), why);
            return;
        }
        if (c.exitCode() == 0) {
            const QList<clean_::Noted> l = clean_::noted(s.folder);
            check(l.size() == 1 && !l.first().moving && clean_::cutOff(s.folder).first.isEmpty() && clean_::undo(s.p.get(), l.value(0).first).ok, QS("(without a crash it goes through, and back)"));
            break;
        }
        ++crashes;
        if (c.exitCode() != 77) {
            ++bad;
            why = QS("at %1: exit %2 %3").arg(at).arg(c.exitCode()).arg(QString::fromUtf8(c.readAllStandardOutput() + c.readAllStandardError()).right(600));
            break;
        }
        const clean_::Noted n = clean_::cutOff(s.folder);
        if (!n.first.isEmpty()) {
            ++moving;
            const clean_::Report r = clean_::undo(s.p.get(), n.first);
            if (!r.ok)
                why = r.left.join(QLatin1Char('\n'));
        }
        const QStringList l = changed(was, w);
        if (!l.isEmpty() || !clean_::noted(s.folder).isEmpty() || !clean_::asidesIn(s.backups, id).isEmpty()) {
            ++bad;
            why = QS("at %1: ").arg(at) + why + l.join(QLatin1Char('\n'));
            break;
        }
    }
    check(crashes > 12 && moving > 6 && bad == 0, QS("the program ends without a word at %1 different moments, %2 of them after files were moved: the next start puts everything back").arg(crashes).arg(moving), why);
    const check_::Result r = check_::look(optionsOf(s.p.get(), s.backups));
    check(r.ok && r.snapshots == 5 && r.snapshotTitles.values().contains(QS("For my sister")), QS("... the snapshots have their titles"), QStringList(r.snapshotTitles.values()).join(QLatin1Char('|')));
}

#ifdef Q_OS_WIN
// as a sync program, a virus scanner, or a preview has a file open: others may read it, and nobody can rename, change, or delete it
static HANDLE holdOpen(const QString &path)
{
    return ::CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
}

static void held(const QString &w)
{
    const auto allKept = [](const QString &folder) {
        const QSet<QString> has = collected(folder);
        return std::all_of(onlyOld().begin(), onlyOld().end(), [&](const QString &x) { return has.contains(x); });
    };
    {
        Small s = small(w + QS("/open"));
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result before = check_::look(o);
        const QMap<QString, QByteArray> was = bytesBelow(w + QS("/open"));
        const QString zip = before.copies.last().path, own = s.folder + QS("/content/%1/images/unused.png").arg(s.id);
        HANDLE h[] = {holdOpen(zip), holdOpen(own)};
        check(h[0] != INVALID_HANDLE_VALUE && h[1] != INVALID_HANDLE_VALUE, QS("(a backup and a picture are open in another program)"));
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
        for (HANDLE x : h)
            ::CloseHandle(x);
        const clean_::Aside a = clean_::readPlace(out.first);
        check(out.ok && out.moved.left.size() == 2 && QFileInfo::exists(zip) && QFileInfo::exists(own) && a.files.size() == out.moved.files && out.moved.files > 8 && allKept(s.folder),
              QS("what another program has open stays where it is and is named, the others go"), out.error + out.moved.left.join(QLatin1Char('\n')));
        check(std::none_of(a.files.begin(), a.files.end(), [&](const clean_::Aside::File &f) { return own.endsWith(f.rel) || zip.endsWith(QLatin1Char('/') + f.rel); }) && !QFileInfo::exists(out.first + QS("/backups/") + QFileInfo(zip).fileName()),
              QS("... and no copy of it lies aside"));
        // one of them is open when all of it is to come back
        const QString one = out.first + QS("/backups/") + QDir(out.first + QS("/backups")).entryList(QDir::Files).value(0);
        h[0] = holdOpen(one);
        const clean_::Report part = clean_::undo(s.p.get(), out.first);
        const QList<clean_::Aside> l = clean_::asidesIn(s.backups, o.projectId);
        check(h[0] != INVALID_HANDLE_VALUE && !part.ok && part.left.size() == 1 && l.size() == 1 && l.first().files.size() == 1 && bytes(one).size() == l.first().files.first().bytes,
              QS("Undo while one of them is open: the others are back, and this one is still in the list"), part.error + part.left.join(QLatin1Char('\n')));
        // ... or to be deleted
        const clean_::Outcome gone = clean_::deleteAside(s.p.get(), o, out.first);
        check(!gone.ok && QFileInfo::exists(one) && clean_::asidesIn(s.backups, o.projectId).size() == 1, QS("Delete for Good while it is open: it is still there, and in the list"), gone.error);
        ::CloseHandle(h[0]);
        const clean_::Report rest = clean_::undo(s.p.get(), out.first);
        const QStringList c = changed(was, w + QS("/open"));
        check(rest.ok && c.isEmpty() && clean_::noted(s.folder).isEmpty() && clean_::asidesIn(s.backups, o.projectId).isEmpty(), QS("... once it is closed, everything is back"), rest.left.join(QLatin1Char('\n')) + c.join(QLatin1Char('\n')));
    }
    {
        // paths of more than 260 characters
        QString deep = w;
        for (int i = 0; i < 3; ++i)
            deep += QLatin1Char('/') + QString(50, QLatin1Char('a' + i));
        Small s = small(deep);
        const check_::Options o = optionsOf(s.p.get(), s.backups);
        const check_::Result before = check_::look(o);
        const QMap<QString, QByteArray> was = bytesBelow(deep);
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
        const clean_::Aside a = clean_::readPlace(out.first);
        const bool longer = std::any_of(a.files.begin(), a.files.end(), [&](const clean_::Aside::File &f) { return (out.first + QS("/project/") + f.rel).size() > 260; });
        const clean_::Report back = clean_::undo(s.p.get(), out.first);
        QStringList c = changed(was, deep);
        check(out.ok && out.moved.left.isEmpty() && longer && back.ok && c.isEmpty(), QS("paths of more than 260 characters: put aside, and back"), out.error + out.moved.left.join(QLatin1Char('\n')) + back.left.join(QLatin1Char('\n')) + c.join(QLatin1Char('\n')));
        const check_::Result again = check_::look(o);
        const clean_::Outcome second = clean_::cleanUp(s.p.get(), o, again, everything(s, again));
        const clean_::Outcome gone = clean_::deleteAside(s.p.get(), o, second.first);
        check(second.ok && gone.ok && !QFileInfo::exists(QFileInfo(second.first).absolutePath()) && allKept(s.folder), QS("... and deleted for good, with their folder"), second.error + gone.error);
    }
    {
        // the backup folder has two names: the letter of a drive (a mapped network folder), and its path; in other capital letters as well
        Small s = small(w + QS("/Two Names"));
        QString drive;
        for (char l = 'Q'; l <= 'Y' && drive.isEmpty(); ++l)
            if (!QFileInfo::exists(QLatin1Char(l) + QS(":/")))
                drive = QLatin1Char(l) + QS(":");
        const bool made = QProcess::execute(QS("subst"), {drive, QDir::toNativeSeparators(s.backups)}) == 0;
        check(made && QFileInfo::exists(drive + QLatin1Char('/')), QS("(a drive %1 for the backup folder)").arg(drive));
        const QMap<QString, QByteArray> was = bytesBelow(w + QS("/Two Names"));
        check_::Options o = optionsOf(s.p.get(), drive + QLatin1Char('/'));
        o.others = {s.backups.toUpper(), s.backups};
        const check_::Result before = check_::look(o);
        const clean_::Outcome out = clean_::cleanUp(s.p.get(), o, before, everything(s, before));
        const QList<clean_::Aside> l = clean_::asidesOf(s.folder, o.projectId, {s.backups, drive + QLatin1Char('/'), s.backups.toUpper()});
        const clean_::Aside a = clean_::readPlace(out.first);
        check(out.ok && a.others.isEmpty() && a.files.size() == out.moved.files && out.first.startsWith(drive + QLatin1Char('/')) && l.size() == 1 && l.first().files.size() == a.files.size() && !l.first().place.contains(QLatin1Char('?')),
              QS("the backup folder is the root of a drive and has a second name: one cleanup, one list"), out.error + QS(" %1 %2 %3 %4 ").arg(l.size()).arg(a.files.size()).arg(out.moved.files).arg(a.others.size()) + out.first);
        QProcess::execute(QS("subst"), {drive, QS("/D")});
        // the drive is not there any more: the way back goes by the other name, and the program does not ask about it later
        check(clean_::noted(s.folder.toUpper()).size() == 1, QS("the project's folder in capital letters is the same project"));
        const clean_::Report back = clean_::undo(s.p.get(), clean_::asidesOf(s.folder, o.projectId, {s.backups}).value(0).place);
        const QStringList c = changed(was, w + QS("/Two Names"));
        check(back.ok && c.isEmpty(), QS("... Undo by its other name brings everything back"), back.error + back.left.join(QLatin1Char('\n')) + c.join(QLatin1Char('\n')));
        const QList<clean_::Noted> n = clean_::noted(s.folder);
        check(n.isEmpty(), QS("... and nothing is left in the list of this device"), n.value(0).first);
    }
}
#endif

int main(int argc, char **argv)
{
    QTemporaryDir own;
    const QString home = ownHome = qEnvironmentVariable("QB_V0114C_HOME", own.path());
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QS("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QS("/data")).toUtf8());
#ifdef Q_OS_WIN
    qputenv("QB_DATA_DIR", (home + QS("/data/Quillbinder")).toUtf8());
#endif
    qputenv("XDG_RUNTIME_DIR", (home + QS("/run")).toUtf8());
    QDir().mkpath(home + QS("/run"));
    QFile::setPermissions(home + QS("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", (QS("file:") + home + QS("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setOrganizationName(QS("QuillbinderV0114cTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0114cTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QS("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = as.spellCheck = false;
    as.theme = QS("light");
    as.save();
    if (!available()) {
        check(false, QS("this build has the encryption (tools/get-crypto.sh before configure)"));
        return failures;
    }
    pk::setOwnCard(QS("dev-pc"), QS("Workstation"), {});
    const QString only = qEnvironmentVariable("QB_V0114C_PART");
    const struct { const char *name; void (*run)(const QString &); } parts[] = {{"sentences", sentences}, {"hidden", hidden}, {"untouched", untouched}, {"copies", copies}, {"trial", trial}, {"rubbish", rubbish}, {"window", window}, {"large", large}, {"trouble", trouble}, {"limits", limits}, {"later", later}, {"names", names}, {"fonts", fonts}, {"crash", crash}, {"crash-child", crashChild},
#ifdef Q_OS_WIN
        {"held", held},
#endif
        {"window-en", windowEnglish}, {"window-de", windowGerman}, {"outside-en", outsideEnglish}, {"outside-de", outsideGerman}};
    for (const auto &p : parts)
        if ((only.isEmpty() && !QByteArray(p.name).startsWith("window-") && !QByteArray(p.name).startsWith("outside-") && QByteArray(p.name) != "large" && QByteArray(p.name) != "crash-child") || only.split(QLatin1Char(',')).contains(QLatin1String(p.name))) {
            QTemporaryDir w;
            p.run(w.path());
            for (const pk::Kept &k : pk::kept())
                pk::forget(k.set);
        }
    std::printf("%d failure(s)\n", failures);
    return failures > 250 ? 250 : failures;
}
