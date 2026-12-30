#pragma once
// 0.100.0 (item 136): the dialog of one entry of the pronunciation list: the word, how it is spoken (a respelling in the spelling of
// the language that reads it), a help text per language (long and short vowels, stress, how a sound is written in that language) and
// a Play button that reads the respelling with the voice that is set. One entry counts for all languages of the project; the hints'
// language only decides which help is shown.
//
// Play is struck through while no Read Aloud model is installed (readaloud::modelUsable()); a click then opens the page of
// the options where it is downloaded (0.114.0; before, a window of its own) instead. Object names: pronWord, pronSpoken, pronHintLanguage, pronHint, pronPlay, pronStatus.
#include "core/Pronunciation.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;

namespace qb {

class PronunciationDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PronunciationDialog(const pronunciation::Entry &entry, QWidget *parent = nullptr);
    pronunciation::Entry entry() const;
    // the help text for a language of the program (the languages Read Aloud speaks have their own, any other the general one)
    static QString hintFor(const QString &language);
    static QStringList hintLanguages();
    // what the Play button does (also the checks'): reads the respelling, or opens the download window when no model is installed
    void play();
    bool playStruckThrough() const;

private:
    void refreshPlay();
    void showHint();

    QLineEdit *m_word = nullptr, *m_spoken = nullptr;
    QComboBox *m_language = nullptr;
    QTextBrowser *m_hint = nullptr;
    QPushButton *m_play = nullptr;
    QLabel *m_status = nullptr;
};

} // namespace qb
