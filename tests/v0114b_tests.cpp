// 0.114.0, small backups (core/BackupFonts.h, core/Backup.h, core/crypto/OpenPgp.cpp): encrypted files are packed before they are encrypted, the
// fonts of a project lie once beside its backups, and no backup is made by itself when nothing has changed.
//
//   packing    what gets smaller and what stays, that it is read again, also beside files that were not packed
//   beside     a readable and an encrypted project: what is in the backup, in the folder and in its list, and that everything comes back
//   trouble    the folder cannot take the fonts, a font there is damaged or goes meanwhile, the drive is nearly full, a backup copied away alone
//   cleaning   which font goes, and what keeps it
//   unchanged  the program's window: closed, saved and opened with and without a change, and a last backup that is gone, damaged or incomplete
//   xvfb-run -a ./qb_v0114b_tests /tmp/shots       (QB_V0114B_PART=packing|beside|...: one part)
// Exit code = number of failed checks.
static const char *kSuite = "v0114b";
#include "keys_window_fixture.h"

#include "AppInfo.h"
#include "core/BackupFonts.h"
#include "core/DecryptCopy.h"
#include "core/FontFile.h"
#include "core/Paths.h"
#include "core/Zip.h"
#include "ui/BinderPanel.h"
#include "ui/Language.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QTranslator>

namespace bf = qb::backup::fonts;

static const QString kSource = QStringLiteral(QB_TEST_SOURCE_DIR);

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

static bool age(const QString &path, int days)
{
    QFile f(path);
    return f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime::currentDateTime().addDays(-days), QFileDevice::FileModificationTime);
}

static QString shaOf(const QByteArray &b) { return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex()); }
static QStringList namesIn(const QString &folder) { return QDir(folder).entryList(QDir::Files, QDir::Name); }
static QStringList zipsOf(const QString &folder) { return QDir(folder).entryList({QS("*.zip"), QS("*.zip.gpg")}, QDir::Files, QDir::Name); }
static QStringList storedIn(const QString &folder)
{
    QStringList l;
    for (const QString &n : namesIn(folder))
        if (bf::isStoredName(n))
            l << n;
    return l;
}

// every file of a project, without what a restored one has of its own
static QMap<QString, QByteArray> tree(const QString &folder)
{
    QMap<QString, QByteArray> m;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next(), rel = f.mid(folder.size() + 1);
        if (!rel.startsWith(QLatin1String("settings/")))
            m.insert(rel, bytes(f));
    }
    return m;
}

static QByteArray random(qsizetype n)
{
    QByteArray b(n, Qt::Uninitialized);
    QRandomGenerator g(7);
    for (qsizetype i = 0; i < n; ++i)
        b[i] = char(g.generate());
    return b;
}

static QByteArray prose(int paragraphs)
{
    QByteArray b;
    QRandomGenerator g(11);
    const QList<QByteArray> words{"the", "heron", "weir", "harbor", "evening", "slowly", "under", "a", "lantern", "stone", "waited", "and", "nobody", "said", "river", "again"};
    for (int i = 0; i < paragraphs; ++i) {
        for (int k = 0; k < 60; ++k)
            b += words.at(int(g.bounded(quint32(words.size())))) + ' ';
        b += "\n\n";
    }
    return b;
}

// two fonts of the program's own sources, in the project's folder under their names there. Their bytes by these names
static QMap<QString, QByteArray> addFonts(const QString &folder)
{
    QMap<QString, QByteArray> m;
    for (const char *f : {"/tests/fonts/source-serif-4/SourceSerif4Variable-Roman.ttf", "/tests/fonts/source-serif-4/SourceSerif4Variable-Italic.ttf"}) {
        const QByteArray b = bytes(kSource + QLatin1String(f));
        const QString name = fontfile::nameFor(b);
        if (!name.isEmpty() && put(folder + QS("/fonts/") + name, b))
            m.insert(name, b);
    }
    check(m.size() == 2, QS("(two fonts for the project)"));
    return m;
}

static QString makeBook(const QString &under, const QString &title)
{
    QDir().mkpath(under);
    QString err;
    auto p = Project::create(under, title, &err);
    if (!p)
        return QString();
    for (int i = 1; i <= 4; ++i) {
        BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Chapter %1").arg(i));
        QTextCursor(p->docs()->text(t->id)).insertText(QS("%1, chapter %2. ").arg(title).arg(i) + QString::fromLatin1(prose(6)));
        QTextCursor(p->docs()->notes(t->id)).insertText(QS("A note on chapter %1").arg(i));
    }
    p->save(&err);
    return p->indexPath();
}

static QString encrypt(const QString &index, const QString &id)
{
    const QString folder = QFileInfo(index).absolutePath();
    const pk::Created made = pk::create(id, QFileInfo(index).completeBaseName());
    QString err;
    const bool ok = made.ok && pk::writeFiles(folder, made.files, &err) && encryptFolder(folder, made.recipients, {}, &err, made.set);
    check(ok && !plainFiles(folder).contains(QFileInfo(index).fileName()), QS("(%1 is encrypted with a key of its own)").arg(QFileInfo(folder).fileName()), made.error + err);
    return ok ? made.words : QString();
}

struct Made {
    bool ok = false, waiting = false, unchanged = false;
    QString zip, error;
};
static Made backUp(const QString &index, const QString &dir, int keep = 0, bool byItself = false, backup::Where where = backup::Where::BackupFolder)
{
    Made m;
    QString err;
    const auto p = Project::open(index, &err);
    if (!p) {
        m.error = err;
        return m;
    }
    m.ok = backup::backupProject(p.get(), dir, keep, &m.zip, &m.error, where, &m.waiting, nullptr, nullptr, nullptr, byItself ? &m.unchanged : nullptr);
    return m;
}
static QString idOf(const QString &index)
{
    QString err;
    const auto p = Project::open(index, &err);
    return p ? backup::projectId(p.get()) : QString();
}
static QStringList fontsInZip(const QString &zip)
{
    QStringList l;
    for (const QString &n : ZipReader(zip).fileNames())
        if (n.contains(QLatin1String("/fonts/")))
            l << n;
    return l;
}
// the restored project's files, or nothing
static QMap<QString, QByteArray> restored(const QString &zip, const QString &into, const QString &words, QString *note, const QString &alsoIn = QString(), QString *index = nullptr)
{
    QDir().mkpath(into);
    QString file, err;
    const QString dest = backup::restore(zip, into, &file, &err, nullptr, words, note, alsoIn);
    check(!dest.isEmpty() && !file.isEmpty() && err.isEmpty(), QS("(restored: %1)").arg(QFileInfo(zip).fileName()), err);
    if (index)
        *index = file;
    return file.isEmpty() ? QMap<QString, QByteArray>() : tree(QFileInfo(file).absolutePath());
}
static QStringList unlike(const QMap<QString, QByteArray> &a, const QMap<QString, QByteArray> &b)
{
    QStringList l;
    for (auto it = a.begin(); it != a.end(); ++it)
        if (!b.contains(it.key()) || b.value(it.key()) != it.value())
            l << it.key();
    for (auto it = b.begin(); it != b.end(); ++it)
        if (!a.contains(it.key()))
            l << QS("not wanted: ") + it.key();
    return l;
}

// ---------------------------------------------------------------- 1. packed before it is encrypted

static void packing(const QString &tmp)
{
    std::printf("== packed before it is encrypted\n");
    KeyRing ring;
    Error e = Error::None;
    const QString key = ring.createKey(QS("Packing"), QByteArrayLiteral("one two three"), &e);
    check(!key.isEmpty() && ring.unlock(key, QByteArrayLiteral("one two three")) == Error::None, QS("(a key)"), errorText(e));
    const QByteArray text = prose(200), noise = random(200000);
    const auto size = [&](const QByteArray &plain) {
        const QByteArray c = ring.encrypt(plain, {key}, &e);
        check(e == Error::None && looksEncrypted(c.left(64)) && ring.decrypt(c, &e) == plain && e == Error::None, QS("%1 bytes come back as they were").arg(plain.size()), errorText(e));
        return c.size();
    };
    const qsizetype textSize = size(text), noiseSize = size(noise);
    std::printf("      text %lld -> %lld, noise %lld -> %lld\n", (long long)text.size(), (long long)textSize, (long long)noise.size(), (long long)noiseSize);
    check(textSize < text.size() / 2, QS("a text is less than half as large, encrypted"));
    check(noiseSize > noise.size() && noiseSize < noise.size() + 1000, QS("what does not pack is only encrypted"));
    size(QByteArray());
    size("x");
    size(QByteArray(127, 'a'));
    check(size(QByteArray(100000, 'a')) < 2000, QS("a file of one letter gets very small"));
    // a picture with a readable beginning (its colors, a small preview): the middle and the end tell
    const QByteArray picture = prose(8).left(3000) + random(400000);
    check(size(picture) > picture.size(), QS("a readable beginning does not make a picture one that packs"));
    // from file to file, and from the middle of a device
    const QString plain = tmp + QS("/plain"), sealed = tmp + QS("/sealed"), back = tmp + QS("/back");
    put(plain, text);
    check(ring.encryptFile(plain, sealed, {key}) == Error::None && QFileInfo(sealed).size() < text.size() / 2 && ring.decryptFile(sealed, back) == Error::None && bytes(back) == text,
          QS("a file is packed, encrypted, and the same when it is opened"));
    {
        QFile f(plain);
        check(f.open(QIODevice::ReadOnly) && f.seek(1000) && ring.encryptFrom(f, sealed, {key}) == Error::None && ring.decryptFile(sealed, back) == Error::None && bytes(back) == text.mid(1000),
              QS("... from where the device stands on"));
    }
    put(plain, picture);
    check(ring.encryptFile(plain, sealed, {key}) == Error::None && QFileInfo(sealed).size() > picture.size() && ring.decryptFile(sealed, back) == Error::None && bytes(back) == picture, QS("... and a picture as it is"));
    const QByteArray armored = ring.encrypt(text, {key}, &e, true);
    check(armored.startsWith("-----BEGIN PGP MESSAGE-----") && ring.decrypt(armored, &e) == text, QS("as letters for a mail, too"));
    // a message that grows without end is stopped (0.99.0): packed files made that a daily thing
    const QByteArray bomb = ring.encrypt(QByteArray(50 * 1000 * 1000, 'a'), {key}, &e);
    check(bomb.size() < 200000 && ring.decrypt(bomb, &e, 1000000).isEmpty() && e == Error::TooLarge, QS("a small file that unpacks to more than is allowed is not opened"), errorText(e));
    QByteArray hurt = ring.encrypt(text, {key}, &e);
    hurt[hurt.size() / 2] = char(hurt[hurt.size() / 2] ^ 1);
    check(ring.decrypt(hurt, &e).isEmpty() && e != Error::None, QS("one changed bit in a packed file, and it is not opened"));

    // a project: its files are smaller, and its texts are the same
    const QString index = makeBook(tmp + QS("/book"), QS("Packed"));
    const QString folder = QFileInfo(index).absolutePath();
    const auto sizeOfTexts = [&] {
        qint64 n = 0;
        QDirIterator it(folder + QS("/content"), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            n += QFileInfo(it.next()).size();
        return n;
    };
    const qint64 readable = sizeOfTexts();
    encrypt(index, QS("PACKD"));
    const qint64 locked = sizeOfTexts();
    std::printf("      content/ readable %lld, encrypted %lld\n", (long long)readable, (long long)locked);
    QString err;
    const auto p = Project::open(index, &err);
    int same = 0;
    if (p)
        for (BinderItem *t : p->draft()->children)
            same += p->docs()->text(t->id)->toPlainText().startsWith(QS("Packed, chapter ")) && p->docs()->notes(t->id)->toPlainText().startsWith(QS("A note on"));
    check(p && same == 4 && locked < readable, QS("an encrypted project of texts takes less room than the readable one, and reads the same"), QS("%1 %2").arg(same).arg(err));
}

// ---------------------------------------------------------------- 2. the fonts beside the backups

static void beside(const QString &tmp)
{
    std::printf("== the fonts beside the backups\n");
    // the list and the names
    QString id;
    check(bf::folderName(QS("K7T2M")) == QLatin1String("Quillbinder fonts #K7T2M") && bf::isFolderName(QS("Quillbinder fonts #K7T2M"), &id) && id == QLatin1String("K7T2M")
              && !bf::isFolderName(QS("Quillbinder fonts #K7T2M (2)")) && !bf::isFolderName(QS("My Novel")),
          QS("the folder's name is known by its form"));
    check(bf::isStoredName(QString(64, QLatin1Char('a')) + QS(".ttf")) && !bf::isStoredName(QString(64, QLatin1Char('A')) + QS(".ttf")) && !bf::isStoredName(QString(32, QLatin1Char('a')) + QS(".ttf"))
              && !bf::isStoredName(QS("../") + QString(61, QLatin1Char('a')) + QS(".ttf")),
          QS("... and a font's"));
    check(bf::fromComment(QByteArray()).state == bf::List::State::Inside && bf::fromComment("made by another program").state == bf::List::State::Inside
              && bf::fromComment(R"({"quillbinder-fonts":2,"folder":"Quillbinder fonts #K7T2M","fonts":[]})").state == bf::List::State::Unknown
              && bf::fromComment(R"({"quillbinder-fonts":1,"folder":"../elsewhere","fonts":[]})").state == bf::List::State::Unknown
              && bf::fromComment(R"({"quillbinder-fonts":1,"folder":"Quillbinder fonts #K7T2M","fonts":[{"file":"../x.ttf"}]})").state == bf::List::State::Unknown
              && bf::fromComment(R"({"quillbinder-fonts":1,"folder":"Quillbinder)").state == bf::List::State::Unknown,
          QS("a list of a later version, or one that makes no sense, is not guessed at"));

    // a readable project
    const QString dir = tmp + QS("/backups"), index = makeBook(tmp + QS("/one"), QS("Harbor")), folder = QFileInfo(index).absolutePath();
    const auto fonts = addFonts(folder);
    put(folder + QS("/fonts/read me.txt"), "a file by hand");
    qint64 fontBytes = 0;
    for (const QByteArray &b : fonts)
        fontBytes += b.size();
    const Made first = backUp(index, dir);
    check(first.ok && first.error.isEmpty() && !first.waiting, QS("a backup is made"), first.error);
    const QString home = dir + QLatin1Char('/') + bf::folderName(idOf(index));
    QStringList want;
    for (const QByteArray &b : fonts)
        want << shaOf(b) + QS(".ttf");
    want.sort();
    check(storedIn(home) == want && bytes(home + QLatin1Char('/') + want.first()).size() > 100000, QS("the fonts lie in \"%1\", each by the checksum of its bytes").arg(QFileInfo(home).fileName()), namesIn(home).join(QS(", ")));
    check(bytes(home + QS("/README.txt")).contains("do not delete this folder"), QS("a README says what the folder is for"));
    check(fontsInZip(first.zip) == QStringList{QS("Harbor.quillbinder/fonts/read me.txt")} && QFileInfo(first.zip).size() < fontBytes / 4, QS("the backup has none of them (%1 kB of %2 kB); another file in fonts/ stays in it").arg(QFileInfo(first.zip).size() / 1000).arg(fontBytes / 1000),
          fontsInZip(first.zip).join(QS(", ")));
    const bf::List list = bf::listOf(first.zip);
    check(list.state == bf::List::State::Beside && list.fonts.size() == 2 && list.fonts.first().families.contains(QS("Source Serif 4 Variable")) && list.fonts.first().size == fonts.first().size() && list.fonts.first().path == QS("Harbor.quillbinder/fonts/") + fonts.firstKey(),
          QS("... and lists them, with their names"), QString::fromUtf8(ZipReader::commentOf(first.zip)));
    check(ZipWriter::verify(first.zip) > 0, QS("the ZIP file is whole"));
    {
        QProcess unzip;
        unzip.start(QS("unzip"), {QS("-tqq"), first.zip});
        if (unzip.waitForStarted(2000))
            check(unzip.waitForFinished(20000) && unzip.exitCode() == 0, QS("another ZIP program reads it"), QString::fromLocal8Bit(unzip.readAll()));
    }
    const QDateTime when = QFileInfo(home + QLatin1Char('/') + want.first()).lastModified();
    const Made second = backUp(index, dir);
    check(second.ok && second.zip != first.zip && storedIn(home) == want && QFileInfo(home + QLatin1Char('/') + want.first()).lastModified() == when, QS("the next backup writes no font again"));
    QString note;
    check(unlike(tree(folder), restored(second.zip, tmp + QS("/back1"), QString(), &note)).isEmpty() && note.isEmpty(), QS("restored: every file is as in the project, the fonts, too"),
          unlike(tree(folder), tree(tmp + QS("/back1"))).join(QS(", ")) + note);
    const Made alone = backUp(index, tmp + QS("/stick"), 0, false, backup::Where::AsChosen);
    check(!alone.ok ? false : fontsInZip(alone.zip).size() == 3 && bf::listOf(alone.zip).state == bf::List::State::Inside && QDir(tmp + QS("/stick")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty(),
          QS("Back Up To... has everything in one file"), alone.error);
    // by the copy that the host of a shared project makes (HostBackup.h)
    {
        QString err, zip;
        const auto p = Project::open(index, &err);
        backup::FrozenView view;
        view.folder = tmp + QS("/freeze");
        view.quiet = true;
        for (auto it = QDirIterator(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext();) {
            const QString f = it.next(), to = view.folder + f.mid(folder.size());
            QDir().mkpath(QFileInfo(to).absolutePath());
            QFile::copy(f, to);
        }
        check(backup::backupProject(p.get(), dir, 0, &zip, &err, backup::Where::BackupFolder, nullptr, nullptr, &view) && fontsInZip(zip).size() == 1 && bf::listOf(zip).fonts.size() == 2 && storedIn(home) == want,
              QS("the backup that a host makes leaves them out as well"), err);
    }

    // an encrypted one: with the words, and on a device that has access
    const QString index2 = makeBook(tmp + QS("/two"), QS("Weir")), folder2 = QFileInfo(index2).absolutePath();
    const auto fonts2 = addFonts(folder2);
    const QString words = encrypt(index2, QS("K7T2M"));
    const Made locked = backUp(index2, dir);
    const QString home2 = dir + QLatin1Char('/') + bf::folderName(idOf(index2));
    check(locked.ok && locked.error.isEmpty() && home2 != home && storedIn(home2).size() == 2, QS("an encrypted project has a folder of its own"), locked.error);
    int sealed = 0, asInProject = 0;
    for (const QString &n : storedIn(home2)) {
        const QByteArray b = bytes(home2 + QLatin1Char('/') + n);
        sealed += looksEncrypted(b.left(64));
        for (const QString &f : fonts2.keys())
            asInProject += bytes(folder2 + QS("/fonts/") + f) == b;
    }
    check(sealed == 2 && asInProject == 2, QS("... with the fonts as they lie in the project: encrypted"));
    const bf::List outside = bf::listOf(locked.zip);
    const QByteArray said = ZipReader::commentOf(locked.zip);
    check(outside.state == bf::List::State::Beside && outside.fonts.size() == 2 && outside.fonts.first().path.isEmpty() && !said.contains("Serif") && !said.contains("Weir"), QS("its list can be read without a key, and tells neither the title nor a font's name"), QString::fromUtf8(said));
    check(ZipReader(locked.zip).fileData(QS("README.txt")).contains("Quillbinder fonts #"), QS("its README says where the fonts are"));
    check(unlike(tree(folder2), restored(locked.zip, tmp + QS("/back2"), QString(), &note)).isEmpty() && note.isEmpty(), QS("restored on a device with access: every file, the fonts, too"),
          unlike(tree(folder2), tree(tmp + QS("/back2"))).join(QS(", ")) + note);
    const auto byWords = restored(locked.zip, tmp + QS("/back3"), words, &note);
    int there = 0;
    for (const QString &f : fonts2.keys())
        there += byWords.contains(QS("fonts/") + f);
    check(there == 2 && note.isEmpty(), QS("restored with the six words: the fonts are there"), note);
    // Decrypt a Project...
    {
        QString why;
        const auto found = decryptcopy::find(locked.zip, &why);
        check(found.size() == 1 && decryptcopy::deviceOpens(found.first()), QS("(Decrypt a Project... finds the backup)"), why);
        QDir().mkpath(tmp + QS("/plain"));
        const decryptcopy::Result r = found.isEmpty() ? decryptcopy::Result() : decryptcopy::make(found.first(), nullptr, tmp + QS("/plain"));
        int good = 0;
        for (auto it = fonts2.begin(); it != fonts2.end(); ++it)
            good += bytes(r.folder + QS("/fonts/") + it.key()) == it.value();
        check(r.ok && r.failed.isEmpty() && good == 2, QS("the decrypted copy of a backup has its fonts, readable"), r.error + r.failed.join(QS(", ")));
    }
    // a project in Scrivener format: what the program keeps beside it is in the backup as well, with fonts
    const QString file = locked.zip;
    check(QFileInfo(file).size() < fontBytes / 4, QS("the encrypted backup is small: %1 kB, its fonts %2 kB").arg(QFileInfo(file).size() / 1000).arg(fontBytes / 1000));
}

// ---------------------------------------------------------------- 3. trouble

static void trouble(const QString &tmp)
{
    std::printf("== trouble with the folder of the fonts\n");
    const QString index = makeBook(tmp + QS("/one"), QS("Storm")), folder = QFileInfo(index).absolutePath();
    const auto fonts = addFonts(folder);
    const QString id = idOf(index);
    const auto home = [&](const QString &dir) { return dir + QLatin1Char('/') + bf::folderName(id); };
    QString note;

    // it cannot be written: the fonts are in the backup
    QString dir = tmp + QS("/b1");
    qputenv("QB_TEST_FONT_COPY_FAILS", "Quillbinder fonts");
    Made m = backUp(index, dir);
    qunsetenv("QB_TEST_FONT_COPY_FAILS");
    check(m.ok && m.error.isEmpty() && fontsInZip(m.zip).size() == 2 && bf::listOf(m.zip).state == bf::List::State::Inside, QS("a font cannot be written into the folder: the backup has them inside"), m.error);
    // a file where the folder should be
    dir = tmp + QS("/b2");
    put(home(dir), "a file of this name");
    m = backUp(index, dir);
    check(m.ok && fontsInZip(m.zip).size() == 2 && bytes(home(dir)) == "a file of this name", QS("a file lies where the folder should be: the same, and the file stays"), m.error);

    // damaged there: written again
    dir = tmp + QS("/b3");
    m = backUp(index, dir);
    const QString one = home(dir) + QLatin1Char('/') + storedIn(home(dir)).value(0);
    const QByteArray good = bytes(one);
    put(one, good.left(good.size() / 2));
    m = backUp(index, dir);
    check(m.ok && bytes(one) == good && fontsInZip(m.zip).isEmpty(), QS("half a font there (a copy that was cut off): it is written again"));
    QByteArray bad = good;
    bad[1000] = char(bad[1000] ^ 1);
    put(one, bad);
    m = backUp(index, dir);
    check(m.ok && bytes(one) == good, QS("a font of the right size with one other byte: the same"));
    QFile::remove(one);
    m = backUp(index, dir);
    check(m.ok && bytes(one) == good, QS("a font that somebody deleted: the same"));
    // its time is as it was, and it is read once a month (a drive that loses bits)
    {
        const QString noteFile = backup::workFolderFor(dir) + QS("/notes/fonts-") + id + QS(".json");
        QJsonObject o = QJsonDocument::fromJson(bytes(noteFile)).object(), stored = o.value(QS("stored")).toObject();
        check(stored.size() == 2, QS("(the note of what was looked at)"), QString::fromUtf8(bytes(noteFile)));
        const QDateTime when = QFileInfo(one).lastModified();
        put(one, bad);
        {
            QFile f(one);
            (void)f.open(QIODevice::ReadWrite);
            f.setFileTime(when, QFileDevice::FileModificationTime);
        }
        backUp(index, dir);
        const bool notYet = bytes(one) == bad;
        for (const QString &k : stored.keys()) {
            QJsonObject e = stored.value(k).toObject();
            e.insert(QS("checked"), double(QDateTime::currentDateTime().addDays(-31).toMSecsSinceEpoch()));
            stored.insert(k, e);
        }
        o.insert(QS("stored"), stored);
        put(noteFile, QJsonDocument(o).toJson());
        backUp(index, dir);
        check(notYet && bytes(one) == good, QS("damaged without a trace: it is found after a month at the latest, and written again"));
    }
    // it goes while the backup is made
    qputenv("QB_TEST_FONTS_GONE", "1");
    m = backUp(index, dir);
    qunsetenv("QB_TEST_FONTS_GONE");
    check(m.ok && m.error.isEmpty() && fontsInZip(m.zip).size() == 2 && bf::listOf(m.zip).state == bf::List::State::Inside && zipsOf(dir).size() == 7, QS("the folder goes while the backup is made, and cannot be made again: the fonts are inside"),
          m.error + zipsOf(dir).join(QS(", ")));

    QFile::remove(home(dir));

    // the backup folder is out of reach: the backup waits with everything in it
    dir = tmp + QS("/b4");
    put(dir, "not a folder");
    m = backUp(index, dir);
    check(!m.ok && m.waiting && fontsInZip(m.zip).size() == 2 && bf::listOf(m.zip).state == bf::List::State::Inside, QS("a backup that waits for its folder has its fonts inside"), m.zip + m.error);
    QFile::remove(dir);
    m = backUp(index, dir);
    int inside = 0;
    for (const QString &z : zipsOf(dir))
        inside += fontsInZip(dir + QLatin1Char('/') + z).size() == 2;
    check(m.ok && zipsOf(dir).size() == 2 && inside == 1 && storedIn(home(dir)).size() == 2, QS("the folder is back: the one that waited goes there, the new one has its fonts beside it"));

    // nearly full
    dir = tmp + QS("/b5");
    QDir().mkpath(dir);
    backup::setSpaceProbe([dir](const QString &f) {
        backup::Space s;
        const bool there = f.startsWith(dir);
        s.free = there ? 1000000 : 500000000000;
        s.total = there ? 10000000 : 1000000000000;
        s.drive = there ? QS("full") : QS("large");
        return s;
    });
    m = backUp(index, dir);
    backup::setSpaceProbe(nullptr);
    check(!m.ok && m.waiting && fontsInZip(m.zip).size() == 2 && !QFileInfo::exists(home(dir)), QS("a drive that is nearly full gets neither the fonts nor the backup; it waits, whole"), m.error);

    // copied away alone
    dir = tmp + QS("/b3");
    m = backUp(index, dir);
    const QString away = tmp + QS("/away/") + QFileInfo(m.zip).fileName();
    QDir().mkpath(tmp + QS("/away"));
    QFile::copy(m.zip, away);
    QString file;
    auto back = restored(away, tmp + QS("/back1"), QString(), &note, dir);
    check(unlike(tree(folder), back).isEmpty() && note.isEmpty(), QS("a backup copied to another place finds its fonts in the backup folder"), note);
    back = restored(away, tmp + QS("/back2"), QString(), &note, QString(), &file);
    QStringList missing = unlike(tree(folder), back), names;
    for (const QString &f : fonts.keys())
        names << QS("fonts/") + f;
    std::printf("      %s\n", qPrintable(note));
    check(missing == names && note.contains(QLatin1String("Source Serif 4 Variable")) && note.contains(QLatin1String("Every text")), QS("without the folder: every file but the fonts, and the note names them"), missing.join(QS(", ")) + note);
    {
        QString err;
        const auto p = Project::open(file, &err);
        check(p && p->draft()->children.size() == 4 && p->docs()->text(p->draft()->children.first()->id)->toPlainText().startsWith(QS("Storm, chapter 1.")), QS("... and the project opens with its texts"), err);
    }
    // a font there is damaged and the project is gone: it is not taken
    put(home(dir) + QLatin1Char('/') + storedIn(home(dir)).value(0), bad);
    back = restored(m.zip, tmp + QS("/back3"), QString(), &note);
    check(unlike(tree(folder), back).size() == 1 && !note.isEmpty(), QS("a damaged font is not put into a restored project"), note);
}

// ---------------------------------------------------------------- 4. what goes

static void cleaning(const QString &tmp)
{
    std::printf("== a font that no backup needs any more\n");
    const QString index = makeBook(tmp + QS("/one"), QS("Tide")), folder = QFileInfo(index).absolutePath();
    const auto fonts = addFonts(folder);
    const QString id = idOf(index), dir = tmp + QS("/backups"), home = dir + QLatin1Char('/') + bf::folderName(id);
    const Made old = backUp(index, dir);
    const QStringList both = storedIn(home);
    for (const QString &f : both)
        age(home + QLatin1Char('/') + f, 60);
    // one font is no longer used, one stays
    const QString gone = shaOf(fonts.first()) + QS(".ttf"), stays = shaOf(fonts.last()) + QS(".ttf");
    QFile::remove(folder + QS("/fonts/") + fonts.firstKey());
    const Made now = backUp(index, dir);
    check(both.size() == 2 && now.ok && bf::listOf(now.zip).fonts.size() == 1, QS("(two backups, the newer one with one font)"), now.error);
    QString why;
    check(bf::unneeded(dir, id, &why).isEmpty() && why.isEmpty(), QS("the older backup needs it: it stays"));
    // an older version's backup does not need the folder, and one of another device with a list does
    const QString theirs = dir + QS("/Tide #") + id + QS(" bak 2026-11-01 10-00-00 @K7T2.zip");
    QFile::copy(old.zip, theirs);
    QFile::remove(old.zip);
    check(bf::unneeded(dir, id).isEmpty(), QS("so does a backup of another device"));
    QDir().mkpath(dir + QS("/older ones"));
    QFile::rename(theirs, dir + QS("/older ones/Tide #") + id + QS(" bak 2026-11-01 10-00-00-DESKTOP-safeBackup-0001.zip"));
    check(bf::unneeded(dir, id).isEmpty(), QS("... and one that was moved into a folder, or named by a sync program"));
    QDir(dir + QS("/older ones")).removeRecursively();
    check(bf::unneeded(dir, id) == QStringList{QFileInfo(home).absoluteFilePath() + QLatin1Char('/') + gone}, QS("none is left that needs it: this one font can go"), bf::unneeded(dir, id).join(QS(", ")));
    put(dir + QS("/Tide #") + id + QS(" bak 2026-11-01 10-00-00.zip"), "PK cut off");
    check(bf::unneeded(dir, id, &why).isEmpty() && !why.isEmpty(), QS("a backup that cannot be read: nothing goes"), why);
    QFile::remove(dir + QS("/Tide #") + id + QS(" bak 2026-11-01 10-00-00.zip"));
    put(dir + QS("/Tide #") + id + QS(" bak 2026-11-01 10-00-00.zip.gpg"), "locked");
    check(bf::unneeded(dir, id, &why).isEmpty(), QS("... nor with an encrypted one of the kind before 0.113, which nobody can look into without its key"));
    QFile::remove(dir + QS("/Tide #") + id + QS(" bak 2026-11-01 10-00-00.zip.gpg"));
    put(dir + QS("/Another #") + id + QS("X bak 2026-11-01 10-00-00.zip"), "of another project");
    age(home + QLatin1Char('/') + gone, 10);
    check(bf::unneeded(dir, id).isEmpty(), QS("a font of the last 30 days stays: its backup may be on the way"));
    age(home + QLatin1Char('/') + gone, 60);
    // by a backup: when it is allowed to delete (it was asked today already, by the second backup above, with keep 0: not counted)
    put(folder + QS("/notes.txt"), "a change");
    const Made next = backUp(index, dir, 5);
    check(next.ok && storedIn(home) == QStringList{stays}, QS("the next backup takes it away, and only it"), storedIn(home).join(QS(", ")));
    // the last font goes, and the folder with it
    QFile::remove(folder + QS("/fonts/") + fonts.lastKey());
    const Made without = backUp(index, dir);
    for (const QString &z : zipsOf(dir))
        if (dir + QLatin1Char('/') + z != without.zip && !z.startsWith(QLatin1String("Another")))
            QFile::remove(dir + QLatin1Char('/') + z);
    check(without.ok && bf::listOf(without.zip).state == bf::List::State::Inside && bf::cleanUp(dir, id) == 1 && !QFileInfo::exists(home) && QFileInfo::exists(dir + QS("/Another #") + id + QS("X bak 2026-11-01 10-00-00.zip")),
          QS("no backup needs a font: the folder goes with its README"), namesIn(home).join(QS(", ")));
    // a file by hand keeps it
    put(home + QLatin1Char('/') + QString(64, QLatin1Char('b')) + QS(".ttf"), "x");
    age(home + QLatin1Char('/') + QString(64, QLatin1Char('b')) + QS(".ttf"), 60);
    put(home + QS("/my own list.txt"), "x");
    check(bf::cleanUp(dir, id) == 1 && namesIn(home) == QStringList{QS("my own list.txt")}, QS("a file of the writer in it stays, and the folder with it"));
}

// ---------------------------------------------------------------- 5. nothing has changed

static void unchanged(const QString &tmp)
{
    std::printf("== nothing has changed since the last backup\n");
    AppSettings &as = AppSettings::instance();
    const QString dir = tmp + QS("/backups"), index = makeBook(tmp + QS("/one"), QS("Quiet"));
    addFonts(QFileInfo(index).absolutePath());
    as.backupDir = dir;
    as.backupKeep = 50;
    as.backupOnClose = true;
    as.save();
    Window w;
    const auto round = [&](const std::function<void()> &f = {}) { // opened, closed
        const bool ok = w.openProject(index);
        QTest::qWait(150);
        if (ok && f)
            f();
        QTest::qWait(1100); // (the names of the backups have the second)
        const bool closed = w.closeProject();
        if (!ok || !closed)
            std::printf("      opened %d, closed %d\n", ok, closed);
        return ok && closed;
    };
    const auto count = [&] { return zipsOf(dir).size(); };
    check(round() && count() == 1, QS("the project is closed for the first time: a backup"));
    check(round() && count() == 1, QS("opened and closed, nothing written: no other one"), QS("%1").arg(count()));
    round([&] { w.resize(900, 700); });
    round([&] { w.findChild<BinderPanel *>()->select({w.project()->draft()->children.at(2)}, true); });
    check(count() == 1, QS("the window has another size, another text is shown: none either"), QS("%1").arg(count()));
    w.resize(1100, 760);
    round([&] { QTextCursor(w.project()->docs()->text(w.project()->draft()->children.at(0)->id)).insertText(QS("One more sentence. ")); });
    check(count() == 2, QS("a sentence was written: a backup"), QS("%1").arg(count()));
    round([&] { w.project()->draft()->children.at(1)->synopsis = QS("Rain"); w.project()->markIndexDirty(); });
    check(count() == 3, QS("a synopsis: a backup"), QS("%1").arg(count()));
    check(round() && count() == 3, QS("... and then none again"));
    // a file with the same size and the same time
    {
        const QString f = QFileInfo(index).absolutePath() + QS("/content/of/hand.txt");
        put(f, "aaaa");
        age(f, 3);
        round();
        const int n = int(count());
        const QDateTime t = QFileInfo(f).lastModified();
        put(f, "aaab");
        round();
        check(n == 4 && count() == 5, QS("a file changed by another program without another size: a backup"), QS("%1 %2").arg(n).arg(count()));
        Q_UNUSED(t)
    }
    // the last one
    const auto last = [&] { return dir + QLatin1Char('/') + zipsOf(dir).value(zipsOf(dir).size() - 1); };
    QFile::remove(last());
    round();
    check(count() == 5, QS("the last backup was deleted: a new one"), QS("%1").arg(count()));
    {
        const QString f = last();
        QByteArray b = bytes(f);
        b[b.size() / 2] = char(b[b.size() / 2] ^ 1);
        const QDateTime t = QFileInfo(f).lastModified();
        put(f, b);
        QFile q(f);
        (void)q.open(QIODevice::ReadWrite);
        q.setFileTime(t, QFileDevice::FileModificationTime);
    }
    round();
    check(count() == 6, QS("one byte of the last backup is another one: a new one"), QS("%1").arg(count()));
    {
        const QString home = dir + QLatin1Char('/') + bf::folderName(idOf(index));
        const QString f = home + QLatin1Char('/') + storedIn(home).value(0);
        QFile::remove(f);
        round();
        check(QFileInfo::exists(f) && count() == 6, QS("a font beside it is gone: it is put there again, and that is enough"), QS("%1").arg(count()));
    }
    qputenv("QB_TEST_UNREADABLE", "hand.txt");
    round([&] { QTextCursor(w.project()->docs()->text(w.project()->draft()->children.at(0)->id)).insertText(QS("And another. ")); });
    const int incomplete = int(count());
    round();
    qunsetenv("QB_TEST_UNREADABLE");
    round();
    check(incomplete == 7 && zipsOf(dir).filter(QS("(incomplete")).size() == 2 && !last().contains(QS("(incomplete")), QS("after an incomplete backup one is made until one is complete"), zipsOf(dir).join(QS("\n      ")));
    const int before = int(count());
    // by hand always
    w.openProject(index);
    QTest::qWait(1100);
    w.findChild<QAction *>(QS("backupNow"))->trigger();
    check(count() == before + 1, QS("Back Up Now makes one whenever it is asked"), QS("%1").arg(count()));
    // with each manual save
    as.backupOnManualSave = true;
    as.save();
    QTest::qWait(1100);
    w.manualSave();
    check(count() == before + 1, QS("File > Save without a change: none"), QS("%1").arg(count()));
    QTextCursor(w.project()->docs()->text(w.project()->draft()->children.at(0)->id)).insertText(QS("Third. "));
    w.manualSave();
    check(count() == before + 2, QS("... with one: a backup"), QS("%1").arg(count()));
    QTest::qWait(1100);
    w.closeProject();
    check(count() == before + 2, QS("... and none at closing for the same text"), QS("%1").arg(count()));
    as.backupOnManualSave = false;
    as.save();
    // the work folder's note does not follow into another backup folder
    as.backupDir = tmp + QS("/other");
    as.save();
    round();
    check(zipsOf(tmp + QS("/other")).size() == 1 && storedIn(tmp + QS("/other/") + bf::folderName(idOf(index))).size() == 2, QS("another backup folder is chosen: it gets a backup and the fonts"));
    // an encrypted project
    {
        const QString index2 = makeBook(tmp + QS("/two"), QS("Locked"));
        encrypt(index2, QS("QX7T2"));
        as.backupDir = tmp + QS("/locked");
        as.save();
        const auto again = [&] {
            const bool ok = w.openProject(index2);
            QTest::qWait(1200);
            return ok && w.closeProject();
        };
        const bool ok = again() && again() && again();
        check(ok && zipsOf(as.backupDir).size() == 1, QS("an encrypted project, opened and closed three times: one backup"), zipsOf(as.backupDir).join(QS(", ")));
    }
    as.backupOnClose = false;

    // what the window says after a restore when a font is nowhere any more
    {
        const QString withFonts = makeBook(tmp + QS("/gone"), QS("Without Fonts")), lonely = tmp + QS("/lonely");
        addFonts(QFileInfo(withFonts).absolutePath());
        const Made made = backUp(withFonts, tmp + QS("/gone-backups"));
        QDir().mkpath(lonely);
        const QString alone = lonely + QLatin1Char('/') + QFileInfo(made.zip).fileName();
        check(made.ok && QFile::copy(made.zip, alone), QS("(a backup is copied to another place, without the folder of its fonts)"), made.error);
        as.backupDir = lonely;
        const QByteArray quiet = qgetenv("QB_NO_DIALOGS");
        for (const char *language : {"", "de"}) {
            QTranslator german;
            if (*language)
                check(german.load(QS(":/translations/quillbinder_de.qm")) && QApplication::installTranslator(&german), QS("(the German texts)"));
            qunsetenv("QB_NO_DIALOGS");
            QString said;
            QTimer t;
            QObject::connect(&t, &QTimer::timeout, &w, [&] {
                QWidget *box = QApplication::activeModalWidget();
                if (!box || box->objectName() != QLatin1String("restoreResult"))
                    return;
                t.stop();
                shot(box, *language ? QS("restored-without-fonts-de") : QS("restored-without-fonts"));
                said = qobject_cast<QMessageBox *>(box)->text();
                qobject_cast<QMessageBox *>(box)->reject();
            });
            t.start(100);
            const bool ok = w.restoreBackupFile(alone);
            t.stop();
            qputenv("QB_NO_DIALOGS", quiet);
            check(ok && said.contains(*language ? QS("Schrift") : QS("font")), QS("the window says after the restore that fonts are missing (%1)").arg(QLatin1String(*language ? language : "en")), said);
        }
    }
}

// ---------------------------------------------------------------- by hand: what a program of another version opens
//
// QB_V0114B_LEAVE=<folder>: a readable and an encrypted project with fonts and two backups each stay there, with the six words. The program of
// 0.113.0 (its suite v0113k takes commands: --device restore <zip> <into> <words>, open <folder>, sum <folder> <file>) has to open all of it.
static void leave(const QString &dir)
{
    QDir().mkpath(dir);
    QJsonObject all;
    for (const bool sealed : {false, true}) {
        const QString name = sealed ? QS("sealed") : QS("readable");
        const QString index = makeBook(dir + QLatin1Char('/') + name, sealed ? QS("Sealed Book") : QS("Readable Book")), folder = QFileInfo(index).absolutePath();
        addFonts(folder);
        const QMap<QString, QByteArray> files = tree(folder);
        const QString words = sealed ? encrypt(index, QS("SEAL5")) : QString();
        const QString backups = dir + QLatin1Char('/') + name + QS("-backups");
        QStringList zips;
        for (int i = 0; i < 2; ++i) {
            const Made m = backUp(index, backups);
            check(m.ok, QS("(%1: backup %2)").arg(name).arg(i + 1), m.error);
            zips << m.zip;
            QThread::msleep(1100);
        }
        QJsonObject sums;
        for (auto it = files.begin(); it != files.end(); ++it)
            if (it.key().startsWith(QLatin1String("content/")) || it.key().startsWith(QLatin1String("fonts/")))
                sums.insert(it.key(), shaOf(it.value()));
        all.insert(name, QJsonObject{{QS("folder"), folder}, {QS("words"), words}, {QS("zips"), QJsonArray::fromStringList(zips)}, {QS("sums"), sums}});
    }
    put(dir + QS("/what.json"), QJsonDocument(all).toJson());
}

int main(int argc, char **argv)
{
    QTemporaryDir own;
    const QString home = own.path();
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
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setOrganizationName(QS("QuillbinderV0114bTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0114bTest"));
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
    if (const QString dir = qEnvironmentVariable("QB_V0114B_LEAVE"); !dir.isEmpty()) {
        leave(dir);
        return failures;
    }
    const QString only = qEnvironmentVariable("QB_V0114B_PART");
    const struct { const char *name; void (*run)(const QString &); } parts[] = {{"packing", packing}, {"beside", beside}, {"trouble", trouble}, {"cleaning", cleaning}, {"unchanged", unchanged}};
    for (const auto &p : parts)
        if (only.isEmpty() || only == QLatin1String(p.name)) {
            const QString tmp = home + QLatin1Char('/') + QLatin1String(p.name);
            QDir().mkpath(tmp);
            p.run(tmp);
        }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
