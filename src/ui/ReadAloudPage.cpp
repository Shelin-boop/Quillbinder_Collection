#include "ui/ReadAloudPage.h"

#include "core/AiEngine.h"
#include "ui/AiDownloads.h"
#include "ui/AboutDialog.h"
#include "ui/AiEngineBar.h"
#include "ui/AiModelForm.h"
#include "ui/Ask.h"
#include "ui/Language.h"
#include "ui/OptionStorage.h"

#include <initializer_list>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QShowEvent>
#include <QSlider>
#include <QMessageBox>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

namespace qb {
namespace readaloud {

const QList<double> &ReadAloudPage::livelySteps()
{
    // five steps around the engine's own temperature (0 = nothing is passed: the engine's default, the middle step)
    static const QList<double> v = {0.6, 0.75, 0.0, 1.05, 1.2};
    return v;
}

const QList<double> &ReadAloudPage::innerPauseSteps()
{
    static const QList<double> v = {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0};
    return v;
}

static int nearestIndex(const QList<double> &steps, double v)
{
    int best = 0;
    for (int i = 1; i < steps.size(); ++i)
        if (std::fabs(steps[i] - v) < std::fabs(steps[best] - v))
            best = i;
    return best;
}

ReadAloudPage::ReadAloudPage(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("readAloudPage"));
    m_keep = Config::instance().get();
    m_presetId = m_keep.presetId;
    auto *lay = new QVBoxLayout(this);

    // 0.100.0 (item 143): the explanation is in Help > About (tab AI models); the page keeps the AI note and a "Details..." link
    lay->addWidget(aboutdialog::aiNoteRow(aboutdialog::partReadAloud(), this));

    // ---- the model: language, engine line, the short model form, device and speed test
    auto *box = new QGroupBox(tr("Voice model"), this);
    auto *bl = new QVBoxLayout(box);
    auto *f = new QFormLayout;
    m_language = new QComboBox(box);
    m_language->setObjectName(QStringLiteral("raLanguage"));
    f->addRow(tr("Language:"), m_language);
    bl->addLayout(f);
    m_engineBar = new AiEngineBar(ai::aiEngineId(), box);
    bl->addWidget(m_engineBar);
    m_form = new AiModelForm({QStringLiteral("tts")}, box);
    m_form->setLanguageRowAllowed(false);   // the language is chosen above (the program's languages, as the presets belong to them)
    m_form->setAutomaticEngine(true);       // the engine row: Automatic / Qwen3-TTS / Pocket TTS / Phonon
    bl->addWidget(m_form);
    m_engineReason = new QLabel(box);       // which engine reads and why, in one short line
    m_engineReason->setObjectName(QStringLiteral("raEngineReason"));
    m_engineReason->setWordWrap(true);
    bl->addWidget(m_engineReason);
    auto *f2 = new QFormLayout;
    m_device = new QComboBox(box);
    m_device->setObjectName(QStringLiteral("raDevice"));
    m_device->setToolTip(tr("Automatic: the graphics card when the model fits into its free memory, else the computer's memory "
                            "and processor.") + QLatin1Char('\n') +
                         tr("The processor cores and the minutes a model stays loaded are set for all AI functions in "
                            "File > Options > General > AI Models."));
    f2->addRow(tr("Device:"), m_device);
    m_speed = new QLabel(box);
    m_speed->setObjectName(QStringLiteral("raSpeed"));
    m_speed->setWordWrap(true);
    m_speedCancel = new QPushButton(tr("Cancel"), box);
    m_speedCancel->setObjectName(QStringLiteral("raSpeedCancel"));
    m_speedCancel->setToolTip(tr("Ends the speed test"));
    m_speedCancel->hide();
    connect(m_speedCancel, &QPushButton::clicked, this, [] { Session::shared().cancelMeasure(); });
    auto *speedRow = new QHBoxLayout;
    m_measure = new QPushButton(tr("Measure"), box);
    m_measure->setObjectName(QStringLiteral("raMeasure"));
    connect(m_measure, &QPushButton::clicked, this, [this] {
        fetchVoices(true);
        if (voiceProblem().isEmpty())
            measure();   // (without the voices: it begins when they have come)
    });
    speedRow->addWidget(m_speed, 1);
    speedRow->addWidget(m_measure, 0, Qt::AlignTop);
    speedRow->addWidget(m_speedCancel, 0, Qt::AlignTop);
    f2->addRow(tr("Model speed:"), speedRow);
    m_state = new QLabel(box);
    m_state->setObjectName(QStringLiteral("raState"));
    m_state->setWordWrap(true);
    f2->addRow(m_state);
    bl->addLayout(f2);
    lay->addWidget(box);

    // 0.99.0: where each value is kept (File > Options tells it in the tool tip, as on the other pages): the program's,
    // for this computer's models
    qb::optstore::mark(m_language, QStringLiteral("readaloud/language"));
    qb::optstore::mark(m_device, QStringLiteral("readaloud/device"));

    // ---- the presets
    auto *pbox = new QGroupBox(tr("Voices"), this);
    auto *pl = new QVBoxLayout(pbox);
    m_presets = new QListWidget(pbox);
    m_presets->setObjectName(QStringLiteral("raPresets"));
    m_presets->setMinimumHeight(120);
    m_presets->setToolTip(tr("The ticked voices are in the drop-down of the Read Aloud toolbar. The built-in voices cannot be "
                             "changed or removed; copy one to make your own."));
    m_presets->setSelectionMode(QAbstractItemView::SingleSelection);
    pl->addWidget(m_presets);
    m_showHidden = new QCheckBox(tr("Show hidden voices"), pbox);
    m_showHidden->setObjectName(QStringLiteral("raShowHidden"));
    pl->addWidget(m_showHidden);
    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(new QLabel(tr("Name:"), pbox));
    m_name = new QLineEdit(pbox);
    m_name->setObjectName(QStringLiteral("raPresetName"));
    nameRow->addWidget(m_name, 1);
    pl->addLayout(nameRow);
    auto *buttons = new QHBoxLayout;
    m_add = new QPushButton(tr("Add"), pbox);
    m_add->setObjectName(QStringLiteral("raPresetAdd"));
    m_add->setToolTip(tr("Keeps the voice and the sliders below as a new voice with this name"));
    m_save = new QPushButton(tr("Save Changes"), pbox);
    m_save->setObjectName(QStringLiteral("raPresetSave"));
    m_save->setToolTip(tr("Keeps the name, the voice and the sliders below in the voice chosen in the list"));
    m_copy = new QPushButton(tr("Copy"), pbox);
    m_copy->setObjectName(QStringLiteral("raPresetCopy"));
    m_remove = new QPushButton(tr("Remove"), pbox);
    m_remove->setObjectName(QStringLiteral("raPresetRemove"));
    m_hide = new QPushButton(tr("Hide"), pbox);
    m_hide->setObjectName(QStringLiteral("raPresetHide"));
    // two rows, so that the buttons fit a narrow window (REST-9)
    auto *buttons2 = new QHBoxLayout;
    for (QPushButton *b : {m_add, m_save, m_copy})
        buttons->addWidget(b);
    for (QPushButton *b : {m_remove, m_hide})
        buttons2->addWidget(b);
    buttons->addStretch(1);
    buttons2->addStretch(1);
    pl->addLayout(buttons);
    pl->addLayout(buttons2);
    lay->addWidget(pbox);

    // ---- the reading
    auto *rbox = new QGroupBox(tr("Reading"), this);
    auto *rl = new QFormLayout(rbox);
    m_readingForm = rl;
    m_voice = new QComboBox(rbox);
    m_voice->setObjectName(QStringLiteral("raVoice"));
    for (const QString &id : voiceIds())
        m_voice->addItem(voiceLabel(id), id);
    rl->addRow(tr("Voice:"), m_voice);
    auto addSlider = [&](const QString &label, const char *name, int lo, int hi, QSlider **out, const QString &tip, const QString &left,
                         const QString &right) {
        auto *row = new QWidget(rbox);
        // the slider and its readout on top, the names of its two ends under it: no fixed widths beside the slider (REST-9)
        auto *g = new QGridLayout(row);
        g->setContentsMargins(0, 0, 0, 0);
        g->setVerticalSpacing(0);
        auto *s = new QSlider(Qt::Horizontal, row);
        s->setObjectName(QLatin1String(name));
        s->setRange(lo, hi);
        s->setToolTip(tip);
        s->setTickPosition(QSlider::TicksBelow);
        s->setTickInterval(1);
        s->setMinimumWidth(100);
        auto *l = new QLabel(left, row);
        auto *r = new QLabel(right, row);
        r->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto *val = new QLabel(row);
        val->setMinimumWidth(56);
        val->setObjectName(QLatin1String(name) + QStringLiteral("Value"));
        m_readouts << val;
        g->addWidget(s, 0, 0, 1, 2);
        g->addWidget(val, 0, 2);
        g->addWidget(l, 1, 0);
        g->addWidget(r, 1, 1);
        g->setColumnStretch(0, 1);
        g->setColumnStretch(1, 1);
        rl->addRow(label, row);
        *out = s;
    };
    addSlider(tr("Emotion:"), "raEmotion", 1, 5, &m_emotion, tr("From whiny to happy: five steps of the voice's own style"), tr("Whiny"), tr("Happy"));
    addSlider(tr("Expression:"), "raExpression", 1, 5, &m_expression, tr("From calm to active: five steps of the voice's own style"), tr("Calm"),
              tr("Active"));
    addSlider(tr("Speed:"), "raSpeedSlider", 14, 28, &m_speedSlider, tr("How fast the voice reads"), tr("Slower"), tr("Faster"));
    addSlider(tr("Pitch:"), "raPitch", 14, 28, &m_pitch, tr("How high the voice reads"), tr("Lower"), tr("Higher"));
    addSlider(tr("Pause after a sentence:"), "raSentencePause", 0, 30, &m_sentencePause, tr("Silence after each sentence"), tr("Short"),
              tr("Long"));
    addSlider(tr("Pause after a paragraph:"), "raParagraphPause", 0, 30, &m_paragraphPause, tr("Silence after each paragraph"), tr("Short"),
              tr("Long"));
    addSlider(tr("Pauses inside a sentence:"), "raInnerPause", 0, int(innerPauseSteps().size()) - 1, &m_inner,
              tr("The pauses at commas, colons and dashes, shorter or longer than the voice makes them"), tr("Shorter"), tr("Longer"));
    addSlider(tr("Liveliness:"), "raLively", 0, int(livelySteps().size()) - 1, &m_lively,
              tr("How much the voice varies from reading to reading; the middle step is the model's own"), tr("Even"), tr("Lively"));
    m_same = new QCheckBox(tr("Same reading every time"), rbox);
    m_same->setObjectName(QStringLiteral("raSameReading"));
    m_same->setToolTip(tr("The same text is read the same way each time (a fixed seed)"));
    rl->addRow(QString(), m_same);
    m_availability = new QLabel(rbox);
    m_availability->setObjectName(QStringLiteral("raAvailability"));
    m_availability->setWordWrap(true);
    rl->addRow(m_availability);
    lay->addWidget(rbox);
    // the voices (their names and readings) are kept by the program for this computer, like the model and the device
    for (QWidget *c : std::initializer_list<QWidget *>{m_showHidden, m_name, m_voice, m_emotion, m_expression, m_speedSlider, m_pitch,
                                                       m_sentencePause, m_paragraphPause, m_inner, m_lively, m_same})
        qb::optstore::mark(c, QStringLiteral("readaloud/presets"));

    lay->addStretch(1);

    connect(m_engineBar, &AiEngineBar::changed, this, [this] {
        fill();
        measure();
    });
    connect(m_form, &AiModelForm::sizeChosen, this, [this](const QString &id) {
        if (m_filling)
            return;
        // under Automatic: one that is there and is picked in the size row is the writer's choice from now on (not one that the engine
        // row brings along: choosing Automatic there stays Automatic)
        const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
        if (m_keep.engine == QLatin1String("auto") && m && ai::isInstalled(*m))
            m_keep.engine = engineSettingOf(m->engine);
        m_keep.model = keptModel(id);
    });
    connect(m_form, &AiModelForm::modelChosen, this, [this] {
        if (m_filling)
            return;
        fill();
        fetchVoices(true);
        measure();
    });
    connect(m_form, &AiModelForm::engineChosen, this, [this](const QString &key) {
        if (m_filling)
            return;
        m_keep.engine = engineSettingOf(key);
        m_keep.model = keptModel(m_form->model());
        fill();
        fetchVoices(true);
        measure();
    });
    connect(&AiDownloads::instance(), &AiDownloads::changed, this, [this] {
        fill();
        // (0.114.0: only what has no figure yet: the voices and then the styles that come one after the other are no reason to measure twice)
        const Settings s = shown();
        const ai::CatalogModel *m = resolveModel(s, ai::Engine::instance().knownDevices(), true);
        if (!m || measuredSpeed(m->id, speedDeviceOf(m, s.device)) <= 0)
            measure();
    });
    connect(&AiDownloads::instance(), &AiDownloads::finished, this, [this](const QString &what, bool ok) {
        showState();
        showSpeed();
        // the voices of the language shown here follow a Qwen3-TTS model (a moment later: the others have heard of its end by then)
        const ai::CatalogModel *m = ok ? ai::Catalog::builtIn().model(what) : nullptr;
        if (m && m->engine == QLatin1String("qwen3-tts"))
            QTimer::singleShot(0, this, [this] { fetchVoices(true); });
    });
    connect(&AiDownloads::instance(), &AiDownloads::started, this, [this] {   // (the voices' own, perhaps)
        showState();
        showSpeed();
    });
    connect(m_language, &QComboBox::currentIndexChanged, this, [this] {
        if (m_filling)
            return;
        m_keep.language = m_language->currentData().toString();
        m_keep.model.clear();
        if (!m_presetId.isEmpty())
            m_presetId = presets::counterpart(m_presetId, language());
        fill();
        if (const presets::Preset p = presets::byId(m_presetId); p.isValid()) {   // the same voice of the new language
            Settings s = shown();
            presets::apply(s, p);
            loadControls(s);
            m_name->setText(p.name);
        }
        fetchVoices(true);   // the voices and styles of the chosen language, when a Qwen model is installed
        measure();
    });
    connect(m_device, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_filling) {
            m_keep.device = m_device->currentData().toString();
            fill();
            measure();
        }
    });
    connect(m_showHidden, &QCheckBox::toggled, this, [this] { fillPresets(); });
    connect(m_presets, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *cur) {
        if (m_filling || !cur)
            return;
        m_presetId = cur->data(Qt::UserRole).toString();
        const presets::Preset p = presets::byId(m_presetId);
        if (p.isValid()) {
            Settings s = shown();
            presets::apply(s, p);
            loadControls(s);
            m_name->setText(p.name);
        }
        showPresetState();
    });
    connect(m_presets, &QListWidget::itemChanged, this, [this](QListWidgetItem *it) {
        if (!m_filling)
            presets::setToolbar(it->data(Qt::UserRole).toString(), it->checkState() == Qt::Checked);
    });
    connect(m_add, &QPushButton::clicked, this, [this] { addPreset(); });
    connect(m_save, &QPushButton::clicked, this, [this] { savePreset(); });
    connect(m_copy, &QPushButton::clicked, this, [this] { copyPreset(); });
    connect(m_remove, &QPushButton::clicked, this, [this] { removePreset(); });
    connect(m_hide, &QPushButton::clicked, this, [this] { hidePreset(); });
    for (QSlider *s : {m_emotion, m_expression, m_speedSlider, m_pitch, m_sentencePause, m_paragraphPause, m_inner, m_lively})
        connect(s, &QSlider::valueChanged, this, [this] { showReadouts(); });
    connect(m_voice, &QComboBox::currentIndexChanged, this, [this] { showReadouts(); });
    connect(&Session::shared(), &Session::speedMeasured, this, &ReadAloudPage::onMeasured);
    connect(&Session::shared(), &Session::readingMeasured, this, [this] {
        showSpeed();
        showEngine();
    });
    connect(&Session::shared(), &Session::stateChanged, this, [this] {
        showSpeed();
        takeUpTest();
    });
    fill();
    loadControls(m_keep);
    if (const presets::Preset p = presets::byId(m_presetId); p.isValid())
        m_name->setText(p.name);
    m_atLoad = shown(); // (0.106.2, item 271: what the page shows before the writer changes anything)
}

QString ReadAloudPage::language() const { return effectiveLanguage(shown()); }

void ReadAloudPage::fill()
{
    m_filling = true;
    ai::Engine &engine = ai::Engine::instance();
    // 0.100.0 (STF4b): the engine is loaded and its devices read in a work thread, not here; the page fills again when that is done
    const bool checking = engine.isInstalled() && !engine.isPrepared();
    if (checking && !m_engineWait) {
        m_engineWait = true;
        connect(&engine, &ai::Engine::prepared, this, [this] {
            m_engineWait = false;
            fill();
            if (m_measureLater) {   // (0.114.0: a test that was asked for meanwhile)
                m_measureLater = false;
                measure();
            } else {
                takeUpTest();
            }
        }, Qt::SingleShotConnection);
        engine.prepare();
    }
    const QList<ai::Device> devices = engine.knownDevices();

    m_language->clear();
    for (const QString &code : language::available()) // English and German, both with voices (0.108.0)
        m_language->addItem(language::displayName(code), code);
    m_language->setCurrentIndex(qMax(0, m_language->findData(effectiveLanguage(m_keep))));

    m_device->clear();
    for (const auto &p : ai::deviceChoices(devices))
        m_device->addItem(p.second, p.first);
    m_device->setCurrentIndex(qMax(0, m_device->findData(m_keep.device)));

    Settings now = m_keep;
    now.device = m_device->currentData().toString();
    m_engineBar->refresh();
    m_form->setEngineChoice(engineKeyOf(m_keep.engine));
    if (!m_keep.model.isEmpty())
        m_form->setModel(m_keep.model);
    else if (m_keep.engine == QLatin1String("auto")) {
        // Automatic: the row shows the model it takes (the one to download when none is there)
        if (const ai::CatalogModel *m = readingModel(now, devices))
            m_form->setModel(m->id);
    }
    m_filling = false;
    fillPresets();
    showEngine();
    showState();
    showSpeed();
    showReadouts();   // (0.114.0: "Voice not installed yet." goes when the voices have come)
}

void ReadAloudPage::showState()
{
    ai::Engine &engine = ai::Engine::instance();
    const QList<ai::Device> devices = engine.knownDevices();
    const Settings now = shown();
    if (!engine.isInstalled()) {
        // (what is wrong with it, missing or switched off, and what helps stands in the engine's own line above)
        m_state->setText(tr("Read Aloud can read as soon as the AI engine is there."));
    } else if (!engine.isPrepared()) {
        m_state->setText(tr("Checking the AI engine ..."));
    } else if (!resolveModel(now, devices, true)) {
        // (a small voice can be here while its engine is not: the line names the part that is missing)
        const ai::CatalogModel *m = resolveModel(now, devices, false);
        QString why;
        const bool engineMissing = m && isSmallVoice(m) && ai::isInstalled(*m) && !smallVoiceUsable(m, &why);
        m_state->setText(engineMissing ? why : tr("The model is not installed yet: download it above."));
    } else if (const QString voices = voiceProblem(); !voices.isEmpty()) {
        m_state->setText(voices);   // 0.114.0: not "Ready" while the model has no voice to read with
    } else {
        m_state->setText(tr("Ready: press Play on the Read Aloud toolbar."));
    }
}

QString ReadAloudPage::engineKeyOf(const QString &setting)
{
    return setting == QLatin1String("qwen") ? QStringLiteral("qwen3-tts") : setting == QLatin1String("pocket") ? QStringLiteral("pocket-tts") :
           setting == QLatin1String("phonon") ? QStringLiteral("phonon") : QStringLiteral("auto");
}

// the model the settings name: only the size of Qwen3-TTS is the writer's choice (the other engines have one model a language)
QString ReadAloudPage::keptModel(const QString &id) const
{
    const ai::CatalogModel *m = m_keep.engine == QLatin1String("qwen") ? ai::Catalog::builtIn().model(id) : nullptr;
    return m && m->engine == QLatin1String("qwen3-tts") ? id : QString();
}

QString ReadAloudPage::engineSettingOf(const QString &key)
{
    return key == QLatin1String("qwen3-tts") ? QStringLiteral("qwen") : key == QLatin1String("pocket-tts") ? QStringLiteral("pocket") :
           key == QLatin1String("phonon") ? QStringLiteral("phonon") : QStringLiteral("auto");
}

void ReadAloudPage::showEngine()
{
    ai::Engine &e = ai::Engine::instance();
    const Settings now = shown();
    const QList<ai::Device> devices = e.knownDevices();   // (STF4b: the list read in a work thread)
    EngineChoice c = chooseEngine(now, devices, true);
    QString text = c.text;
    if (!c.model) {
        c = chooseEngine(now, devices, false);   // nothing installed yet: what would be downloaded
        text = QString();
    }
    m_engineReason->setText(text);
    m_engineReason->setVisible(m_form->rowVisible(AiModelForm::Row::Engine) && !text.isEmpty());
    // the controls the engine reading now offers: a small voice has no emotion and expression
    const Controls ctl = controlsFor(c.small);
    const QString was = m_voice->currentData().toString();
    const bool wasFilling = m_filling;
    m_filling = true;
    if (m_voice->count() != ctl.voices.size() || (m_voice->count() > 0 && !ctl.voices.contains(m_voice->itemData(0).toString()))) {
        m_voice->clear();
        for (const QString &id : ctl.voices)
            m_voice->addItem(voiceLabel(id), id);
    }
    m_voice->setCurrentIndex(qMax(0, m_voice->findData(was)));
    m_filling = wasFilling;
    m_readingForm->setRowVisible(m_emotion->parentWidget(), ctl.emotionExpression);
    m_readingForm->setRowVisible(m_expression->parentWidget(), ctl.emotionExpression);
    m_readingForm->setRowVisible(m_lively->parentWidget(), ctl.liveliness);
    m_readingForm->setRowVisible(m_same, ctl.seed);
}

void ReadAloudPage::fillPresets()
{
    const bool was = m_filling;
    m_filling = true;
    m_presets->clear();
    const QString lang = language();
    int select = -1;
    for (const presets::Preset &p : presets::all(lang, m_showHidden->isChecked())) {
        auto *it = new QListWidgetItem(p.hidden ? tr("%1 (hidden)").arg(p.name) : p.name, m_presets);
        it->setData(Qt::UserRole, p.id);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(p.toolbar ? Qt::Checked : Qt::Unchecked);
        it->setToolTip(p.builtIn ? tr("Built-in voice") : tr("Your voice"));
        if (p.id == m_presetId)
            select = m_presets->count() - 1;
    }
    if (select >= 0)
        m_presets->setCurrentRow(select);
    else
        m_presetId.clear();
    m_filling = was;
    showPresetState();
}

void ReadAloudPage::showPresetState()
{
    const presets::Preset p = presets::byId(m_presetId);
    const bool own = p.isValid() && !p.builtIn;
    m_save->setEnabled(own);
    m_remove->setEnabled(own);
    m_copy->setEnabled(p.isValid());
    m_hide->setEnabled(p.isValid() && p.builtIn);
    m_hide->setText(p.hidden ? tr("Show") : tr("Hide"));
    m_hide->setToolTip(p.builtIn ? tr("Takes a built-in voice out of the list and the toolbar, or brings it back")
                                 : tr("Only built-in voices can be hidden; remove your own"));
    m_remove->setToolTip(p.builtIn ? tr("Built-in voices cannot be removed") : QString());
    m_save->setToolTip(p.builtIn ? tr("Built-in voices cannot be changed: use Add for a voice of your own")
                                 : tr("Keeps the name, the voice and the sliders below in the voice chosen in the list"));
}

void ReadAloudPage::loadControls(const Settings &in)
{
    const bool was = m_filling;
    m_filling = true;
    Settings s = in;
    s.clamp();
    const int e = s.point().emotion, x = s.point().expression;
    m_voice->setCurrentIndex(qMax(0, m_voice->findData(s.voice)));
    m_emotion->setValue(e);
    m_expression->setValue(x);
    m_speedSlider->setValue(qRound(s.speedValue() * 20));
    m_pitch->setValue(qRound(s.pitch * 20));
    m_sentencePause->setValue(qBound(0, qRound(s.sentencePauseMs / 50.0), 30));
    m_paragraphPause->setValue(qBound(0, qRound(s.paragraphPauseMs / 100.0), 30));
    m_inner->setValue(nearestIndex(innerPauseSteps(), s.innerPauseFactor));
    m_lively->setValue(nearestIndex(livelySteps(), s.temperature));
    m_same->setChecked(s.seed >= 0);
    m_filling = was;
    showReadouts();
}

void ReadAloudPage::showReadouts()
{
    auto set = [this](const char *name, const QString &text) {
        if (QLabel *l = findChild<QLabel *>(QLatin1String(name) + QStringLiteral("Value")))
            l->setText(text);
    };
    set("raEmotion", QString::number(m_emotion->value()) + QStringLiteral(" / 5"));
    set("raExpression", QString::number(m_expression->value()) + QStringLiteral(" / 5"));
    set("raSpeedSlider", QString::number(m_speedSlider->value() / 20.0, 'f', 2) + QStringLiteral("x"));
    set("raPitch", QString::number(m_pitch->value() / 20.0, 'f', 2) + QStringLiteral("x"));
    set("raSentencePause", tr("%1 ms").arg(m_sentencePause->value() * 50));
    set("raParagraphPause", tr("%1 ms").arg(m_paragraphPause->value() * 100));
    set("raInnerPause", QString::number(innerPauseSteps().value(m_inner->value(), 1.0)) + QStringLiteral("x"));
    set("raLively", livelySteps().value(m_lively->value()) > 0 ? QString::number(livelySteps().value(m_lively->value())) : tr("default"));
    // can the voice read this style? (the style pack of the language is needed for the steps beside the three built-in styles)
    const Settings s = shown();
    ai::Engine &e = ai::Engine::instance();
    const ai::CatalogModel *model = readingModel(s, e.knownDevices());
    const Availability a = pointAvailability(model, effectiveLanguage(s), s.voice, s.point());
    m_availability->setText(a.ok ? QString() : a.reason);
}

Settings ReadAloudPage::shown() const
{
    Settings s = m_keep;
    s.language = m_language->currentData().toString();
    s.device = m_device->currentData().toString();
    s.voice = m_voice->currentData().toString();
    s.emotion = m_emotion->value();
    s.expression = m_expression->value();
    s.speedRate = m_speedSlider->value() / 20.0;
    s.pitch = m_pitch->value() / 20.0;
    s.sentencePauseMs = m_sentencePause->value() * 50;
    s.paragraphPauseMs = m_paragraphPause->value() * 100;
    s.innerPauseFactor = innerPauseSteps().value(m_inner->value(), 1.0);
    s.temperature = livelySteps().value(m_lively->value());
    s.seed = m_same->isChecked() ? 42 : -1;
    s.clamp();
    // REST-10: values moved away from the voice's own are not under its name any more (the toolbar ticks no voice then)
    s.presetId = controlsMatchPreset(s) ? m_presetId : QString();
    return s;
}

bool ReadAloudPage::controlsMatchPreset(const Settings &shownValues) const
{
    const presets::Preset p = presets::byId(m_presetId);
    if (!p.isValid())
        return false;
    // the values of a Settings as the sliders show them
    auto sliderValues = [](const Settings &s) {
        return QList<qint64>{qRound(s.speedValue() * 20), qRound(s.pitch * 20), qBound(0, qRound(s.sentencePauseMs / 50.0), 30),
                             qBound(0, qRound(s.paragraphPauseMs / 100.0), 30), nearestIndex(innerPauseSteps(), s.innerPauseFactor),
                             nearestIndex(livelySteps(), s.temperature), s.seed >= 0 ? 1 : 0, s.point().emotion, s.point().expression};
    };
    Settings ps = shownValues;
    presets::apply(ps, p);
    ps.clamp();
    return ps.voice == shownValues.voice && sliderValues(ps) == sliderValues(shownValues);
}

presets::Preset ReadAloudPage::presetFromControls() const
{
    presets::Preset p = presets::fromSettings(shown());
    p.language = language();
    p.name = m_name->text().trimmed();
    return p;
}

void ReadAloudPage::selectPreset(const QString &id)
{
    for (int i = 0; i < m_presets->count(); ++i)
        if (m_presets->item(i)->data(Qt::UserRole).toString() == id) {
            m_presets->setCurrentRow(i);
            return;
        }
}

void ReadAloudPage::addPreset()
{
    presets::Preset p = presetFromControls();
    if (p.name.isEmpty())
        p.name = tr("My Voice");
    const QString id = presets::add(p);
    m_presetId = id;
    fillPresets();
    selectPreset(id);
    m_name->setText(presets::byId(id).name);
}

void ReadAloudPage::savePreset()
{
    const presets::Preset old = presets::byId(m_presetId);
    if (!old.isValid() || old.builtIn)
        return;
    presets::Preset p = presetFromControls();
    p.id = old.id;
    p.toolbar = old.toolbar;
    presets::change(p);
    fillPresets();
    selectPreset(old.id);
    m_name->setText(presets::byId(old.id).name);
}

void ReadAloudPage::copyPreset()
{
    const QString id = presets::copy(m_presetId);
    if (id.isEmpty())
        return;
    m_presetId = id;
    fillPresets();
    selectPreset(id);
    m_name->setText(presets::byId(id).name);
}

void ReadAloudPage::removePreset()
{
    const presets::Preset p = presets::byId(m_presetId);
    if (!p.isValid() || p.builtIn)
        return;
    // REST-10: it cannot be brought back
    if (!ask::confirm(this, tr("Remove Voice"), tr("Remove the voice \"%1\"? This cannot be undone.").arg(p.name), tr("Remove")))
        return;
    const int row = m_presets->currentRow();
    presets::remove(p.id);
    m_presetId.clear();
    fillPresets();
    if (m_presets->count() > 0)
        m_presets->setCurrentRow(qBound(0, row - 1, m_presets->count() - 1));
}

void ReadAloudPage::hidePreset()
{
    const presets::Preset p = presets::byId(m_presetId);
    if (!p.isValid() || !p.builtIn)
        return;
    presets::setHidden(p.id, !p.hidden);
    if (!p.hidden && !m_showHidden->isChecked())
        m_presetId.clear();
    fillPresets();
}

void ReadAloudPage::showSpeed()
{
    const Settings s = shown();
    ai::Engine &e = ai::Engine::instance();
    Session &session = Session::shared();
    const ai::CatalogModel *m = resolveModel(s, e.knownDevices(), true);
    const QString device = m ? speedDeviceOf(m, s.device) : QString();
    const bool running = m && session.measuring(m->id, device);
    const bool reading = session.state() != Session::Idle;
    const bool checking = e.isInstalled() && !e.isPrepared();
    const QString voices = voiceProblem();
    const AiDownloads::Voices fetching = AiDownloads::instance().voicesState(language());
    m_speedCancel->setVisible(running);
    m_measure->setVisible(!running);
    // (without the voices it fetches them first, unless they are on their way)
    m_measure->setEnabled(m && e.isInstalled() && !checking && !reading
                          && (voices.isEmpty() || (fetching != AiDownloads::Voices::Coming && fetching != AiDownloads::Voices::Queued
                                                   && fetching != AiDownloads::Voices::Complete)));
    m_measure->setToolTip(reading ? Session::busyText() : tr("Measures how fast the model speaks on this device, with a short test sentence"));
    if (checking) {
        m_speed->setText(tr("Checking the AI engine ..."));
        return;
    }
    if (!m) {
        m_speed->setText(tr("Not measured: no model is installed."));
        return;
    }
    if (running) {
        m_speed->setText(tr("Measuring the speed with a short test sentence..."));
        return;
    }
    if (const QString why = session.speedProblem(m->id, device); !why.isEmpty()) {
        m_speed->setText(tr("The speed test failed: %1").arg(why));
        return;
    }
    const double r = measuredSpeed(m->id, device);
    if (r <= 0) {
        // 0.114.0: why there is no figure
        m_speed->setText(!voices.isEmpty() ? tr("Not measured yet: the voices are missing.") :
                         reading ? tr("Not measured yet: %1").arg(Session::busyText()) :
                         !m_refused.isEmpty() ? tr("Not measured yet: %1").arg(m_refused) : tr("Not measured yet."));
        return;
    }
    if (r > 1.0)
        m_speed->setText(tr("Slower than real time (about %1 times slower on this device): Read Aloud makes a few sentences "
                            "ahead before it plays.")
                             .arg(QString::number(r, 'f', 1)));
    else
        m_speed->setText(tr("Faster than real time (%1 seconds of work for one second of sound).").arg(QString::number(r, 'f', 2)));
    // 0.103.0 (item 215): where it ran, since Automatic may have taken the processor
    if (const QString on = measuredOn(m->id, device); !on.isEmpty())
        m_speed->setText(m_speed->text() + QLatin1Char(' ') + tr("Measured on: %1.").arg(on));
}

void ReadAloudPage::measure()
{
    if (ai::Engine::instance().isInstalled() && !ai::Engine::instance().isPrepared()) {   // (STF4b) not while it is being loaded
        m_measureLater = true;
        showSpeed();
        return;
    }
    m_refused.clear();
    QString err;
    if (!Session::shared().measureSpeed(shown(), &err))
        m_refused = err;   // (no model, no voices, a text is read ...: showSpeed() says so)
    showSpeed();
}

void ReadAloudPage::onMeasured(const QString &id, double, const QString &error)
{
    showSpeed();
    showEngine();   // Automatic may take a smaller model now (this one measured slower than real time)
    if (!error.isEmpty())
        return;     // (showSpeed() has told it)
    const Settings s = shown();
    const ai::CatalogModel *m = resolveModel(s, ai::Engine::instance().knownDevices(), true);
    if (m && m->id != id && measuredSpeed(m->id, speedDeviceOf(m, s.device)) <= 0)
        measure();   // ... and that one has not been measured yet
    else
        takeUpTest();   // (a reading that ended the test and could not start)
}

// 0.114.0: a reading goes before the speed test: it ends one that runs, and none begins beside it. The test is made up for as soon as
// nothing is read any more and the page is open.
void ReadAloudPage::takeUpTest()
{
    if (!isVisible() || Session::shared().state() != Session::Idle)
        return;
    const Settings s = shown();
    const ai::CatalogModel *m = resolveModel(s, ai::Engine::instance().knownDevices(), true);
    if (m && Session::shared().testOwed(m->id, speedDeviceOf(m, s.device)))
        measure();
}

QString ReadAloudPage::voiceProblem() const
{
    const Settings s = shown();
    const ai::CatalogModel *m = resolveModel(s, ai::Engine::instance().knownDevices(), true);
    if (!m)
        return QString();
    const QString lang = effectiveLanguage(s);
    const Availability a = voiceAvailability(m, lang, s.voice, s.style);
    if (a.ok || isSmallVoice(m))
        return a.reason;
    const AiDownloads &downloads = AiDownloads::instance();
    const AiDownloads::Voices state = downloads.voicesState(lang);
    QString text = downloads.voicesText(lang);
    if (state == AiDownloads::Voices::Stopped || state == AiDownloads::Voices::Failed || state == AiDownloads::Voices::Missing)
        text += QLatin1Char(' ') + tr("Press Measure to download them.");
    return text;
}

// 0.114.0: the voices belong to the Qwen3-TTS model that the writer has downloaded. Before, they came only right after that download (for
// the language of the settings, not for the one this page shows) or when the language was changed here; a download that did not work was
// never made up for, and without the voices neither Play nor the speed test worked.
void ReadAloudPage::fetchVoices(bool again)
{
    AiDownloads::instance().ensureReadAloudPacks(language(), again);
    showState();
    showSpeed();
}

void ReadAloudPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_opened || event->spontaneous())
        return;
    m_opened = true;
    fetchVoices(true);
    takeUpTest();
}

void ReadAloudPage::apply()
{
    // 0.106.2 (item 271): only what the writer changed on the page is written, on top of what is set now (the toolbar's Voice menu may
    // have changed something while the window was open). Before, OK wrote everything the page shows: with nothing changed the language
    // "" (the program's) became "en", a preset's mark could go and the speed 0 (from the voice) became 1.0, and a running reading ended.
    const Settings page = shown();
    Settings s = Config::instance().get();
    bool changed = false;
    auto take = [&changed](auto &to, const auto &from, const auto &was) {
        if (!(from == was)) {
            to = from;
            changed = true;
        }
    };
    auto takeReal = [&changed](double &to, double from, double was) {
        if (!qFuzzyCompare(1.0 + from, 1.0 + was)) {
            to = from;
            changed = true;
        }
    };
    take(s.language, page.language, m_atLoad.language);
    take(s.model, page.model, m_atLoad.model);
    take(s.device, page.device, m_atLoad.device);
    take(s.voice, page.voice, m_atLoad.voice);
    take(s.style, page.style, m_atLoad.style);
    take(s.speed, page.speed, m_atLoad.speed);
    take(s.emotion, page.emotion, m_atLoad.emotion);
    take(s.expression, page.expression, m_atLoad.expression);
    takeReal(s.temperature, page.temperature, m_atLoad.temperature);
    take(s.seed, page.seed, m_atLoad.seed);
    takeReal(s.pitch, page.pitch, m_atLoad.pitch);
    take(s.sentencePauseMs, page.sentencePauseMs, m_atLoad.sentencePauseMs);
    take(s.paragraphPauseMs, page.paragraphPauseMs, m_atLoad.paragraphPauseMs);
    takeReal(s.innerPauseFactor, page.innerPauseFactor, m_atLoad.innerPauseFactor);
    takeReal(s.speedRate, page.speedRate, m_atLoad.speedRate);
    take(s.presetId, page.presetId, m_atLoad.presetId);
    take(s.engine, page.engine, m_atLoad.engine);
    if (changed)
        Config::instance().set(s);
    m_keep = Config::instance().get();
    m_atLoad = page;
}

} // namespace readaloud
} // namespace qb
