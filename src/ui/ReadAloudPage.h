#pragma once
// 0.99.0 (item 114), rebuilt in 0.100.0 (items 136 and 138): File > Options > Read Aloud > Voice. From top to bottom:
//   - the language, the engine line and the model form of the one speech model in the short form (no engine or size menu, ui/AiEngineBar.h
//     and ui/AiModelForm.h), the device and the speed test of the model;
//   - the presets of the language: a list whose tick decides what the toolbar's drop-down shows, with Add, Save Changes, Copy, Remove
//     (own presets) and Hide / Show (built-in presets, which are neither changed nor deleted);
//   - the reading of the preset chosen: the voice, emotion (whiny to happy) and expression (calm to active) in five steps each, and the
//     sliders for the speed, the pitch, the pauses after a sentence and a paragraph and inside a sentence, the liveliness, and the tick
//     "Same reading every time" (a fixed seed).
// The place for the engine choice (Automatic, Qwen3-TTS, Pocket TTS, Phonon) is the form's engine row of the model part (Settings::engine): the page shows
// it as soon as the catalog has a second speech engine, with one short line (raEngineReason) that says which engine reads and why
// (chooseEngine()). With a small voice (Pocket TTS, Phonon) the controls it cannot do (emotion, expression) are hidden (controlsFor()); the
// small voices' models appear only under the engine choice (the form's size menu), never as voices of Qwen3-TTS.
//
// 0.114.0: the page fetches the voices of the language it shows when a Qwen3-TTS model is there and they are missing (fetchVoices()), and
// says so (raState); the speed line says why nothing is measured; a test that a reading ended is taken up again.
//
// What the preset buttons do is kept at once (presets are per computer, core/ReadAloudPresets.h); the language, the preset chosen and
// the values of the controls are kept by OK and Apply of the Options window (apply()). Kept per device (readaloud::Config).
// Object names: readAloudPage, raLanguage, raDevice, raSpeed (the measured speed), raPresets, raPresetName, raPresetAdd, raPresetSave,
// raMeasure, raSpeedCancel, raState, raPresetCopy, raPresetRemove, raPresetHide, raShowHidden, raVoice, raEmotion, raExpression, raSpeedSlider, raPitch, raSentencePause,
// raParagraphPause, raInnerPause, raLively, raSameReading, raAvailability, raEngineReason.
#include "core/ReadAloud.h"
#include "core/ReadAloudPresets.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSlider;

namespace qb {

class AiEngineBar;
class AiModelForm;

namespace readaloud {

class ReadAloudPage : public QWidget
{
    Q_OBJECT
public:
    explicit ReadAloudPage(QWidget *parent = nullptr);
    void apply();                    // the widgets -> the settings
    Settings shown() const;
    bool controlsMatchPreset(const Settings &shownValues) const;          // what the widgets show now
    // the speed test of the model shown (also started when the choice changes, and by the button "Measure")
    void measure();

    // the presets list
    QString currentPresetId() const { return m_presetId; }
    void selectPreset(const QString &id);
    void addPreset();                // from the controls and the name field
    void savePreset();               // own preset: the controls -> the preset
    void copyPreset();
    void removePreset();
    void hidePreset();               // built-in: hide or show
    // the levels of the sliders as values (the checks)
    static const QList<double> &livelySteps();       // temperatures; 0 = the engine's default
    static const QList<double> &innerPauseSteps();   // factors of the gaps inside a sentence

protected:
    void showEvent(QShowEvent *event) override;

private:
    void fill();                     // the lists, after an install or a change of language
    void showState();                // what is missing before a text can be read
    QString voiceProblem() const;    // why the model that reads has no voice of the language ("": it has)
    void fetchVoices(bool again);    // the voices and styles of the language shown, when they are missing
    void takeUpTest();               // a speed test that a reading ended or refused, when nothing is read
    void fillPresets();
    void loadControls(const Settings &s);
    void showReadouts();
    void showPresetState();
    void showSpeed();
    void showEngine();               // the engine line (which engine reads and why) and the controls that engine offers
    static QString engineKeyOf(const QString &setting);       // Settings::engine -> the form's key
    static QString engineSettingOf(const QString &key);       // the form's key -> Settings::engine
    QString keptModel(const QString &id) const;               // what Settings::model names after `id` was chosen in the form
    void onMeasured(const QString &id, double ratio, const QString &error);
    QString language() const;
    presets::Preset presetFromControls() const;

    QComboBox *m_language = nullptr, *m_device = nullptr, *m_voice = nullptr;
    QPushButton *m_speedCancel = nullptr;   // 0.103.0 (item 207): ends the speed test
    QPushButton *m_measure = nullptr;       // 0.114.0: starts it
    QLabel *m_speed = nullptr, *m_state = nullptr, *m_availability = nullptr, *m_engineReason = nullptr;
    QFormLayout *m_readingForm = nullptr;
    AiEngineBar *m_engineBar = nullptr;
    AiModelForm *m_form = nullptr;
    QListWidget *m_presets = nullptr;
    QLineEdit *m_name = nullptr;
    QPushButton *m_add = nullptr, *m_save = nullptr, *m_copy = nullptr, *m_remove = nullptr, *m_hide = nullptr;
    QCheckBox *m_showHidden = nullptr, *m_same = nullptr;
    QSlider *m_emotion = nullptr, *m_expression = nullptr, *m_speedSlider = nullptr, *m_pitch = nullptr, *m_sentencePause = nullptr,
            *m_paragraphPause = nullptr, *m_inner = nullptr, *m_lively = nullptr;
    QList<QLabel *> m_readouts;
    Settings m_keep;
    Settings m_atLoad; // 0.106.2 (item 271): the page's values as they were shown at its start (or the last OK): OK writes only the changes
    QString m_presetId;
    bool m_filling = false;
    bool m_engineWait = false;   // (STF4b) the AI engine is loaded in a work thread; the page fills again then
    bool m_measureLater = false;            // 0.114.0: asked for while the engine was being loaded
    bool m_opened = false;
    QString m_refused;                      // why the last speed test could not begin
};

} // namespace readaloud
} // namespace qb
