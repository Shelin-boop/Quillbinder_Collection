#pragma once
// The system test (crash safety and usability), stage 1: shared parts.
// Specification: the project document claude/quillbinder-test-procedure-crashsafe.md (revision of
// 2026-11-08 for 0.63.0). Each case runs in a child process of its own (qb_crashsafe_tests --case
// <id> <dir>); packaging/android/android-system-test.sh starts them, then a fresh process checks what the case left
// (--verify <dir>: G1, G2, G3, G4).
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "text/Tables.h"
#include "tools/ToolApi.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QAction>
#include <QApplication>
#include <QMessageBox>
#include <functional>
#include <memory>
#include <vector>

#include "cs_plat.h"   // 0.99.0: what differs between Linux and Windows

class QTextDocument;

namespace qb {
class MainWindow;
class TextEditor;
class EditorPane;
class BinderPanel;
}

namespace cs {

using namespace qb;

// ---------------------------------------------------------------- the case and its results
struct Ctx {
    QString id;        // "S-T01"
    QString dir;       // the case's result folder
    QString work;      // its working folder (fixture copies)
    QString fixtures;  // the golden fixtures of the run
    QString buildDir;  // where the program and the tests were built
    QString sourceDir; // the repository
    bool quick = true; // QB_CS_PROFILE=quick (standard) or full
    bool encrypted = false; // an id ending in "e" (0.99.0): the project copies are encrypted (switch 2 on)
    bool smoke = false; // QB_CS_PROFILE=smoke: quick, with the shortest typing runs and loops (a shakedown)
    quint32 seed = 1;  // QB_CS_SEED or derived from the case id
    int failures = 0;
    int passes = 0;
    QJsonObject facts; // recorded observations (written to facts.json)
};
Ctx &ctx();

void check(bool ok, const QString &what, const QString &detail = QString());
// a speed goal (the user, 2026-12-31: one that is missed by a little does not hold up a release): missed, it is a line "GOAL" of the log and
// a word in the run's summary, no failure. What the writer would notice, or a text that is lost, is a check() with its own hard limit beside it
void goal(bool ok, const QString &what, const QString &detail = QString());
void note(const QString &s);
void fact(const QString &key, const QJsonValue &v);   // an observation for the report
void step(const QString &s);                          // crash::note + a line in the log
// the events let through, at most every 200 ms, in the component cases (C-...) and S-E05, which call the libraries in
// loops of their own: G2's watchdog then reports one operation that holds the thread, not the harness's loop
void heartbeat();
void settle(int ms = 150);
void leaveWindowsOpen(bool on);   // a window nobody answers is closed after a while (UNANSWERED); on: not now
bool waitFor(const std::function<bool()> &cond, int ms);
void shot(QWidget *w, const QString &name);
QString readText(const QString &file);
bool writeText(const QString &file, const QByteArray &data);
// 0.64.2: the project file in a folder (unpacked backup, copy): never settings/spare-copy.qbx
QString projectFileIn(const QString &dir);
bool copyTree(const QString &from, const QString &to);
QString runTool(const QString &program, const QStringList &args, int *rc = nullptr, int ms = 120000);

// alive: when given, the answer waits only while *alive is true (see BoxText)
// (from the Android copy, 2026-11-16: on the tablet a window may come late, and a waiter of an earlier step then answered a
// later step's window with references to variables gone by then (U-04 crashed so on 2026-11-14, run 43648133653).
// So (second form, run 43856407155): waiters of one kind of window answer in the order they were armed (an open
// dialog's waiter before the save dialog's waiter armed after it); step() and a new waiter of the same kind end the
// waiters that have already looked for their window in vain (those of an earlier action), not those armed just before.
std::shared_ptr<bool> newWaiter(const char *kind);
bool waiterMayAct(const char *kind, const std::shared_ptr<bool> &alive); // the oldest pending waiter of its kind
QString visibleWindowsText();   // (Windows 0.100.0) the visible top-level windows: class, object name and title
void waiterLooked(const std::shared_ptr<bool> &alive);                   // it looked once and found nothing
void waiterDone(const char *kind, const std::shared_ptr<bool> &alive);
void endWaiters();
template <typename T>
void withModalTry(int delayMs, std::function<void(T *)> fn, int tries, std::shared_ptr<bool> alive)
{
    QTimer::singleShot(delayMs, qApp, [fn, tries, alive] {
        if (alive && !*alive)
            return;   // the step that waited for the window is over
        const char *kind = T::staticMetaObject.className();
        if (!alive || waiterMayAct(kind, alive))
            for (QWidget *tl : QApplication::topLevelWidgets())
                if (auto *d = qobject_cast<T *>(tl))
                    if (d->isVisible()) {
                        waiterDone(kind, alive);
                        fn(d);
                        return;
                    }
        if (alive)
            waiterLooked(alive);
        if (tries > 0) {
            withModalTry<T>(150, fn, tries - 1, alive);
            return;
        }
        waiterDone(kind, alive);
        // (Windows 0.100.0) which window was awaited, and which ones were there instead
        note(QStringLiteral("(the expected window did not open: %1; on the screen: %2)").arg(QLatin1String(kind), visibleWindowsText()));
    });
}
template <typename T>
void withModal(int delayMs, std::function<void(T *)> fn, int tries = 100,   // about 15 s (shakedown 2026-11-09: 6 s was too short)
               std::shared_ptr<bool> alive = nullptr)
{
    withModalTry<T>(delayMs, fn, tries, alive ? alive : newWaiter(T::staticMetaObject.className()));
}

// The text of a box answered by answerBoxLater: the answer waits only while this variable lives. (2026-11-12, S-I10:
// a box that never came left its answer waiting 15 s; it wrote into a variable gone out of scope, which corrupted the
// stack and later the heap, and it would have answered a box of another step.)
class BoxText : public QString
{
public:
    BoxText() : alive(std::make_shared<bool>(true)) {}
    ~BoxText() { *alive = false; }
    BoxText(const BoxText &) = delete;
    BoxText &operator=(const BoxText &) = delete;
    using QString::operator=;
    std::shared_ptr<bool> alive;
};

// A waiter that ends with the scope that armed it (from the Android copy): for a waiter whose answer writes into
// that scope's variables (a loop over windows: U-04, U-05). On the tablet a window may come after its loop step is
// over; such a late answer wrote into a dead variable (U-04's SIGSEGV, runs 43856407155 and 43870845331).
class ScopedWaiter
{
public:
    explicit ScopedWaiter(const char *kind) : alive(newWaiter(kind)) {}
    ~ScopedWaiter() { *alive = false; }
    ScopedWaiter(const ScopedWaiter &) = delete;
    ScopedWaiter &operator=(const ScopedWaiter &) = delete;
    std::shared_ptr<bool> alive;
};

// (from the Android copy, 2026-11-16; one harness since Android 0.100.0) a window is hidden before it is deleted, as the
// program closes its windows before deleting them. On Android a window that disappears makes another one active at
// once, and a main window half deleted answered that change of focus (U-05 crashed so on 2026-11-14).
void dropWindow(QWidget *w);
// (Android 0.93.2; one harness since Android 0.100.0) File > Save As on a tablet asks the format first (MainWindowFormat.cpp,
// chooseSaveAs): the question is answered with the format of `path` (".scriv": Scrivener 3, else the program's own), before
// the file window that fileDialogLater answers. Nothing happens elsewhere (no such question there).
void formatQuestionLater(int ms, const QString &path);

// ---------------------------------------------------------------- G5, G6
void installMessageCounter();          // G6: qFatal / qCritical and the listed warnings fail
void finishMessages();                 // writes the counts, fails the case on G6
void checkCleanWindows(QWidget *main); // G5
// F1 (item 160): the plug-in object of a writing tool. On Android a cast from the tool's interface to its QObject fails across the
// libraries (the interface is defined in a header only: each library has its own type information), so the object the plug-in
// loader gave is taken there (PluginManager::toolObject), as the program does (ToolHost)
QObject *toolObjectOf(tools::ToolInterface *t);

// ---------------------------------------------------------------- the writer's text (AT) and typing (TM)
QStringList atParagraphs(quint32 seed, int words, bool german = false);
// text for the outside sender: only characters a German keyboard gives without AltGr or dead keys
QString gateText(quint32 seed, int chars);
// TM: types `text` at the end of the editor's document like a writer (chunks, corrections,
// overtyping, undo and redo); returns the text the document should end with (raw, with U+2029)
QString typeLikeWriter(TextEditor *e, const QString &text, quint32 seed);
void keysInto(QWidget *w, const QString &text);   // plain key events, '\n' = Return

// ---------------------------------------------------------------- G7 typing gates (outside sender)
struct GateResult {
    QString label, profile, result;   // result: "Pass fast", "Pass slow", "Fail"
    int sent = 0, handled = 0;
    bool textOk = false;
    double median = 0, p95 = 0, p99 = 0, largest = 0, throughput = 0;
    int backlog = 0;
    QString line;
};
// Sends keys from outside (tests/crashsafe/sender.py through XTest) into the focused editor for
// `seconds` with the profile ("slow", "fast"), measures key-to-screen, compares the text.
// asCheck false (F1, S-D05's speed ramp): the result is a note, not a check; the caller judges it (a step above the speed that
// holds ends the ramp and is no failure)
GateResult typingGate(TextEditor *e, const QString &profile, int seconds, const QString &label, bool asCheck = true);
// the app: notes when key presses are handled and when the editor's viewport is painted
class CsApp : public QApplication
{
public:
    CsApp(int &argc, char **argv) : QApplication(argc, argv) {}
    bool notify(QObject *o, QEvent *e) override;
};
qint64 nowNs();

// ---------------------------------------------------------------- the program in this process
void setUpProgram();   // style, icons, settings for the tests, plugins, crash handlers
// a main window (shown, active) with the project at `path` (.qbx, .scriv or .scrivx)
MainWindow *openWindow(const QString &path, int w = 1400, int h = 950);
TextEditor *showDoc(MainWindow *w, BinderItem *it);   // in the active pane, as a single document
EditorPane *visiblePane(MainWindow *w);
QList<EditorPane *> visiblePanes(MainWindow *w);
QAction *action(MainWindow *w, const QString &name);
// a menu entry chosen the way the writer does: the menu bar, then each entry by mouse
bool chooseMenu(MainWindow *w, const QStringList &path);
// the same for the menu bar entry of an action (found by its object name)
bool chooseByMenu(MainWindow *w, const QString &actionName);
QStringList menuPathOf(MainWindow *w, const QString &actionName);
// the text's right-click menu at a position; the entry chosen by mouse. "" = only open and close
bool rightClickChoose(TextEditor *e, int position, const QString &entry, QStringList *entries = nullptr);
// 0.105.0: the same on any widget at `pos` (a toolbar's menu)
bool rightClickChooseOn(QWidget *w, const QPoint &pos, const QString &entry, QStringList *entries = nullptr);
BinderItem *itemByTitle(Project *p, const QString &title);
QList<BinderItem *> textItems(Project *p, BinderItem *under = nullptr);
QString rawText(QTextDocument *d);
QString firstDifference(const QString &a, const QString &b, int context = 80);   // "" when equal

// ---------------------------------------------------------------- fixtures (section 4.3)
// FX-1 "Novel" (stage 1: without mind map, objects, collections, templates), FX-2 "Big"
bool buildFixtures(const QString &dir);
// a fresh copy of a fixture in the case's working folder; returns the path to open
QString fixtureCopy(const QString &name);   // "fx1-qb", "fx1-scriv", "fx2-scriv", "fx2-qb"
QImage testPicture(int w, int h, QRgb color = 0xff4477aa);
int insertPicture(Project *p, BinderItem *it, QTextDocument *d, int position, const QImage &img);
QString tableShape(QTextDocument *d);   // tables and figures as text (G3 model)
// stage 2: projects made by code
std::unique_ptr<Project> projectFromTemplate(const QString &dir, const QString &name, const QString &templateId);
void fillText(Project *p, BinderItem *it, const QStringList &paras);   // paragraphs at the end of its text
void fillNovelInto(Project *p);                                        // FX-1's content
void fillBigInto(Project *p, int chapters, int scenes, int sceneWords); // FX-2's generator
QObject *speechToolObject();   // the speech add-on's tool (cs_sync.cpp), nullptr when not loaded
QString runsOf(QTextDocument *d);                                      // the format runs as G3 sees them

// ---------------------------------------------------------------- stage 2: system cases (cs_sys_common.cpp)
bool menuPath(MainWindow *w, const QString &path);          // "Documents > Convert > Convert to Folder"
void clickLater(int ms, const QString &buttonText, int tries = 40);   // a button of the next window, by its text
void answerBoxLater(int ms, QMessageBox::StandardButton button, BoxText *text = nullptr);
void fileDialogLater(int ms, const QString &path, bool *asked = nullptr);
void closeDialogsLater(int ms);                             // rejects every open dialog
BinderPanel *binderOf(MainWindow *w);
void selectItems(MainWindow *w, const QList<BinderItem *> &items);
QString projectPathOf(Project *p);
// 0.99.0 (cs_enc099.cpp): the run's keys in this home, an encrypted copy, the cases of the new families
void encryptionSetUp();
bool encryptFixtureAt(const QString &openPath);
void caseSZ01();
void caseSZ02();
void caseSZ03();
void caseSZ04();
void caseSZ05();
void caseSZ06();
void caseSZ07();
void caseSZ08();
// Android's own cases (cs_android.cpp, 2026-11-16; one harness since Android 0.100.0)
void caseAF01();
void caseAA01();
void caseAK01();
void caseAK02();
void verifyDecryptCut(const QString &caseDir); // the check after A-K02, in the app's next start
void caseAH01();
// (Android 0.106.0, item 346) steps done from outside by the script (cs_android2.cpp's outside()): true when the script answered
bool outsideSteps(const QStringList &steps, int waitMs);
QImage screenPicture(const QString &name);                 // the whole screen, as Android shows it
int shownAsDrawn(QWidget *part, const QImage &screen);     // how much of it the screen shows as the program draws it (percent)
// F1 (item 159): seven more of Android's own (cs_android2.cpp; needs "O": steps from outside, "C": a planned crash)
void caseAU01();
void caseAE01();
void caseAM01();
void caseAR01();
void caseAS01();
void caseAH02();
void caseAC01();
void caseAW01();   // (Android 0.106.0, item 346)
void caseAW02();
void caseAW03();
void caseAW04();   // (Android 0.109.2) the on-screen keyboard and the panes
void caseAW05();   // (Android 0.109.2) every entry of the View menu, with a finger
void caseAW06();   // (Android 0.109.2) Enter on the on-screen keyboard
void caseAW07();   // (Android 0.109.2) the words of the on-screen keyboard
// (Android 0.109.2, cs_hands.cpp) every menu and what the menus open, with a finger (0), a pen (1) or a mouse (2), in `parts` parts;
// and focus mode with all three
void handsCase(int tool, int part, int parts);
void focusCase();
void caseAW09();   // (Android 0.111.0) what was changed on two devices, answered by hand
void caseAW10();   // (Android 0.112.0) the papers of a project, set by hand
void caseAW11();   // (Android 0.113.0) a key for every project: its windows, by hand
void caseAW12();   // (Android 0.114.0) Project > Check and Clean Up..., by hand
void caseAW13();   // (Android 0.115.0) the color buttons of the format bar, by hand
void caseAW14();   // (Android 0.115.0) the login of a sync server, by hand
void caseAW15();   // (Android 0.116.0) the world of a series, by hand
void caseAW16();   // (Android 0.116.0) the revision pass, by hand
void caseAW17();   // (Android 0.116.0) who appears where, the plot grid, and the timeline, by hand
void caseAW18();   // (Android 0.116.0) documents dragged with a finger and a pen
// (cs_android2.cpp) the program is told that the emulated tablet has no keyboard of its own, so that it asks for the on-screen one; and where that one has a
// letter or the space, for a tap from outside (English, the tablet lying)
void noKeyboardAttached(bool none);
QPoint keyFor(qb::MainWindow *w, QChar c);
void caseAW08();   // (Android 0.109.2) a window that opens is on the screen
void caseAR02();   // (Android 0.106.0, item 162)
void caseAI01();   // (Android 0.106.0, item 34)
void caseAR03();   // (Android 0.106.0, item 162)
void plannedCrashStart(const QString &caseDir);                         // the check afterwards of a planned crash (A-C01)
void plannedCrashChecks(const QString &caseDir, QStringList *crashes);   // ... takes its one report out of `crashes`
void caseSH01();
void caseSH02();
void caseSH03();
void caseSH04();
void caseSH05();
void caseSH06();
void caseSH07(); // 0.105.0 (item 251)
void caseSG01();
void caseSG02();
void caseSG03();
void caseSG04();
void caseSS01();
void caseSS02();
void caseSS03();
void caseU21();
void caseU22();
void caseU23();
void caseU24();
void caseU25();
void caseU26();
void caseX13();
void caseX14();
void caseX15();
void caseX16();
void caseSJ01();
void caseSJ02();
void caseSJ03();
void caseSJ04();
void caseSJ06();                          // Read Aloud with a small voice chosen
void caseSJ05();                          // the .qbx, or the .scriv
// 0.100.0 (cs_new0100.cpp): Read Aloud's page, presets, pronunciation, engine choice, 0.99.0's settings; the download window
void caseSJ07();
void caseSJ08();
void caseSJ09();
void caseSJ10();
void caseSJ11();
void caseSG05();
// 0.100.0 (cs_new0100b.cpp): Speech Transcription 1.11, the mind map's mouse, full messages, the parts, the dictionaries
void caseSR06();
void caseSR07();
void caseSI13();
void caseSI14();
void caseU30();
void caseU31(); // 0.105.0 (item 249)
// 0.106.0 (cs_new0106.cpp): toolbars at the panes' sides (254), the turned boxes (254), the icon bar's standard set and Shelin's (256, 257),
// full screen without the menu bar (258)
void caseU32();
void caseU33();
void caseU34();
void caseU35();
void caseSA09();
// 0.100.0 (cs_new0100c.cpp): Translation Helper 2.0
void caseSA08();
// 0.99.0 (cs_livesync.cpp): Live Sync between real programs; (cs_new099d.cpp) three things of the version through the window
void caseSF01();
void caseSF02();
void caseSF03();
void caseSF04();
void caseSF05();
void caseSF06();
void caseSF07();
void caseSF08();
void caseSF16();
void caseAL01(); // (Android 0.111.0)
void caseAL02(); // (Android 0.112.0)
void caseSF09(); // 0.105.0 (item 250, Co-Op)
void caseSF10();
// rc8 (cs_livesync.cpp, item 278): the Quillbinder PIN, the whole way, in the real program
void caseSQ01();
// rc8 (cs_livesync.cpp, item 277): the toolbars and full screen in KWin's Wayland session, pointer and keys through KWin
void caseX17();
void caseX18();
// rc8 (cs_livesync.cpp, items 272 to 274): two computers; the agent of the other one
void caseSF11();
void caseSF12();
void caseSF13();
void caseSF14();
void caseSF15();
int remoteAgent(quint16 port);
void caseU27();
void caseU28();
void caseU29();
MainWindow *reopenWindow(MainWindow *w);                    // save, close, open again (deletes w)
QString docText(Project *p, BinderItem *it);
QString pdfToText(const QString &pdf, bool layout = false);
QByteArray zipFile(const QString &zip, const QString &name);
QString variant();                                          // QB_CS_VARIANT of a sub-run
// runs this case again in a fresh home (QB_CS_VARIANT=name; env: more variables, a null value removes one);
// returns its failures (-1: it did not end), the FAIL lines in *summary
int subCase(const QString &variantName, const QMap<QString, QString> &env = {}, QString *summary = nullptr);
// (Android 0.110.0) the second half of a case that needs a new start of the app: the tablet's script starts the case once more after
// this one ended, as "<case>@<variant>", and counts its checks as those of a case of its own; keepData: with the app's settings and
// data as this start leaves them (a restart), otherwise with none
void nextStart(const QString &variantName, bool keepData = true);
bool realDrag(QWidget *from, const QPoint &a, QWidget *to, const QPoint &b);
// the start dialog (File > New Project): a template, a name, a folder, the format; Create (cs_sys_projects.cpp)
void startDialogLater(int ms, const templates::Info &t, const QString &name, const QString &folder, bool scrivener, bool *done);   // the mouse through xdotool
QPoint binderPoint(MainWindow *w, BinderItem *it);          // the item's row in the binder (shown)
void typeInto(QWidget *w, const QString &text);

// ---------------------------------------------------------------- ZIP files and packages (cs_zip.cpp, from the Android copy)
struct ZipPart {
    QString name;
    QByteArray data;
    bool badCrc = false;
};
bool writeStoredZip(const QString &out, const QList<ZipPart> &parts);
bool zipWithEntries(const QString &out, const QStringList &entries); // "name=text", "crc:name=...", "cut:name=..."
bool makeAddonPackage(const QString &folder, const QString &out);     // as tools/make-package.py addon
QString jfkSample();   // whisper.cpp's sample recording: beside the build or in the installed part (cs_sync.cpp)
bool makeCorePackage(const QByteArray &binary, const QString &binaryName, const QString &version, const QString &runtime,
                     const QString &out);                              // as tools/make-package.py core
bool makeBundle(const QString &id, const QString &name, const QString &version, const QStringList &packages,
                const QString &out);                                   // as tools/make-package.py bundle

// ---------------------------------------------------------------- fault injection (cs_faults.cpp, libqbfault.so)
QString faultLibrary();                               // <build>/tests/libqbfault.so
bool faultsLoaded();                                  // this process runs with the library (LD_PRELOAD)
QMap<QString, QString> faultEnv(const QString &dir);  // LD_PRELOAD, QB_FAULT_CTL, QB_FAULT_LOG for a sub-run
void setFaults(const QStringList &rules);             // "<op> <path part> <errno> [<after> [<times>]]"
void clearFaults();
QStringList firedFaults(bool reset = true);           // the faults that hit since the last reset
bool runUnderFaults();                                // true: the case ran in a sub-run with the library
QString modelDifference(const QJsonObject &a, const QJsonObject &b);   // "" when equal (silent compareModels)
QString scrivUuidOf(const QString &id);               // the UUID an item has in the .scriv (as the program writes it)

// ---------------------------------------------------------------- G3 model, G4, the verify step
// Saves, writes model.json (every item: title, text, format runs, notes, synopsis, label, status,
// keywords, tables, figures; the project's own settings), closes the project.
bool finishProject(MainWindow *w);
bool writeModel(Project *p);
QJsonObject modelOf(Project *p, bool reduced);   // reduced: what a .scriv read afresh must give back
int compareModels(const QJsonObject &want, const QJsonObject &got, const QString &what);
int verifyCase(const QString &caseDir);   // a fresh process: G1, G2, G3, G4

// ---------------------------------------------------------------- the cases
struct Case {
    QString id;
    QString title;
    int estQuickSec;
    int estFullSec;
    QString needs;   // "", "S" (whisper + add-on), "L" (LibreOffice), "A" (add-ons); Android: "T" (the translation
                     // add-on and a model, fetched by the script), "K" (killed from outside), "H" (Home, then killed),
                     // "O" (steps from outside, cs_android2.cpp), "C" (a planned crash), "W" (2560 x 1600 pixels, 2 a unit)
                     // or "D" (the screen of a Lenovo Idea Tab Pro: 2944 x 1840, 2 a unit), set before the app starts
    std::function<void()> run;
    bool verify;     // a project is left for the verify step
};
// 0.90.0 (cs_new090.cpp): what came after 0.64.2
void caseC43();
void caseSN01();
void caseSN02();
void caseSN03();
void caseSN04();
void caseSN05();
const std::vector<Case> &cases();   // every case, one list (crashsafe/cs_list.cpp)
// a count for a loop: n in quick and full, at most `smokeMax` (at least 1) in a smoke run
int sized(int n, int smokeMax = 3);

// case groups (cs_tables.cpp, cs_cases.cpp, cs_process.cpp)
void caseC28();
void caseST01();
void caseST02();
void caseST03();
void caseST04();
void caseST05();
void caseC27();
void caseSW15();
void caseSW18();
void caseSI11();
void caseSL06();
void caseSR01();
void caseSD01();
void caseSY01();
void caseSY02();
void caseSY03();
void caseSR05();
void caseX02();
void caseX03();

// stage 2 (2026-11-09): cs_component.cpp ...
void caseC01();
void caseC02();
void caseC03();
void caseC04();
void caseC05();
void caseC06();
void caseC07();
void caseC08();
void caseC09();
void caseC10();
void caseC11();
void caseC12();
void caseC13();
void caseC14();
void caseC15();
void caseC16();
void caseC17();
void caseC18();
void caseC19();
void caseC20();
void caseC21();
void caseC22();
void caseC23();
void caseC24();
void caseC25();
void caseC26();
void caseC29();
void caseC30();
void caseC31();
void caseC32();
void caseC33();
void caseSP01();
void caseSP02();
void caseSP03();
void caseSP04();
void caseSP05();
void caseSP06();
void caseSP07();
void caseSB01();
void caseSB02();
void caseSB03();
void caseSB04();
void caseSB05();
void caseSB06();
void caseSB07();
void caseSB08();
void caseSB09();
void caseSB10();
void caseSB11();
void caseSW01();
void caseSW02();
void caseSW03();
void caseSW04();
void caseSW05();
void caseSW06();
void caseSW07();
void caseSW08();
void caseSW09();
void caseSW10();
void caseSW11();
void caseSW12();
void caseSW13();
void caseSW14();
void caseSW16();
void caseSW17();
void caseSW19();
void caseSK01();
void caseSK02();
void caseSK03();
void caseSK04();
void caseSK05();
void caseST06();
void caseSV01();
void caseSV02();
void caseSV03();
void caseSV04();
void caseSV05();
void caseSV06();
void caseSV07();
void caseSV08();
void caseSV09();
void caseSV10();
void caseSV11();
void caseSI01();
void caseSI02();
void caseSI03();
void caseSI04();
void caseSI05();
void caseSI06();
void caseSI07();
void caseSI08();
void caseSI09();
void caseSI10();
void caseSO01();
void caseSO02();
void caseSO03();
void caseSO04();
void caseSO05();
void caseSO06();
void caseSC01();
void caseSC02();
void caseSC03();
void caseSC04();
void caseSC05();
void caseSC06();
void caseSM01();
void caseSM02();
void caseSM03();
void caseSM04();
void caseSM05();
void caseSM06();
void caseSL01();
void caseSL02();
void caseSL03();
void caseSL04();
void caseSL05();
void caseSL07();
void caseSR02();
void caseSR03();
void caseSR04();
void caseSA01();
void caseSA02();
void caseSA03();
void caseSA04();
void caseSA05();
void caseSA06();
void caseSD02();
void caseSD03();
void caseSD04();
void caseSD05();
void caseSY04();
void caseSE01();
void caseSE02();
void caseSE03();
void caseSE04();
void caseU01();
void caseU02();
void caseU03();
void caseU04();
void caseU05();
void caseU06();
void caseU07();
void caseU08();
void caseU09();
void caseU10();
void caseU11();
void caseU12();
void caseU13();
void caseU14();
void caseU15();
void caseU16();
void caseU17();
void caseU18();
void caseU19();
void caseX01();
void caseX04();
void caseX05();
void caseX06();
void caseX07();
void caseX08();
void caseX09();
// the four areas added on 2026-11-09 (cs_faults.cpp, cs_roundtrip.cpp, cs_process.cpp)
void caseC34();
void caseC35();
void caseC36();
void caseC37();
void caseC38();
void caseC39();
void caseSD06();
void caseSP08();
void caseSE05();
void caseX10();
void caseX11();
void caseX12();
// 0.64.1 (2026-11-09): the external audit's fixes (cs_audit.cpp)
void caseC40();
void caseC41();
void caseC42();
void caseSP09();
void caseSI12();
void caseSL08();
void caseSA07();
void caseU20();

} // namespace cs
