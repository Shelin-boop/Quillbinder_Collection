// The fixes and small functions of 0.102.0 that have no suite of their own (xvfb-run -a ./qb_v0102a_tests /tmp/shots; exit code =
// number of failed checks):
//   - 186, 188: replacing in the whole project: a document whose snapshot fails stays as it is and is named; a stopped run says so
//   - 189: the handwriting lines are written and deleted as pairs
//   - 190, 192: the start window: a recent project that is not there, and why Create is off
//   - 191: a search of more than 64 words
//   - 193: what a crash left of a backup goes at the start
//   - 182: Save and Save As on the main toolbar, put there once
#include "core/Backup.h"
#include "core/Paths.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "core/Replace.h"
#include "core/Search.h"
#include "core/collab/Registry.h"
#include "core/collab/net/PeerStore.h"
#include "ui/AppSettings.h"
#include "ui/SpellChecker.h"
#include "ui/StartDialog.h"
#include "ui/Theme.h"
#include "ui/ToolbarConfig.h"
#include "ui/handwriting/LearningStore.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLockFile>
#include <QPushButton>
#include <QSettings>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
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
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}
static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}

// a project with `count` documents; every text holds the word "lantern"
static std::unique_ptr<Project> makeProject(const QString &dir, const QString &name, int count, QStringList *ids)
{
    QString err;
    auto p = Project::create(dir, name, &err);
    for (int i = 0; p && i < count; ++i) {
        BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter %1").arg(i + 1));
        writeFile(p->contentDir(it->id) + QStringLiteral("/text.md"), QByteArray("The lantern of chapter ") + QByteArray::number(i + 1) + ".\n");
        *ids << it->id;
    }
    if (p)
        p->save();
    return p;
}

static void replaceTests()
{
    std::printf("== replacing in the whole project (items 186 and 188)\n");
    QTemporaryDir tmp;
    QStringList ids;
    auto p = makeProject(tmp.path(), QStringLiteral("Lanterns"), 3, &ids);
    check(p && ids.size() == 3, QStringLiteral("(a project of three documents)"));
    if (!p)
        return;
    // the snapshots of the second document cannot be written: a file stands where their folder would be
    writeFile(p->snapshotsDir(ids[1]), "in the way");
    ReplaceOptions o;
    o.find = QStringLiteral("lantern");
    o.with = QStringLiteral("lamp");
    o.snapshotFirst = true;
    o.snapshotTitle = QStringLiteral("Before");
    ReplaceResult r = replace::run(p.get(), o, false);
    auto text = [&](int i) { return p->docs()->plainText(ids[i]); };
    check(text(0).contains(QLatin1String("lamp")) && text(2).contains(QLatin1String("lamp")), QStringLiteral("the documents whose snapshot was taken are changed"), text(0) + text(2));
    check(text(1).contains(QLatin1String("lantern")) && !text(1).contains(QLatin1String("lamp")), QStringLiteral("the one whose snapshot could not be taken is left as it is"), text(1));
    check(r.noSnapshot.size() == 1 && r.noSnapshot.first().contains(QLatin1String("Chapter 2")) && !r.snapshotError.isEmpty(), QStringLiteral("... and it is named, with the reason"),
          r.noSnapshot.join(QLatin1Char('|')) + QLatin1Char(' ') + r.snapshotError);
    check(r.texts == 2 && r.snapshots == 2 && !r.stopped, QStringLiteral("the counts are those of what was changed"), QStringLiteral("%1 %2").arg(r.texts).arg(r.snapshots));
    // stopped after the first document
    o.find = QStringLiteral("chapter");
    o.with = QStringLiteral("part");
    o.snapshotFirst = false;
    o.inTitles = false;
    int steps = 0, lastDone = 0, total = 0;
    r = replace::run(p.get(), o, false, [&](int done, int all) {
        lastDone = done;
        total = all;
        return ++steps < 2;
    });
    check(r.stopped && r.looked > 0 && r.looked < r.all, QStringLiteral("a run that is stopped says so: %1 of %2 looked through").arg(r.looked).arg(r.all));
    check(lastDone < total, QStringLiteral("... and the progress is not set to the end"), QStringLiteral("%1 of %2").arg(lastDone).arg(total));
    r = replace::run(p.get(), o, false);
    check(!r.stopped && r.looked == r.all, QStringLiteral("a run to the end is none that was stopped"), QStringLiteral("%1 of %2").arg(r.looked).arg(r.all));
}

static void searchTests()
{
    std::printf("== a search of more than 64 words (item 191)\n");
    QTemporaryDir tmp;
    QStringList ids;
    auto p = makeProject(tmp.path(), QStringLiteral("Words"), 2, &ids);
    QStringList words;
    for (int i = 0; i < 70; ++i)
        words << QStringLiteral("word%1x").arg(i);
    writeFile(p->contentDir(ids[0]) + QStringLiteral("/text.md"), words.join(QLatin1Char(' ')).toUtf8() + "\n");
    writeFile(p->contentDir(ids[1]) + QStringLiteral("/text.md"), words.mid(0, 69).join(QLatin1Char(' ')).toUtf8() + "\n");   // (the last is missing)
    SearchQuery q;
    q.text = words.join(QLatin1Char(' '));
    auto has = [&](const QString &id) {
        for (BinderItem *it : searchProject(p.get(), q))
            if (it->id == id)
                return true;
        return false;
    };
    check(has(ids[0]), QStringLiteral("the document that holds all 70 words is found"));
    check(!has(ids[1]), QStringLiteral("the one without the 70th word is not"));
    q.anyWord = true;
    q.allWords = false;
    q.text = words.mid(0, 69).join(QLatin1Char(' ')).replace(QLatin1String("word"), QLatin1String("none")) + QLatin1Char(' ') + words.last();
    check(has(ids[0]) && !has(ids[1]), QStringLiteral("any of the words: the 70th counts too"));
}

#ifdef Q_OS_WIN
#include <windows.h>
#include <aclapi.h>

static bool privateAccess(const QString &path)
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    QByteArray data(int(size), 0);
    const bool gotUser = GetTokenInformation(token, TokenUser, data.data(), size, &size);
    CloseHandle(token);
    if (!gotUser)
        return false;
    auto native = QDir::toNativeSeparators(path).toStdWString();
    PACL acl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (GetNamedSecurityInfoW(native.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                              nullptr, nullptr, &acl, nullptr, &sd) != ERROR_SUCCESS)
        return false;
    bool ok = acl != nullptr, user = false;
    for (DWORD i = 0; ok && i < acl->AceCount; ++i) {
        void *raw = nullptr;
        ok = GetAce(acl, i, &raw);
        if (!ok)
            break;
        auto *ace = static_cast<ACCESS_ALLOWED_ACE *>(raw);
        if (ace->Header.AceType != ACCESS_ALLOWED_ACE_TYPE)
            ok = false;
        else if (EqualSid(&ace->SidStart, reinterpret_cast<TOKEN_USER *>(data.data())->User.Sid))
            user = true;
        else
            ok = IsWellKnownSid(&ace->SidStart, WinLocalSystemSid);
    }
    LocalFree(sd);
    return ok && user;
}
#endif

static void learningTests()
{
    std::printf("== the handwriting lines (item 189)\n");
    using handwriting::LearningStore;
    LearningStore::removeAll();
    const QString folder = LearningStore::folder();
    QImage img(20, 10, QImage::Format_RGB32);
    img.fill(Qt::white);
    check(LearningStore::add(img, QStringLiteral("one line")) && LearningStore::count() == 1, QStringLiteral("a line is kept"));
    check(QDir(folder).entryList(QDir::Files).size() == 2, QStringLiteral("... as two files"));
    // 0.109.0 (the audit of 2026-12-18, item 384): the writer's ink and words are readable by their owner only, the folder too
    {
#ifdef Q_OS_WIN
        bool closed = privateAccess(folder);
        QStringList open;
        for (const QFileInfo &i : QDir(folder).entryInfoList(QDir::Files))
            if (!privateAccess(i.absoluteFilePath()))
                open << i.fileName();
#else
        const QFileDevice::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                                                | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
        bool closed = !(QFile::permissions(folder) & others);
        QStringList open;
        for (const QFileInfo &i : QDir(folder).entryInfoList(QDir::Files))
            if (i.permissions() & others)
                open << i.fileName();
#endif
        closed = closed && open.isEmpty();
        check(closed, QStringLiteral("384: the lines and their folder are readable by their owner only"), open.join(QLatin1Char(' ')));
    }
    // Exercise deletion failures on both parts of each stored line.
    const QString stuck = folder + QStringLiteral("/1600000000000-1");
    writeFile(stuck + QStringLiteral(".png"), "x");
    writeFile(stuck + QStringLiteral(".txt"), "x");
    QStringList left;
#ifdef Q_OS_WIN
    // Directory read-only attributes do not prevent Windows file deletion.
    // Hold each file without FILE_SHARE_DELETE, even on an elevated runner.
    QList<HANDLE> locks;
    QStringList expected;
    for (const QFileInfo &entry : QDir(folder).entryInfoList(QDir::Files)) {
        const QString path = QDir::toNativeSeparators(entry.absoluteFilePath());
        HANDLE handle = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle != INVALID_HANDLE_VALUE)
            locks.append(handle);
        expected << path;
    }
    const int removed = LearningStore::removeAll(&left);
    for (HANDLE handle : locks)
        CloseHandle(handle);
    expected.sort();
    left.sort();
    check(locks.size() == 4 && removed == 0 && left == expected && LearningStore::count() == 2,
          QStringLiteral("locked handwriting files are retained and each undeleted path is reported"));
    left.clear();
#else
    QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    const int removed = LearningStore::removeAll(&left);
    const bool canWriteAnyway = QFileInfo(folder).isWritable();   // (a run as root)
    QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (canWriteAnyway)
        std::printf("SKIP  a folder that cannot be written: these checks run with rights that write everywhere\n");
    else
        check(removed == 0 && left.size() == 4, QStringLiteral("files that cannot be deleted do not count as deleted, and they are named"), QStringLiteral("%1, %2").arg(removed).arg(left.join(QLatin1Char(' '))));
#endif
    LearningStore::removeAll(&left);
    check(LearningStore::count() == 0 && QDir(folder).entryList(QDir::Files).isEmpty(), QStringLiteral("then all of it goes"));
    check(LearningStore::add(img, QStringLiteral("a")), QStringLiteral("(one line)"));
    for (const QString &f : QDir(folder).entryList({QStringLiteral("*.png")}, QDir::Files))
        QFile::remove(folder + QLatin1Char('/') + f);
    check(LearningStore::removeAll() == 1 && QDir(folder).entryList(QDir::Files).isEmpty(), QStringLiteral("a text that lost its picture is deleted too"));
}

static void startTests()
{
    std::printf("== the start window (items 190 and 192)\n");
    QTemporaryDir tmp;
    QStringList ids;
    auto p = makeProject(tmp.path(), QStringLiteral("There"), 1, &ids);
    const QString there = p->indexPath();
    p.reset();
    const QString gone = QDir::tempPath() + QStringLiteral("/qb-not-there-drive/Gone/Gone.qbx");
    AppSettings &as = AppSettings::instance();
    as.recentProjects = {there, gone};
    as.save();
    StartDialog d(nullptr, true);
    d.show();
    QTest::qWait(100);
    auto *list = [&]() -> QListWidget * {
        for (QListWidget *l : d.findChildren<QListWidget *>())
            for (int i = 0; i < l->count(); ++i)
                if (l->item(i)->text().contains(QLatin1String("Gone")))
                    return l;
        return nullptr;
    }();
    check(list != nullptr, QStringLiteral("a recent project whose drive is not there stays in the list"));
    if (!list)
        return;
    int goneRow = -1, thereRow = -1;
    for (int i = 0; i < list->count(); ++i)
        (list->item(i)->text().contains(QLatin1String("Gone")) ? goneRow : thereRow) = i;
    check(list->item(goneRow)->text().contains(QLatin1String("not available")), QStringLiteral("... and says that it is not available"), list->item(goneRow)->text());
    auto *create = d.findChild<QPushButton *>(QStringLiteral("startCreate"));
    auto *missing = d.findChild<QWidget *>(QStringLiteral("recentMissing"));
    list->setCurrentRow(goneRow);
    check(create && missing && !create->isEnabled() && missing->isVisible(), QStringLiteral("chosen: Open is off, Locate and Remove from List show"));
    shot(&d, QStringLiteral("start-not-available"));
    list->setCurrentRow(thereRow);
    check(create->isEnabled() && !missing->isVisible(), QStringLiteral("one that is there can be opened"));
    list->setCurrentRow(goneRow);
    d.findChild<QPushButton *>(QStringLiteral("recentRemove"))->click();
    check(!as.recentProjects.contains(gone) && as.recentProjects.contains(there) && list->count() == 1, QStringLiteral("Remove from List takes it off, and only it"), as.recentProjects.join(QLatin1Char(' ')));
    // a new project: why Create is off
    auto *cats = [&]() -> QListWidget * {
        for (QListWidget *l : d.findChildren<QListWidget *>())
            if (l != list)
                return l;
        return nullptr;
    }();
    auto *hint = d.findChild<QLabel *>(QStringLiteral("startHint"));
    if (cats)
        cats->setCurrentRow(1); // (the first category of templates; the recent projects are before it)
    list->setCurrentRow(0);
    QLineEdit *name = nullptr;
    for (QLineEdit *e : d.findChildren<QLineEdit *>())
        if (!name)
            name = e;
    check(hint && name, QStringLiteral("(the name field and the hint)"));
    if (hint && name) {
        name->setText(QStringLiteral("A Book"));
        check(create->isEnabled() && !hint->isVisible(), QStringLiteral("with a template, a name and a place Create is on"), hint->text());
        name->clear();
        check(!create->isEnabled() && hint->isVisible() && hint->text().contains(QLatin1String("name")), QStringLiteral("without a name Create is off, and a line says that the name is missing"), hint->text());
        shot(&d, QStringLiteral("start-no-name"));
        name->setText(QStringLiteral("   "));
        check(!create->isEnabled(), QStringLiteral("... also with blanks only"));
    }
    as.recentProjects.clear();
    as.save();
}

static void backupTests()
{
    std::printf("== what a crash left of a backup (item 193)\n");
    const QString work = backup::workDirectory(), sub = work + QStringLiteral("/key1");
    writeFile(sub + QStringLiteral("/cut-off.zip.part"), "plain text of a project");
    writeFile(sub + QStringLiteral("/running.zip.part"), "plain text of a project");
    writeFile(sub + QStringLiteral("/young.zip.part"), "plain text of a project");
    writeFile(work + QStringLiteral("/restore-1.zip"), "plain text of a project");
    // the lock of a process that is gone, and the lock of one that runs (this one)
    writeFile(sub + QStringLiteral("/cut-off.zip.part.lock"), "999999\nquillbinder\n\n");
    writeFile(work + QStringLiteral("/restore-1.zip.lock"), "999999\nquillbinder\n\n");
    QLockFile running(sub + QStringLiteral("/running.zip.part.lock"));
    running.setStaleLockTime(0);
    check(running.tryLock(0), QStringLiteral("(a backup that runs)"));
    QStringList told;
    backup::setPlainLeftHandler([&](const QStringList &l) { told << l; });
    backup::sweepLeftovers();
    check(!QFile::exists(sub + QStringLiteral("/cut-off.zip.part")) && !QFile::exists(work + QStringLiteral("/restore-1.zip")), QStringLiteral("files whose program is gone are deleted at the start"));
    check(QFile::exists(sub + QStringLiteral("/running.zip.part")), QStringLiteral("the file of a backup that still runs stays"));
    check(QFile::exists(sub + QStringLiteral("/young.zip.part")), QStringLiteral("a file without a lock stays for an hour (an older version may be making it)"));
    check(told.isEmpty(), QStringLiteral("nothing is told when everything could be deleted"), told.join(QLatin1Char(' ')));
#ifdef Q_OS_UNIX
    const auto others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    check(!(QFile::permissions(work) & others), QStringLiteral("the work folder is the writer's alone"));
#endif
    running.unlock();
    backup::setPlainLeftHandler({});
    QDir(work).removeRecursively();
}

static void toolbarTests()
{
    std::printf("== Save and Save As on the main toolbar (item 182)\n");
    const QStringList std = toolbars::standard(toolbars::Bar::Main);
    const int trash = int(std.indexOf(QStringLiteral("trash")));
    check(trash >= 2 && std.at(trash - 2) == QLatin1String("save") && std.at(trash - 1) == QLatin1String("saveAs"), QStringLiteral("the standard toolbar: Save and Save As left of the trash can"), std.join(QLatin1Char(' ')));
    // a toolbar of the writer's own from an older version gets them once
    AppSettings &as = AppSettings::instance();
    QSettings s;
    const QString key = QStringLiteral("toolbars/bar-") + toolbars::barKey(toolbars::Bar::Main);
    s.setValue(key, QStringList{QStringLiteral("add"), QStringLiteral("trash"), QStringLiteral("undo")});
    s.remove(QStringLiteral("toolbars/saveButtons1020"));
    s.sync();
    as.load();
    check(as.toolbarList(int(toolbars::Bar::Main)) == QStringList({QStringLiteral("add"), QStringLiteral("save"), QStringLiteral("saveAs"), QStringLiteral("trash"), QStringLiteral("undo")}),
          QStringLiteral("a toolbar of one's own gets the two buttons left of the trash can"), as.toolbarList(int(toolbars::Bar::Main)).join(QLatin1Char(' ')));
    as.toolbarList(int(toolbars::Bar::Main)) = QStringList{QStringLiteral("add"), QStringLiteral("trash")};
    as.save();
    as.load();
    check(as.toolbarList(int(toolbars::Bar::Main)) == QStringList({QStringLiteral("add"), QStringLiteral("trash")}), QStringLiteral("taken out by the writer, they stay out"), as.toolbarList(int(toolbars::Bar::Main)).join(QLatin1Char(' ')));
    for (const char *n : {"qb-save", "qb-save-as"}) {
        const QIcon icon = QIcon::fromTheme(QLatin1String(n));
        const QImage i = icon.pixmap(32, 32).toImage();
        int blue = 0, seen = 0;
        for (int y = 0; y < i.height(); ++y)
            for (int x = 0; x < i.width(); ++x) {
                const QColor c = i.pixelColor(x, y);
                if (c.alpha() < 128)
                    continue;
                ++seen;
                blue += c.blue() > c.red() + 30 ? 1 : 0;
            }
        check(seen > 100 && blue * 4 > seen, QStringLiteral("the picture %1 is there and blue").arg(QLatin1String(n)), QStringLiteral("%1 of %2").arg(blue).arg(seen));
    }
}

// (the first use of the spelling checker in this program: run before everything else)
static void personalDictionaryTests()
{
    std::printf("== the personal dictionary when its file cannot be read (item 176)\n");
    const QString file = dataDir() + QStringLiteral("/personal-dictionary.txt");
    QFile::remove(file);
    QDir().mkpath(file); // (a folder under its name: it is there and cannot be opened)
    SpellChecker &c = SpellChecker::instance();
    c.addToPersonal(QStringLiteral("firstword"));
    check(QFileInfo(file).isDir(), QStringLiteral("a personal dictionary that cannot be read is not written over"));
    QDir().rmdir(file);
    writeFile(file, "oldone\noldtwo\n");
    c.addToPersonal(QStringLiteral("secondword"));
    QFile f(file);
    check(f.open(QIODevice::ReadOnly), QStringLiteral("(readable again)"));
    const QStringList words = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    check(words.contains(QLatin1String("oldone")) && words.contains(QLatin1String("oldtwo")) && words.contains(QLatin1String("firstword")) && words.contains(QLatin1String("secondword")),
          QStringLiteral("readable again: the old words and the new ones are in it"), words.join(QLatin1Char(' ')));
}

static void peerStoreTests()
{
    std::printf("== the list of paired devices (item 176)\n");
    using collab::net::PeerRecord;
    using collab::net::PeerStore;
    QTemporaryDir tmp;
    PeerStore s(tmp.path());
    PeerRecord a, b;
    a.pin = QByteArray(32, 'a');
    b.pin = QByteArray(32, 'b');
    a.name = QStringLiteral("A");
    check(s.add(a) && s.peers().size() == 1, QStringLiteral("(a paired device)"));
#ifdef Q_OS_UNIX
    const auto others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther | QFileDevice::WriteOther;
    check(!(QFile::permissions(s.filePath()) & others), QStringLiteral("the file with the pairings' secrets is the writer's alone"));
#endif
    QFile::rename(s.filePath(), s.filePath() + QStringLiteral(".aside"));
    QDir().mkpath(s.filePath());
    s.reload();
    QString why;
    check(s.peers().size() == 1 && s.unreadable() && !s.add(b, &why) && !why.isEmpty() && !QFile::exists(s.filePath() + QStringLiteral(".bad")),
          QStringLiteral("a list that cannot be opened now stays as it was known, and nothing is written over it"), why);
    QDir().rmdir(s.filePath());
    QFile::rename(s.filePath() + QStringLiteral(".aside"), s.filePath());
    check(s.add(b) && s.peers().size() == 2, QStringLiteral("readable again: the next device joins the first"));
}

static void registryTests()
{
    std::printf("== the list of shared projects (item 176)\n");
    QTemporaryDir tmp;
    const QString file = tmp.path() + QStringLiteral("/registry.json");
    collab::RegistryEntry e;
    e.uuid = collab::Registry::newUuid();
    e.folder = tmp.path();
    e.title = QStringLiteral("One");
    collab::Registry r(tmp.path());
    check(r.upsert(e) && r.entries().size() == 1, QStringLiteral("(a project in the list)"));
    // the file cannot be read for a moment: something else stands under its name
    QFile::rename(file, file + QStringLiteral(".aside"));
    QDir().mkpath(file);
    collab::RegistryEntry e2 = e;
    e2.uuid = collab::Registry::newUuid();
    QString why;
    check(!r.upsert(e2, &why) && !why.isEmpty() && r.entries().size() == 1, QStringLiteral("a list that cannot be read now is not taken for an empty one: nothing is written, the reason is told"), why);
    check(!r.remove(e.uuid) && r.entries().size() == 1, QStringLiteral("... and nothing is taken off it"));
    QDir().rmdir(file);
    QFile::rename(file + QStringLiteral(".aside"), file);
    check(r.upsert(e2) && r.entries().size() == 2, QStringLiteral("readable again: the next project joins the first"));
}

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    setvbuf(stdout, nullptr, _IONBF, 0);
#else
    setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
    QTemporaryDir home;
    qputenv("HOME", (home.path() + QLatin1String("/h")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0102aTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0102aTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
    personalDictionaryTests();
    replaceTests();
    searchTests();
    learningTests();
    startTests();
    backupTests();
    toolbarTests();
    registryTests();
    peerStoreTests();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
