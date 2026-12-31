#pragma once
// 0.99.0 (item 114): Read Aloud in the main window: the toolbar "Read Aloud" (Play/Pause, Stop and a Voice button with its menu),
// the sentence marked in the editor and the first click that opens File > Options > Read Aloud (core/ReadAloud.h has the reading).
//
// The Voice menu has three groups with headings (Voice, Style, Speed) and "Read Aloud Settings..." at the bottom; a choice the
// model in use cannot do is greyed out and its tool tip says why. The buttons follow the toolbar size setting (MainWindow).
#include "core/ReadAloud.h"

#include <QObject>
#include <QPointer>

class QAction;
class QLabel;
class QMenu;
class QSlider;
class QToolBar;
class QToolButton;

namespace qb {

class GripBar;
class MainWindow;
class TextEditor;

namespace readaloud {

class Controller : public QObject
{
    Q_OBJECT
public:
    // `editor` gives the text editor the writer works in (null when none)
    Controller(MainWindow *window, std::function<TextEditor *()> editor);

    GripBar *createBar();                   // the toolbar (made once)
    QAction *showAction() const { return m_show; }   // View > Toolbars > Read Aloud
    QAction *playAction() const { return m_play; }
    QAction *stopAction() const { return m_stop; }
    QToolButton *voiceButton() const { return m_voice; }
    QMenu *voiceMenu() const { return m_menu; }
    // 0.109.1 (item 408): the volume button and the slider it drops down (0 .. 200 %, 100 at first, kept between starts)
    QToolButton *volumeButton() const { return m_volumeButton; }
    QSlider *volumeSlider() const { return m_volumeSlider; }
    Session &session() const { return *m_session; }
    bool barShown() const;
    void setBarShown(bool on);

    // The Play/Pause button's work
    void playPause();
    void stopReading();
    // 0.100.0: the window or its project is closed: a reading that this window started stops (the session is the program's one)
    void stopForClose();
    ~Controller() override;
    // Can Play read now: the engine and a model for the language are installed
    bool ready() const;
    void fillMenu();                        // the Voice menu (also when it opens)
    QString tooltip() const;                // "Female 2 · Calm · Medium"

signals:
    void settingsRequested();               // File > Options > Read Aloud
    void barShownChanged(bool on);
    void message(const QString &text);
    void statusChanged(const QString &text);   // 0.103.1 (item 225): the lasting status ("" at the end)

public:
    QString statusText() const;

private:
    void emitStatus();
    QString m_lastStatus;
    void refresh();
    void start();
    bool fetchVoices(const Settings &s);    // 0.114.0: the voices are missing: they are fetched, and nothing can be read yet
    QMetaObject::Connection m_voicesConn;
    void markSentence(int start, int length);
    void clearMark();

    MainWindow *m_window = nullptr;
    std::function<TextEditor *()> m_editorOf;
    Session *m_session = nullptr;
    GripBar *m_bar = nullptr;
    QAction *m_play = nullptr, *m_stop = nullptr, *m_show = nullptr;
    QToolButton *m_voice = nullptr;
    QMenu *m_menu = nullptr;
    QToolButton *m_volumeButton = nullptr;
    QSlider *m_volumeSlider = nullptr;
    QLabel *m_volumeValue = nullptr;
    void showVolume(int percent);           // the button's icon, text and tool tip, the label beside the slider
    void keepVolume();                      // the slider's value into the settings (when it is let go and when the list folds up)
    QPointer<TextEditor> m_target;
    bool m_started = false;                 // this controller started the running reading
    Settings m_readingWith;                 // 0.106.2 (item 271): the settings the running reading started with
    QString m_textAtStart;                  // 0.106.2 (item 271): the document's text then (a change of format only is no change)
    bool m_checking = false;                // (STF4b) Play waits for the AI engine's load in a work thread
public:
    bool isChecking() const { return m_checking; }
private:
    QMetaObject::Connection m_docConn;
};

} // namespace readaloud
} // namespace qb
