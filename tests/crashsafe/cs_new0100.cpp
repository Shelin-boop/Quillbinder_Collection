// The system test, 0.100.0: Read Aloud's own page in File > Options, its presets, the pronunciation dialog, the engine choice, the
// settings of 0.99.0, and the download window of the AI models, as a writer uses them (the menus, the buttons by mouse, the sliders by
// keys). The speech is the fake AI engine's (QB_AI_ENGINE_LIB, set by the runner's main for S-J and S-G ids); its sound output counts
// frames and plays nothing. The catalog of models is a file of the case (QB_AI_CATALOG).
//   S-J07  the page: own top point, sliders, emotion and expression, Same reading every time, presets added, changed, copied, hidden and
//          removed, the toolbar's drop-down lists the ticked ones, and the values reach the engine
//   S-J08  without the model: Play opens the page, the pronunciation dialog's Play is struck through and opens the download window;
//          then with the model: Play reads, Stop, the note while it waits for the next sentence
//   S-J09  the engine choice Automatic / Qwen3-TTS / Pocket TTS on the page and the controls a small voice hides
//   S-J10  the pronunciation dialog: a made-up word with its respelling, Play, the reading uses it, the list kept after closing and
//          opening the project and in a backup
//   S-J11  0.99.0's settings (Pocket TTS, another Qwen3-TTS size, a voice and a style) come over to the one model and a built-in preset
//   S-G05  the download window: All Models..., a model that does not fit, Download, Remove with its question, the files of removed models
//          (never the voice and style packs)
#include "cs.h"
#include "../engine_names.h"   // (Windows 0.100.0: the engines' file names per system)

#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/AiModelInfo.h"
#include "core/ModelMemory.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudPresets.h"
#include "core/Zip.h"
#include "ui/AiDownloads.h"
#include "ui/AiModelForm.h"
#include "ui/AiModelWindow.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/FooterStatus.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/PronunciationDialog.h"
#include "ui/PronunciationPage.h"
#include "ui/ReadAloudController.h"
#include "ui/ReadAloudPage.h"
#include "ui/TextEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLibrary>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QSlider>
#include <QTest>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>

#include <cmath>

namespace cs {

using namespace qb;
using namespace qb::readaloud;

namespace {

typedef void (*OutStats)(int *, long long *, int *, int *, int *, int *);
typedef void (*OutScale)(double);
typedef void (*LastSynth)(int *, double *, long long *, int *);
typedef long long (*LastVoice)(char *, int, char *, int);
OutStats g_stats = nullptr;
OutScale g_scale = nullptr;
LastSynth g_synth = nullptr;
LastVoice g_voice = nullptr;

void scale(double x)
{
    if (g_scale)
        g_scale(x);
}
long long written()
{
    long long v = 0;
    if (g_stats)
        g_stats(nullptr, &v, nullptr, nullptr, nullptr, nullptr);
    return v;
}

const QString kQwen = QStringLiteral("qwen3-tts-1.7b-q8");

QByteArray wav(int rate, int samples)
{
    QByteArray d;
    auto le = [&](quint32 v, int n) {
        for (int i = 0; i < n; ++i)
            d.append(char((v >> (8 * i)) & 0xff));
    };
    d += "RIFF";
    le(36 + samples * 2, 4);
    d += "WAVEfmt ";
    le(16, 4);
    le(1, 2);
    le(1, 2);
    le(rate, 4);
    le(rate * 2, 4);
    le(2, 2);
    le(16, 2);
    d += "data";
    le(samples * 2, 4);
    for (int i = 0; i < samples; ++i)
        le(quint16(qint16(3000 * ((i / 20) % 2 ? 1 : -1))), 2);
    return d;
}

QJsonObject ttsEntry(const QString &id, const QString &title, const QString &engine, int memoryMB, const QStringList &voices = {})
{
    QJsonArray vs;
    for (const QString &v : voices)
        vs << v;
    const bool small = engine == QLatin1String("pocket-tts");
    const QString a = small ? QStringLiteral("model.safetensors") : QStringLiteral("talker.gguf"), b = small ? QStringLiteral("voice-anna.safetensors") : QStringLiteral("tok.gguf");
    const QString sha(64, QLatin1Char('0'));   // (a full checksum: the model counts as published)
    return QJsonObject{{"id", id}, {"title", title}, {"kinds", QJsonArray{"tts"}}, {"engine", engine}, {"languages", QJsonArray{"en", "de"}}, {"voices", vs},
                       {"memoryMB", memoryMB}, {"sizeMB", 2}, {"model", a}, {"extra", b}, {"license", "Apache-2.0"},
                       {"files", QJsonArray{QJsonObject{{"name", a}, {"asset", id + "--a"}, {"size", 2000}, {"sha256", sha}},
                                            QJsonObject{{"name", b}, {"asset", id + "--b"}, {"size", 500}, {"sha256", sha}}}}};
}

void writeCatalog(const QJsonArray &models)
{
    const QString file = qEnvironmentVariable("QB_AI_CATALOG");
    QDir().mkpath(QFileInfo(file).absolutePath());
    writeText(file, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-7"}, {"models", models}}).toJson());
}

void installModel(const QString &id, bool on, bool small = false)
{
    const QString dir = ai::modelDir(id);
    if (!on) {
        QDir(dir).removeRecursively();
        return;
    }
    writeText(dir + (small ? QStringLiteral("/model.safetensors") : QStringLiteral("/talker.gguf")), QByteArray(2000, 'm'));
    writeText(dir + (small ? QStringLiteral("/voice-anna.safetensors") : QStringLiteral("/tok.gguf")), QByteArray(500, 't'));
    writeText(dir + QStringLiteral("/.checked"), "ok");
}

// the voice pack of 0.99.0's kind (the fallback of the style clips): every voice in the three styles, its reference text names it
void writeVoicePack(const QString &lang)
{
    for (const QString &v : voiceIds())
        for (const QString &st : styleIds()) {
            const QString base = voicesDir(lang) + QLatin1Char('/') + v + QLatin1Char('-') + st;
            writeText(base + QStringLiteral(".wav"), wav(24000, 12000));
            writeText(base + QStringLiteral(".txt"), QStringLiteral("Reference %1 %2.").arg(v, st).toUtf8());
        }
}

// the style pack of a language (release models-6's kind): 25 clips per voice, one for each point of emotion x expression
bool writeStylePack(const QString &lang)
{
    const QString zip = ctx().work + QStringLiteral("/styles-") + lang + QStringLiteral(".zip");
    {
        ZipWriter zw(zip);
        for (const QString &v : voiceIds())
            for (int e = 1; e <= 5; ++e)
                for (int x = 1; x <= 5; ++x)
                    zw.addFile(QStringLiteral("%1-e%2x%3.wav").arg(v).arg(e).arg(x), wav(24000, 2400 + 10 * e + x));
        zw.addFile(QStringLiteral("styles.json"), QJsonDocument(QJsonObject{{"format", 1}, {"text", "The reference text of every clip."}}).toJson());
        zw.close();
    }
    QString err;
    const bool ok = installStylePack(zip, lang, &err);
    check(ok, QStringLiteral("(the style pack is installed)"), err);
    return ok;
}

struct Ra {
    MainWindow *w = nullptr;
    Controller *ctl = nullptr;
    TextEditor *ed = nullptr;
};

// The window with a document of three sentences; the engine and the catalog as the case wants them. The catalog is read once per process
// (at its first use), so the case writes it before anything else.
bool raStart(Ra &r, const QJsonArray &catalog, bool qwenInstalled, const QString &body)
{
    writeCatalog(catalog);
    installModel(kQwen, qwenInstalled);
    writeVoicePack(QStringLiteral("en"));
    const QString fakeLib = ctx().buildDir + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI);
    g_stats = reinterpret_cast<OutStats>(QLibrary(fakeLib).resolve("qbai_fake_out_stats"));
    g_scale = reinterpret_cast<OutScale>(QLibrary(fakeLib).resolve("qbai_fake_out_set_scale"));
    g_synth = reinterpret_cast<LastSynth>(QLibrary(fakeLib).resolve("qbai_fake_last_synth"));
    g_voice = reinterpret_cast<LastVoice>(QLibrary(fakeLib).resolve("qbai_fake_last_voice"));
    check(g_stats && g_scale && g_synth && g_voice, QStringLiteral("(the fake engine's functions)"));
    QString why;
    check(ai::Engine::instance().ensureLoaded(&why), QStringLiteral("(the fake engine loads)"), why);
    Config::forceAndroid(0);
    Config::instance().reload();
    Settings s = Config::instance().get();
    s.barShown = true;
    s.settingsOpened = true;
    s.language = QStringLiteral("en");
    Config::instance().set(s);
    modelmem::ModelMemory::instance().reset();
    Session::forgetModels();
    r.w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1400, 860);
    if (!r.w || !r.w->project())
        return false;
    r.ctl = r.w->readAloud();
    r.ed = showDoc(r.w, textItems(r.w->project()).value(3));
    if (!r.ctl || !r.ed)
        return false;
    r.ed->setPlainText(body);
    QTextCursor c = r.ed->textCursor();
    c.setPosition(0);
    r.ed->setTextCursor(c);
    r.ed->setFocus();
    settle(200);
    scale(40);
    return true;
}

const QString kBody = QStringLiteral("The lamp was lit. Nobody came to the door. The wind turned in the night.");

// the visible button of the window's bars that carries the action
QToolButton *barButton(MainWindow *w, QAction *a)
{
    for (QToolButton *b : w->findChildren<QToolButton *>())
        if (b->isVisible() && b->defaultAction() == a && qobject_cast<QToolBar *>(b->parentWidget()))
            return b;
    return nullptr;
}

void clickButton(QAbstractButton *b)
{
    if (b)
        QTest::mouseClick(b, Qt::LeftButton);
    settle(150);
}

// the icon of a section in the row at the top of File > Options, clicked
bool clickSection(OptionsDialog *d, const QString &name)
{
    auto *row = d->findChild<QListWidget *>(QStringLiteral("optionPages"));
    for (int i = 0; row && i < row->count(); ++i)
        if (row->item(i)->text() == name) {
            row->scrollToItem(row->item(i));
            QTest::mouseClick(row->viewport(), Qt::LeftButton, Qt::NoModifier, row->visualItemRect(row->item(i)).center());
            settle(300);
            return row->currentRow() == i;
        }
    return false;
}

// a slider set by the keys: Home, then Right n times
void sliderTo(QSlider *s, int value)
{
    if (!s)
        return;
    s->setFocus();
    QTest::keyClick(s, Qt::Key_Home);
    for (int v = s->minimum(); v < value; v += s->singleStep())
        QTest::keyClick(s, Qt::Key_Right);
}

void pressOk(QDialog *d)
{
    if (auto *bb = d->findChild<QDialogButtonBox *>())
        if (QPushButton *ok = bb->button(QDialogButtonBox::Ok)) {
            QTest::mouseClick(ok, Qt::LeftButton);
            return;
        }
    d->accept();
}

int rowOf(QListWidget *l, const QString &id)
{
    for (int i = 0; l && i < l->count(); ++i)
        if (l->item(i)->data(Qt::UserRole).toString() == id)
            return i;
    return -1;
}

void clickRow(QListWidget *l, int row)
{
    if (!l || row < 0)
        return;
    l->scrollToItem(l->item(row));
    settle(50);
    QRect r = l->visualItemRect(l->item(row));
    QTest::mouseClick(l->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(r.right() - 20, r.center().y()));   // the name, not the tick
    settle(100);
}

QAction *menuEntry(QMenu *m, const QString &name)
{
    for (QAction *a : m->actions())
        if (a->objectName() == name)
            return a;
    return nullptr;
}

AiModelWindow *openModelWindow()
{
    AiModelWindow *found = nullptr;
    for (QWidget *t : QApplication::topLevelWidgets())
        if (auto *m = qobject_cast<AiModelWindow *>(t); m && m->isVisible())
            found = m;
    return found;
}

QStringList presetsOfToolbar(Controller *ctl)
{
    ctl->fillMenu();
    QStringList out;
    for (QAction *a : ctl->voiceMenu()->actions())
        if (a->objectName().startsWith(QLatin1String("readAloudPreset:")))
            out << a->text();
    return out;
}

} // namespace

// ================================================================ S-J07 the page in File > Options
void caseSJ07()
{
    Ra r;
    if (!raStart(r, {ttsEntry(kQwen, QStringLiteral("Qwen3-TTS 1.7B (8-bit)"), QStringLiteral("qwen3-tts"), 50)}, true, kBody))
        return;
    writeStylePack(QStringLiteral("en"));   // (a voice of one's own at another point of the grid reads with the pack's clip)
    presets::resetAll();
    QStringList before = presetsOfToolbar(r.ctl);
    check(before.size() == 6, QStringLiteral("the toolbar's drop-down starts with the six neutral voices"), before.join(QLatin1String(", ")));
    step(QStringLiteral("File > Options > Read Aloud"));
    bool seen = false, ownTop = false, generalHasIt = true;
    QString ownId, copyId, why;
    int listBefore = -1, listAfterAdd = -1, listAfterRemove = -1;
    bool removeAsked = false, keptOnNo = false, fiveSteps = false, builtinLocked = false, ownButtons = false, hidden = false, shownAgain = false, changed = false, copied = false;
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            seen = true;
            generalHasIt = d->pageNames(OptionsDialog::SGeneral).contains(QStringLiteral("Read Aloud"));
            ownTop = clickSection(d, QStringLiteral("Read Aloud"));
            d->showSection(OptionsDialog::SReadAloud, QStringLiteral("Voice"));
            settle(300);
            auto *page = d->findChild<ReadAloudPage *>(QStringLiteral("readAloudPage"));
            if (!page || !page->isVisible()) {
                why = QStringLiteral("the page is not shown");
                d->reject();
                return;
            }
            auto *emo = page->findChild<QSlider *>(QStringLiteral("raEmotion"));
            auto *exp = page->findChild<QSlider *>(QStringLiteral("raExpression"));
            auto *pitch = page->findChild<QSlider *>(QStringLiteral("raPitch"));
            auto *speed = page->findChild<QSlider *>(QStringLiteral("raSpeedSlider"));
            auto *sentence = page->findChild<QSlider *>(QStringLiteral("raSentencePause"));
            auto *lively = page->findChild<QSlider *>(QStringLiteral("raLively"));
            auto *same = page->findChild<QCheckBox *>(QStringLiteral("raSameReading"));
            auto *list = page->findChild<QListWidget *>(QStringLiteral("raPresets"));
            auto *name = page->findChild<QLineEdit *>(QStringLiteral("raPresetName"));
            auto *add = page->findChild<QPushButton *>(QStringLiteral("raPresetAdd"));
            auto *save = page->findChild<QPushButton *>(QStringLiteral("raPresetSave"));
            auto *copy = page->findChild<QPushButton *>(QStringLiteral("raPresetCopy"));
            auto *remove = page->findChild<QPushButton *>(QStringLiteral("raPresetRemove"));
            auto *hide = page->findChild<QPushButton *>(QStringLiteral("raPresetHide"));
            auto *showHidden = page->findChild<QCheckBox *>(QStringLiteral("raShowHidden"));
            if (!emo || !exp || !pitch || !speed || !sentence || !lively || !same || !list || !name || !add || !save || !copy || !remove || !hide || !showHidden) {
                why = QStringLiteral("a control is missing");
                d->reject();
                return;
            }
            fiveSteps = emo->minimum() == 1 && emo->maximum() == 5 && exp->minimum() == 1 && exp->maximum() == 5;
            shot(d, QStringLiteral("j07-page"));
            listBefore = list->count();
            // a built-in preset is selected: no Save Changes, no Remove
            clickRow(list, rowOf(list, QStringLiteral("builtin:en:female2:neutral")));
            builtinLocked = !save->isEnabled() && !remove->isEnabled() && copy->isEnabled() && hide->isEnabled();
            // the reading: by the keys
            sliderTo(emo, 2);
            sliderTo(exp, 4);
            sliderTo(pitch, pitch->minimum() + 2);
            sliderTo(speed, speed->maximum());
            sliderTo(sentence, 6);
            sliderTo(lively, lively->minimum() + 3);   // the fourth step (1.05)
            if (!same->isChecked())
                QTest::mouseClick(same, Qt::LeftButton, Qt::NoModifier, QPoint(8, same->height() / 2));
            // Add: the controls under a name of one's own
            name->setFocus();
            name->selectAll();
            QTest::keyClicks(name, QStringLiteral("Night Reader"));
            clickButton(add);
            ownId = page->currentPresetId();
            listAfterAdd = list->count();
            ownButtons = save->isEnabled() && remove->isEnabled() && !hide->isEnabled();
            // its tick: into the toolbar's drop-down
            if (const int row = rowOf(list, ownId); row >= 0)
                list->item(row)->setCheckState(Qt::Checked);
            // change it: the pitch one step up, Save Changes
            sliderTo(pitch, pitch->minimum() + 3);
            clickButton(save);
            changed = presets::byId(ownId).isValid() && std::abs(presets::byId(ownId).pitch - (pitch->value() / 20.0)) < 0.051;
            // copy a built-in one, then remove the copy
            clickRow(list, rowOf(list, QStringLiteral("builtin:en:male1:calm")));
            clickButton(copy);
            copyId = page->currentPresetId();
            copied = copyId.startsWith(QLatin1String("own:")) && presets::byId(copyId).voice == QLatin1String("male1");
            // Remove asks first (0.100.0): No keeps the voice, Yes removes it
            {
                ScopedWaiter ask(QMessageBox::staticMetaObject.className());
                withModal<QMessageBox>(300, [&](QMessageBox *b) {
                    removeAsked = b->text().contains(QLatin1String("Remove the voice"));
                    b->button(QMessageBox::No)->click();
                }, 60, ask.alive);
                clickButton(remove);
                settle(300);
            }
            keptOnNo = presets::byId(copyId).isValid() && list->count() == listAfterAdd + 1;
            {
                ScopedWaiter ask(QMessageBox::staticMetaObject.className());
                withModal<QMessageBox>(300, [](QMessageBox *b) { b->button(QMessageBox::Yes)->click(); }, 60, ask.alive);
                clickButton(remove);
                settle(300);
            }
            listAfterRemove = list->count();
            // hide a built-in one: gone from the list; "Show hidden voices" lists it, Show brings it back
            clickRow(list, rowOf(list, QStringLiteral("builtin:en:female1:action")));
            clickButton(hide);
            hidden = rowOf(list, QStringLiteral("builtin:en:female1:action")) < 0 && presets::byId(QStringLiteral("builtin:en:female1:action")).hidden;
            QTest::mouseClick(showHidden, Qt::LeftButton, Qt::NoModifier, QPoint(8, showHidden->height() / 2));
            settle(100);
            const int hr = rowOf(list, QStringLiteral("builtin:en:female1:action"));
            clickRow(list, hr);
            shot(d, QStringLiteral("j07-hidden-shown"));
            if (hide->text() == QLatin1String("Show"))
                clickButton(hide);
            shownAgain = hr >= 0 && !presets::byId(QStringLiteral("builtin:en:female1:action")).hidden;
            // hide the male 3 neutral one for good: the drop-down must lose it
            clickRow(list, rowOf(list, QStringLiteral("builtin:en:male3:neutral")));
            clickButton(hide);
            QTest::mouseClick(showHidden, Qt::LeftButton, Qt::NoModifier, QPoint(8, showHidden->height() / 2));
            // the own preset again, so that OK keeps it as the chosen one
            clickRow(list, rowOf(list, ownId));
            shot(d, QStringLiteral("j07-presets"));
            pressOk(d);
        }, 100, waiter.alive);
        chooseByMenu(r.w, QStringLiteral("options"));
        settle(600);
    }
    check(seen && why.isEmpty(), QStringLiteral("File > Options opens and shows the page Read Aloud > Voice"), why);
    check(ownTop && !generalHasIt, QStringLiteral("Read Aloud has its own point in the row of File > Options (not a page of General)"));
    check(fiveSteps, QStringLiteral("emotion and expression have five steps each"));
    check(builtinLocked, QStringLiteral("a built-in voice: Save Changes and Remove are off, Copy and Hide on"));
    check(!ownId.isEmpty() && ownId.startsWith(QLatin1String("own:")) && listAfterAdd == listBefore + 1 && ownButtons,
          QStringLiteral("Add keeps the controls as a voice of one's own (one more in the list; Save Changes and Remove on, Hide off)"),
          QStringLiteral("%1, %2 -> %3").arg(ownId).arg(listBefore).arg(listAfterAdd));
    check(changed, QStringLiteral("Save Changes changes the own voice"));
    check(removeAsked && keptOnNo, QStringLiteral("Remove asks first; No keeps the voice"));
    check(copied && listAfterRemove == listAfterAdd && !presets::byId(copyId).isValid(), QStringLiteral("Copy of a built-in voice makes an own one; Remove takes it away again"),
          QStringLiteral("%1 %2 %3").arg(copyId).arg(listAfterAdd).arg(listAfterRemove));
    check(hidden && shownAgain, QStringLiteral("Hide takes a built-in voice out of the list, \"Show hidden voices\" and Show bring it back"));
    const Settings kept = Config::instance().get();
    const presets::Preset own = presets::byId(ownId);
    check(kept.presetId == ownId && kept.emotion == 2 && kept.expression == 4 && kept.seed >= 0 && own.voice == QLatin1String("female2") && own.emotion == 2 && own.expression == 4,
          QStringLiteral("OK keeps the voice chosen, emotion 2, expression 4 and a fixed seed (Same reading every time)"),
          QStringLiteral("preset %1, emotion %2, expression %3, seed %4").arg(kept.presetId).arg(kept.emotion).arg(kept.expression).arg(kept.seed));
    step(QStringLiteral("the toolbar's drop-down"));
    const QStringList after = presetsOfToolbar(r.ctl);
    check(after.contains(QStringLiteral("Night Reader")) && after.size() == 6 && !after.contains(QString::fromUtf8("Male 3 · Neutral")),
          QStringLiteral("the drop-down lists the ticked voices: the own one, not the hidden one"), after.join(QLatin1String(", ")));
    if (QToolButton *vb = r.ctl->voiceButton()) {
        r.ctl->voiceMenu()->popup(vb->mapToGlobal(QPoint(0, vb->height())));
        settle(250);
        shot(r.ctl->voiceMenu(), QStringLiteral("j07-dropdown"));
        r.ctl->voiceMenu()->hide();
    }
    r.ctl->fillMenu();   // (the drop-down opened again for each choice)
    if (QAction *a = menuEntry(r.ctl->voiceMenu(), QStringLiteral("readAloudPreset:builtin:en:female1:neutral")))
        a->trigger();
    check(Config::instance().get().presetId == QLatin1String("builtin:en:female1:neutral"), QStringLiteral("a choice in the drop-down sets that voice"));
    r.ctl->fillMenu();
    QAction *ownEntry = menuEntry(r.ctl->voiceMenu(), QStringLiteral("readAloudPreset:") + ownId);
    QStringList names;
    for (QAction *a : r.ctl->voiceMenu()->actions())
        names << a->objectName();
    check(ownEntry != nullptr, QStringLiteral("(the own voice is an entry of the drop-down)"), ownId + QStringLiteral(" / ") + names.join(QLatin1String(", ")));
    if (ownEntry) {
        check(ownEntry->isEnabled(), QStringLiteral("... and it can be chosen (its clip is there)"), ownEntry->toolTip());
        ownEntry->trigger();
    }
    check(r.ctl->tooltip() == QLatin1String("Night Reader"), QStringLiteral("... the own one again: the button's tool tip names it"), r.ctl->tooltip());
    step(QStringLiteral("Play: the values reach the engine"));
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    clickButton(barButton(r.w, r.ctl->playAction()));
    check(waitFor([&] { return !fin.isEmpty(); }, 20000) && written() > 0, QStringLiteral("Play on the toolbar reads with the own voice"));
    int size = 0, calls = 0;
    double temperature = -9;
    long long seed = -9;
    g_synth(&size, &temperature, &seed, &calls);
    check(calls > 0 && seed == own.seed && std::abs(temperature - ReadAloudPage::livelySteps().value(3)) < 1e-6,
          QStringLiteral("the fixed seed and the liveliness step reach the engine"), QStringLiteral("seed %1 (%2), temperature %3").arg(seed).arg(own.seed).arg(temperature));
    step(QStringLiteral("the page again: the values are kept"));
    bool again = false;
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            clickSection(d, QStringLiteral("Read Aloud"));
            auto *page = d->findChild<ReadAloudPage *>(QStringLiteral("readAloudPage"));
            auto *emo = page ? page->findChild<QSlider *>(QStringLiteral("raEmotion")) : nullptr;
            auto *same = page ? page->findChild<QCheckBox *>(QStringLiteral("raSameReading")) : nullptr;
            again = page && emo && same && page->currentPresetId() == ownId && emo->value() == 2 && same->isChecked();
            d->reject();
        }, 100, waiter.alive);
        chooseByMenu(r.w, QStringLiteral("options"));
        settle(400);
    }
    check(again, QStringLiteral("opened again, the page shows the own voice with its values"));
    presets::resetAll();
    finishProject(r.w);
}

// ================================================================ S-J08 without the model, then with it
void caseSJ08()
{
    Ra r;
    if (!raStart(r, {ttsEntry(kQwen, QStringLiteral("Qwen3-TTS 1.7B (8-bit)"), QStringLiteral("qwen3-tts"), 50)}, false, kBody))
        return;
    QStringList said;
    QObject::connect(r.ctl, &Controller::message, [&said](const QString &t) { said << t; });
    step(QStringLiteral("no model: Play on the toolbar"));
    bool pageShown = false, notInstalled = false, struck = false, windowOpened = false, dialogSeen = false;
    QString stateText, sizeEntries;
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            settle(300);
            auto *page = d->findChild<ReadAloudPage *>(QStringLiteral("readAloudPage"));
            pageShown = page && page->isVisible();
            if (auto *st = d->findChild<QLabel *>(QStringLiteral("raState")))
                stateText = st->text();
            if (auto *form = page ? page->findChild<AiModelForm *>(QStringLiteral("aiModelForm")) : nullptr)
                sizeEntries = form->entries(AiModelForm::Row::Size).join(QLatin1String(" | ")) + QLatin1String(" / ") + form->stateText();
            notInstalled = stateText.contains(QLatin1String("not installed")) && sizeEntries.contains(QLatin1String("not downloaded"));
            shot(d, QStringLiteral("j08-page-no-model"));
            // the pronunciation dialog's Play
            d->showSection(OptionsDialog::SReadAloud, QStringLiteral("Pronunciation"));
            settle(300);
            auto *addBtn = d->findChild<QPushButton *>(QStringLiteral("pronAdd"));
            ScopedWaiter inner(PronunciationDialog::staticMetaObject.className());
            withModal<PronunciationDialog>(300, [&](PronunciationDialog *p) {
                dialogSeen = true;
                auto *word = p->findChild<QLineEdit *>(QStringLiteral("pronWord"));
                auto *spoken = p->findChild<QLineEdit *>(QStringLiteral("pronSpoken"));
                auto *play = p->findChild<QPushButton *>(QStringLiteral("pronPlay"));
                if (word)
                    QTest::keyClicks(word, QStringLiteral("Quillinor"));
                if (spoken)
                    QTest::keyClicks(spoken, QStringLiteral("Kwil ee nor"));
                struck = play && play->font().strikeOut() && p->playStruckThrough();
                if (play)
                    QTest::mouseClick(play, Qt::LeftButton);
                settle(500);
                if (AiModelWindow *m = openModelWindow()) {
                    windowOpened = m->modelIds().contains(kQwen);
                    shot(m, QStringLiteral("j08-download-window"));
                    m->close();
                    settle(200);
                }
                pressOk(p);
            }, 100, inner.alive);
            if (addBtn)
                QTest::mouseClick(addBtn, Qt::LeftButton);
            settle(300);
            pressOk(d);
        }, 100, waiter.alive);
        clickButton(barButton(r.w, r.ctl->playAction()));
        settle(600);
    }
    check(pageShown, QStringLiteral("without the model, Play opens File > Options > Read Aloud > Voice"));
    check(notInstalled, QStringLiteral("the page says that the model is not installed, its entry \"not downloaded\""), stateText + QLatin1String(" / ") + sizeEntries);
    check(dialogSeen && struck, QStringLiteral("the pronunciation dialog's Play is struck through without the model"));
    check(windowOpened, QStringLiteral("... and its click opens the download window with the model"));
    check(r.w->project()->pronunciations.size() == 1 && r.w->project()->pronunciations.value(0).word == QLatin1String("Quillinor"),
          QStringLiteral("the word added in the dialog is in the project's list after OK"));
    check(r.ctl->session().state() == Session::Idle && written() == 0, QStringLiteral("nothing was read without the model"));
    step(QStringLiteral("the model is there: Play, Stop"));
    installModel(kQwen, true);
    AiDownloads::instance().notifyChanged();
    settle(300);
    scale(2);
    clickButton(barButton(r.w, r.ctl->playAction()));
    check(waitFor([&] { return r.ctl->session().state() == Session::Playing && r.ed->readingLength() > 0; }, 15000),
          QStringLiteral("with the model Play reads, the sentence is marked"));
    shot(r.w, QStringLiteral("j08-reading"));
    QToolButton *stop = barButton(r.w, r.ctl->stopAction());
    check(stop && stop->isEnabled(), QStringLiteral("Stop is on while it reads"));
    clickButton(stop);
    check(r.ctl->session().state() == Session::Idle && r.ed->readingLength() == 0 && !r.ctl->stopAction()->isEnabled(),
          QStringLiteral("Stop ends the reading and the mark; Stop is off again"));
    step(QStringLiteral("a model slower than the voice: the note"));
    said.clear();
    // Windows 0.104.0 (S-J08; Linux RC4's system test failed it the same way): since 0.103.1 (item 225) the writer is told by
    // Read Aloud's lasting status in the bottom line, not by a message: "Preparing Voice" until the first sound and again whenever
    // the voice waits for the next sentence, "Playing Voice" while it plays. The statuses are recorded as they come (a context
    // object of this block's own ends the connection with it).
    QStringList statuses;
    QString shownWhileWaiting;
    QObject statusGuard;
    QObject::connect(r.ctl, &Controller::statusChanged, &statusGuard, [&](const QString &t) {
        statuses << t;
        if (t == QLatin1String("Preparing Voice") && statuses.contains(QLatin1String("Playing Voice")))
            shownWhileWaiting = r.w->readAloudStatus();
    });
    qputenv("QBAI_FAKE_SLOW_MS", "80");   // a piece of 50 ms of sound takes 80 ms: the model is slower than the voice
    scale(40);
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    clickButton(barButton(r.w, r.ctl->playAction()));
    auto waitedAfterPlaying = [&statuses] {
        const qsizetype played = statuses.indexOf(QLatin1String("Playing Voice"));
        return played >= 0 && statuses.indexOf(QLatin1String("Preparing Voice"), played + 1) > played;
    };
    const bool noted = waitFor(waitedAfterPlaying, 20000);
    shot(r.w, QStringLiteral("j08-waiting"));
    check(noted && shownWhileWaiting == QLatin1String("Preparing Voice"),
          QStringLiteral("while the next sentence is made the writer is told that Read Aloud waits"),
          statuses.join(QLatin1String(" | ")) + QStringLiteral(" / the window: ") + shownWhileWaiting);
    fact(QStringLiteral("S-J08 the footer while it waits"), shownWhileWaiting);
    check(waitFor([&] { return !fin.isEmpty(); }, 30000), QStringLiteral("... and the reading goes on to the end"));
    // the writer leaves while it reads (the model still slower than the voice): the case ends with the reading going on, and the
    // runner checks that the process ends (G2)
    step(QStringLiteral("the program is left while it reads"));
    scale(1);
    clickButton(barButton(r.w, r.ctl->playAction()));
    check(waitFor([&] { return r.ctl->session().state() != Session::Idle; }, 8000), QStringLiteral("(a reading runs when the program is left)"));
    settle(500);
    finishProject(r.w);   // (QBAI_FAKE_SLOW_MS stays: the reading goes on as slowly as before until the process ends)
}

// ================================================================ S-J09 the engine choice
void caseSJ09()
{
    Ra r;
    const QJsonArray catalog{ttsEntry(kQwen, QStringLiteral("Qwen3-TTS 1.7B (8-bit)"), QStringLiteral("qwen3-tts"), 50),
                             ttsEntry(QStringLiteral("pocket-en"), QStringLiteral("Pocket TTS, English"), QStringLiteral("pocket-tts"), 50, {QStringLiteral("anna"), QStringLiteral("anna"), QStringLiteral("anna"), QStringLiteral("anna"), QStringLiteral("anna"), QStringLiteral("anna")})};
    if (!raStart(r, catalog, true, kBody))
        return;
    qputenv("QB_VOICE_ENGINE_LIB", (ctx().buildDir + QStringLiteral("/tests/fake-voice-engine/" QB_TEST_QBVOICE)).toUtf8());
    installModel(QStringLiteral("pocket-en"), true, true);
    struct Look {
        QStringList engines, voices;
        bool emotion = false, lively = false, same = false, engineRow = false;
        QString reason;
    };
    auto look = [](OptionsDialog *d) {
        Look l;
        auto *page = d->findChild<ReadAloudPage *>(QStringLiteral("readAloudPage"));
        auto *form = page ? page->findChild<AiModelForm *>(QStringLiteral("aiModelForm")) : nullptr;
        if (!page || !form)
            return l;
        l.engineRow = form->rowVisible(AiModelForm::Row::Engine);
        l.engines = form->entries(AiModelForm::Row::Engine);
        if (auto *v = page->findChild<QComboBox *>(QStringLiteral("raVoice")))
            for (int i = 0; i < v->count(); ++i)
                l.voices << v->itemText(i);
        auto shown = [page](const char *n) {
            QWidget *w = page->findChild<QWidget *>(QLatin1String(n));
            return w && w->isVisibleTo(page);
        };
        l.emotion = shown("raEmotion") && shown("raExpression");
        l.lively = shown("raLively");
        l.same = shown("raSameReading");
        if (auto *why = page->findChild<QLabel *>(QStringLiteral("raEngineReason")))
            l.reason = why->isVisibleTo(page) ? why->text() : QString();
        return l;
    };
    auto chooseEngine = [](OptionsDialog *d, const QString &text) {
        auto *combo = d->findChild<QComboBox *>(QStringLiteral("aiFormEngine"));
        if (!combo)
            return false;
        const int i = combo->findText(text, Qt::MatchStartsWith);
        if (i < 0)
            return false;
        combo->setFocus();
        combo->setCurrentIndex(i);
        emit combo->activated(i);
        settle(300);
        return true;
    };
    Look automatic, small, qwen, back;
    bool pickedSmall = false, pickedQwen = false, pickedAuto = false;
    step(QStringLiteral("File > Options > Read Aloud: the engine"));
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            clickSection(d, QStringLiteral("Read Aloud"));
            automatic = look(d);
            shot(d, QStringLiteral("j09-automatic"));
            pickedSmall = chooseEngine(d, QStringLiteral("Pocket TTS"));
            small = look(d);
            shot(d, QStringLiteral("j09-pocket"));
            pressOk(d);
        }, 100, waiter.alive);
        chooseByMenu(r.w, QStringLiteral("options"));
        settle(500);
    }
    check(automatic.engineRow && automatic.engines.size() == 3 && automatic.engines.value(0).startsWith(QLatin1String("Automatic")),
          QStringLiteral("with a second engine in the catalog the page has the engine menu: Automatic, Qwen3-TTS, Pocket TTS"), automatic.engines.join(QLatin1String(", ")));
    check(automatic.emotion && automatic.lively && automatic.same, QStringLiteral("Automatic with Qwen3-TTS installed: emotion, expression, liveliness and the fixed seed are shown"));
    fact(QStringLiteral("S-J09 the reason line with Automatic"), automatic.reason);
    check(pickedSmall && !small.emotion && small.lively && small.same, QStringLiteral("Pocket TTS chosen: emotion and expression are hidden, the rest stays"));
    check(small.voices.size() == voiceIds().size(), QStringLiteral("... and the voice list holds its six voices"), small.voices.join(QLatin1String(", ")));
    check(Config::instance().get().engine == QLatin1String("pocket"), QStringLiteral("OK keeps the choice Pocket TTS"), Config::instance().get().engine);
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            clickSection(d, QStringLiteral("Read Aloud"));
            back = look(d);
            pickedQwen = chooseEngine(d, QStringLiteral("Qwen3-TTS"));
            qwen = look(d);
            pickedAuto = chooseEngine(d, QStringLiteral("Automatic"));
            pressOk(d);
        }, 100, waiter.alive);
        chooseByMenu(r.w, QStringLiteral("options"));
        settle(500);
    }
    check(!back.emotion && back.lively, QStringLiteral("opened again: still Pocket TTS with its controls"));
    check(pickedQwen && qwen.emotion && qwen.lively && qwen.same && qwen.voices.size() == voiceIds().size(),
          QStringLiteral("Qwen3-TTS chosen: the controls and the six voices come back"), qwen.voices.join(QLatin1String(", ")));
    check(pickedAuto && Config::instance().get().engine == QLatin1String("auto"), QStringLiteral("Automatic chosen and kept"));
    finishProject(r.w);
}

// ================================================================ S-J10 the pronunciation dialog
void caseSJ10()
{
    Ra r;
    if (!raStart(r, {ttsEntry(kQwen, QStringLiteral("Qwen3-TTS 1.7B (8-bit)"), QStringLiteral("qwen3-tts"), 50)}, true,
                 QStringLiteral("Zorbinax opened the gate. The others waited.")))
        return;
    AppSettings &as = AppSettings::instance();
    as.backupDir = ctx().work + QStringLiteral("/backups");
    as.save();
    step(QStringLiteral("File > Options > Read Aloud > Pronunciation > Add..."));
    bool dialogSeen = false, notStruck = false, played = false;
    QString heard;
    int rows = -1;
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            clickSection(d, QStringLiteral("Read Aloud"));
            d->showSection(OptionsDialog::SReadAloud, QStringLiteral("Pronunciation"));
            settle(300);
            auto *addBtn = d->findChild<QPushButton *>(QStringLiteral("pronAdd"));
            ScopedWaiter inner(PronunciationDialog::staticMetaObject.className());
            withModal<PronunciationDialog>(300, [&](PronunciationDialog *p) {
                dialogSeen = true;
                auto *word = p->findChild<QLineEdit *>(QStringLiteral("pronWord"));
                auto *spoken = p->findChild<QLineEdit *>(QStringLiteral("pronSpoken"));
                auto *play = p->findChild<QPushButton *>(QStringLiteral("pronPlay"));
                if (word)
                    QTest::keyClicks(word, QStringLiteral("Zorbinax"));
                if (spoken)
                    QTest::keyClicks(spoken, QStringLiteral("Zor bee nax"));
                notStruck = play && !play->font().strikeOut();
                QSignalSpy fin(&Session::shared(), &Session::finished);
                if (play)
                    QTest::mouseClick(play, Qt::LeftButton);
                played = waitFor([&] { return !fin.isEmpty(); }, 15000);
                heard = Session::shared().spokenTexts().join(QLatin1Char('|'));
                shot(p, QStringLiteral("j10-dialog"));
                pressOk(p);
            }, 100, inner.alive);
            if (addBtn)
                QTest::mouseClick(addBtn, Qt::LeftButton);
            settle(300);
            if (auto *t = d->findChild<QWidget *>(QStringLiteral("pronTable")))
                if (auto *tw = qobject_cast<QAbstractItemView *>(t))
                    rows = tw->model()->rowCount();
            shot(d, QStringLiteral("j10-list"));
            pressOk(d);
        }, 100, waiter.alive);
        chooseByMenu(r.w, QStringLiteral("options"));
        settle(600);
    }
    check(dialogSeen && notStruck, QStringLiteral("with the model the dialog's Play is not struck through"));
    check(played && heard == QLatin1String("Zor bee nax"), QStringLiteral("Play reads the respelling as it is"), heard);
    check(rows == 1, QStringLiteral("the list on the page has the word"), QString::number(rows));
    const pronunciation::List list = r.w->project()->pronunciations;
    check(list.size() == 1 && list.value(0).word == QLatin1String("Zorbinax") && list.value(0).spoken == QLatin1String("Zor bee nax"),
          QStringLiteral("OK puts it into the project's list"));
    step(QStringLiteral("the reading uses it"));
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    clickButton(barButton(r.w, r.ctl->playAction()));
    check(waitFor([&] { return !fin.isEmpty(); }, 15000), QStringLiteral("(the reading ends)"));
    const QString spoken = r.ctl->session().spokenTexts().join(QLatin1Char('|'));
    check(spoken.contains(QLatin1String("Zor bee nax")) && !spoken.contains(QLatin1String("Zorbinax")), QStringLiteral("Play on the toolbar reads the word as respelled"), spoken);
    step(QStringLiteral("closed and opened again"));
    MainWindow *w = reopenWindow(r.w);
    r.w = w;
    check(w && w->project() && w->project()->pronunciations.size() == 1 && w->project()->pronunciations.value(0).spoken == QLatin1String("Zor bee nax"),
          QStringLiteral("the list is kept in the project after closing and opening it"));
    if (!w || !w->project())
        return;
    step(QStringLiteral("File > Back Up > Back Up Now"));
    answerBoxLater(700, QMessageBox::Ok);
    chooseByMenu(w, QStringLiteral("backupNow"));
    settle(2000);
    QStringList zips;
    QDirIterator it(as.backupDir, {QStringLiteral("*.zip")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        zips << it.next();
    zips.sort();
    bool inBackup = false;
    if (!zips.isEmpty()) {
        const QString out = ctx().work + QStringLiteral("/restored");
        ZipReader z(zips.last());
        z.extractAll(out);
        const QString qbx = projectFileIn(out);
        inBackup = !qbx.isEmpty() && readText(qbx).contains(QLatin1String("Zor bee nax"));
        fact(QStringLiteral("S-J10 the backup"), QFileInfo(zips.last()).fileName());
    }
    check(!zips.isEmpty() && inBackup, QStringLiteral("the backup's project file has the list"), zips.join(QLatin1String(", ")));
    as.backupDir.clear();
    as.save();
    finishProject(w);
}

// ================================================================ S-J11 0.99.0's settings
void caseSJ11()
{
    // what 0.99.0 left: Pocket TTS chosen with a voice and a style, its measured speed, its files; the settings are written before the
    // first use of Read Aloud's settings in this process, as a first start after the update finds them
    {
        QSettings q;
        q.beginGroup(QStringLiteral("readaloud"));
        q.setValue(QStringLiteral("model"), QStringLiteral("pocket-tts-en"));
        q.setValue(QStringLiteral("voice"), QStringLiteral("male2"));
        q.setValue(QStringLiteral("style"), QStringLiteral("action"));
        q.setValue(QStringLiteral("speed"), QStringLiteral("fast"));
        q.setValue(QStringLiteral("language"), QStringLiteral("en"));
        q.setValue(QStringLiteral("barShown"), true);
        q.setValue(QStringLiteral("settingsOpened"), true);
        q.setValue(QStringLiteral("rtf/pocket-tts-en/cpu"), 0.4);
        q.endGroup();
        q.sync();
    }
    writeText(ai::modelDir(QStringLiteral("pocket-tts-en")) + QStringLiteral("/pocket-tts.gguf"), QByteArray(3000, 'p'));
    writeText(ai::modelDir(QStringLiteral("kokoro-en")) + QStringLiteral("/kokoro.onnx"), QByteArray(1500, 'q')); // (0.102.0: Kokoro is gone)
    writeCatalog({ttsEntry(kQwen, QStringLiteral("Qwen3-TTS 1.7B (8-bit)"), QStringLiteral("qwen3-tts"), 50)});
    Config::forceAndroid(0);
    Config::instance().reload();
    const Settings s = Config::instance().get();
    check(s.model.isEmpty() && s.presetId == QLatin1String("builtin:en:male2:action") && s.voice == QLatin1String("male2"),
          QStringLiteral("Pocket TTS with Male 2 and Action: the one model, the built-in voice \"Male 2 · Action\""),
          QStringLiteral("model '%1', preset %2").arg(s.model, s.presetId));
    {
        QSettings q;
        check(q.value(QStringLiteral("readaloud/model")).toString().isEmpty() && !q.contains(QStringLiteral("readaloud/rtf/pocket-tts-en/cpu")),
              QStringLiteral("the settings file names Pocket TTS no more (model and its measured speed)"));
    }
    Ra r;
    if (!raStart(r, {ttsEntry(kQwen, QStringLiteral("Qwen3-TTS 1.7B (8-bit)"), QStringLiteral("qwen3-tts"), 50)}, true, kBody))
        return;
    check(Config::instance().get().presetId == QLatin1String("builtin:en:male2:action"), QStringLiteral("(the window keeps it)"), Config::instance().get().presetId);
    check(r.ctl->tooltip() == QString::fromUtf8("Male 2 · Action"), QStringLiteral("the toolbar's button names the voice"), r.ctl->tooltip());
    fact(QStringLiteral("S-J11 the toolbar's drop-down after the update"), presetsOfToolbar(r.ctl).join(QLatin1String(", ")));
    QSignalSpy fin(&r.ctl->session(), &Session::finished);
    clickButton(barButton(r.w, r.ctl->playAction()));
    check(waitFor([&] { return !fin.isEmpty(); }, 15000) && r.ctl->session().usedModelId() == kQwen, QStringLiteral("Play reads with the one model"),
          r.ctl->session().usedModelId());
    char clip[200] = {}, text[200] = {};
    g_voice(clip, sizeof clip, text, sizeof text);
    check(QString::fromUtf8(clip).contains(QLatin1String("male2 action")), QStringLiteral("... with the voice and style of 0.99.0"), QString::fromUtf8(clip));
    step(QStringLiteral("the page and the files of the models gone"));
    QString presetShown, leftovers;
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            clickSection(d, QStringLiteral("Read Aloud"));
            if (auto *page = d->findChild<ReadAloudPage *>(QStringLiteral("readAloudPage")))
                presetShown = page->currentPresetId();
            shot(d, QStringLiteral("j11-page"));
            d->showSection(OptionsDialog::SGeneral, QStringLiteral("AI Models"));
            settle(300);
            if (auto *all = d->findChild<QPushButton *>(QStringLiteral("optAiAllModels")))
                QTest::mouseClick(all, Qt::LeftButton);
            settle(500);
            if (AiModelWindow *m = openModelWindow()) {
                QStringList labels;
                if (auto *t = m->findChild<QTreeWidget *>(QStringLiteral("aiWindowLeftoverList")))
                    for (int i = 0; i < t->topLevelItemCount(); ++i)
                        labels << t->topLevelItem(i)->text(0);
                leftovers = labels.join(QLatin1String(", "));
                shot(m, QStringLiteral("j11-leftovers"));
                m->close();
            }
            d->reject();
        }, 100, waiter.alive);
        chooseByMenu(r.w, QStringLiteral("options"));
        settle(500);
    }
    check(presetShown == QLatin1String("builtin:en:male2:action"), QStringLiteral("the page shows that voice chosen"), presetShown);
    check(leftovers.contains(QLatin1String("pocket-tts")) && leftovers.contains(QLatin1String("kokoro-en")),
          QStringLiteral("the download window lists the files of the old Pocket TTS and Kokoro for removal"), leftovers);
    step(QStringLiteral("another Qwen3-TTS size of 0.99.0"));
    {
        QSettings q;
        q.beginGroup(QStringLiteral("readaloud"));
        q.remove(QString());
        q.setValue(QStringLiteral("model"), QStringLiteral("qwen3-tts-0.6b-q8"));
        q.setValue(QStringLiteral("voice"), QStringLiteral("female3"));
        q.setValue(QStringLiteral("style"), QStringLiteral("calm"));
        q.setValue(QStringLiteral("settingsOpened"), true);
        q.setValue(QStringLiteral("barShown"), true);
        q.endGroup();
    }
    Config::instance().reload();
    const Settings t = Config::instance().get();
    check(t.model.isEmpty() && t.presetId == QLatin1String("builtin:en:female3:calm"), QStringLiteral("Qwen3-TTS 0.6B with Female 3 and Calm: the one model, \"Female 3 · Calm\""),
          QStringLiteral("model '%1', preset %2").arg(t.model, t.presetId));
    QSignalSpy fin2(&r.ctl->session(), &Session::finished);
    clickButton(barButton(r.w, r.ctl->playAction()));
    check(waitFor([&] { return !fin2.isEmpty(); }, 15000) && r.ctl->session().usedModelId() == kQwen, QStringLiteral("... and reads with it"));
    finishProject(r.w);
}

// ================================================================ S-G05 the download window
void caseSG05()
{
    // a model to download from a folder of the case (QB_AI_MODEL_SOURCE), one too large for any computer, the installed voice model,
    // the voice and style packs installed, and what 0.99.0's models left
    const QString source = ctx().work + QStringLiteral("/release");
    QDir().mkpath(source);
    QByteArray body;
    for (int i = 0; i < 4000; ++i)
        body += QByteArray::number(i * 7919) + ' ';
    writeText(source + QStringLiteral("/asr-small--m"), body);
    const QString sha = QString::fromLatin1(QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex());
    qputenv("QB_AI_MODEL_SOURCE", source.toUtf8());
    const QJsonObject asr{{"id", "asr-small"}, {"title", "Test Speech Model"}, {"kinds", QJsonArray{"asr"}}, {"engine", "whisper"}, {"languages", QJsonArray{"en"}},
                          {"memoryMB", 40}, {"sizeMB", 1}, {"model", "model.bin"}, {"license", "MIT"},
                          {"files", QJsonArray{QJsonObject{{"name", "model.bin"}, {"asset", "asr-small--m"}, {"size", body.size()}, {"sha256", sha}}}}};
    const QJsonObject voices{{"id", "voices-en"}, {"title", "Voices"}, {"kinds", QJsonArray{"voicepack"}}, {"engine", ""}, {"languages", QJsonArray{"en"}}, {"sizeMB", 1},
                             {"model", "read-aloud-voices-en.zip"}, {"files", QJsonArray{QJsonObject{{"name", "read-aloud-voices-en.zip"}, {"asset", "v"}, {"size", 10}, {"sha256", "00"}}}}};
    const QJsonObject styles{{"id", "styles-en"}, {"title", "Styles"}, {"kinds", QJsonArray{"stylepack"}}, {"engine", ""}, {"languages", QJsonArray{"en"}}, {"sizeMB", 1},
                             {"model", "read-aloud-styles-en.zip"}, {"files", QJsonArray{QJsonObject{{"name", "read-aloud-styles-en.zip"}, {"asset", "s"}, {"size", 10}, {"sha256", "00"}}}}};
    Ra r;
    if (!raStart(r, {ttsEntry(kQwen, QStringLiteral("Qwen3-TTS 1.7B (8-bit)"), QStringLiteral("qwen3-tts"), 50),
                     ttsEntry(QStringLiteral("big-tts"), QStringLiteral("Huge Voice Model"), QStringLiteral("qwen3-tts"), 100000000), asr, voices, styles},
                 true, kBody))
        return;
    writeText(stylesDir(QStringLiteral("en")) + QStringLiteral("/female1-e3x3.wav"), wav(24000, 2400));
    writeText(ai::modelsRoot() + QStringLiteral("/read-aloud-styles/en.new/female1-e1x1.wav"), wav(24000, 2400));
    writeText(ai::modelDir(QStringLiteral("pocket-tts-en")) + QStringLiteral("/pocket-tts.gguf"), QByteArray(3000, 'p'));
    writeText(ai::modelDir(QStringLiteral("kokoro-en")) + QStringLiteral("/kokoro.onnx"), QByteArray(1500, 'q')); // (0.102.0: Kokoro is gone)
    const QString voiceClip = voicesDir(QStringLiteral("en")) + QStringLiteral("/female1-neutral.wav");
    struct Seen {
        bool window = false, listed = false, noPacks = false, tooLarge = false, downloadOff = false, downloaded = false, askedNo = false, keptNo = false,
             removed = false, leftoverAsked = false, leftoversGone = false;
        QString fitText, detail, leftovers, rows, askText, message;
    } s;
    step(QStringLiteral("File > Options > General > AI Models > All Models..."));
    {
        ScopedWaiter waiter(OptionsDialog::staticMetaObject.className());
        withModal<OptionsDialog>(400, [&](OptionsDialog *d) {
            d->showSection(OptionsDialog::SGeneral, QStringLiteral("AI Models"));
            settle(300);
            if (auto *all = d->findChild<QPushButton *>(QStringLiteral("optAiAllModels")))
                QTest::mouseClick(all, Qt::LeftButton);
            settle(600);
            AiModelWindow *m = openModelWindow();
            s.window = m != nullptr;
            if (!m) {
                d->reject();
                return;
            }
            const QStringList ids = m->modelIds();
            s.rows = ids.join(QLatin1String(", "));
            s.listed = ids.contains(kQwen) && ids.contains(QStringLiteral("big-tts")) && ids.contains(QStringLiteral("asr-small"));
            s.noPacks = !ids.contains(QStringLiteral("voices-en")) && !ids.contains(QStringLiteral("styles-en"));
            s.fitText = m->rowText(QStringLiteral("big-tts"), 4) + QStringLiteral(" / ") + m->rowText(QStringLiteral("big-tts"), 5);
            s.tooLarge = s.fitText == QLatin1String("Does not fit / Not downloaded");   // (published: only the fit keeps it from Download)
            m->selectModel(QStringLiteral("big-tts"));
            settle(150);
            if (auto *det = m->findChild<QLabel *>(QStringLiteral("aiWindowDetail")))
                s.detail = det->text();
            auto *download = m->findChild<QPushButton *>(QStringLiteral("aiWindowDownload"));
            auto *remove = m->findChild<QPushButton *>(QStringLiteral("aiWindowRemove"));
            s.downloadOff = download && !download->isEnabled();
            shot(m, QStringLiteral("g05-does-not-fit"));
            // Download from the release (a folder here)
            m->selectModel(QStringLiteral("asr-small"));
            settle(150);
            clickButton(download);
            s.downloaded = waitFor([&] { return m->rowText(QStringLiteral("asr-small"), 5) == QLatin1String("Downloaded"); }, 30000);
            s.message = m->message();
            shot(m, QStringLiteral("g05-downloaded"));
            // Remove: the question; No keeps it, Yes removes it
            {
                ScopedWaiter ask(QMessageBox::staticMetaObject.className());
                withModal<QMessageBox>(300, [&](QMessageBox *b) {
                    s.askedNo = b->objectName() == QLatin1String("aiRemoveAsk");
                    s.askText = b->text();
                    b->button(QMessageBox::No)->click();
                }, 60, ask.alive);
                clickButton(remove);
                settle(300);
            }
            s.keptNo = QFileInfo::exists(ai::modelDir(QStringLiteral("asr-small")) + QStringLiteral("/model.bin"));
            {
                ScopedWaiter ask(QMessageBox::staticMetaObject.className());
                withModal<QMessageBox>(300, [](QMessageBox *b) { b->button(QMessageBox::Yes)->click(); }, 60, ask.alive);
                clickButton(remove);
                settle(300);
            }
            s.removed = !QFileInfo::exists(ai::modelDir(QStringLiteral("asr-small")) + QStringLiteral("/model.bin"))
                        && m->rowText(QStringLiteral("asr-small"), 5) == QLatin1String("Not downloaded");
            // the files of removed models
            auto *left = m->findChild<QTreeWidget *>(QStringLiteral("aiWindowLeftoverList"));
            QStringList labels;
            for (int i = 0; left && i < left->topLevelItemCount(); ++i) {
                labels << left->topLevelItem(i)->text(0);
                left->topLevelItem(i)->setCheckState(0, Qt::Checked);
            }
            s.leftovers = labels.join(QLatin1String(", "));
            shot(m, QStringLiteral("g05-leftovers"));
            {
                ScopedWaiter ask(QMessageBox::staticMetaObject.className());
                withModal<QMessageBox>(300, [&](QMessageBox *b) {
                    s.leftoverAsked = b->objectName() == QLatin1String("aiRemoveLeftoversAsk") && b->defaultButton() == b->button(QMessageBox::No);
                    b->button(QMessageBox::Yes)->click();
                }, 60, ask.alive);
                clickButton(m->findChild<QPushButton *>(QStringLiteral("aiWindowRemoveLeftovers")));
                settle(400);
            }
            s.leftoversGone = m->leftoverCount() == 0;
            m->close();
            settle(200);
            d->reject();
        }, 100, waiter.alive);
        chooseByMenu(r.w, QStringLiteral("options"));
        settle(600);
    }
    check(s.window, QStringLiteral("All Models... opens the download window"));
    check(s.listed && s.noPacks, QStringLiteral("it lists the models of every function, not the voice and style packs"), s.rows);
    check(s.tooLarge && s.downloadOff, QStringLiteral("a model larger than this computer can hold: \"Does not fit\", no Download"), s.fitText);
    check(s.detail.contains(QLatin1String("80 %")), QStringLiteral("... the detail names the rule and its figures"), s.detail);
    check(s.downloaded, QStringLiteral("Download fetches a model (checked by its SHA-256)"), s.message);
    check(s.askedNo && s.keptNo && s.askText.contains(QLatin1String("Test Speech Model")), QStringLiteral("Remove asks first; No keeps the model"), s.askText);
    check(s.removed, QStringLiteral("Remove and Yes: the model is gone, its row says \"Not downloaded\""));
    check(s.leftovers.contains(QLatin1String("pocket-tts")) && s.leftovers.contains(QLatin1String("kokoro-en")) && !s.leftovers.contains(QLatin1String("read-aloud")),
          QStringLiteral("the files of removed models: the old Pocket TTS and Kokoro, never the voice or style packs"), s.leftovers);
    check(s.leftoverAsked && s.leftoversGone, QStringLiteral("Remove These Files asks (No is the default); Yes removes them"));
    check(QFileInfo::exists(voiceClip) && QFileInfo::exists(stylesDir(QStringLiteral("en")) + QStringLiteral("/female1-e3x3.wav")),
          QStringLiteral("the voice and style packs are still there"));
    check(!QFileInfo::exists(ai::modelDir(QStringLiteral("pocket-tts-en")) + QStringLiteral("/pocket-tts.gguf"))
              && !QFileInfo::exists(ai::modelDir(QStringLiteral("kokoro-en")) + QStringLiteral("/kokoro.onnx")),
          QStringLiteral("the files of the removed models are gone"));
    fact(QStringLiteral("S-G05 the folders of the removed models after the removal"),
         QStringLiteral("pocket-tts-en %1, kokoro-en %2").arg(QFileInfo::exists(ai::modelDir(QStringLiteral("pocket-tts-en"))) ? QStringLiteral("stays") : QStringLiteral("gone"),
                                                                    QFileInfo::exists(ai::modelDir(QStringLiteral("kokoro-en"))) ? QStringLiteral("stays") : QStringLiteral("gone")));
    qunsetenv("QB_AI_MODEL_SOURCE");
    finishProject(r.w);
}

} // namespace cs
