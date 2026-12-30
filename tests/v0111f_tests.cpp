// 0.111.0, the fonts of a project: the font files that travel with a shared project (fonts/<checksum>.<ending>), which fonts are sent,
// the question with the note on their licenses, and that a font which is not installed never changes what is saved. Checks: the frame
// of a font file (also damaged ones, thousands of them), its class, which fonts a project's files name; a missing font in the texts,
// notes, styles, the script format, the mind map and in every window that shows a font; the fonts in the folder made known when the
// project opens, sealed in an encrypted one, and packed into the backup; two devices with real services: the question once, sending,
// arriving, removing, a font that may not be passed on, a reader, a damaged file, and two devices that add the same font.
//
//   xvfb-run -a ./qb_v0111f_tests /tmp/shots      (QB_V0111F_PART=file|use|keep|box|open|sync|protocol|crypt: one part only)
// Exit code = number of failed checks. The fonts of the checks are made while they run, from the DejaVu fonts of the system and the
// Source Serif 4 of tests/fonts, under names of their own.
#include "core/Backup.h"
#include "core/BackupFonts.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/FontFile.h"
#include "core/FontUse.h"
#include "core/MindMap.h"
#include "core/PrintSettings.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/Zip.h"
#include "core/collab/ClientSession.h"
#include "core/collab/Gate.h"
#include "core/collab/HostSession.h"
#include "core/collab/Manifest.h"
#include "core/collab/PathClass.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/Clock.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/net/PeerStore.h"
#include "core/collab/proto/Messages.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"
#include "text/DirectFormat.h"
#include "text/DisplayFormat.h"
#include "text/FontFaces.h"
#include "text/MarkdownIO.h"
#include "text/ProjectFontFiles.h"
#include "text/RtfIO.h"
#include "text/Script.h"
#include "text/Styles.h"
#include "ui/AppSettings.h"
#include "ui/CompileDialog.h"
#include "ui/EditorPane.h"
#include "ui/FontBox.h"
#include "ui/FormatDialogs.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/LiveSyncTab.h"
#include "ui/LiveSyncUi.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/PrintDialogs.h"
#include "ui/ProjectFonts.h"
#include "ui/ProjectFontsDialog.h"
#include "ui/ProjectSettingsDialog.h"
#include "ui/ScriptDialogs.h"
#include "ui/TextEditor.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSet>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QTranslator>
#include <QTreeWidget>

#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static int total = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    ++total;
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(3000)));
    }
    std::fflush(stdout);
}

static bool waitFor(const std::function<bool()> &cond, int ms = 8000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (cond())
            return true;
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    return cond();
}
static void settle(int ms = 150)
{
    waitFor([] { return false; }, ms);
}
static void shot(QWidget *w, const QString &name)
{
    settle(250);
    w->grab().save(outDir + QLatin1Char('/') + name + QLatin1String(".png"));
}

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static bool put(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QStringList namesIn(const QString &folder) { return QDir(folder).entryList(QDir::Files, QDir::Name); }

// ---------------------------------------------------------------- the fonts of the checks

static quint32 be32(const QByteArray &b, qsizetype at)
{
    return (quint32(uchar(b[at])) << 24) | (quint32(uchar(b[at + 1])) << 16) | (quint32(uchar(b[at + 2])) << 8) | uchar(b[at + 3]);
}
static qsizetype tableAt(const QByteArray &b, const char *tag)
{
    const int n = (uchar(b[4]) << 8) | uchar(b[5]);
    for (int i = 0; i < n; ++i)
        if (b.mid(12 + 16 * i, 4) == tag)
            return be32(b, 12 + 16 * i + 8);
    return -1;
}
// a font file under another name of the same length (Windows' and the Mac's strings of its name table)
static QByteArray renamed(QByteArray b, const QString &from, const QString &to, int fsType = -1)
{
    auto wide = [](const QString &s) {
        QByteArray w;
        for (const QChar c : s) {
            w += char(c.unicode() >> 8);
            w += char(c.unicode() & 0xff);
        }
        return w;
    };
    b.replace(wide(from), wide(to));
    b.replace(from.toLatin1(), to.toLatin1());
    if (fsType >= 0) {
        const qsizetype os2 = tableAt(b, "OS/2");
        b[os2 + 8] = char(fsType >> 8);
        b[os2 + 9] = char(fsType & 0xff);
    }
    return b;
}
static const QString kMono = QStringLiteral("DejaVu Sans Mono"); // (16 letters, like the names below)
static QByteArray monoFile(bool bold = false)
{
    static QHash<bool, QByteArray> kept;
    const QString file = bold ? QStringLiteral("DejaVuSansMono-Bold.ttf") : QStringLiteral("DejaVuSansMono.ttf");
    // (Windows 0.111.0: Windows tells the name of a font's file in capital letters)
    if (!kept.contains(bold))
        for (const fontfaces::FamilyFile &f : fontfaces::filesOf(kMono))
            if (QFileInfo(f.path).fileName().compare(file, Qt::CaseInsensitive) == 0)
                kept.insert(bold, readAll(f.path));
#ifdef Q_OS_WIN
    // (what is asked of the system has checks of its own, testSystem; the others go on with the file itself)
    if (!kept.contains(bold))
        kept.insert(bold, readAll(qEnvironmentVariable("WINDIR") + QStringLiteral("/Fonts/") + file));
#endif
    return kept.value(bold);
}
static QByteArray fontNamed(const QString &name, bool bold = false, int fsType = -1) { return renamed(monoFile(bold), kMono, name, fsType); }

static double widthIn(const QString &family)
{
    QFont f(family);
    f.setPointSizeF(12);
    return QFontMetricsF(f).horizontalAdvance(QStringLiteral("iiiiiiiiii"));
}

// ---------------------------------------------------------------- 1. the file

static void testFile()
{
    std::printf("== a font file\n");
    using fontfile::inspect;
    using fontfile::nameFor;
    using fontfile::Info;
    using fontfile::kMaxBytes;
    const QByteArray good = fontNamed(QStringLiteral("Harbor Test File"));
    check(good.size() > 100000 && tableAt(good, "OS/2") > 0, QStringLiteral("(the font of the checks could be made)"), QString::number(good.size()));
    Info info;
    const QString name = nameFor(good, &info);
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(good, QCryptographicHash::Sha256).toHex().left(32));
    check(name == hash + QLatin1String(".ttf") && info.ok && info.provides(QStringLiteral("harbor test file")) && info.faces.size() == 1
              && !info.restricted(),
          QStringLiteral("its name in a project is its checksum, and its family is read from it"), name + QLatin1Char(' ') + info.families().join(','));
    QString why;
    check(fontfile::check(name, good, &why), QStringLiteral("the file passes the check of the receiver"), why);
    QByteArray changed = good;
    changed[good.size() / 2] = char(changed[good.size() / 2] ^ 1);
    check(!fontfile::check(name, changed, &why) && why.contains(QLatin1String("does not fit")), QStringLiteral("one changed bit and it does not"), why);
    check(!fontfile::check(hash + QLatin1String(".otf"), good, &why) && !fontfile::check(QStringLiteral("font.ttf"), good, &why)
                && !fontfile::check(hash.toUpper() + QLatin1String(".ttf"), good, &why),
            QStringLiteral("nor under another ending or another kind of name"));
    // what is no font at all, under the right checksum
    auto refused = [](const QByteArray &b) {
        const QString n = QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex().left(32)) + QLatin1String(".ttf");
        return !fontfile::check(n, b) && nameFor(b).isEmpty();
    };
    QByteArray outside = good;
    outside[12 + 8] = char(0x7f); // the first table lies far behind the end
    check(refused(QByteArray()) && refused("wOF2") && refused(QByteArray("ttcf\0\1\0\0\xff\xff\xff\xff", 12)) && refused(good.left(400)) && refused(outside)
                && refused(QByteArray(2000, '\0')) && refused("%!PS-AdobeFont-1.0: Old") && refused(QByteArray(int(kMaxBytes) + 1, 'x')),
            QStringLiteral("nothing, a web font, a wild collection, a cut-off font, a table outside, zeros, a Type 1 font and one over 64 MiB are refused"));
    QByteArray locked = fontNamed(QStringLiteral("Harbor Test File"), false, 0x0002);
    nameFor(locked, &info);
    const bool two = info.ok && info.restricted();
    nameFor(fontNamed(QStringLiteral("Harbor Test File"), false, 0x0008), &info);
    check(two && info.ok && !info.restricted(), QStringLiteral("a font whose license mark forbids passing it on is told from one that may be edited"));
    // damaged on the way, in every place: never a crash, never a read outside (the same reader runs on the host)
    QRandomGenerator rnd(111);
    int sound = 0;
    const QByteArray head = good.left(60000);
    for (int i = 0; i < 6000; ++i) {
        QByteArray b = i % 3 == 0 ? head.left(rnd.bounded(60000)) : head;
        for (int k = rnd.bounded(1, 12); k > 0 && !b.isEmpty(); --k)
            b[rnd.bounded(qMin<qsizetype>(b.size(), i % 2 ? 700 : 60000))] = char(rnd.bounded(256));
        sound += inspect(b).ok;
    }
    check(true, QStringLiteral("6000 damaged files are read without a crash (%1 still have a sound frame)").arg(sound));

    std::printf("== its place in a project\n");
    const PathInfo pi = classify(QStringLiteral("fonts/") + name);
    check(pi.kind == PathKind::Font && pi.resource == QLatin1String("font:") + hash && pi.replicated() && pi.capturable() && !pi.hostOnly(),
            QStringLiteral("fonts/<checksum>.ttf goes to the other devices, and a device may add it"), pi.resource);
    int refusedPaths = 0;
    const QStringList bad{QStringLiteral("fonts/arial.ttf"), QStringLiteral("fonts/") + hash.toUpper() + QStringLiteral(".ttf"), QStringLiteral("fonts/") + hash + QStringLiteral(".exe"),
                          QStringLiteral("fonts/") + hash + QStringLiteral(".woff2"), QStringLiteral("fonts/a/") + name, QStringLiteral("fonts/") + hash.left(31) + QStringLiteral(".ttf"),
                          QStringLiteral("fonts")};
    for (const QString &p : bad)
        refusedPaths += !classify(p).replicated();
    check(refusedPaths == bad.size(), QStringLiteral("anything else in that folder does not"), QString::number(refusedPaths));
}

// ---------------------------------------------------------------- 2. which fonts the files name

static QString shortList(QStringList l)
{
    l.sort(Qt::CaseInsensitive);
    return l.join(QLatin1Char('|'));
}

static void insertIn(QTextDocument *doc, const QString &text, const QString &family, bool newBlock = false)
{
    QTextCursor c(doc);
    c.movePosition(QTextCursor::End);
    if (newBlock)
        c.insertBlock();
    QTextCharFormat cf;
    if (!family.isEmpty())
        cf.setFontFamilies({family});
    c.insertText(text, cf);
}

static void testUse(const QString &tmp)
{
    std::printf("== which fonts a project names\n");
    using fontuse::familiesIn;
    check(shortList(familiesIn(QStringLiteral("content/1/text.md"), "A <span style=\"font-family:'Harbor Hand'; font-size:14pt\">b</span> and `font-family` and "
                                                                    "<span class=\"X\" style=\"font-family:'Quay &amp; Sons'\">c</span>"))
              == QLatin1String("Harbor Hand|Quay & Sons"),
          QStringLiteral("a Markdown text: the fonts of its spans"));
    const QByteArray rtf = "{\\rtf1\\ansi\\uc1\\deff0{\\fonttbl{\\f0\\fnil Body Serif;}{\\f1\\fnil Listed Only;}{\\f2\\fnil{\\*\\panose 0202}Used {\\*\\falt Other}Face;}{\\f3 \\u196?rger Sans;}}"
                           "{\\stylesheet{\\s1\\f1 Heading;}}{\\*\\qbformat 1}\\pard\\f0 Text {\\f2 more\\f3  and}{\\pict\\pngblip\\f1 00ff}\\f1\\par}";
    check(shortList(familiesIn(QStringLiteral("content/1/notes.rtf"), rtf)) == QStringLiteral("Body Serif|Used Face|Ärger Sans"),
          QStringLiteral("an RTF text: the fonts its runs use, not the ones that are only listed"), shortList(familiesIn(QStringLiteral("content/1/notes.rtf"), rtf)));
    check(shortList(familiesIn(QStringLiteral("settings/look.json"), "{\"theme\":\"x\",\"fonts\":{\"binder\":\"Harbor Look|10|0|0\"},\"v\":1}")) == QLatin1String("Harbor Look")
              && shortList(familiesIn(QStringLiteral("objects/person/1.json"), "{\"a\":[{\"text\":\"<p style='font-family:Harbor Card, serif'>x</p>\"}]}")) == QLatin1String("Harbor Card")
              && familiesIn(QStringLiteral("content/1/picture.png"), "font-family:'No'").isEmpty(),
          QStringLiteral("the look, an object; never a picture"));

    for (const StorageFormat storage : {StorageFormat::Markdown, StorageFormat::Rtf}) {
        const bool md = storage == StorageFormat::Markdown;
        const QString kind = md ? QStringLiteral("Markdown") : QStringLiteral("RTF");
        QString err;
        auto p = Project::create(tmp + QStringLiteral("/use-") + kind, QStringLiteral("Use"), &err);
        if (!md)
            p->docs()->convertStorage(StorageFormat::Rtf, &err);
        p->formatting.fontFamily = QStringLiteral("Harbor Body");
        BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("One"));
        insertIn(p->docs()->text(a->id), QStringLiteral("Plain words. "), QString());
        insertIn(p->docs()->text(a->id), QStringLiteral("In a hand."), QStringLiteral("Harbor Hand"));
        insertIn(p->docs()->notes(a->id), QStringLiteral("A note."), QStringLiteral("Harbor Note"));
        script::Format sf = script::standard();
        sf.fontFamily = QStringLiteral("Harbor Script");
        p->formatting = script::withFormat(p->formatting, sf);
        StyleSheet sheet = styles::sheet(p->formatting);
        Style st;
        st.name = QStringLiteral("Letter");
        st.chars.family = QStringLiteral("Harbor Style");
        sheet.styles << st;
        p->formatting.styles = QSharedPointer<const StyleSheet>(new StyleSheet(sheet));
        p->notifyItemChanged(p->draft());
        check(p->save(&err), QStringLiteral("(%1: the project is saved)").arg(kind), err);
        fontuse::Scan scan(p->folderPath());
        scan.start();
        while (scan.next())
            ;
        QStringList got = scan.result().keys();
        for (const char *n : {"Harbor Body", "Harbor Hand", "Harbor Note", "Harbor Script", "Harbor Style"})
            check(got.contains(QLatin1String(n)), QStringLiteral("%1: %2 is found").arg(kind, QLatin1String(n)), shortList(got));
        const int read = scan.filesRead();
        scan.start();
        while (scan.next())
            ;
        check(read > 2 && scan.filesRead() == read, QStringLiteral("%1: files that did not change are not read again").arg(kind), QString::number(scan.filesRead()));
    }
}

// ---------------------------------------------------------------- 3. a missing font never changes what is saved

static const QString kMissing = QStringLiteral("Harbor Test Gone"); // on no computer

static QString familyAt(QTextDocument *doc, const QString &word)
{
    QTextCursor c(doc);
    c.setPosition(int(doc->toPlainText().indexOf(word)) + 1);
    return c.charFormat().fontFamilies().toStringList().value(0);
}

static TextEditor *editorFor(const QString &id)
{
    for (QWidget *wd : QApplication::allWidgets())
        if (auto *te = qobject_cast<TextEditor *>(wd))
            if (te->item() && te->item()->id == id && te->isVisible() && !te->isNotes())
                return te;
    return nullptr;
}

static FontBox *toolbarFont(MainWindow &w)
{
    for (FontBox *f : w.findChildren<FontBox *>())
        if (!f->window()->isModal() && f->maximumWidth() == 200)
            return f;
    return nullptr;
}

template <class D> static void withModal(int ms, const std::function<void(D *)> &fn)
{
    QTimer::singleShot(ms, qApp, [fn] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *d = qobject_cast<D *>(w))
                if (d->isVisible()) {
                    fn(d);
                    return;
                }
    });
}

static void testKeep(const QString &tmp)
{
    std::printf("== a font this device does not have\n");
    check(fontfaces::isMissing(kMissing) && !fontfaces::isMissing(kMono) && !fontfaces::isMissing(QStringLiteral("serif")) && !fontfaces::isMissing(QString())
              && !fontfaces::isMissing(QStringLiteral("DejaVuSansMono-Bold")) && fontfaces::isMissing(QStringLiteral("DejaVu Sans Harbor")),
          QStringLiteral("a font counts as missing when text in it is shown in another one; a kind of font and the name of a face do not"));
    MainWindow w;
    w.resize(1250, 800);
    w.show();
    for (const StorageFormat storage : {StorageFormat::Markdown, StorageFormat::Rtf}) {
        const bool md = storage == StorageFormat::Markdown;
        const QString kind = md ? QStringLiteral("Markdown") : QStringLiteral("RTF");
        QString err, folder, id, map;
        {
            auto p = Project::create(tmp + QStringLiteral("/keep-") + kind, QStringLiteral("Keep"), &err);
            if (!md)
                p->docs()->convertStorage(StorageFormat::Rtf, &err);
            p->formatting.fontFamily = QStringLiteral("Harbor Test Body");
            BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("One"));
            id = a->id;
            QTextDocument *doc = p->docs()->text(id);
            insertIn(doc, QStringLiteral("Plain words before. "), QString());
            insertIn(doc, QStringLiteral("lantern"), kMissing);
            insertIn(doc, QStringLiteral(" and plain words after."), QString());
            insertIn(doc, QStringLiteral("Ferry"), QStringLiteral("Größe Süd Sans"), true);
            insertIn(p->docs()->notes(id), QStringLiteral("anchor"), kMissing);
            StyleSheet sheet = styles::sheet(p->formatting);
            Style st;
            st.name = QStringLiteral("Überschrift Süd");
            st.chars.family = kMissing;
            sheet.styles << st;
            p->formatting.styles = QSharedPointer<const StyleSheet>(new StyleSheet(sheet));
            QTextCursor c(doc);
            c.movePosition(QTextCursor::End);
            c.insertBlock(display::blockFormatFor(p->formatting, st.name, QTextBlockFormat()));
            c.insertText(QStringLiteral("Styled line"));
            script::Format sf = script::standard();
            sf.fontFamily = kMissing;
            p->formatting = script::withFormat(p->formatting, sf);
            p->notifyItemChanged(p->draft());
            p->save(&err);
            folder = p->folderPath();
        }
        const QString file = Project::resolveProjectFile(folder);
        check(w.openProject(file) && w.project(), QStringLiteral("%1: a project whose texts name fonts that are not here opens").arg(kind));
        Project *p = w.project();
        if (!p)
            continue;
        w.findChildren<EditorPane *>().value(0)->showItems({p->item(id)});
        settle(300);
        TextEditor *ed = editorFor(id);
        check(ed != nullptr, QStringLiteral("(its text is shown)"));
        if (!ed)
            continue;
        FontBox *box = toolbarFont(w);
        auto cursorIn = [&](const QString &word, int into) {
            QTextCursor c = ed->textCursor();
            c.setPosition(int(ed->toPlainText().indexOf(word)) + into);
            ed->setTextCursor(c);
            settle(120);
        };
        cursorIn(QStringLiteral("lantern"), 3);
        check(box && box->family() == kMissing && box->isMissing() && box->currentText() == kMissing + QLatin1String(" (missing)")
                  && box->toolTip().contains(QLatin1String("not installed")),
              QStringLiteral("%1: the toolbar names the text's font, marked as missing, not the one that stands in").arg(kind),
              box ? box->currentText() + QLatin1String(" / ") + box->currentFont().family() : QStringLiteral("no box"));
        shot(&w, QStringLiteral("keep-toolbar-") + kind);
        ed->setFocus();
        QTest::keyClicks(ed, "xy");
        settle(100);
        check(ed->toPlainText().contains(QLatin1String("lanxytern")) && familyAt(ed->document(), QStringLiteral("xy")) == kMissing,
              QStringLiteral("%1: what is typed inside keeps the missing font").arg(kind), familyAt(ed->document(), QStringLiteral("xy")));
        cursorIn(QStringLiteral("before"), 6);
        check(box && box->family() == QLatin1String("Harbor Test Body") && box->isMissing(), QStringLiteral("%1: beside it the project's font shows").arg(kind),
              box ? box->currentText() : QString());
        QTest::keyClicks(ed, "z");
        settle(100);
        // the notes too
        insertIn(p->docs()->notes(id), QStringLiteral(" chain"), QString());
        check(p->save(&err), QStringLiteral("(saved)"), err);
        const QByteArray text = readAll(p->docs()->textPath(id)), notes = readAll(p->docs()->notesPath(id)), index = readAll(p->indexPath());
        check(text.contains("Harbor Test Gone") && notes.contains("Harbor Test Gone") && (md || text.contains("Harbor Test Body")),
              QStringLiteral("%1: the saved text and the saved notes name the missing font").arg(kind), QString::fromUtf8(text.left(1500)));
        check(!text.contains("DejaVu") && !text.contains("Liberation") && !text.contains("Noto"), QStringLiteral("%1: no other font's name came into the text").arg(kind),
              QString::fromUtf8(text.left(1500)));
        check(index.contains("font=\"Harbor Test Body\"") && index.count("Harbor Test Gone") >= 2, QStringLiteral("%1: the project's font, the style and the script format keep their fonts").arg(kind),
              QString::fromUtf8(index.mid(index.indexOf("<Formatting"), 400)));

        // the windows that show a font: OK without a change changes nothing
        const QString allText = QString::fromUtf8(text);
        withModal<ProjectSettingsDialog>(500, [&](ProjectSettingsDialog *d) {
            FontBox *fb = d->findChild<FontBox *>();
            check(fb && fb->family() == QLatin1String("Harbor Test Body") && fb->currentText().contains(QLatin1String("missing")),
                  QStringLiteral("%1: Project Settings show the project's own font").arg(kind), fb ? fb->currentText() : QString());
            if (md && fb) {
                for (QListWidget *l : d->findChildren<QListWidget *>())
                    for (int i = 0; i < l->count(); ++i)
                        if (l->item(i)->text().contains(QLatin1String("Formatting")))
                            l->setCurrentRow(i);
                d->grab().save(outDir + QStringLiteral("/keep-project-settings.png"));
            }
            d->findChild<QDialogButtonBox *>(QStringLiteral("projectSettingsButtons"))->button(QDialogButtonBox::Ok)->click();
        });
        QAction *settings = nullptr;
        for (QAction *a : w.findChildren<QAction *>())
            if (a->text().remove(QLatin1Char('&')).startsWith(QLatin1String("Project Settings")))
                settings = a;
        check(settings != nullptr, QStringLiteral("(the command Project Settings)"));
        if (settings)
            settings->trigger();
        settle(300);
        p = w.project();
        p->save(&err);
        check(p->formatting.fontFamily == QLatin1String("Harbor Test Body") && QString::fromUtf8(readAll(p->docs()->textPath(id))) == allText,
              QStringLiteral("%1: OK in Project Settings leaves the project's font and every text as they were").arg(kind), p->formatting.fontFamily);

        // closed and opened again: the same fonts
        check(w.closeProject() && w.openProject(file) && w.project(), QStringLiteral("(closed and opened again)"));
        p = w.project();
        QTextDocument *doc = p->docs()->text(id);
        check(familyAt(doc, QStringLiteral("lanxytern")) == kMissing && familyAt(p->docs()->notes(id), QStringLiteral("anchor")) == kMissing,
              QStringLiteral("%1: opened again, text and notes still have it").arg(kind), familyAt(doc, QStringLiteral("lanxytern")));
        check(familyAt(doc, QStringLiteral("Ferry")) == QStringLiteral("Größe Süd Sans"),
              QStringLiteral("%1: a font whose name has letters outside ASCII keeps its name").arg(kind), familyAt(doc, QStringLiteral("Ferry")));
        QString style;
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
            if (b.text() == QLatin1String("Styled line"))
                style = b.blockFormat().stringProperty(props::Style);
        check(style == QStringLiteral("Überschrift Süd"), QStringLiteral("%1: and so does a style").arg(kind), style);
        // the script format: its styles name its own font
        const StyleSheet scriptSheet = script::toStyleSheet(p->formatting.script->format);
        check(script::resolvedFontFamily(p->formatting.script->format) == kMissing && !scriptSheet.styles.isEmpty() && scriptSheet.styles.first().chars.family == kMissing,
              QStringLiteral("%1: the styles of a script name the format's font, not the typewriter font of this device").arg(kind),
              script::resolvedFontFamily(p->formatting.script->format));
        QFont sf(kMissing);
        check(QFontInfo(sf).fixedPitch(), QStringLiteral("%1: on the screen a typewriter font stands in for it").arg(kind), QFontInfo(sf).family());
        {
            ScriptSettingsDialog d(p->formatting.script->format, &w);
            FontBox *fb = d.findChild<FontBox *>(QStringLiteral("scriptFont"));
            check(fb && fb->family() == kMissing && d.format().fontFamily == kMissing, QStringLiteral("%1: the window of the script format shows and keeps it").arg(kind),
                  fb ? fb->family() : QString());
        }
        w.closeProject();
    }
}

static void testWindows(const QString &tmp)
{
    std::printf("== the windows that show a font\n");
    QWidget parent;
    Formatting f;
    // the window of the fonts
    {
        FontChoice c;
        c.spec.family = kMissing;
        c.spec.weight = 600;
        c.spec.size = 14;
        FontDialog d(c, f, QStringLiteral("lantern"), &parent);
        d.show();
        auto *list = d.findChild<QListWidget *>(QStringLiteral("fontFamilies"));
        check(list && list->currentItem() && list->currentItem()->text() == kMissing + QLatin1String(" (missing)"), QStringLiteral("Format > Font: the text's font is in the list and selected"),
              list && list->currentItem() ? list->currentItem()->text() : QString());
        check(d.changedMembers() == 0 && d.choice().spec.family == kMissing && d.choice().spec.weight == 600,
              QStringLiteral("Format > Font: OK without a change keeps its font and its weight"),
              d.choice().spec.family + QLatin1Char(' ') + QString::number(d.choice().spec.weight) + QLatin1Char(' ') + QString::number(d.changedMembers()));
        shot(&d, QStringLiteral("keep-font-window"));
    }
    // printing
    {
        PrintSettings s;
        s.editorFont = false;
        s.fontFamily = kMissing;
        s.cardFont = kMissing;
        s.outlinerFont = kMissing;
        PrintSettingsDialog d(s, &parent);
        const PrintSettings out = d.settings();
        check(out.fontFamily == kMissing && out.cardFont == kMissing && out.outlinerFont == kMissing, QStringLiteral("Print Settings: the three fonts stay"),
              out.fontFamily + QLatin1Char('|') + out.cardFont + QLatin1Char('|') + out.outlinerFont);
    }
    // the compile format
    {
        QString err;
        auto p = Project::create(tmp + QStringLiteral("/windows"), QStringLiteral("Windows"), &err);
        compile::Format cf;
        cf.fontFamily = kMissing;
        cf.headingFontFamily = kMissing;
        compile::StyleOverride o;
        o.style = QStringLiteral("Heading 1");
        o.mode = compile::StyleOverride::Restyle;
        o.fontFamily = kMissing;
        cf.styleOverrides << o;
        FormatEditorDialog d(cf, p.get(), &parent);
        d.show();
        settle(100);
        d.accept();
        const compile::Format out = d.format();
        check(out.fontFamily == kMissing && out.headingFontFamily == kMissing && out.styleOverrides.value(0).fontFamily == kMissing,
              QStringLiteral("the compile format: the fonts of the text, the headings and a style stay"),
              out.fontFamily + QLatin1Char('|') + out.headingFontFamily + QLatin1Char('|') + out.styleOverrides.value(0).fontFamily);
    }
    // the mind map
    {
        mindmap::Board b;
        b.settings.font = kMissing;
        mindmap::Note n;
        n.id = 1;
        n.text = QStringLiteral("Harbor");
        b.notes << n;
        QString err;
        mindmap::Board again;
        const bool ok = again.fromXml(b.toXml(), &err);
        check(ok && again.settings.font == kMissing && again.fontFamily() == kMissing, QStringLiteral("a mind map keeps its font"), again.settings.font + err);
    }
}

static void testBox()
{
    std::printf("== the list of fonts\n");
    FontBox box;
    box.show();
    QSignalSpy spy(&box, &FontBox::familyChanged);
    box.setFamily(kMono);
    check(box.family() == kMono && box.currentText() == kMono && !box.isMissing() && spy.isEmpty(), QStringLiteral("a font that is here shows by its name; setting it tells nothing"), box.currentText());
    box.setFamily(kMissing);
    check(box.family() == kMissing && box.isMissing() && spy.isEmpty(), QStringLiteral("a font that is not here stays what was set"), box.family());
    // Qt's own box: the reason for this one
    QFontComboBox plain;
    plain.setCurrentFont(QFont(kMissing));
    check(plain.currentFont().family() != kMissing || plain.currentText() != kMissing, QStringLiteral("(Qt's box names the font that stands in)"), plain.currentText());
    // picking the font that is shown in its place
    const QString standsIn = QFontInfo(QFont(kMissing)).family();
    const int i = box.findText(standsIn);
    box.setCurrentIndex(i);
    emit box.activated(i);
    check(i >= 0 && spy.size() == 1 && spy.value(0).value(0).toString() == standsIn && box.family() == standsIn && !box.isMissing(),
          QStringLiteral("picking the very font that stood in is a change, told once"), QString::number(spy.size()) + QLatin1Char(' ') + box.family());
    // a font is added while the box shows a missing one
    box.setFamily(kMissing);
    spy.clear();
    const int other = QFontDatabase::addApplicationFontFromData(fontNamed(QStringLiteral("Harbor Test Else")));
    settle(100);
    check(other >= 0 && box.family() == kMissing && box.isMissing() && spy.isEmpty() && box.currentText().startsWith(kMissing), QStringLiteral("another font arrives: the box stays with the text's"),
          box.currentText() + QLatin1Char(' ') + QString::number(spy.size()));
    box.setFamily(kMono);
    const int more = QFontDatabase::addApplicationFontFromData(fontNamed(QStringLiteral("Harbor Test More")));
    settle(100);
    check(more >= 0 && box.family() == kMono && box.currentText() == kMono && spy.isEmpty(), QStringLiteral("also with a font that is here"), box.currentText());
    box.setFamily(QStringLiteral("Harbor Test Late"));
    const bool before = box.isMissing();
    QFontDatabase::addApplicationFontFromData(fontNamed(QStringLiteral("Harbor Test Late")));
    settle(100);
    check(before && !box.isMissing() && box.currentText() == QLatin1String("Harbor Test Late") && spy.isEmpty() && box.toolTip().isEmpty(),
          QStringLiteral("the missing font arrives: the mark goes"), box.currentText() + QLatin1String(" / ") + box.toolTip());
    box.clearFamily();
    check(box.family().isEmpty() && box.currentText().isEmpty() && spy.isEmpty(), QStringLiteral("and it can show nothing"));
}

// ---------------------------------------------------------------- 4. the fonts in the folder of a project that is opened

static void testOpen(const QString &tmp)
{
    std::printf("== fonts that a project brings\n");
    const QString family = QStringLiteral("Harbor Test Open");
    QString err, folder, id;
    {
        auto p = Project::create(tmp + QStringLiteral("/open"), QStringLiteral("Open"), &err);
        BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("One"));
        id = a->id;
        insertIn(p->docs()->text(id), QStringLiteral("iiiiiiiiiiiiiiiiiiiiiiii"), family);
        insertIn(p->docs()->text(id), QStringLiteral("Optical"), QStringLiteral("Harborly Wharf 4 Variab Display"), true);
        p->save(&err);
        folder = p->folderPath();
    }
    const QByteArray font = fontNamed(family), bold = fontNamed(family, true);
    const QByteArray serif = renamed(readAll(QStringLiteral(QB_TEST_SOURCE_DIR "/fonts/source-serif-4/SourceSerif4Variable-Roman.ttf")),
                                     QStringLiteral("Source Serif 4 Variable"), QStringLiteral("Harborly Wharf 4 Variab"));
    const QString fonts = folder + QStringLiteral("/fonts/");
    put(fonts + fontfile::nameFor(font), font);
    put(fonts + fontfile::nameFor(bold), bold);
    put(fonts + fontfile::nameFor(serif), serif);
    put(fonts + fontfile::nameFor(monoFile()), monoFile());                  // a font the system has
    put(fonts + QString(32, QLatin1Char('a')) + QStringLiteral(".ttf"), font); // a content that is not what its name says
    put(fonts + QStringLiteral("readme.txt"), "x");
    const QStringList sound = QFontDatabase::families();
    check(fontfaces::isMissing(family) && !fontfile::nameFor(serif).isEmpty(), QStringLiteral("(the font is not here yet)"));
    const double alone = widthIn(family);
    MainWindow w;
    w.resize(1200, 750);
    w.show();
    check(w.openProject(Project::resolveProjectFile(folder)), QStringLiteral("the project opens"));
    Project *p = w.project();
    w.findChildren<EditorPane *>().value(0)->showItems({p->item(id)});
    settle(200);
    check(!fontfaces::isMissing(family) && projectfonts::cameWithProject(family) && qAbs(widthIn(family) - alone) > 5 && qAbs(widthIn(family) - widthIn(kMono)) < 0.01,
          QStringLiteral("its font is known to the program from the first moment, and text is shown in it"), QStringLiteral("%1 -> %2").arg(alone).arg(widthIn(family)));
    QFont b(family);
    b.setBold(true);
    check(QFontInfo(b).styleName().contains(QLatin1String("Bold")) && QFontDatabase::styles(family).size() == 2, QStringLiteral("with all its faces"), QFontDatabase::styles(family).join(','));
    const QString display = QStringLiteral("Harborly Wharf 4 Variab Display");
    QFont df(display);
    df.setBold(true);
    check(QFontDatabase::hasFamily(display) && projectfonts::cameWithProject(display) && QFontInfo(df).family() == display && QFontDatabase::styles(display).contains(QLatin1String("Bold"))
              && QFontInfo(df).weight() == QFont::Bold && QFontMetricsF(df).horizontalAdvance(QStringLiteral("Optical")) > QFontMetricsF(QFont(display)).horizontalAdvance(QStringLiteral("Optical")) + 1,
          QStringLiteral("a font with several designs is divided as an installed one is, and its designs have their faces"), QStringLiteral("%1 %2 %3 %4").arg(QFontInfo(df).family()).arg(QFontInfo(df).weight()).arg(QFontMetricsF(df).horizontalAdvance(QStringLiteral("Optical"))).arg(QFontMetricsF(QFont(display)).horizontalAdvance(QStringLiteral("Optical"))));
    check(!projectfonts::cameWithProject(kMono) && QDir::isAbsolutePath(fontfaces::filesOf(kMono).value(0).path), QStringLiteral("a font the system has stays the system's"));
    check(fontfaces::filesOf(family).size() == 2 && fontfaces::filesOf(family).first().memory, QStringLiteral("(the project's font is known as bytes, not as a file)"));
    int installed = 0;
    for (const QString &dir : {QDir::homePath() + QStringLiteral("/.local/share/fonts"), QDir::homePath() + QStringLiteral("/.fonts"),
                               qEnvironmentVariable("XDG_DATA_HOME") + QStringLiteral("/fonts")})
        installed += QDir(dir).exists();
    check(installed == 0, QStringLiteral("nothing is installed in the system"));
    ProjectFonts *pf = w.findChild<ProjectFonts *>();
    check(pf != nullptr, QStringLiteral("a project that brings fonts has the list, also when it is not shared"));
    auto *liveUi = w.findChild<livesync::LiveSyncUi *>();
    QAction *listCommand = liveUi && liveUi->menu() ? liveUi->menu()->findChild<QAction *>(QStringLiteral("lsProjectFonts")) : nullptr;
    if (listCommand)
        emit liveUi->menu()->aboutToShow();
    check(listCommand && listCommand->isEnabled(), QStringLiteral("... and its command, also for a project opened before the window was complete"));
    if (pf) {
        pf->readNow();
        check(waitFor([&] { return pf->read(); }), QStringLiteral("(its files are read)"));
        bool damaged = false, there = false;
        for (const ProjectFonts::Row &r : pf->rows()) {
            damaged = damaged || r.state == ProjectFonts::State::Damaged;
            there = there || (r.family == family && r.fromProject && r.files.size() == 2 && r.state == ProjectFonts::State::InProject);
        }
        check(damaged && there && !pf->question() && pf->waitingFiles() == 0, QStringLiteral("the list knows the font, the file that is not sound, and asks nothing here"));
        ProjectFontsDialog *d = livesync::showProjectFontsDialog(&w, pf);
        check(d && d->findChild<QTreeWidget *>(QStringLiteral("projectFontsTree"))->topLevelItemCount() == pf->rows().size(), QStringLiteral("the window shows it"));
        shot(d, QStringLiteral("fonts-window-not-shared"));
        d->close();
    }
    // the backup has the fonts: beside it since 0.114.0 (core/BackupFonts.h, suite v0114b)
    QString zip;
    const bool backed = backup::backupProject(p, tmp + QStringLiteral("/backups"), 5, &zip, &err, backup::Where::BackupFolder);
    int listed = 0;
    for (const backup::fonts::Font &f : backup::fonts::listOf(zip).fonts)
        listed += f.path.endsWith(QStringLiteral("/fonts/") + fontfile::nameFor(font)) && f.families.contains(family);
    check(backed && listed == 1 && backup::fonts::allThere(tmp + QStringLiteral("/backups"), backup::fonts::listOf(zip)), QStringLiteral("the backup of the project has its fonts beside it"), zip + err);
    w.closeProject();
    settle(100);
    check(!fontfaces::isMissing(family), QStringLiteral("(a font stays known until the program ends)"));
    Q_UNUSED(sound)
}

// ---------------------------------------------------------------- 5. two devices with their services

struct Dev {
    QString name, dir;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    QString deviceId() const { return id->deviceId(); }
    bool run()
    {
        Service::Config cfg;
        cfg.dir = dir;
        cfg.identity = id.get();
        cfg.deviceName = name;
        cfg.address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.discovery = false;
        cfg.localSocket = false;
        svc = std::make_unique<Service>(cfg);
        QString err;
        const bool ok = svc->start(&err);
        if (!ok)
            std::printf("      service %s: %s\n", qPrintable(name), qPrintable(err));
        return ok;
    }
};
static std::unique_ptr<Dev> makeDev(const QString &tmp, const QString &name)
{
    auto d = std::make_unique<Dev>();
    d->name = name;
    d->dir = tmp + QLatin1Char('/') + name;
    d->id = net::DeviceIdentity::createEphemeral(name);
    d->run();
    return d;
}
static bool pair(Dev &host, Dev &guest)
{
    QString ca, cb;
    QObject ctx;
    bool fh = false, fg = false, okh = false, okg = false;
    QObject::connect(host.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { ca = c; });
    QObject::connect(guest.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { cb = c; });
    QObject::connect(host.svc.get(), &Service::pairingFinished, &ctx, [&](bool ok, const QString &) { fh = true; okh = ok; });
    QObject::connect(guest.svc.get(), &Service::pairingFinished, &ctx, [&](bool ok, const QString &) { fg = true; okg = ok; });
    if (!host.svc->openPairing())
        return false;
    guest.svc->pairWith(QStringLiteral("127.0.0.1"), host.svc->port());
    if (!waitFor([&] { return !ca.isEmpty() && !cb.isEmpty(); }))
        return false;
    host.svc->confirmPairing(ca == cb);
    guest.svc->confirmPairing(ca == cb);
    waitFor([&] { return fh && fg; });
    return okh && okg;
}
// a window of a service without a window: a follower project and its client
struct Win {
    std::unique_ptr<ServiceClient> client;
    std::unique_ptr<Project> project;
    QStringList told;
    bool open(Service &svc, const QString &folder)
    {
        net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
        svc.attachWindow(pr.a);
        client = std::make_unique<ServiceClient>(pr.b);
        if (!client->attach(folder, false).ok)
            return false;
        QString err;
        project = Project::open(folder, &err, client->follower());
        if (!project)
            return false;
        ServiceClient *c = client.get();
        c->follower()->capture().setListener([c] { QMetaObject::invokeMethod(c, [c] { c->sendCaptured(); }, Qt::QueuedConnection); });
        QObject::connect(c, &ServiceClient::committed, c, [this](const QString &, qint64) { told << QStringLiteral("committed"); });
        QObject::connect(c, &ServiceClient::rejected, c, [this](const QString &, const QJsonArray &r) { told << QStringLiteral("rejected ") + QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact)); });
        QObject::connect(c, &ServiceClient::draftKept, c, [this](const QString &, const QString &r) { told << QStringLiteral("draft ") + r; });
        QObject::connect(c, &ServiceClient::problem, c, [this](const QString &, const QString &r) { told << QStringLiteral("problem ") + r; });
        return true;
    }
    void close()
    {
        project.reset();
        client.reset();
    }
};

static const ProjectFonts::Row *rowOf(const QList<ProjectFonts::Row> &rows, const QString &family)
{
    for (const ProjectFonts::Row &r : rows)
        if (r.family == family)
            return &r;
    return nullptr;
}

static void testSync(const QString &tmp)
{
    std::printf("== two devices\n");
    if (!net::DeviceIdentity::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: the checks of two devices are skipped)"));
        return;
    }
    const QString sent = QStringLiteral("Harbor Test Send"), arrives = QStringLiteral("Harbor Test Come"), locked = QStringLiteral("Harbor Test Lock"),
                  later = QStringLiteral("Harbor Test Next");
    // the fonts of the first device: files in a folder of its own, as installed ones
    const QString mine = tmp + QStringLiteral("/device-fonts/");
    put(mine + QStringLiteral("send.ttf"), fontNamed(sent));
    put(mine + QStringLiteral("send-bold.ttf"), fontNamed(sent, true));
    put(mine + QStringLiteral("lock.ttf"), fontNamed(locked, false, 0x0002));
    put(mine + QStringLiteral("next.ttf"), fontNamed(later));
    for (const char *f : {"send.ttf", "send-bold.ttf", "lock.ttf", "next.ttf"})
        QFontDatabase::addApplicationFont(mine + QLatin1String(f));

    auto H = makeDev(tmp, QStringLiteral("FontHost"));
    auto C = makeDev(tmp, QStringLiteral("FontGuest"));
    check(pair(*H, *C), QStringLiteral("(the devices are paired)"));
    QString err, folder, id, two;
    {
        auto p = Project::create(tmp + QStringLiteral("/hosted"), QStringLiteral("Harbor Book"), &err);
        BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("One"));
        BinderItem *b = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Two"));
        id = a->id;
        two = b->id;
        insertIn(p->docs()->text(id), QStringLiteral("A line in the first font. "), sent);
        insertIn(p->docs()->text(id), QStringLiteral("One in a font that must not travel. "), locked);
        insertIn(p->docs()->text(id), QStringLiteral("iiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiiii"), arrives, true);
        insertIn(p->docs()->text(two), QStringLiteral("Nothing special."), QString());
        p->save(&err);
        folder = p->folderPath();
    }
    const QString uuid = H->svc->shareProject(folder, &err);
    H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
    const QString replica = C->svc->joinProject(H->deviceId(), uuid, QStringLiteral("Harbor Book"), QStringLiteral("127.0.0.1"), H->svc->port(), &err);
    check(waitFor([&] { return C->svc->clientSession(uuid) && C->svc->clientSession(uuid)->state() == ClientSession::State::Ready; }, 25000), QStringLiteral("(the second device has its copy)"), err);

    ProjectFonts::delays() = ProjectFonts::Delays{300, 200, 200, 0, 50};
    livesync::ServiceControl control(H->svc.get());
    livesync::setLiveSyncControl(&control);
    const auto noControl = qScopeGuard([] { livesync::setLiveSyncControl(nullptr); });
    ui::setInProcessLiveSyncService(H->svc.get());
    MainWindow w;
    w.resize(1250, 800);
    w.show();
    check(w.openProject(folder) && w.project() && w.project()->isFollower(), QStringLiteral("the first device opens the shared project"));
    w.findChildren<EditorPane *>().value(0)->showItems({w.project()->item(id)});
    ProjectFonts *pf = w.findChild<ProjectFonts *>();
    check(pf != nullptr, QStringLiteral("(it has its fonts)"));
    if (!pf)
        return;
    QStringList notes;
    QObject::connect(pf, &ProjectFonts::note, pf, [&](const QString &t, int) { notes << t; });
    check(waitFor([&] { return pf->read(); }), QStringLiteral("which fonts it uses is read in the background"));
    if (auto *glue = w.findChild<LiveSyncGlue *>()) {
        ServiceClient *gc = glue->client();
        QObject::connect(gc, &ServiceClient::rejected, gc, [](const QString &, const QJsonArray &r) { std::printf("      rejected %s\n", QJsonDocument(r).toJson(QJsonDocument::Compact).constData()); });
        QObject::connect(gc, &ServiceClient::problem, gc, [](const QString &, const QString &r) { std::printf("      problem %s\n", qPrintable(r)); });
        QObject::connect(gc, &ServiceClient::draftKept, gc, [](const QString &, const QString &r) { std::printf("      draft %s\n", qPrintable(r)); });
    }
    auto *live = w.findChild<livesync::LiveSyncUi *>();
    auto *bars = live ? live->barsWidget() : nullptr;
    const QString question = bars ? bars->barText(QStringLiteral("barFonts")) : QString();
    check(pf->question() && question.contains(sent) && !question.contains(locked) && !question.contains(kMono) && question.contains(QLatin1String("2 files"))
              && question.contains(QLatin1String("You are responsible")) && question.contains(QLatin1String("all devices and people")),
          QStringLiteral("a bar asks before the first font goes: which one, where to, and who answers for the license"), question);
    check(notes.size() == 1 && notes.value(0).contains(arrives) && !notes.value(0).contains(sent), QStringLiteral("one line says which font is missing here"), notes.join('|'));
    settle(400);
    check(!QFileInfo::exists(folder + QStringLiteral("/fonts")), QStringLiteral("nothing is sent before the answer"));
    shot(&w, QStringLiteral("fonts-question"));

    // Do Not Send, then Send in the window
    QPushButton *no = bars ? bars->findChild<QPushButton *>(QStringLiteral("barFonts:Do Not Send")) : nullptr;
    check(no != nullptr, QStringLiteral("(the bar has its buttons)"));
    if (no)
        no->click();
    settle(300);
    check(pf->answer() == ProjectFonts::Answer::DoNotSend && bars->barText(QStringLiteral("barFonts")).isEmpty() && !QFileInfo::exists(folder + QStringLiteral("/fonts")),
          QStringLiteral("Do Not Send: the bar goes and nothing is sent"));
    pf->readNow();
    settle(500);
    check(!pf->question() && !QFileInfo::exists(folder + QStringLiteral("/fonts")), QStringLiteral("it is not asked again"));
    ProjectFontsDialog *d = livesync::showProjectFontsDialog(&w, pf);
    settle(300);
    auto *tree = d->findChild<QTreeWidget *>(QStringLiteral("projectFontsTree"));
    auto stateOf = [&](const QString &family) {
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->text(0) == family)
                return tree->topLevelItem(i)->text(1) + QLatin1Char('|') + tree->topLevelItem(i)->text(2);
        return QString();
    };
    check(stateOf(sent) == QLatin1String("Installed|Not sent") && stateOf(locked) == QLatin1String("Installed|Not sent: restricted license") && stateOf(arrives) == QLatin1String("Missing|No"),
          QStringLiteral("the window lists every font with its state"), stateOf(sent) + QLatin1String(" / ") + stateOf(locked) + QLatin1String(" / ") + stateOf(arrives));
    auto *send = d->findChild<QCheckBox *>(QStringLiteral("projectFontsSend"));
    check(send && send->isEnabled() && !send->isChecked() && d->findChild<QLabel *>(QStringLiteral("projectFontsLicense"))->text() == ProjectFonts::licenseText(),
          QStringLiteral("... the answer, which can be changed, and the note on the licenses"));
    shot(d, QStringLiteral("fonts-window"));
    if (send)
        send->click();
    const QString f1 = fontfile::nameFor(fontNamed(sent)), f2 = fontfile::nameFor(fontNamed(sent, true));
    check(waitFor([&] { return namesIn(replica + QStringLiteral("/fonts")).size() == 2; }, 15000), QStringLiteral("Send: all faces of the font reach the other device"),
          namesIn(folder + QStringLiteral("/fonts")).join(',') + QLatin1Char('|') + namesIn(replica + QStringLiteral("/fonts")).join(','));
    settle(600);
    QStringList both{f1, f2};
    both.sort();
    check(namesIn(replica + QStringLiteral("/fonts")) == both && namesIn(folder + QStringLiteral("/fonts")) == both && readAll(replica + QStringLiteral("/fonts/") + f1) == fontNamed(sent),
          QStringLiteral("the same files on both, and not the font that may not be passed on"), namesIn(replica + QStringLiteral("/fonts")).join(','));
    check(waitFor([&] { return stateOf(sent) == QLatin1String("Installed|Yes"); }, 4000), QStringLiteral("the list says so"), stateOf(sent));
    check(w.project()->docs()->hasDirty() == false && H->svc->hostSession(uuid)->locks().find(QStringLiteral("doc:") + id) == nullptr, QStringLiteral("no document became unsaved or was taken for it"));

    // a font that is used later goes along without a question
    notes.clear();
    {
        Win cw;
        check(cw.open(*C->svc, replica), QStringLiteral("(a window on the second device)"));
        cw.client->lock({QStringLiteral("doc:") + two});
        waitFor([&] { return cw.client->holds(QStringLiteral("doc:") + two); });
        insertIn(cw.project->docs()->text(two), QStringLiteral(" Later."), later);
        cw.project->save(&err);
        check(waitFor([&] { return namesIn(folder + QStringLiteral("/fonts")).contains(fontfile::nameFor(fontNamed(later))); }, 12000),
              QStringLiteral("a font used later, by the other device, is sent by the device that has it"), namesIn(folder + QStringLiteral("/fonts")).join(',') + cw.told.join('|'));

        // a font arrives while its text is open
        check(fontfaces::isMissing(arrives), QStringLiteral("(the third font is still missing here)"));
        TextEditor *ed = editorFor(id);
        auto heightOf = [&] {
            const QTextBlock b = ed->document()->lastBlock();
            return b.layout()->lineCount() > 0 ? b.layout()->lineAt(0).naturalTextWidth() : 0.0;
        };
        const double before = ed ? heightOf() : 0;
        shot(&w, QStringLiteral("fonts-before-arrival"));
        const QByteArray font = fontNamed(arrives);
        const QString name = fontfile::nameFor(font);
        cw.told.clear();
        safesave::writeFile(replica + QStringLiteral("/fonts/") + name, font);
        cw.client->follower()->capture().flush();
        check(waitFor([&] { return !fontfaces::isMissing(arrives); }, 12000), QStringLiteral("a font of the other device arrives and is known at once"), cw.told.join('|'));
        settle(300);
        check(ed && qAbs(heightOf() - before) > 20, QStringLiteral("the open text is laid out in it"), QStringLiteral("%1 -> %2").arg(before).arg(ed ? heightOf() : 0));
        check(!w.project()->docs()->hasDirty() && H->svc->hostSession(uuid)->locks().find(QStringLiteral("doc:") + id) == nullptr,
              QStringLiteral("without a change to the text"));
        check(!notes.filter(arrives).isEmpty() && notes.filter(QLatin1String("New fonts")).size() == 1, QStringLiteral("and one line says so"), notes.join('|'));
        shot(&w, QStringLiteral("fonts-after-arrival"));

        // the same font from two devices; a file that is no font; one under a wrong name
        cw.told.clear();
        safesave::writeFile(replica + QStringLiteral("/fonts/") + f1, fontNamed(sent));
        cw.client->follower()->capture().flush();
        waitFor([&] { return !cw.told.isEmpty(); }, 6000);
        check(cw.told.filter(QLatin1String("rejected")).isEmpty() && cw.told.filter(QLatin1String("draft")).isEmpty(), QStringLiteral("a font that is there already is no conflict"), cw.told.join('|'));
        cw.told.clear();
        QByteArray damaged = font;
        damaged[5000] = char(damaged[5000] ^ 0x20);
        safesave::writeFile(replica + QStringLiteral("/fonts/") + QString(32, QLatin1Char('b')) + QStringLiteral(".ttf"), damaged);
        cw.client->follower()->capture().flush();
        waitFor([&] { return !cw.told.isEmpty(); }, 6000);
        settle(200);
        check(!cw.told.filter(QLatin1String("no font for a project")).isEmpty() && !QFileInfo::exists(folder + QStringLiteral("/fonts/") + QString(32, QLatin1Char('b')) + QStringLiteral(".ttf")),
              QStringLiteral("the host refuses a file whose content does not fit its name"), cw.told.join('|'));
        cw.told.clear();
        const QByteArray program = "MZ this is no font";
        const QString pn = QString::fromLatin1(QCryptographicHash::hash(program, QCryptographicHash::Sha256).toHex().left(32)) + QStringLiteral(".ttf");
        safesave::writeFile(replica + QStringLiteral("/fonts/") + pn, program);
        cw.client->follower()->capture().flush();
        waitFor([&] { return !cw.told.isEmpty(); }, 6000);
        settle(200);
        check(!cw.told.filter(QLatin1String("rejected")).isEmpty() && !QFileInfo::exists(folder + QStringLiteral("/fonts/") + pn), QStringLiteral("and one that is no font"), cw.told.join('|'));
        check(C->svc->statusModel()->project(uuid).draftCount == 0, QStringLiteral("no recovery draft is made of a font"));

        // a reader can add nothing
        H->svc->setAccess(uuid, C->deviceId(), Role::Reader);
        waitFor([&] { return cw.client->readOnly(); }, 8000);
        cw.told.clear();
        const QByteArray rf = fontNamed(QStringLiteral("Harbor Test Read"));
        safesave::writeFile(replica + QStringLiteral("/fonts/") + fontfile::nameFor(rf), rf);
        cw.client->follower()->capture().flush();
        waitFor([&] { return !cw.told.isEmpty(); }, 3000);
        settle(300);
        check(cw.client->readOnly() && !QFileInfo::exists(folder + QStringLiteral("/fonts/") + fontfile::nameFor(rf)), QStringLiteral("a device that may only read adds no font"), cw.told.join('|'));
        cw.close();
        H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
        waitFor([&] { return C->svc->clientSession(uuid) && C->svc->clientSession(uuid)->state() == ClientSession::State::Ready
                             && C->svc->clientSession(uuid)->role() != QLatin1String("reader"); }, 20000);
    }

    // removing
    livesync::DialogHooks &hooks = livesync::dialogHooks();
    QString asked;
    hooks.confirm = [&](QWidget *, const QString &, const QString &text, const QString &) {
        asked = text;
        return true;
    };
    d = livesync::showProjectFontsDialog(&w, pf);
    tree = d->findChild<QTreeWidget *>(QStringLiteral("projectFontsTree"));
    waitFor([&] { return stateOf(sent) == QLatin1String("Installed|Yes"); }, 5000);
    auto select = [&](const QString &family) {
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->text(0) == family)
                tree->setCurrentItem(tree->topLevelItem(i));
    };
    select(sent);
    QPushButton *remove = d->findChild<QPushButton *>(QStringLiteral("projectFontRemove")), *again = d->findChild<QPushButton *>(QStringLiteral("projectFontAgain"));
    check(remove && remove->isEnabled() && again && !again->isEnabled(), QStringLiteral("a font of the project can be removed"));
    if (remove)
        remove->click();
    check(waitFor([&] { return !QFileInfo::exists(replica + QStringLiteral("/fonts/") + f1) && !QFileInfo::exists(replica + QStringLiteral("/fonts/") + f2); }, 12000) && asked.contains(sent),
          QStringLiteral("Remove takes its files from both devices"), namesIn(replica + QStringLiteral("/fonts")).join(',') + asked);
    check(waitFor([&] { return stateOf(sent) == QLatin1String("Installed|Removed"); }, 5000), QStringLiteral("the list says so"), stateOf(sent));
    pf->readNow();
    settle(1200);
    check(!QFileInfo::exists(folder + QStringLiteral("/fonts/") + f1) && readAll(replica + QStringLiteral("/settings/fonts.json")).contains(sent.toUtf8()),
          QStringLiteral("no device adds it again by itself (the list of removed fonts is shared)"));
    select(sent);
    shot(d, QStringLiteral("fonts-window-removed"));
    if (again && again->isEnabled())
        again->click();
    check(waitFor([&] { return QFileInfo::exists(replica + QStringLiteral("/fonts/") + f1) && QFileInfo::exists(replica + QStringLiteral("/fonts/") + f2); }, 12000),
          QStringLiteral("Allow Again: the device that has it sends it again"));
    hooks.confirm = nullptr;
    d->close();
    {
        QTranslator german;
        const bool loaded = german.load(QStringLiteral(":/translations/quillbinder_de.qm"));
        QCoreApplication::installTranslator(&german);
        ProjectFontsDialog g(pf, &w);
        g.setAttribute(Qt::WA_DeleteOnClose, false);
        g.show();
        settle(100);
        auto *t = g.findChild<QTreeWidget *>(QStringLiteral("projectFontsTree"));
        bool cut = false;
        for (int i = 0; i < t->topLevelItemCount(); ++i) {
            t->setCurrentItem(t->topLevelItem(i));
            for (int c = 0; c < 3; ++c)
                cut = cut || t->visualItemRect(t->topLevelItem(i)).width() < 1 || t->fontMetrics().horizontalAdvance(t->topLevelItem(i)->text(c)) > t->columnWidth(c);
        }
        check(loaded && g.windowTitle() == QStringLiteral("Schriften dieses Projekts") && ProjectFonts::licenseText().contains(QStringLiteral("dafür verantwortlich")) && !cut,
              QStringLiteral("in German too, and nothing is cut off"));
        shot(&g, QStringLiteral("fonts-window-german"));
        QCoreApplication::removeTranslator(&german);
    }
    const QByteArray text = readAll(folder + QStringLiteral("/content/") + id + QStringLiteral("/text.md"));
    check(text.contains(sent.toUtf8()) && text.contains(arrives.toUtf8()) && text.contains(locked.toUtf8()), QStringLiteral("through all of it the text names its three fonts"), QString::fromUtf8(text));

    // the menu of the Live Sync button
    QAction *command = live && live->menu() ? live->menu()->findChild<QAction *>(QStringLiteral("lsProjectFonts")) : nullptr;
    if (live && live->menu())
        emit live->menu()->aboutToShow();
    check(command && command->isEnabled(), QStringLiteral("the menu of the Live Sync button has the command while a shared project is open"));
    check(w.closeProject(), QStringLiteral("(closed)"));
    if (live && live->menu())
        emit live->menu()->aboutToShow();
    check(command && !command->isEnabled() && !w.findChild<ProjectFonts *>(), QStringLiteral("... and not without one"));

    ui::setInProcessLiveSyncService(nullptr);
}

// ---------------------------------------------------------------- 6. what travels between the devices

static void testProtocol(const QString &tmp)
{
    std::printf("== what travels between the devices\n");
    static const char *kUuid = "11111111-2222-3333-4444-555555555555";
    const QString folder = tmp + QStringLiteral("/proto/host");
    put(folder + QStringLiteral("/Test.qbx"), "<?xml version=\"1.0\"?>\n<QuillbinderProject version=\"1\" title=\"Test\"><Binder><Item id=\"docA\" type=\"text\" created=\"2026-01-01T00:00:00\" "
                                              "modified=\"2026-01-01T00:00:00\"><Title>A</Title></Item><Item id=\"TRASH\" type=\"Trash\"><Title>Trash</Title></Item></Binder></QuillbinderProject>\n");
    put(folder + QStringLiteral("/content/docA/text.md"), "Text\n");
    const QByteArray there = fontNamed(QStringLiteral("Harbor Test Prot"));
    const QString thereName = fontfile::nameFor(there);
    ManualClock clock;
    HostSession::Options o;
    o.folder = folder;
    o.uuid = QString::fromLatin1(kUuid);
    o.hostName = QStringLiteral("Host");
    o.clock = &clock;
    Manifest before;
    Manifest::scan(folder, QString(), {}, &before);
    put(folder + QStringLiteral("/fonts/") + thereName, there);
    Manifest with;
    Manifest::scan(folder, QString(), {}, &with);
    check(with.entries.size() == before.entries.size() + 1 && with.stateHash() == before.stateHash(), QStringLiteral("the state that devices compare when a host is chosen leaves the fonts out"));
    HostSession host(o);
    QString err;
    check(host.start(&err), QStringLiteral("(a host with a font)"), err);
    const QByteArray hostPin = QCryptographicHash::hash("host", QCryptographicHash::Sha256);
    struct Raw {
        net::MemLink *link = nullptr;
        QList<QJsonObject> got;
        QString all(const QString &type) const
        {
            QString s;
            for (const QJsonObject &m : got)
                if (m.value(QStringLiteral("t")).toString() == type)
                    s += QString::fromUtf8(QJsonDocument(m).toJson(QJsonDocument::Compact));
            return s;
        }
    };
    auto raw = [&](const QByteArray &name) {
        auto r = std::make_shared<Raw>();
        const QByteArray pin = QCryptographicHash::hash(name, QCryptographicHash::Sha256);
        host.setRole(net::MemLink::deviceIdOfPin(pin), Role::Editor);
        const net::MemLink::Pair pr = net::MemLink::createPair(hostPin, pin, &host);
        r->link = pr.b;
        Raw *p = r.get();
        QObject::connect(pr.b, &net::Link::frameReceived, pr.b, [p](const net::Frame &f) {
            bool ok = false;
            const QJsonObject m = f.object(&ok);
            if (ok)
                p->got << m;
        });
        host.addLink(pr.a);
        const QString u = QString::fromLatin1(kUuid);
        r->link->sendJson(proto::make(QStringLiteral("HELLO"), u, QJsonObject{{"protoMin", proto::kProtocol}, {"protoMax", proto::kProtocol}, {"name", QString::fromLatin1(name)}}));
        r->link->sendJson(proto::make(QStringLiteral("JOIN"), u, QJsonObject{{"epoch", 1}, {"seq", 0}}));
        r->link->sendJson(proto::make(QStringLiteral("MANIFEST_GET"), u));
        waitFor([p] { return !p->all(QStringLiteral("MANIFEST")).isEmpty(); }, 3000);
        return r;
    };
    auto now = raw("now");
    check(now->all(QStringLiteral("MANIFEST")).contains(QLatin1String("docA")) && now->all(QStringLiteral("MANIFEST")).contains(thereName),
          QStringLiteral("a device is told of the font in the project"));
    // a device of today adds one
    ClientSession::Config cfg;
    cfg.folder = tmp + QStringLiteral("/proto/new");
    cfg.uuid = QString::fromLatin1(kUuid);
    const QByteArray pin = QCryptographicHash::hash("new", QCryptographicHash::Sha256);
    cfg.deviceId = net::MemLink::deviceIdOfPin(pin);
    cfg.deviceName = QStringLiteral("New");
    cfg.clock = &clock;
    host.setRole(cfg.deviceId, Role::Editor);
    ClientSession client(cfg);
    client.open();
    int committed = 0;
    QObject::connect(&client, &ClientSession::committed, &client, [&](const QString &, qint64) { ++committed; });
    const net::MemLink::Pair pr = net::MemLink::createPair(hostPin, pin, &host);
    host.addLink(pr.a);
    client.attach(pr.b);
    check(waitFor([&] { return client.state() == ClientSession::State::Ready; }) && QFileInfo::exists(cfg.folder + QStringLiteral("/fonts/") + thereName),
          QStringLiteral("a new copy gets the fonts with the rest"));
    const QByteArray font = fontNamed(QStringLiteral("Harbor Test Prod"));
    const QString name = fontfile::nameFor(font);
    QHash<QString, QByteArray> blobs;
    auto fileUnit = [&blobs](const QString &path, const QByteArray &bytes, const QString &unit) {
        proto::Unit u;
        u.name = unit;
        proto::FileOp f;
        f.path = path;
        f.hash = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        f.size = bytes.size();
        u.files << f;
        blobs.insert(f.hash, bytes);
        return u;
    };
    client.submit({fileUnit(QStringLiteral("fonts/") + name, font, QStringLiteral("font:") + name.left(32))}, blobs);
    check(waitFor([&] { return committed == 1 && !now->all(QStringLiteral("COMMIT_EVENT")).isEmpty(); }, 6000)
              && now->all(QStringLiteral("COMMIT_EVENT")).contains(name) && QFileInfo::exists(folder + QStringLiteral("/fonts/") + name),
          QStringLiteral("a font is added; the other device is told of it"), QString::number(committed));
    now->link->close();
}

// ---------------------------------------------------------------- 7. an encrypted project

static void testCrypt(const QString &tmp)
{
    std::printf("== an encrypted project\n");
    if (!crypto::available() || !net::DeviceIdentity::available()) {
        check(true, QStringLiteral("(this build has no encryption: skipped)"));
        return;
    }
    crypto::KeyRing &ring = crypto::KeyRing::device();
    const QByteArray wp = "correct horse battery staple again", rp = "the recovery words are kept on paper";
    const QString writer = ring.createKey(QStringLiteral("Test Writer"), wp);
    const QString recovery = ring.createKey(QStringLiteral("Test Recovery"), rp);
    ring.removeKey(recovery, true);
    ring.unlock(writer, wp);
    ring.save(crypto::KeyRing::deviceDir());
    crypto::keyfolder::setRoles(crypto::keyfolder::Roles{writer, recovery});
    const QString family = QStringLiteral("Harbor Test Safe");
    const QString mine = tmp + QStringLiteral("/crypt-fonts/safe.ttf");
    QString err, folder;
    {
        auto p = Project::create(tmp + QStringLiteral("/crypt"), QStringLiteral("Safe"), &err);
        BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("One"));
        insertIn(p->docs()->text(a->id), QStringLiteral("iiii"), family);
        p->save(&err);
        folder = p->folderPath();
    }
    // a project that has a font already, and is encrypted then
    const QByteArray early = fontNamed(QStringLiteral("Harbor Test Early"));
    const QString earlyPath = folder + QStringLiteral("/fonts/") + fontfile::nameFor(early);
    put(earlyPath, early);
    check(crypto::encryptFolder(folder, crypto::Recipients{writer, recovery}, {}, &err), QStringLiteral("(a project is encrypted)"), err);
    {
        const vault::Scope scope(folder);
        QByteArray plain;
        check(vault::isSealedData(readAll(earlyPath).left(64)) && vault::readFile(earlyPath, &plain) && plain == early, QStringLiteral("... its fonts too"));
    }
    put(mine, fontNamed(family));
    const int fid = QFontDatabase::addApplicationFont(mine);
    auto H = makeDev(tmp, QStringLiteral("SafeHost"));
    const QString uuid = H->svc->shareProject(folder, &err);
    // (until the service has read it once, a window that opens it opens it a second time)
    check(waitFor([&] { return H->svc->clientSession(uuid) && H->svc->clientSession(uuid)->state() == ClientSession::State::Ready; }, 15000), QStringLiteral("(it is shared)"), err);
    ProjectFonts::delays() = ProjectFonts::Delays{100, 200, 200, 0, 50};
    const QString name = fontfile::nameFor(fontNamed(family));
    const QString path = folder + QStringLiteral("/fonts/") + name;
    ui::setInProcessLiveSyncService(H->svc.get());
    {
        MainWindow w;
        w.show();
        settle(100);
        check(w.openProject(Project::resolveProjectFile(folder)) && w.project()->isFollower(), QStringLiteral("(it is hosted and opened)"));
        QPointer<ProjectFonts> pf = w.findChild<ProjectFonts *>();
        check(pf && waitFor([&] { return pf && pf->question(); }) && pf->waiting() == QStringList{family}, QStringLiteral("which fonts it uses is read through the encryption"),
              pf ? QStringLiteral("%1 read %2 change %3 rows %4").arg(pf->waiting().join(',')).arg(pf->read()).arg(pf->canChange()).arg(pf->rows().size()) : QStringLiteral("no list"));
        if (pf)
            pf->setAnswer(ProjectFonts::Answer::Send);
        check(waitFor([&] { return QFileInfo::exists(path); }, 10000), QStringLiteral("its font goes into the project"));
        QByteArray plain;
        check(vault::isSealedData(readAll(path).left(64)) && vault::readFile(path, &plain) && plain == fontNamed(family), QStringLiteral("and lies there encrypted, as every file does"));
        w.closeProject();
        QFontDatabase::removeApplicationFont(fid); // (now it is a device without the font)
        settle(100);
        check(fontfaces::isMissing(family), QStringLiteral("(the font is gone)"));
        check(w.openProject(Project::resolveProjectFile(folder)) && !fontfaces::isMissing(family) && projectfonts::cameWithProject(family),
              QStringLiteral("a device without the font reads it from the encrypted project"));
        w.closeProject();
    }
    ui::setInProcessLiveSyncService(nullptr);
}

#ifdef Q_OS_WIN
// ---------------------------------------------------------------- 9. the files of Windows' own fonts

static void testSystem()
{
    std::printf("== the files behind the fonts of Windows\n");
    auto names = [](const QString &family) {
        QStringList l;
        for (const fontfaces::FamilyFile &f : fontfaces::filesOf(family))
            if (!f.memory && QFileInfo(f.path).isFile())
                l << QFileInfo(f.path).fileName().toLower();
        l.sort();
        return l;
    };
    const QStringList mono = names(kMono);
    check(mono.contains(QLatin1String("dejavusansmono.ttf")) && mono.contains(QLatin1String("dejavusansmono-bold.ttf")), QStringLiteral("a font that was installed gives its files"),
          mono.join(',') + QLatin1Char('|') + fontfaces::filesOf(kMono).value(0).path);
    const QStringList arial = names(QStringLiteral("Arial"));
    check(arial.contains(QLatin1String("arial.ttf")) && arial.contains(QLatin1String("arialbd.ttf")) && arial.contains(QLatin1String("ariali.ttf"))
              && arial.size() == QSet<QString>(arial.begin(), arial.end()).size(),
          QStringLiteral("a family of Windows gives the files of all its faces, each once"), arial.join(','));
    const QStringList ui = names(QStringLiteral("Segoe UI")), light = names(QStringLiteral("Segoe UI Light"));
    check(!light.isEmpty() && light == ui && ui.contains(QLatin1String("segoeui.ttf")) && ui.contains(QLatin1String("segoeuil.ttf")),
          QStringLiteral("a design that Windows lists as a family of its own gives the files of the whole font"), light.join(',') + QLatin1Char('|') + ui.join(','));
    check(names(QStringLiteral("  arial ")) == arial, QStringLiteral("large and small letters make no difference"));
    check(fontfaces::filesOf(kMissing).isEmpty() && fontfaces::filesOf(QString()).isEmpty(), QStringLiteral("a font that is not here has no files"));
    int none = 0;
    QStringList without;
    const QStringList all = QFontDatabase::families();
    for (const QString &f : all)
        if (fontfaces::filesOf(f).isEmpty()) {
            ++none;
            without << f;
        }
    // (Windows' old bitmap fonts, such as "Fixedsys", are in GDI's list only and cannot go with a project)
    check(all.size() > 20 && none * 5 < all.size(), QStringLiteral("nearly every font of the list has its files (%1 of %2)").arg(all.size() - none).arg(all.size()), without.join(','));
    std::printf("      without files: %s\n", qPrintable(without.join(QLatin1String(", "))));
}
#endif

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);   // (Windows 0.106.0: MSVC refuses a line buffer of size 0 and ends the program, 0xC0000409)
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_WELCOME", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QApplication app(argc, argv);
    fontfaces::install();
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::tempPath();
    QDir().mkpath(outDir);
    QTemporaryDir tmpDir;
    const QString tmp = tmpDir.path();
    const QString only = qEnvironmentVariable("QB_V0111F_PART");
    auto want = [&](const char *n) { return only.isEmpty() || only == QLatin1String(n); };
#ifdef Q_OS_WIN
    if (want("system"))
        testSystem();
#endif
    if (want("file"))
        testFile();
    if (want("use"))
        testUse(tmp);
    if (want("keep")) {
        testKeep(tmp);
        testWindows(tmp);
    }
    if (want("box"))
        testBox();
    // a list that is still there when the program ends: Qt empties its fonts then and tells it (Android: v018 crashed there). It is not
    // deleted, so without the test in FontBox::fontsChanged this suite ends with a signal
    auto *last = new QMainWindow;
    last->setCentralWidget(new FontBox(last));
    last->show();
    auto *under = new QMainWindow(last); // (the window that is active is another one)
    under->show();
    under->activateWindow();
    if (want("open"))
        testOpen(tmp);
    if (want("sync"))
        testSync(tmp);
    if (want("protocol"))
        testProtocol(tmp);
    if (want("crypt"))
        testCrypt(tmp);
    std::printf("\n%d check(s)\n%d failure(s)\n", total, failures);
    return failures > 100 ? 100 : failures;
}
