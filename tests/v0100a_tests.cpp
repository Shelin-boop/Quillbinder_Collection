// Checks of 0.100.0, the Live Sync faults of part a that a unit can show:
//  - S-F06: the editors of a project whose follower is read-only (Live Sync turned off on this device, the Reader role) take no
//    keys; they take keys again when the follower may write;
//  - AU-25: SaveBatch::stageFile copies a received file into place in pieces (a big file, byte for byte), also as stored;
//  - AU-26: the wallet's entries still read, replace and remove as before after its plain copies are overwritten.
// (The cases of the system test, S-F04 to S-F08, show the rest between real programs.)
//
//   xvfb-run -a ./qb_v0100a_tests /tmp/shots
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/SaveBatch.h"
#include "core/collab/Gate.h"
#include "core/crypto/Wallet.h"
#include "ui/Corkboard.h"
#include "ui/Inspector.h"
#include "ui/Outliner.h"
#include "ui/TextEditor.h"

#include <QApplication>
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTextDocument>

#include <cstdio>
#include <memory>

using namespace qb;

static int failures = 0;
static int passes = 0;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (ok) {
        ++passes;
    } else {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static QByteArray bigBytes(int n)
{
    QByteArray b(n, '\0');
    for (int i = 0; i < n; ++i)
        b[i] = char(QRandomGenerator::global()->bounded(256));
    return b;
}

// ---- AU-25
static void testStageFile(const QString &tmp)
{
    const QString folder = tmp + QStringLiteral("/stage");
    QDir().mkpath(folder + QStringLiteral("/settings"));
    const QByteArray big = bigBytes(3 * 1024 * 1024 + 517); // more than three pieces of 1 MiB
    QFile src(tmp + QStringLiteral("/source.bin"));
    if (!src.open(QIODevice::WriteOnly))
        return;
    src.write(big);
    src.close();
    for (const bool asStored : {false, true}) {
        const QString target = folder + (asStored ? QStringLiteral("/stored.bin") : QStringLiteral("/plain.bin"));
        QString err;
        {
            savebatch::Batch batch(folder, folder + QStringLiteral("/settings/journal.json"));
            check(batch.stageFile(target, src.fileName(), QStringLiteral("big"), QStringLiteral("test"), &err, asStored),
                  QStringLiteral("stageFile (%1) stages a big file").arg(asStored ? "as stored" : "plain"), err);
            check(!QFileInfo::exists(target), QStringLiteral("... nothing is in place before the commit"));
            check(batch.commit(&err), QStringLiteral("... the commit places it"), err);
        }
        check(readAll(target) == big, QStringLiteral("... the file is the source, byte for byte"));
        check(!QFileInfo::exists(target + QLatin1String(savebatch::kStageSuffix)), QStringLiteral("... no temporary file stays"));
    }
    // a second stage of the same path in one batch: the later content counts
    {
        QString err;
        QFile small(tmp + QStringLiteral("/small.bin"));
        if (!small.open(QIODevice::WriteOnly))
            return;
        small.write("small");
        small.close();
        const QString target = folder + QStringLiteral("/again.bin");
        savebatch::Batch batch(folder, folder + QStringLiteral("/settings/journal.json"));
        const bool a = batch.stageFile(target, src.fileName(), QStringLiteral("a"), QStringLiteral("test"), &err);
        const bool b = batch.stageFile(target, small.fileName(), QStringLiteral("b"), QStringLiteral("test"), &err);
        const bool c = batch.commit(&err);
        check(a && b && c && readAll(target) == "small", QStringLiteral("a path staged twice in one batch holds the later file"), err);
    }
    // a missing source is refused and changes nothing
    {
        QString err;
        savebatch::Batch batch(folder, folder + QStringLiteral("/settings/journal.json"));
        const bool ok = batch.stageFile(folder + QStringLiteral("/none.bin"), tmp + QStringLiteral("/not-there.bin"), QStringLiteral("x"),
                                        QStringLiteral("test"), &err);
        batch.drop();
        check(!ok && !QFileInfo::exists(folder + QStringLiteral("/none.bin")), QStringLiteral("a source that is not there is not staged"), err);
    }
}

// ---- S-F06
static void testReadOnlyEditors(const QString &tmp)
{
    QString err;
    QString file, docId;
    {
        auto p = Project::create(tmp + QStringLiteral("/ro"), QStringLiteral("Shared"), &err);
        check(bool(p), QStringLiteral("the project is made"), err);
        if (!p)
            return;
        BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("One"));
        docId = a->id;
        p->docs()->text(a->id)->setPlainText(QStringLiteral("Words."));
        p->save(&err);
        file = p->indexPath();
    }
    collab::Follower follower;
    follower.setReadOnly(true, QStringLiteral("Live Sync is turned off on this device"));
    auto p = Project::open(file, &err, &follower);
    check(bool(p), QStringLiteral("the project opens as a follower"), err);
    if (!p)
        return;
    BinderItem *item = p->item(docId);
    TextEditor ed;
    ed.setProjectDocument(p.get(), item, p->docs()->text(docId));
    check(ed.isReadOnly(), QStringLiteral("a read-only follower: the editor takes no keys"));
    TextEditor notes;
    notes.setProjectDocument(p.get(), item, p->docs()->notes(docId), true);
    check(notes.isReadOnly(), QStringLiteral("... nor the notes' editor"));
    follower.setReadOnly(false);
    TextEditor::refreshLiveReadOnly(p.get());
    check(!ed.isReadOnly() && !notes.isReadOnly(), QStringLiteral("when the follower may write, both take keys again"));
    follower.setReadOnly(true, QStringLiteral("Reader"));
    TextEditor::refreshLiveReadOnly(p.get());
    check(ed.isReadOnly() && notes.isReadOnly(), QStringLiteral("... and read-only again when the role says so"));
    ed.setProjectDocument(p.get(), item, p->docs()->text(docId));
    check(ed.isReadOnly(), QStringLiteral("the document shown again stays read-only"));
    // S-F01: a state that passes (not connected, being brought up to date) keeps the editors open for keys: what is typed there is
    // kept as a draft (read-only editors lost the keys typed in a moment of reconnecting)
    follower.setReadOnly(true, QStringLiteral("this device is not connected to the host"), false);
    TextEditor::refreshLiveReadOnly(p.get());
    check(follower.isReadOnly() && !follower.isFixedReadOnly() && !p->liveReadOnly(), QStringLiteral("a passing read-only state is not a fixed one"));
    check(!ed.isReadOnly() && !notes.isReadOnly(), QStringLiteral("... the editors keep taking keys"));
    follower.setReadOnly(true, QStringLiteral("this device has read-only access to the project"));
    TextEditor::refreshLiveReadOnly(p.get());
    check(follower.isFixedReadOnly() && ed.isReadOnly() && notes.isReadOnly(), QStringLiteral("... and a fixed one (the Reader role) closes them again"));
    follower.setReadOnly(true, QStringLiteral("connection lost"), false);
    TextEditor::refreshLiveReadOnly(p.get());
    check(!ed.isReadOnly(), QStringLiteral("... and they open again when only a passing state is left"));
}

// ---- S-F06's follow-up: the inspector's fields, the corkboard's cards and the outliner's columns
static void testReadOnlySurfaces(const QString &tmp)
{
    QString err;
    QString file, docId;
    {
        auto p = Project::create(tmp + QStringLiteral("/ro2"), QStringLiteral("Shared"), &err);
        if (!p) {
            check(false, QStringLiteral("the second project is made"), err);
            return;
        }
        BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("One"));
        a->synopsis = QStringLiteral("A line.");
        docId = a->id;
        p->docs()->text(a->id)->setPlainText(QStringLiteral("Words."));
        p->save(&err);
        file = p->indexPath();
    }
    collab::Follower follower;
    follower.setReadOnly(true, QStringLiteral("Live Sync is turned off on this device"));
    auto p = Project::open(file, &err, &follower);
    check(bool(p), QStringLiteral("the project opens as a follower (second)"), err);
    if (!p)
        return;
    BinderItem *item = p->item(docId);
    check(p->liveReadOnly(), QStringLiteral("Project::liveReadOnly follows the follower"));

    // the inspector
    Inspector insp;
    insp.setProject(p.get());
    insp.setItem(item);
    auto *title = insp.findChild<QLineEdit *>(QStringLiteral("cardTitle"));
    auto *syn = insp.findChild<QPlainTextEdit *>(QStringLiteral("synopsisEdit"));
    check(title && syn && title->isReadOnly() && syn->isReadOnly(), QStringLiteral("the inspector's title and synopsis take no input"));
    auto *notes = insp.findChild<TextEditor *>(QStringLiteral("documentNotes"));
    check(notes && notes->isReadOnly(), QStringLiteral("... nor does the document notes' editor of the inspector"));
    follower.setReadOnly(false);
    insp.refreshLiveReadOnly();
    TextEditor::refreshLiveReadOnly(p.get());
    check(title && syn && notes && !title->isReadOnly() && !syn->isReadOnly() && !notes->isReadOnly(),
          QStringLiteral("the inspector's fields take input again when the follower may write"));
    follower.setReadOnly(true, QStringLiteral("Reader"));
    insp.refreshLiveReadOnly();
    check(title && syn && title->isReadOnly() && syn->isReadOnly(), QStringLiteral("... and none again when the role says so"));

    // the outliner: no editor opens in an editable column
    Outliner ol;
    ol.resize(900, 400);
    ol.setProject(p.get());
    ol.setContent({}, {item});
    ol.show();
    qApp->processEvents();
    const QModelIndex idxTitle = ol.model()->index(0, BinderModel::ColTitle);
    const QModelIndex idxLabel = ol.model()->index(0, BinderModel::ColLabel);
    check(idxTitle.isValid() && !(ol.model()->flags(idxTitle) & Qt::ItemIsEditable) && !(ol.model()->flags(idxLabel) & Qt::ItemIsEditable),
          QStringLiteral("the outliner's title and label columns are not editable"));
    ol.edit(idxTitle);
    check(ol.indexWidget(idxTitle) == nullptr, QStringLiteral("... and an edit asked for opens no editor"));
    follower.setReadOnly(false);
    check((ol.model()->flags(idxTitle) & Qt::ItemIsEditable) && (ol.model()->flags(idxLabel) & Qt::ItemIsEditable),
          QStringLiteral("the columns are editable again when the follower may write"));
    ol.edit(idxTitle);
    check(ol.indexWidget(idxTitle) != nullptr, QStringLiteral("... and the editor opens"));
    follower.setReadOnly(true, QStringLiteral("Reader"));
    ol.refreshLiveReadOnly();
    qApp->processEvents();
    check(ol.indexWidget(idxTitle) == nullptr, QStringLiteral("an edit open when the role changes ends without a write"));
    ol.hide();

    // the corkboard: a card's title and synopsis do not open for editing
    Corkboard cork;
    cork.resize(800, 500);
    cork.setProject(p.get());
    cork.setContent({}, {item});
    cork.show();
    qApp->processEvents();
    auto editorsOpen = [&] {
        int n = 0;
        for (QLineEdit *e : cork.viewport()->findChildren<QLineEdit *>())
            n += e->isVisible();
        for (QPlainTextEdit *e : cork.viewport()->findChildren<QPlainTextEdit *>())
            n += e->isVisible();
        return n;
    };
    cork.editTitleOf(item);
    check(editorsOpen() == 0, QStringLiteral("a read-only follower: a corkboard card opens no title editor"));
    follower.setReadOnly(false);
    cork.editTitleOf(item);
    check(editorsOpen() == 1, QStringLiteral("... and it opens when the follower may write"));
    follower.setReadOnly(true, QStringLiteral("Reader"));
    cork.refreshLiveReadOnly();
    check(editorsOpen() == 0, QStringLiteral("a card edit open when the role changes ends"));
    check(item->title == QStringLiteral("One"), QStringLiteral("... and the title is as it was"));
}

// ---- AU-26
static void testWallet(const QString &tmp)
{
    if (!crypto::Wallet::available()) {
        std::printf("SKIP  [crypto] this build has no wallet\n");
        return;
    }
    using crypto::Wallet;
    const QString file = tmp + QStringLiteral("/wallet/wallet.qbw");
    {
        Wallet w(file);
        check(w.create(QStringLiteral("correct horse"), nullptr) == Wallet::Result::Ok, QStringLiteral("the wallet is made"));
        check(w.write(QStringLiteral("a"), "first secret") == Wallet::Result::Ok && w.write(QStringLiteral("b"), "second secret") == Wallet::Result::Ok,
              QStringLiteral("two entries are written"));
        check(w.write(QStringLiteral("a"), "changed secret") == Wallet::Result::Ok, QStringLiteral("an entry is replaced"));
        QByteArray out;
        check(w.read(QStringLiteral("a"), &out) == Wallet::Result::Ok && out == "changed secret", QStringLiteral("... the new value reads"));
        check(w.read(QStringLiteral("b"), &out) == Wallet::Result::Ok && out == "second secret", QStringLiteral("... the other entry is as it was"));
        check(w.remove(QStringLiteral("b")) == Wallet::Result::Ok && w.read(QStringLiteral("b"), &out) == Wallet::Result::NotFound,
              QStringLiteral("an entry is removed"));
        check(w.read(QStringLiteral("a"), &out) == Wallet::Result::Ok && out == "changed secret", QStringLiteral("... the rest is still there"));
        check(w.write(QStringLiteral("c"), "x") == Wallet::Result::Ok && w.entries().size() == 2, QStringLiteral("a new entry after a removal"));
    }
    {
        Wallet w(file);
        QByteArray out;
        check(w.unlock(QStringLiteral("correct horse"), nullptr) == Wallet::Result::Ok && w.read(QStringLiteral("a"), &out) == Wallet::Result::Ok &&
                  out == "changed secret" && w.read(QStringLiteral("b"), &out) == Wallet::Result::NotFound,
              QStringLiteral("the file keeps what the memory showed"));
        check(w.changePassphrase(QStringLiteral("correct horse"), QStringLiteral("battery staple"), nullptr) == Wallet::Result::Ok,
              QStringLiteral("the master passphrase is changed"));
    }
    {
        Wallet w(file);
        QByteArray out;
        check(w.unlock(QStringLiteral("battery staple"), nullptr) == Wallet::Result::Ok && w.read(QStringLiteral("a"), &out) == Wallet::Result::Ok &&
                  out == "changed secret",
              QStringLiteral("the new passphrase opens it, the entries are kept"));
    }
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    testStageFile(tmp.path());
    testReadOnlyEditors(tmp.path());
    testReadOnlySurfaces(tmp.path());
    testWallet(tmp.path());
    std::printf("%d pass\n%d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
