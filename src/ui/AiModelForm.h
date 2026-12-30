#pragma once
// 0.100.0 (item 135): the model menus of every page where an AI model is chosen: one short form with drop-down lists instead
// of a long list of models.
//
//   Engine:   [ Qwen3-TTS            v]      (a list that has one entry only is not shown)
//   Language: [ English              v]
//   Size:     [ Qwen3-TTS 1.7B (Q4), 1.4 GB, not downloaded  v]
//   <the model chosen: downloaded or not, and whether it fits this computer>             [Download (1.4 GB)]
//   [=====progress=====] [Cancel]                                                    (while it is downloaded)
//
// Every model of the catalog (resources/ai/models.json) of the page's kinds is in the menus, downloaded or not; what is not
// downloaded says so in the entry. Engine, language and size are shown only where the function has a choice. 0.114.0 (cleanup of old
// options): the model that is chosen is downloaded here (ui/AiDownloadRow.h); no window is opened any more, and the button "All
// Models..." went: the list of all of them is in File > Options > General > AI Models (ui/AiModelList.h).
//
// API:
//   AiModelForm(kinds, parent)   kinds: the catalog's kinds this page chooses from ("tts", "asr", "handwriting", "wordlist")
//   model()                      the id of the model the menus stand on ("" when the catalog has none for these kinds)
//   setModel(id)                 sets the menus to a model without any signal
//   setLanguageRowAllowed(false) never shows the language menu (a page that chooses the language itself, such as Read Aloud's)
//   setAutomaticEngine(true)     the engine menu gets a first entry "Automatic" (key "auto") when there are two engines or more (Read Aloud's
//                                choice Automatic / Qwen3-TTS / Pocket TTS / Phonon); then the size menu lists the models of every engine
//   engineChoice(), setEngineChoice(key)   the engine menu's key: "auto" or a catalog engine ("qwen3-tts", "pocket-tts")
//   refresh()                    reads the catalog and the disk again (also after every download and removal)
//   rowVisible(Row)              which of the menus are shown
//   row()                        the line with the Download button (of a function that reads aloud it shows the download of the voices and
//                                styles as well, which follow their model by themselves)
//   signals: modelChosen(id)     the writer chose a model (any state)
// Object names: aiModelForm, aiFormEngine, aiFormLanguage, aiFormSize, aiFormState (the line's text); the others: ui/AiDownloadRow.h.
#include <QStringList>
#include <QWidget>

class QComboBox;

namespace qb {

class AiDownloadRow;

class AiModelForm : public QWidget
{
    Q_OBJECT
public:
    enum class Row { Engine, Language, Size };
    explicit AiModelForm(const QStringList &kinds, QWidget *parent = nullptr);

    QStringList kinds() const { return m_kinds; }
    QString model() const;
    void setModel(const QString &id);
    AiDownloadRow *row() const { return m_row; }
    void setLanguageRowAllowed(bool on);
    void setAutomaticEngine(bool on);
    QString engineChoice() const;
    void setEngineChoice(const QString &key);
    bool rowVisible(Row r) const;
    QStringList entries(Row r) const;       // the texts of a menu (the tests)
    void choose(Row r, int index);          // as the writer: a menu's entry
    QString stateText() const;

public slots:
    void refresh();

signals:
    void engineChosen(const QString &key);   // the writer chose in the engine menu ("auto" or the engine's id)
    void sizeChosen(const QString &id);      // the writer picked in the size row (modelChosen follows)
    void modelChosen(const QString &id);

private:
    void fillEngines(const QString &wantEngine);
    void fillLanguages(const QString &wantLanguage);
    void fillSizes(const QString &wantModel);
    void showState();
    void chosen();

    QStringList m_kinds;
    QComboBox *m_engine = nullptr, *m_language = nullptr, *m_size = nullptr;
    QWidget *m_engineRow = nullptr, *m_languageRow = nullptr, *m_sizeRow = nullptr;
    AiDownloadRow *m_row = nullptr;
    bool m_filling = false, m_languageAllowed = true, m_auto = false;
    bool m_languageMatters = false;   // (the models offered depend on the language: only then the language has a menu)
};

} // namespace qb
