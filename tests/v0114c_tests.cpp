// 0.114.0, Project > Check and Clean Up..., the part that only looks (core/ProjectCheck.h, ui/ProjectCheckDialog.h).
//
//   sentences  how texts are cut into sentences and compared, what a file of a project says, the names of sync programs' copies, the rule for backups
//   hidden     a project with a history by chance: passages were taken out, moved, reworded, documents deleted, and its backups, snapshots, and copies lie
//              around. Everything that is gone has to be found, and nothing else. In Markdown, in RTF, and encrypted
//   untouched  not one byte, date, or name of the project, its backups, and the other folders is another one after the look, and nothing new lies anywhere
//   copies     backups of other projects, of an earlier title, without a key, damaged, cut off, made by a sync program; other copies of the folder
//   trial      a copy of a project that was encrypted before 0.113, changed over, and shared, on a device that has no access: the six words, the old key file
//   rubbish    pictures, fonts, layouts, and leftovers that nothing uses, and those that something does; files that are not in order
//   window     the window, in English and German
//   xvfb-run -a ./qb_v0114c_tests /tmp/shots       (QB_V0114C_PART=...: one part; QB_V0114C_SEED=<n>: the same project once more)
// Exit code = number of failed checks.
static const char *kSuite = "v0114c";
#include "keys_window_fixture.h"

#include "core/DecryptCopy.h"
#include "core/OldVersion.h"
#include "core/ProjectCheck.h"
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
#include <QCryptographicHash>
#include <QListWidget>
#include <QProcess>
#include <QRandomGenerator>
#include <QTabWidget>
#include <QTextBrowser>

#include <algorithm>

namespace check_ = qb::projectcheck;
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
    check(r.ok && count(r, Area::Pictures) == 2 && count(r, Area::PicturesUnused) == 1 && r.area(Area::PicturesUnused)->examples.first().endsWith(QFileInfo(unused).fileName()),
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
            d->close();
        });
        a->trigger();
        win.closeProject();
        a = win.findChild<QAction *>(QS("checkProject"));
        check(a && !a->isEnabled(), QS("without a project the command is off"));
    }
}

// (a program has one language as long as it runs)
static void window(const QString &)
{
    for (const QString &code : {QS("en"), QS("de")}) {
        QProcess p;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert(QS("QB_LANGUAGE"), code);
        e.insert(QS("QB_V0114C_PART"), QS("window-") + code);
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

int main(int argc, char **argv)
{
    QTemporaryDir own;
    const QString home = ownHome = own.path();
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
    const struct { const char *name; void (*run)(const QString &); } parts[] = {{"sentences", sentences}, {"hidden", hidden}, {"untouched", untouched}, {"copies", copies}, {"trial", trial}, {"rubbish", rubbish}, {"window", window}, {"large", large}, {"window-en", windowEnglish}, {"window-de", windowGerman}};
    for (const auto &p : parts)
        if ((only.isEmpty() && !QByteArray(p.name).startsWith("window-") && QByteArray(p.name) != "large") || only.split(QLatin1Char(',')).contains(QLatin1String(p.name))) {
            QTemporaryDir w;
            p.run(w.path());
            for (const pk::Kept &k : pk::kept())
                pk::forget(k.set);
        }
    std::printf("%d failure(s)\n", failures);
    return failures > 250 ? 250 : failures;
}
