// 0.113.0, Change Over...: a project that was encrypted before 0.113 gets a key and a recovery sheet of its own (ui/ChangeOver.h). Nothing is lost on the
// way, whatever stops it: the old version and a backup of it are there before the first file is touched. Shared projects: v0113s ("over") and v0113n ("over").
//
//   alone    the whole way in the window; turned away from the sheet; the old version, the old backup, the new keys; the old version deleted
//   stopped  stopped at each step, with a full drive, with a file that is damaged; cut off in the middle and finished at the next opening
//   backups  a project of which only the backups are encrypted
//   xvfb-run -a ./qb_v0113c_tests /tmp/shots       (QB_V0113C_PART=alone|stopped|backups: one part)
// Exit code = number of failed checks.
static const char *kSuite = "v0113c";
#include "keys_window_fixture.h"

#include "core/OldVersion.h"
#include "core/PathSafety.h"
#include "core/crypto/KeyFolder.h"
#include "ui/ChangeOver.h"

#include <QFontInfo>
#include <QFontMetrics>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <atomic>
#include <mutex>
#include <thread>

static const Recipients &oldKeys()
{
    static const Recipients r = [] {
        KeyRing &ring = KeyRing::device();
        Recipients n{ring.createKey(QS("Quillbinder key"), "the writer's passphrase"), ring.createKey(QS("Quillbinder recovery key"), "the recovery words"), {}};
        ring.removeKey(n.recovery, true);
        ring.unlock(n.writer, "the writer's passphrase");
        KeyStore::system().write(KeyStore::passphraseEntry(n.writer), "the writer's passphrase"); // (kept on this device, as the program does it)
        ring.save(KeyRing::deviceDir());
        keyfolder::setRoles(keyfolder::Roles{n.writer, n.recovery});
        return n;
    }();
    return r;
}

// a project with a few documents, notes, and a picture, encrypted as before 0.113
static QString makeOld(const QString &under, const QString &title, bool encrypt = true)
{
    QDir().mkpath(under);
    QString err;
    auto p = Project::create(under, title, &err);
    if (!p)
        return QString();
    for (int i = 1; i <= 12; ++i) {
        BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Chapter %1").arg(i));
        QTextCursor(p->docs()->text(t->id)).insertText(QS("Chapter %1. The lighthouse keeper counted the ships again, and again there was one too many.").arg(i));
        QTextCursor(p->docs()->notes(t->id)).insertText(QS("A note on chapter %1").arg(i));
    }
    p->save(&err);
    const QString index = p->indexPath(), folder = p->folderPath();
    p.reset();
    if (encrypt && !encryptFolder(folder, oldKeys(), {}, &err))
        std::printf("      %s\n", qPrintable(err));
    return index;
}

static QStringList oldVersions(const QString &under) { return QDir(under).entryList({QS("*old version*")}, QDir::AllEntries | QDir::NoDotAndDotDot); }
// (saved as well: the program reads its settings again when a project with settings of its own opens or closes, and every part would use one folder)
static void useBackups(const QString &W)
{
    AppSettings::instance().backupDir = W + QS("/backups");
    AppSettings::instance().save();
}
static QStringList backups() { return QDir(AppSettings::instance().backupDir).entryList({QS("*.zip*")}, QDir::Files, QDir::Name); }
// every file of the project that is not encrypted to exactly these keys
static QStringList sealedOtherwise(const QString &folder)
{
    QStringList want = messageKeyIds(folder + QLatin1Char('/') + QDir(folder).entryList({QS("*.qbx")}, QDir::Files).value(0)), l;
    want.sort();
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next(), rel = f.mid(folder.size() + 1);
        QStringList ids = messageKeyIds(f);
        ids.sort();
        if (!ids.isEmpty() && ids != want && !rel.startsWith(QLatin1String("settings/ui-")) && !rel.startsWith(QLatin1String("settings/spare-copy")))
            l << rel;
    }
    return l;
}
static QMap<QString, QByteArray> bytesOf(const QString &folder)
{
    QMap<QString, QByteArray> m;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile f(it.next());
        const QString rel = f.fileName().mid(folder.size() + 1);
        if ((rel.startsWith(QLatin1String("content/")) || rel == QLatin1String("encryption.json")) && f.open(QIODevice::ReadOnly))
            m.insert(rel, f.readAll());
    }
    return m;
}
static bool allTexts(Project *p)
{
    int n = 0;
    if (p)
        for (BinderItem *t : p->draft()->children)
            n += p->docs()->text(t->id)->toPlainText().contains(QLatin1String("The lighthouse keeper counted")) && p->docs()->notes(t->id)->toPlainText().contains(QLatin1String("A note on"));
    return n == 12;
}

static void alone(const QString &W)
{
    std::printf("== a project from before 0.113 in the window\n");
    const QString index = makeOld(W, QS("My Novel")), folder = QFileInfo(index).absolutePath();
    useBackups(W);
    Window w;
    check(w.openProject(index) && w.project()->isEncrypted() && allTexts(w.project()), QS("it opens as before, with the writer's old key"));
    {
        OptionsDialog od(&w, 0);
        od.resize(960, 860);
        od.showSection(OptionsDialog::SEncryption);
        od.show();
        QTest::qWait(150);
        auto *b = od.findChild<QPushButton *>(QS("encChangeOver"));
        check(b && b->isVisible() && b->isEnabled(), QS("File > Options > Encryption offers Change Over..."));
        check(od.findChild<QTreeWidget *>(QS("encProjectList"))->topLevelItemCount() == 1, QS("... and the list shows that the project has no sheet of its own"));
        check(!od.findChild<QPushButton *>(QS("encDeleteOld"))->isVisible(), QS("... there is no old version to delete"));
        shot(&od, QS("options-before"));
        // turned away from the first page
        next(QS("changeOver"), [&](QWidget *d) {
            check(d->findChild<QPushButton *>(QS("changeOverGo"))->isEnabled() && !d->findChild<QTreeWidget *>(QS("changeOverDevices")), QS("the window says what will happen; without Live Sync there are no devices to wait for"));
            shot(d, QS("start"));
            d->findChild<QPushButton *>(QS("changeOverCancel"))->click();
        });
        b->click();
        until([&] { return !od.isVisible() && !QApplication::activeModalWidget(); });
        QTest::qWait(300);
    }
    const QMap<QString, QByteArray> bytes = bytesOf(folder);
    check(settingsOf(folder).keySet.isEmpty() && oldVersions(W).isEmpty() && backups().isEmpty(), QS("Cancel: nothing happened"));

    std::printf("== turned away from the sheet\n");
    QString result;
    changeover::hooks().start = [] { return true; };
    changeover::hooks().finished = [&](const QString &t) { result = t; };
    sheetui::hooks().confirm = [](const sheetui::Sheet &) { return false; };
    check(!changeover::run(&w) && result.contains(QLatin1String("not changed over")), QS("the project is not changed over"), result);
    check(bytesOf(folder) == bytes && !QFile::exists(folder + QS("/keys")) && pk::kept().isEmpty(), QS("... not one byte of it is another one, and no key is left behind"));
    check(oldVersions(W).isEmpty(), QS("... the copy that was made is gone"), oldVersions(W).join(QLatin1Char(' ')));
    check(backups().size() == 1, QS("... the backup stays, like every other one"), backups().join(QLatin1Char(' ')));
    check(w.project() && allTexts(w.project()), QS("... the project is open as before"));

    std::printf("== the whole way\n");
    sheetui::Sheet sheet;
    QStringList steps;
    sheetui::hooks().confirm = [&](const sheetui::Sheet &s) {
        sheet = s;
        return true;
    };
    changeover::hooks().step = [&](const QString &s) { steps << s; };
    changeover::hooks().finished = [&](const QString &t) {
        result = t;
        if (QWidget *d = QApplication::activeModalWidget())
            shot(d, QS("result"));
    };
    check(changeover::run(&w), QS("the project is changed over"), result);
    std::printf("      %s\n", qPrintable(QString(result).replace(QLatin1Char('\n'), QS("\n      "))));
    check(steps == QStringList({QS("copy"), QS("backup"), QS("sheet"), QS("keys"), QS("compare")}), QS("in the order: old version, backup, sheet, files, comparison"), steps.join(QLatin1Char(' ')));
    const ProjectSettings now = settingsOf(folder);
    const pk::Info i = pk::read(folder);
    check(!now.keySet.isEmpty() && now.converting.isEmpty() && i.ok && i.here == pk::Right::Own && i.devices.size() == 1 && i.sheet == sheet.number, QS("it has a key and a recovery sheet of its own, and this device has access"), i.why);
    check(pk::wordsOpen(pk::projectFileOf(folder), sheet.words), QS("the words on the sheet are the right ones"));
    check(now.recipients.writer != oldKeys().writer && messageKeyIds(index).size() == 2 && sealedOtherwise(folder).isEmpty() && plainFiles(folder).isEmpty(), QS("every file is encrypted with it, and none with the old key"),
          sealedOtherwise(folder).join(QLatin1Char(' ')) + QS(" / ") + plainFiles(folder).join(QLatin1Char(' ')));
    check(w.project() && allTexts(w.project()), QS("the project is open again, with every text and note"));
    check(result.contains(QLatin1String("Before: 12 documents with text, 192 words")) && result.contains(QLatin1String("Now: 12 documents with text, 192 words")), QS("the window shows the documents and words of before and after"), result);
    const QString old = oldVersions(W).value(0);
    check(result.contains(QS("The backup of the old version is in this folder:\n") + QDir::toNativeSeparators(QDir(AppSettings::instance().backupDir).absolutePath())), QS("... and the folder with the backup"),
          result + AppSettings::instance().backupDir);
    check(oldVersions(W).size() == 1 && result.contains(old) && pk::keptOf(now.keySet).oldFolder == W + QLatin1Char('/') + old, QS("the old version is beside the project"), oldVersions(W).join(QLatin1Char(' ')));
    check(bytesOf(W + QLatin1Char('/') + old) == bytes, QS("... to the last byte as it was"));
    check(!changeover::isWanted(w.project()) && !changeover::run(&w), QS("it is not offered again"));

    std::printf("== the old version and the old backup\n");
    check(w.openProject(W + QLatin1Char('/') + old + QLatin1Char('/') + QFileInfo(index).fileName()) && allTexts(w.project()) && settingsOf(w.project()->folderPath()).keySet.isEmpty(), QS("the old version opens with the old key"));
    check(backup::projectId(w.project()) != pk::read(folder).id, QS("... its backups are kept apart from those of the project"));
    QString file, why;
    const QString back = backup::restore(AppSettings::instance().backupDir + QLatin1Char('/') + backups().filter(QS(".gpg")).first(), W + QS("/restored"), &file, &why);
    check(!back.isEmpty() && settingsOf(QFileInfo(file).absolutePath()).recipients == oldKeys() && w.openProject(file) && allTexts(w.project()), QS("the backup of before opens with the old key"), why);
    check(w.openProject(index) && allTexts(w.project()), QS("the project itself opens again"));
    // a new backup is one with the new key
    QString zip;
    check(backup::backupProject(w.project(), AppSettings::instance().backupDir, 0, &zip, &why) && backup::lockedBackup(zip).is && backup::lockedBackup(zip).sheet == sheet.number, QS("the next backup has the new key and the number of the sheet"), why);

    std::printf("== Delete the Old Version...\n");
    const qsizetype kept = backups().size();
    OptionsDialog od(&w, 0);
    od.resize(960, 860);
    od.showSection(OptionsDialog::SEncryption);
    od.show();
    QTest::qWait(150);
    auto *del = od.findChild<QPushButton *>(QS("encDeleteOld"));
    check(del && del->isVisible() && !od.findChild<QPushButton *>(QS("encChangeOver"))->isVisible(), QS("Change Over... is gone, Delete the Old Version... is there"));
    shot(&od, QS("options-after"));
    QStringList asked;
    encui::hooks().confirm = [&](QWidget *, const QString &, const QString &t) {
        asked << t;
        return asked.size() > 1;
    };
    del->click();
    check(oldVersions(W).size() == 1 && asked.value(0).contains(old), QS("it asks first, and names the folder"), asked.value(0));
    del->click();
    check(oldVersions(W).isEmpty() && !del->isVisible() && pk::keptOf(now.keySet).oldFolder.isEmpty(), QS("yes: the folder is gone"));
    check(QFile::exists(index) && backups().size() == kept, QS("... the project and the backups are not"), backups().join(QLatin1Char(' ')));
    encui::hooks() = {};
    od.reject();
    check(w.closeProject() && w.openProject(index) && allTexts(w.project()), QS("the project opens once more"));
}

static void stopped(const QString &W)
{
    std::printf("== stopped at each step\n");
    useBackups(W);
    const QString index = makeOld(W, QS("My Novel")), folder = QFileInfo(index).absolutePath();
    Window w;
    w.openProject(index);
    const QMap<QString, QByteArray> bytes = bytesOf(folder);
    QString result;
    changeover::hooks().start = [] { return true; };
    changeover::hooks().finished = [&](const QString &t) { result = t; };
    sheetui::hooks().confirm = [](const sheetui::Sheet &) { return true; };
    const auto same = [&] { return bytesOf(folder) == bytes && settingsOf(folder).keySet.isEmpty() && oldVersions(W).isEmpty() && pk::kept().isEmpty() && w.project() && allTexts(w.project()); };
    // (Cancel can be pressed only when the window is in front. On a slow tablet, 2026-12-29, the window that says "Decrypting" still stood before it at "sheet":
    // which windows are there is said when it goes wrong)
    QString windows;
    const auto theWindow = [&]() -> QDialog * {
        const QWidget *front = QApplication::activeModalWidget();
        windows = QS(" in front: ") + (front ? front->objectName() + QLatin1Char('/') + QLatin1String(front->metaObject()->className()) : QS("none")) + QS("; open:");
        QDialog *found = nullptr;
        for (QWidget *t : QApplication::topLevelWidgets())
            if (t->isVisible()) {
                windows += QLatin1Char(' ') + t->objectName() + QLatin1Char('/') + QLatin1String(t->metaObject()->className());
                if (t->objectName() == QLatin1String("changeOver"))
                    found = qobject_cast<QDialog *>(t);
            }
        return found;
    };
    for (const char *at : {"copy", "backup", "sheet", "keys"}) {
        windows.clear();
        changeover::hooks().step = [&, at](const QString &s) {
            if (s != QLatin1String(at))
                return;
            if (QDialog *d = theWindow(); d && d == QApplication::activeModalWidget())
                d->reject();
        };
        result.clear();
        const bool ok = !changeover::run(&w) && result.contains(QLatin1String("not changed over")) && same(); // (before the message is put together)
        check(ok, QS("Cancel at \"%1\": everything is as it was").arg(QLatin1String(at)), result + oldVersions(W).join(QLatin1Char(' ')) + windows);
    }
    {
        // another program, such as a virus scanner, reads a file of the copy just when the copy is to go (Windows deletes no file that is open)
        std::thread reader;
        changeover::hooks().step = [&](const QString &s) {
            auto *d = s == QLatin1String("sheet") ? theWindow() : nullptr;
            if (!d)
                return;
            reader = std::thread([file = W + QLatin1Char('/') + oldVersions(W).value(0) + QS("/encryption.json")] {
                QFile f(file);
                if (f.open(QIODevice::ReadOnly))
                    QThread::msleep(2500);
            });
            QThread::msleep(200);
            d->reject();
        };
        result.clear();
        const bool ok = !changeover::run(&w) && result.contains(QLatin1String("not changed over")) && same();
        check(ok && reader.joinable(), QS("... also while another program reads a file of the copy"), result + oldVersions(W).join(QLatin1Char(' ')));
        if (reader.joinable())
            reader.join();
    }
    changeover::hooks().step = nullptr;

    // no room for the copy
    backup::setSpaceProbe([](const QString &) { return backup::Space{1000, 1000000000, QS("small")}; });
    check(!changeover::run(&w) && result.contains(QLatin1String("not enough space")) && same(), QS("a drive without room for the copy: it says so, and everything is as it was"), result);
    backup::setSpaceProbe(nullptr);

    // a file that cannot be read any more: the backup would not have it
    const QString text = folder + QLatin1Char('/') + bytes.keys().value(1);
    {
        QFile f(text);
        f.open(QIODevice::WriteOnly);
        f.write(bytes.value(bytes.keys().value(1)).left(200));
    }
    check(!changeover::run(&w) && result.contains(QLatin1String("not changed over")) && settingsOf(folder).keySet.isEmpty() && oldVersions(W).isEmpty(), QS("a damaged file is found before anything is changed"), result);
    {
        QFile f(text);
        f.open(QIODevice::WriteOnly);
        f.write(bytes.value(bytes.keys().value(1)));
    }

    std::printf("== cut off in the middle of the files\n");
    w.closeProject();
    KeyRing::device().unlockToSign(oldKeys().writer, "the writer's passphrase");
    pk::Created keys = pk::createFrom(oldKeys().writer, QS("K7T2M"), QS("My Novel"));
    int n = 0;
    QString why;
    check(keys.ok && !changeKeys(folder, keys.recipients, keys.files, [&](int, int) { return ++n < 6; }, &why, keys.set) && settingsOf(folder).converting == QLatin1String("renew"), QS("(the change stops after a few files)"), keys.error + why);
    const QStringList left = sealedOtherwise(folder);
    check(!left.isEmpty(), QS("... some files have the old key still, some the new one"));
    KeyRing::device().lock(oldKeys().writer);
    KeyStore::system().remove(KeyStore::passphraseEntry(oldKeys().writer)); // (a passphrase that is not kept here)
    next(QS("unlockDialog"), [&](QWidget *d) {
        check(true, QS("the next opening asks for the passphrase of the old key"));
        d->findChild<QLineEdit *>(QS("unlockPassphrase"))->setText(QS("the writer's passphrase"));
        qobject_cast<QDialog *>(d)->findChild<QPushButton *>()->click();
        if (d->isVisible())
            QTest::keyClick(d, Qt::Key_Return);
    });
    check(w.openProject(index) && settingsOf(folder).converting.isEmpty() && settingsOf(folder).keySet == keys.set && sealedOtherwise(folder).isEmpty(), QS("the next opening finishes it"), sealedOtherwise(folder).join(QLatin1Char(' ')));
    check(allTexts(w.project()), QS("... with every text and note"));
}

static void backupsOnly(const QString &W)
{
    std::printf("== a project of which only the backups are encrypted\n");
    useBackups(W);
    const QString index = makeOld(W, QS("My Diary"), false), folder = QFileInfo(index).absolutePath();
    Window w;
    w.openProject(index);
    QString why, result;
    oldKeys();
    check(setBackupsEncrypted(w.project(), true, oldKeys(), &why) && changeover::isWanted(w.project()), QS("its backups are encrypted with the old key"), why);
    changeover::hooks().start = [] { return true; };
    // (large letters, as somebody can have them, or long names of folders: the last page has to show all of its text)
    changeover::hooks().step = [](const QString &s) {
        QWidget *d = QApplication::activeModalWidget();
        const auto *pages = d ? d->findChild<QStackedWidget *>() : nullptr;
        if (!pages || s != QLatin1String("backup"))
            return;
        const QString text = QS("The project has a key and a recovery sheet (0000-0000) of its own now.\n\nThe backup of the old version is in this folder:\n") + AppSettings::instance().backupDir
                             + QS("\nBackups from before the change open with your old keys: keep the USB stick and the paper.");
        QFont f = d->font(); // (so large that the text needs a little more than the window has, on every system. Android's font has its size in pixels, none in points)
        for (double size = QFontInfo(f).pointSizeF(); size < 60 && QFontMetrics(f).boundingRect(QRect(0, 0, pages->width(), 9999), Qt::TextWordWrap, text).height() < pages->height() * 6 / 5;)
            f.setPointSizeF(size *= 1.1);
        d->setFont(f);
    };
    bool whole = false;
    QString size;
    changeover::hooks().finished = [&](const QString &t) {
        result = t;
        QWidget *d = QApplication::activeModalWidget();
        if (auto *l = d ? d->findChild<QLabel *>(QS("changeOverResult")) : nullptr) {
            QTest::qWait(200); // (the button Close has its place then, too)
            const int need = l->heightForWidth(l->width());
            const auto *close = d->findChild<QPushButton *>(QS("changeOverClose"));
            whole = l->isVisible() && l->height() >= need && close && close->isVisible() && d->rect().contains(QRect(l->mapTo(d, QPoint()), l->size()));
            size = QS("%1 of %2 pixels").arg(l->height()).arg(need);
            shot(d, QS("result-large-letters"));
        }
    };
    sheetui::Sheet sheet;
    sheetui::hooks().confirm = [&](const sheetui::Sheet &s) {
        sheet = s;
        return true;
    };
    check(changeover::run(&w), QS("Change Over..."), result);
    check(whole, QS("... its last page shows all of its text, also with large letters"), size);
    const QStringList before = backups(); // (Change Over... has made one of its own, with the old key)
    const ProjectSettings now = settingsOf(folder);
    check(now.encryptedBackups && !now.encryptedProject && !now.keySet.isEmpty() && pk::read(folder).sheet == sheet.number, QS("the next backups get the new key"));
    check(!plainFiles(folder).isEmpty() && oldVersions(W).isEmpty() && w.project() && allTexts(w.project()), QS("the files stay as they are, and no old version is needed"));
    QString zip;
    check(backup::backupProject(w.project(), AppSettings::instance().backupDir, 0, &zip, &why) && backup::lockedBackup(zip).sheet == sheet.number, QS("a backup carries the number of the sheet"), why);
    const QStringList after = backups();
    check(!before.isEmpty() && std::all_of(before.begin(), before.end(), [&](const QString &b) { return after.contains(b); }) && !before.contains(QFileInfo(zip).fileName()) && after.contains(QFileInfo(zip).fileName()),
          QS("... beside those of before"), QS("before: ") + before.join(QS(", ")) + QS("; after: ") + after.join(QS(", ")));
    // a large backup, or a slow device: decrypting takes longer than 0.7 s, and a window says so. It stayed in front until the whole work was done, and
    // Change Over's own Cancel was behind it (found on a tablet, 2026-12-29); it was empty, too, and the program stood still while it decrypted
    for (const QString &name : backups()) {
        const auto progressWindow = []() -> QWidget * {
            for (QWidget *t : QApplication::topLevelWidgets())
                if (t->objectName() == QLatin1String("backupProgress") && t->isVisible())
                    return t;
            return nullptr;
        };
        const bool old = name.endsWith(QS(".gpg"));
        int ticks = 0;
        bool gone = true;
        for (int tries = 0; tries < 3 && ticks < 3; ++tries) { // (something else of the program may wait for the keys as well, and then the program waits with it)
            QTest::qWait(300);
            std::atomic<bool> held{false};
            std::thread slow([&held] {
                const std::lock_guard<std::recursive_mutex> g(deviceRingLock());
                held = true;
                QThread::msleep(2500);
            });
            while (!held)
                QThread::msleep(1);
            ticks = 0;
            QTimer look;
            QObject::connect(&look, &QTimer::timeout, [&] {
                if (QWidget *p = progressWindow(); p && ++ticks == 3)
                    shot(p, old ? QS("decrypting-before") : QS("decrypting"));
            });
            look.start(20);
            QTemporaryDir place;
            backup::restore(AppSettings::instance().backupDir + QLatin1Char('/') + name, place.path(), nullptr, &why);
            gone = gone && !progressWindow();
            slow.join();
        }
        const QString which = old ? QS("a backup of before") : QS("a backup");
        check(ticks >= 3, QS("decrypting %1 takes long: a window says so, and the program does not stand still").arg(which), QS("seen %1 times").arg(ticks));
        check(gone, QS("... and the window goes as soon as that is done"));
    }
}

int main(int argc, char **argv)
{
    QTemporaryDir own;
    const QString home = own.path();
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QS("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QS("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home + QS("/run")).toUtf8());
    QDir().mkpath(home + QS("/run"));
    QFile::setPermissions(home + QS("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", (QS("file:") + home + QS("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setOrganizationName(QS("QuillbinderV0113cTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0113cTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QS("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = false;
    if (!available()) {
        check(false, QS("this build has the encryption (tools/get-crypto.sh before configure)"));
        return failures;
    }
    pk::setOwnCard(QS("dev-pc"), QS("Workstation"), {});
    const QString only = qEnvironmentVariable("QB_V0113C_PART");
    const struct { const char *name; void (*run)(const QString &); } parts[] = {{"alone", alone}, {"stopped", stopped}, {"backups", backupsOnly}};
    for (const auto &p : parts)
        if (only.isEmpty() || only == QLatin1String(p.name)) {
            QTemporaryDir w;
            p.run(w.path());
            changeover::hooks() = {};
            sheetui::hooks() = {};
            for (const pk::Kept &k : pk::kept())
                pk::forget(k.set);
        }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
