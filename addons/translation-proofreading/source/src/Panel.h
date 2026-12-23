#pragma once
// The Translation Helper's panel (2.0, rebuilt): four panes. Input (a third), settings and operation (a sixth), output (a third)
// and explanation (a sixth). In the inspector they stand one above the other in that order; in the separate window the
// settings run across the top, input and output stand side by side, and the explanation runs across the bottom.
//
// The panel never works itself: it builds a Request in the main thread and hands it to the tool's one job queue (Jobs.h); a
// new input or another setting replaces the job that runs, Stop ends it, and the answer comes back by id (an answer of a
// replaced job is dropped). Nothing is carried over from run to run.
#include "Work.h"

#include <QHash>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTextBrowser>
#include <QTimer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QMenu;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QSplitter;

namespace tp {

class TranslateTool;
class Panel;

// The input: the usual editing; a single click that rests on a word for about a second shows words of a similar meaning.
class InputEdit : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit InputEdit(QWidget *parent);
    void setRestDelay(int ms) { m_rest.setInterval(ms); }
    int restDelay() const { return m_rest.interval(); }
    // Puts the text in as one edit: Undo brings the text that was there back.
    void replaceAll(const QString &text);
signals:
    void wordDoubleClicked(int position);
    void wordRested(int position, const QPoint &globalPos);
protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
private:
    QTimer m_rest;
    QPoint m_pressPos;
    int m_restPos = -1;
    QPoint m_restGlobal;
};

// The output: read only. A click on a word of a sentence offers other words; a click on a colored word of the lists under a
// single word offers "Use this word"; a double click shows the dictionary description of the word in the explanation.
class OutputView : public QTextBrowser
{
    Q_OBJECT
public:
    explicit OutputView(QWidget *parent);
    int charAt(const QPoint &viewportPos) const;   // the document position of the character there, -1: none
signals:
    void wordClicked(int position, const QPoint &globalPos);
    void wordDoubleClicked(int position);
    void linkClicked(const QString &href, const QPoint &globalPos);
protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
private:
    QPoint m_pressPos;
    QTimer m_clickTimer;   // a click waits for the double-click time: a double click is no click
    int m_clickPos = -1;
    QPoint m_clickGlobal;
};

class Panel : public QWidget
{
    Q_OBJECT
public:
    enum class Place { Inspector, Window };
    enum class Pane { Input, Settings, Output, Explanation };
    Panel(TranslateTool *tool, Place place, QWidget *parent);
    ~Panel() override;

    Place place() const { return m_place; }

    // ---- the text
    void setInput(const QString &text);        // as the program does it: no run follows until runNow() or a pause in typing
    QString inputText() const;
    QString resultText() const;                // the top output (what Copy and Into Editor give)
    InputEdit *input() const { return m_input; }
    OutputView *output() const { return m_output; }
    QTextBrowser *explanation() const { return m_explain; }

    // ---- the panes (for the layout and the checks)
    QWidget *pane(Pane p) const;
    QSplitter *mainSplitter() const { return m_split; }
    QSplitter *ioSplitter() const { return m_ioSplit; }          // the window: input beside output
    int zoomSteps(Pane p) const { return m_zoom.value(int(p), 0); }
    void zoomPane(Pane p, int steps);                              // Ctrl+wheel does this for the pane under the pointer
    QLabel *fixedLine() const { return m_fixed; }

    // ---- the settings pane
    QComboBox *inLanguageBox() const { return m_inLang; }
    QComboBox *outLanguageBox() const { return m_outLang; }
    QComboBox *styleBox() const { return m_style; }                // Correct / By meaning (translating)
    QComboBox *toneBox() const { return m_tone; }                  // Formal / Informal / Novel
    QComboBox *taskBox() const { return m_task; }                  // Proofreading / Translation / Automatic
    QCheckBox *contextBox() const { return m_contextBox; }         // 2.1: the text around the input in the editor goes along
    QPushButton *backButton() const { return m_back; }
    QPushButton *intoEditorButton() const { return m_into; }
    QPushButton *copyButton() const { return m_copy; }
    QPushButton *stopButton() const { return m_stop; }
    QPushButton *windowButton() const { return m_window; }
    // what a writer's choice in a drop-down does (the checks use these)
    void chooseInLanguage(const QString &code);                    // "auto" or a code
    void chooseOutLanguage(const QString &code);
    void chooseStyle(const QString &id);                           // "correct", "meaning"
    void chooseTone(const QString &id);                            // "formal", "informal", "novel"
    void chooseTask(const QString &id);                            // "auto", "proofread", "translate"

    void chooseContext(bool on);
    // 2.1: the strip that is there while DeepL translates (File > Options > Translation Helper): the text goes to the internet, when the
    // writer presses its button and never by itself
    QFrame *onlineStrip() const { return m_online; }
    QLabel *onlineText() const { return m_onlineText; }
    QPushButton *sendButton() const { return m_send; }
    QPushButton *onlineOffButton() const { return m_onlineOff; }
    bool isHeld() const { return m_held; }         // the text in the input has not been sent
    // the text around the input that the last run had with it (found in the editor)
    const Around &around() const { return m_around; }

    // ---- operation
    bool isBusy() const { return m_busy; }
    QString status() const;
    QLabel *statusLabel() const { return m_status; }
    QProgressBar *progressBar() const { return m_progress; }
    QStringList notes() const { return m_out.notes; }
    const Outcome &outcome() const { return m_out; }
    bool hasResult() const { return m_hasResult; }
    int typingPause() const;
    // a pause in typing has not run out yet
    bool runPending() const { return m_pause.isActive(); }
    // other words for a word of a sentence of the output: the blocking version for the checks
    struct WordPlace {
        int unit = -1, word = -1, segment = -1;
        QString text;
    };
    WordPlace wordAt(int position) const;
    void applyAlternative(int unit, const Alternative &a);
    void toggleSegment(int unit, int segment);
    // a single word: the clicked word of the lists becomes the top output
    void useWord(const QString &word);
    // the dictionary description of a word, in the explanation pane
    void describe(const QString &lang, const QString &word);
    void describeInput(int position);
    void describeOutput(int position);
    // the similar words for the word of the input at that position, as the click shows them
    QList<WordClass> similarAt(int position, QString *word = nullptr, QString *lang = nullptr) const;
    // the transient languages of Translate back: the settings come back with the next input
    bool isTransient() const { return m_transient; }

    // The state of another panel (the text, the result): the panel that takes the work over when the window opens or closes.
    void takeOver(Panel *other);
    void reloadSettings();             // models, rules and languages after File > Options or the update (works again)
    void reloadSettingsQuietly();      // the drop-downs show the settings (another panel changed them); no work follows
    void moveToWindow();               // the window button of the inspector
    void moveToInspector();            // the window button of the window

public slots:
    void runNow();                     // starts at once (no pause)
    void translateOnline();            // DeepL: sends the text
    void stop();
    void translateBack();
    void putIntoEditor();
    void copyResult();

signals:
    void finished();                   // a run ended (also stopped or failed)
    void explanationShown();           // a dictionary description arrived in the explanation pane
    void otherWordsShown(int count);   // the menu of other words for a word of the output has its words (or none)
    void similarShown(const QString &word, int classes);   // the input's similar words were shown for the clicked word

protected:
    void showEvent(QShowEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    bool eventFilter(QObject *watched, QEvent *e) override;

private:
    struct DictionaryNote;
    void buildInspectorLayout();
    void buildWindowLayout();
    QWidget *buildSettingsPane();
    void fillLanguageBoxes();
    void syncBoxesFromSettings();
    void settingChanged();             // the writer chose something: save, then work again
    void userTyped();
    void startWork(bool send = false);   // `send`: the writer asked for this text to go to DeepL
    bool buildRequest(Request *r, QString *problem, bool send);
    QWidget *buildOnlineStrip();
    void findAround();
    void deliver(quint64 gen, const Outcome &o);
    void applyOutcome(const Outcome &o);
    void setStatus(const QString &text);
    void setBusy(bool busy);
    void updateButtons();
    void updateNotice();
    void render();
    void renderSingle(QTextCursor &c, const QTextCharFormat &plain);
    QString unitText(int unit) const;
    void outputClicked(int position, const QPoint &globalPos);
    void closeWordMenu();
    bool resultOutdated() const;
    void listClicked(const QString &href, const QPoint &globalPos);
    void inputRested(int position, const QPoint &globalPos);
    QString slotName() const { return QStringLiteral("main"); }
    void saveSplitters();
    void applyZoom();
    void resetTransient();
    QString languageOfInput() const;
    QString inputWordAt(int position, QString *langOut) const;
    void showSimilarMenu(int position, const QPoint &globalPos, const QString &word, const QList<WordClass> &classes);
    QString htmlFor(const WordInfo &info) const;
    QString posLabel(const QString &pos, const QString &gender) const;

    TranslateTool *m_tool;
    Place m_place;
    // the panes
    QWidget *m_inputPane = nullptr, *m_settingsPane = nullptr, *m_outputPane = nullptr, *m_explainPane = nullptr;
    QScrollArea *m_settingsScroll = nullptr;
    QWidget *m_settingsBody = nullptr;
    InputEdit *m_input = nullptr;
    OutputView *m_output = nullptr;
    QTextBrowser *m_explain = nullptr;
    QLabel *m_fixed = nullptr, *m_status = nullptr, *m_notesLabel = nullptr, *m_noticeText = nullptr;
    QWidget *m_notice = nullptr;
    QPushButton *m_noticeButton = nullptr;
    QFrame *m_online = nullptr;
    QLabel *m_onlineText = nullptr;
    QPushButton *m_send = nullptr, *m_onlineOff = nullptr;
    QProgressBar *m_progress = nullptr;
    QSplitter *m_split = nullptr, *m_ioSplit = nullptr;
    QComboBox *m_inLang = nullptr, *m_outLang = nullptr, *m_style = nullptr, *m_tone = nullptr, *m_task = nullptr;
    QCheckBox *m_contextBox = nullptr;
    Around m_around;                    // 2.1: where the input stands in the editor's text ...
    QString m_aroundFor;                // ... and the input it was found for (it stays while the writer works on that text here)
    QPushButton *m_back = nullptr, *m_into = nullptr, *m_copy = nullptr, *m_stop = nullptr, *m_window = nullptr;
    bool m_sized = false;
    QHash<int, int> m_zoom;
    QHash<int, int> m_baseSize;        // the font size of each pane before zooming
    // the work
    bool m_busy = false;
    bool m_programmatic = false;       // the program, not the writer, changes the input
    bool m_transient = false;          // Translate back: the languages of this run are not the settings
    QString m_transientIn, m_transientOut;
    quint64 m_gen = 0;                 // the job whose answer counts
    quint64 m_job = 0;                 // its number in the queue
    bool m_stopped = false;
    QTimer m_pause;
    Outcome m_out;
    std::shared_ptr<ResultCache> m_cache = std::make_shared<ResultCache>(); // (item 200) of the sentences worked on
    bool m_hasResult = false;
    bool m_sending = false;            // the job that runs may send the text to DeepL
    bool m_held = false;               // the text waits for the writer to press the button; a result on show is an older one
    QString m_onlineKey, m_onlineStatus;   // what DeepL's result on show was made for, and its status line
    QPointer<QMenu> m_wordMenu;
    int m_altRequest = 0;
    quint64 m_resultSerial = 0;        // changes with every result that is shown, and when it is cleared (TRANSLATION-3)
    quint64 m_describeSerial = 0;      // the lookup whose answer counts (TRANSLATION-4)
    quint64 m_similarSerial = 0;
};

} // namespace tp
