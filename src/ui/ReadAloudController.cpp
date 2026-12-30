#include "ui/ReadAloudController.h"

#include <QPointer>

#include "core/AiEngine.h"
#include "core/ReadAloudPresets.h"
#include "ui/AiDownloads.h"
#include "ui/GripBar.h"
#include "core/ItemIcons.h"
#include "core/Project.h"
#include "ui/MainWindow.h"
#include "ui/TextEditor.h"

#include <QActionGroup>
#include <QApplication>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QSignalBlocker>
#include <QSlider>
#include <QWidgetAction>
#include <QTextDocument>
#include <QToolButton>

namespace qb {
namespace readaloud {

Controller::Controller(MainWindow *window, std::function<TextEditor *()> editor)
    : QObject(window), m_window(window), m_editorOf(std::move(editor))
{
    m_session = &Session::shared();
    connect(m_session, &Session::sentence, this, [this](int s, int l) { markSentence(s, l); });
    connect(m_session, &Session::stateChanged, this, [this] {
        if (m_session->state() == Session::Idle)
            m_started = false;
        refresh();
        emitStatus();
    });
    connect(m_session, &Session::finished, this, [this](bool) { clearMark(); refresh(); });
    connect(m_session, &Session::failed, this, [this](const QString &why) { emit message(why); });
    // the chosen model could not be loaded during the reading (the memory rule, most often) and another took over: the writer is told
    // which one reads and why
    connect(m_session, &Session::engineChanged, this, [this](const QString &id, const QString &reason) {
        const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
        const QString name = m ? m->title : id;
        emit message(reason == QLatin1String("memory")
                         ? tr("%1 reads: there is not enough free memory for the bigger voice.").arg(name)
                         : tr("%1 reads: the other voice could not be loaded.").arg(name));
    });
    // audit READALOUD-3: on a slow computer the model is slower than the voice: say why it is quiet (and that it is not stuck).
    // 0.103.1 (item 225): a status that lasts from Play to the end of the reading (statusText)
    connect(m_session, &Session::waiting, this, [this](bool) { emitStatus(); });
    connect(&Config::instance(), &Config::changed, this, [this] {
        // 0.106.2 (item 271): OK in File > Options ends a running reading only when a Read Aloud setting changed (it would sound
        // different now); any other option leaves it reading
        if (m_started && m_session->state() != Session::Idle && !Config::instance().get().readsLike(m_readingWith))
            stopReading();
        // 0.109.1 (item 408): the volume as it is set now (another window's slider, the settings read again); not while this
        // slider is being moved
        if (m_volumeSlider && !m_volumeSlider->isSliderDown() && m_volumeSlider->value() != Config::instance().get().volume) {
            const QSignalBlocker block(m_volumeSlider);
            m_volumeSlider->setValue(Config::instance().get().volume);
            showVolume(m_volumeSlider->value());
        }
        refresh();
    });
}

// 0.103.1 (item 225): "Preparing Voice" until the first sound and whenever the voice waits for the next sentence, "Playing Voice"
// while it plays, "Voice Paused"; "" when nothing is read
QString Controller::statusText() const
{
    switch (m_session->state()) {
    case Session::Loading: return tr("Preparing Voice");
    case Session::Playing: return m_session->isWaiting() ? tr("Preparing Voice") : tr("Playing Voice");
    case Session::Paused: return tr("Voice Paused");
    case Session::Idle: break;
    }
    return QString();
}

void Controller::emitStatus()
{
    const QString s = statusText();
    if (s == m_lastStatus)
        return;
    m_lastStatus = s;
    emit statusChanged(s);
}

bool Controller::barShown() const { return Config::instance().get().barShown; }

void Controller::setBarShown(bool on)
{
    Settings s = Config::instance().get();
    if (s.barShown == on)
        return;
    s.barShown = on;
    Config::instance().set(s);
    emit barShownChanged(on);
}

GripBar *Controller::createBar()
{
    if (m_bar)
        return m_bar;
    m_bar = new GripBar(QCoreApplication::translate("readaloud", "Read Aloud"));
    m_bar->setObjectName(QStringLiteral("readAloudBar"));
    m_bar->setMovable(true);
    m_bar->setFloatable(false);
    m_bar->setAllowedAreas(Qt::AllToolBarAreas); // (0.105.0, item 249: the left and right edges too)
    m_play = new QAction(icons::action(QStringLiteral("media-playback-start")), tr("Play"), this);
    m_play->setObjectName(QStringLiteral("readAloudPlay"));
    connect(m_play, &QAction::triggered, this, [this] { playPause(); });
    m_stop = new QAction(icons::action(QStringLiteral("media-playback-stop")), tr("Stop"), this);
    m_stop->setObjectName(QStringLiteral("readAloudStop"));
    connect(m_stop, &QAction::triggered, this, [this] { stopReading(); });
    m_bar->addAction(m_play);
    m_bar->addAction(m_stop);
    m_voice = new QToolButton;
    m_voice->setObjectName(QStringLiteral("readAloudVoice"));
    m_voice->setIcon(icons::action(QStringLiteral("player-volume")));
    m_voice->setPopupMode(QToolButton::InstantPopup);
    m_menu = new QMenu(m_voice);
    m_menu->setObjectName(QStringLiteral("readAloudVoiceMenu"));
    m_menu->setToolTipsVisible(true);
    connect(m_menu, &QMenu::aboutToShow, this, [this] { fillMenu(); });
    m_voice->setMenu(m_menu);
    m_bar->addWidget(m_voice);

    // 0.109.1 (item 408): the volume: a button that drops down a slider from 0 to 200 % (since the leveling of 0.108.0 the voices
    // read quietly); a change is heard at once, also in the middle of a sentence, and is kept for the next start
    m_volumeButton = new QToolButton;
    m_volumeButton->setObjectName(QStringLiteral("readAloudVolume"));
    m_volumeButton->setAccessibleName(tr("Read Aloud volume"));
    m_volumeButton->setPopupMode(QToolButton::InstantPopup);
    m_volumeButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    auto *volumeMenu = new QMenu(m_volumeButton);
    volumeMenu->setObjectName(QStringLiteral("readAloudVolumeMenu"));
    auto *box = new QWidget(volumeMenu);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(10, 6, 10, 6);
    row->addWidget(new QLabel(tr("Volume"), box));
    m_volumeSlider = new QSlider(Qt::Horizontal, box);
    m_volumeSlider->setObjectName(QStringLiteral("readAloudVolumeSlider"));
    m_volumeSlider->setRange(0, 200);
    m_volumeSlider->setSingleStep(5);
    m_volumeSlider->setPageStep(25);
    m_volumeSlider->setTickPosition(QSlider::TicksBelow);
    m_volumeSlider->setTickInterval(50);
    m_volumeSlider->setMinimumWidth(180);
    m_volumeSlider->setValue(Config::instance().get().volume);
    m_volumeSlider->setAccessibleName(tr("Read Aloud volume"));
    row->addWidget(m_volumeSlider, 1);
    m_volumeValue = new QLabel(box);
    m_volumeValue->setObjectName(QStringLiteral("readAloudVolumeValue"));
    m_volumeValue->setMinimumWidth(QFontMetrics(m_volumeValue->font()).horizontalAdvance(QStringLiteral("200 %")) + 4);
    m_volumeValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    row->addWidget(m_volumeValue);
    auto *holder = new QWidgetAction(volumeMenu);
    holder->setDefaultWidget(box);
    volumeMenu->addAction(holder);
    m_volumeButton->setMenu(volumeMenu);
    connect(m_volumeSlider, &QSlider::valueChanged, this, [this](int v) {
        showVolume(v);
        m_session->setVolume(v);   // (the reading that plays, whichever window started it: there is one reading in the program)
    });
    connect(m_volumeSlider, &QSlider::sliderReleased, this, [this] { keepVolume(); });
    connect(volumeMenu, &QMenu::aboutToShow, this, [this] { m_volumeSlider->setFocus(); });
    connect(volumeMenu, &QMenu::aboutToHide, this, [this] { keepVolume(); });
    m_bar->addWidget(m_volumeButton);
    showVolume(m_volumeSlider->value());
    refresh();
    return m_bar;
}

void Controller::showVolume(int percent)
{
    if (!m_volumeButton)
        return;
    const QString text = tr("%1 %").arg(percent);
    m_volumeButton->setIcon(icons::action(percent == 0 ? QStringLiteral("player-volume-muted") : QStringLiteral("player-volume")));
    m_volumeButton->setText(text);
    m_volumeButton->setToolTip(tr("Read Aloud volume: %1").arg(text));
    m_volumeValue->setText(text);
}

void Controller::keepVolume()
{
    if (!m_volumeSlider)
        return;
    Settings s = Config::instance().get();
    if (s.volume == m_volumeSlider->value())
        return;
    s.volume = m_volumeSlider->value();
    Config::instance().set(s);
}

QString Controller::tooltip() const { return Config::instance().get().summary(); }

void Controller::refresh()
{
    if (!m_play)
        return;
    const Session::State st = m_session->state();
    const bool playing = st == Session::Playing;
    m_play->setIcon(icons::action(playing ? QStringLiteral("media-playback-pause") : QStringLiteral("media-playback-start")));
    m_play->setText(playing ? tr("Pause") : st == Session::Paused ? tr("Resume") : tr("Play"));
    m_play->setToolTip(tr("Read Aloud: %1 (the marked text, or from the cursor to the end)").arg(m_play->text()));
    if (m_checking) {   // (STF4b) the AI engine is being loaded in a work thread: Play goes on by itself when it is there
        m_play->setText(tr("Checking ..."));
        m_play->setToolTip(tr("Read Aloud: checking the AI engine ..."));
    }
    m_play->setEnabled(!m_checking);
    m_stop->setEnabled(st != Session::Idle);
    m_stop->setToolTip(tr("Read Aloud: Stop"));
    m_voice->setToolTip(tooltip());
}

bool Controller::ready() const
{
    // 0.100.0 (STF4b): the engine was loaded and its devices read in a work thread (Engine::prepare), never here
    ai::Engine &e = ai::Engine::instance();
    if (!e.isInstalled() || !e.isLoaded())
        return false;
    return resolveModel(Config::instance().get(), e.knownDevices(), true) != nullptr;
}

void Controller::playPause()
{
    switch (m_session->state()) {
    case Session::Playing:
        m_session->pause();
        return;
    case Session::Paused:
        m_session->resume();
        return;
    case Session::Loading:
        return;
    case Session::Idle:
        break;
    }
    // 0.106.2 (item 269): Play reads at once when an engine and a model are installed, also the first Play of all (before, the first
    // click only opened the settings); the settings open while there is nothing to read with (below)
    // 0.100.0 (STF4b): the first Play loads the AI engine and reads its devices in a work thread ("Checking ..." on the button);
    // the window's thread does not wait, and Play goes on when that is done
    ai::Engine &e = ai::Engine::instance();
    if (m_checking)
        return;
    if (e.isInstalled() && !e.isPrepared()) {
        m_checking = true;
        refresh();
        connect(&e, &ai::Engine::prepared, this, [this] {
            m_checking = false;
            refresh();
            playPause();
        }, Qt::SingleShotConnection);
        e.prepare();
        return;
    }
    if (!ready()) {            // every click while no engine (or no model) is installed opens the settings
        Settings s = Config::instance().get();
        if (!s.settingsOpened) {
            s.settingsOpened = true;
            Config::instance().set(s);
        }
        emit settingsRequested();
        return;
    }
    start();
}

void Controller::start()
{
    TextEditor *ed = m_editorOf ? m_editorOf() : nullptr;
    if (!ed) {
        emit message(tr("Open a text to read it aloud."));
        return;
    }
    const Settings cfg = Config::instance().get();
    if (fetchVoices(cfg))
        return;
    const QString all = ed->document()->toPlainText();
    QTextCursor c = ed->textCursor();
    int from = c.hasSelection() ? c.selectionStart() : c.position();
    int to = c.hasSelection() ? c.selectionEnd() : int(all.size());
    from = qBound(0, from, int(all.size()));
    to = qBound(from, to, int(all.size()));
    QString err;
    clearMark();
    m_target = ed;
    disconnect(m_docConn);
    // a change of the text ends the reading; 0.106.2 (item 271): a change of format only (an option applied to the editor) does not
    m_textAtStart = all;
    m_docConn = connect(ed->document(), &QTextDocument::contentsChange, this, [this, doc = QPointer<QTextDocument>(ed->document())](int, int removed, int added) {
        if (removed == added && doc && doc->toPlainText() == m_textAtStart)
            return;
        m_session->stop();
    });
    // 0.100.0: the open project's pronunciation list is applied to what the engine gets
    m_session->setPronunciations(m_window && m_window->project() ? m_window->project()->pronunciations : pronunciation::List());
    m_readingWith = cfg;
    if (!m_session->start(all.mid(from, to - from), from, cfg, &err)) {
        emit message(err);
        return;
    }
    m_started = true;
    // which engine reads, when it is not the usual one (audit READALOUD-6, package P9): a small voice because Qwen3-TTS is
    // too slow here or no graphics card holds it
    ai::Engine &e = ai::Engine::instance();
    const EngineChoice choice = chooseEngine(cfg, e.knownDevices(), true);   // (STF4b: the list read in a work thread)
    if (choice.small && cfg.engine == QLatin1String("auto") && !choice.text.isEmpty())
        emit message(choice.text);
}

// 0.114.0: Play while the voices of the language are missing (Qwen3-TTS reads after a voice of its own language; they belong to the model
// that is installed): they are fetched, and the bottom line says so, and when they are there. true: nothing can be read yet.
bool Controller::fetchVoices(const Settings &s)
{
    const ai::CatalogModel *m = resolveModel(s, ai::Engine::instance().knownDevices(), true);
    const QString lang = effectiveLanguage(s);
    if (!m || isSmallVoice(m) || voiceAvailability(m, lang, s.voice, s.style).ok)
        return false;
    AiDownloads &downloads = AiDownloads::instance();
    downloads.ensureReadAloudPacks(lang);
    emit message(downloads.voicesText(lang));
    const AiDownloads::Voices state = downloads.voicesState(lang);
    if (state != AiDownloads::Voices::Coming && state != AiDownloads::Voices::Queued)
        return true;
    disconnect(m_voicesConn);
    m_voicesConn = connect(&downloads, &AiDownloads::finished, this, [this, lang](const QString &what, bool ok, const QString &) {
        if (what != voicePackId(lang) && what != stylePackId(lang))
            return;   // (another download went first)
        disconnect(m_voicesConn);
        emit message(ok ? tr("The voices are there: press Play.") : AiDownloads::instance().voicesText(lang));
    });
    return true;
}

Controller::~Controller()
{
    stopForClose();
}

void Controller::stopForClose()
{
    if (m_started && m_session->state() != Session::Idle)
        stopReading();
    m_started = false;
}

void Controller::stopReading()
{
    m_session->stop();
    clearMark();
}

void Controller::markSentence(int start, int length)
{
    if (m_target)
        m_target->setReadingRange(start, length);
}

void Controller::clearMark()
{
    if (m_target)
        m_target->setReadingRange(-1, 0);
}

void Controller::fillMenu()
{
    m_menu->clear();
    const Settings s = Config::instance().get();
    const QList<ai::Device> devices = ai::Engine::instance().knownDevices();   // (STF4b: the list read in a work thread)
    const ai::CatalogModel *model = readingModel(s, devices);
    const QString lang = effectiveLanguage(s);
    m_menu->addSection(tr("Voice"));
    auto *g = new QActionGroup(m_menu);
    g->setExclusive(true);
    for (const presets::Preset &p : presets::toolbarList(lang)) {
        QAction *ac = m_menu->addAction(p.name);
        ac->setObjectName(QStringLiteral("readAloudPreset:") + p.id);
        ac->setCheckable(true);
        ac->setActionGroup(g);
        ac->setChecked(p.id == s.presetId);
        const Availability a = pointAvailability(model, lang, p.voice, StylePoint{p.emotion, p.expression});
        if (!a.ok) {
            ac->setEnabled(false);
            ac->setToolTip(a.reason);
            ac->setStatusTip(a.reason);
        }
        const QString id = p.id;
        connect(ac, &QAction::triggered, this, [id] {
            Settings n = Config::instance().get();
            presets::apply(n, presets::byId(id));
            Config::instance().set(n);
        });
    }
    m_menu->addSeparator();
    QAction *settings = m_menu->addAction(tr("Read Aloud Settings…"));
    settings->setObjectName(QStringLiteral("readAloudSettings"));
    connect(settings, &QAction::triggered, this, [this] { emit settingsRequested(); });
}

} // namespace readaloud
} // namespace qb
