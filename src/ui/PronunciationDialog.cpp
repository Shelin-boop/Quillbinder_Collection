#include "ui/PronunciationDialog.h"

#include "core/ReadAloud.h"
#include "ui/AiDownloads.h"
#include "ui/AiModelWindow.h"
#include "ui/Language.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace qb {

QStringList PronunciationDialog::hintLanguages()
{
    return {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("fr"),
            QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("ru")};
}

QString PronunciationDialog::hintFor(const QString &language)
{
    // (generic examples only; each text tells how a reader of that language writes a sound so that the voice reads it right)
    if (language == QLatin1String("en"))
        return tr("Spell the word the way it sounds, in short pieces joined by hyphens or blanks. A long vowel: double it or add a "
                  "letter (\"ee\" as in \"meet\", \"oo\" as in \"moon\", \"ay\" as in \"day\"). A short vowel: one letter (\"a\" as in "
                  "\"cat\", \"i\" as in \"sit\"). Stress: write the stressed piece in capitals (\"ba-NA-na\"). A hard \"g\" is \"g\", a "
                  "soft one \"j\". Example: \"colonel\" -> \"KER-nul\".");
    if (language == QLatin1String("de"))
        return tr("Spell the word the way a German reader says it. Long vowel: one vowel before a single consonant, or with \"h\" or a "
                  "doubled vowel (\"Ruhe\", \"Beet\"); short vowel: before a doubled consonant (\"Bett\", \"Mutter\"). Stress: the "
                  "stressed syllable in capitals (\"ba-NA-ne\"). German spellings of sounds: \"sch\" for the sh sound, \"z\" for ts, "
                  "\"w\" for English v, \"j\" for English y, \"ch\" as in \"ich\" or \"ach\". Example: \"Orange\" -> \"o-RANG-sche\".");
    if (language == QLatin1String("es"))
        return tr("Spell the word the way a Spanish reader says it, in syllables joined by hyphens. Spanish has five vowels (a e i o u) "
                  "and no long or short ones. Stress: the stressed syllable in capitals (\"ba-NA-na\"). Spanish spellings of "
                  "sounds: \"j\" for the throaty h, \"gu\" before e or i for a hard g, \"qu\" or \"k\" for k, \"ll\" or \"y\" for the y "
                  "sound, \"gü\" for gw; \"h\" is silent. Example: \"whisky\" -> \"güis-ki\".");
    if (language == QLatin1String("fr"))
        return tr("Spell the word the way a French reader says it, in syllables joined by hyphens. Vowels: \"é\" (closed) and \"è\" "
                  "(open) differ, \"ou\" is the oo sound, \"u\" the rounded ee sound, \"eu\" the rounded e. Nasal vowels are written "
                  "\"an\", \"on\", \"in\". Stress falls on the last syllable of a group: write it in capitals (\"ba-na-NE\"). \"ch\" "
                  "is the sh sound, \"j\" the zh sound, \"gn\" the ny sound. Example: \"week-end\" -> \"ouik-ènd\".");
    if (language == QLatin1String("pt"))
        return tr("Spell the word the way a Portuguese reader says it, in syllables joined by hyphens. Open and closed vowels: \"é\" "
                  "and \"ó\" are open, \"ê\" and \"ô\" closed. Nasal sounds: \"ão\", \"ã\", \"em\", \"om\". Stress: the stressed "
                  "syllable in capitals (\"ba-NA-na\"). \"ch\" is the sh sound, \"lh\" the ly sound, \"nh\" the ny sound, \"ss\" a "
                  "sharp s, a single \"s\" between vowels sounds like z. Example: \"mouse\" -> \"mau-zi\".");
    if (language == QLatin1String("it"))
        return tr("Spell the word the way an Italian reader says it, in syllables joined by hyphens. Double consonants are heard "
                  "(\"pala\" and \"palla\" differ). \"e\" and \"o\" can be open (\"è\", \"ò\") or closed (\"é\", \"ó\"). Stress: the "
                  "stressed syllable in capitals (\"ba-NA-na\"). Italian spellings of sounds: \"c\" and \"g\" before e or i are soft "
                  "(ch and j sounds), \"ch\" and \"gh\" keep them hard, \"sc\" before e or i is the sh sound, \"gn\" the ny sound. "
                  "Example: \"weekend\" -> \"uìk-end\".");
    if (language == QLatin1String("ru"))
        return tr("Spell the word in Cyrillic the way a Russian reader says it, in syllables joined by hyphens. Stress: the stressed "
                  "syllable in capitals (\"ба-НА-н\"). Unstressed \"о\" sounds like \"а\" and unstressed \"е\" like \"и\": write what "
                  "you hear. Hard and soft consonants are set by the vowel after them: \"а, о, у, ы, э\" keep the consonant hard, "
                  "\"я, ё, ю, и, е\" make it soft. Example: \"хот-дог\" -> \"хот-ДОГ\".");
    return tr("Spell the word the way a reader of the language would sound it out, in short pieces joined by hyphens. Mark the "
              "stressed piece in capitals. Write each sound with the letters your language uses for it; try the word with Play and "
              "change the spelling until it sounds right.");
}

PronunciationDialog::PronunciationDialog(const pronunciation::Entry &entry, QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("pronunciationDialog"));
    setWindowTitle(tr("Pronunciation"));
    auto *lay = new QVBoxLayout(this);
    auto *f = new QFormLayout;
    m_word = new QLineEdit(entry.word, this);
    m_word->setObjectName(QStringLiteral("pronWord"));
    m_word->setPlaceholderText(tr("The word as you write it"));
    f->addRow(tr("Word:"), m_word);
    auto *row = new QWidget(this);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    m_spoken = new QLineEdit(entry.spoken, row);
    m_spoken->setObjectName(QStringLiteral("pronSpoken"));
    m_spoken->setPlaceholderText(tr("How it is spoken, spelled out"));
    m_play = new QPushButton(tr("Play"), row);
    m_play->setObjectName(QStringLiteral("pronPlay"));
    h->addWidget(m_spoken, 1);
    h->addWidget(m_play);
    f->addRow(tr("Spoken as:"), row);
    lay->addLayout(f);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("pronStatus"));
    m_status->setWordWrap(true);
    lay->addWidget(m_status);

    auto *hl = new QHBoxLayout;
    auto *lbl = new QLabel(tr("Hints for:"), this);
    m_language = new QComboBox(this);
    m_language->setObjectName(QStringLiteral("pronHintLanguage"));
    for (const QString &code : hintLanguages())
        m_language->addItem(language::displayName(code), code);
    lbl->setBuddy(m_language);
    hl->addWidget(lbl);
    hl->addWidget(m_language, 1);
    lay->addLayout(hl);
    m_hint = new QTextBrowser(this);
    m_hint->setObjectName(QStringLiteral("pronHint"));
    m_hint->setMinimumHeight(110);
    lay->addWidget(m_hint, 1);
    auto *note = new QLabel(tr("The entry counts for every language of this project; the hints only help you to spell it for the "
                               "language that reads it."),
                            this);
    note->setWordWrap(true);
    lay->addWidget(note);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_language, &QComboBox::currentIndexChanged, this, [this] { showHint(); });
    connect(m_play, &QPushButton::clicked, this, [this] { play(); });
    connect(&AiDownloads::instance(), &AiDownloads::changed, this, [this] { refreshPlay(); });

    const QString own = readaloud::effectiveLanguage(readaloud::Config::instance().get());
    const int at = m_language->findData(own);
    m_language->setCurrentIndex(at >= 0 ? at : 0);
    showHint();
    refreshPlay();
}

pronunciation::Entry PronunciationDialog::entry() const
{
    return {m_word->text().trimmed(), m_spoken->text().trimmed()};
}

void PronunciationDialog::showHint() { m_hint->setPlainText(hintFor(m_language->currentData().toString())); }

bool PronunciationDialog::playStruckThrough() const { return m_play->font().strikeOut(); }

void PronunciationDialog::refreshPlay()
{
    QString why;
    const bool usable = readaloud::modelUsable(&why);
    QFont f = m_play->font();
    f.setStrikeOut(!usable);
    m_play->setFont(f);
    m_play->setToolTip(usable ? tr("Reads the respelling with the voice that is set for Read Aloud")
                              : tr("No Read Aloud model is installed: click to open the download window"));
}

void PronunciationDialog::play()
{
    refreshPlay();
    if (!readaloud::modelUsable()) {
        AiModelWindow::open({QStringLiteral("tts")}, this);
        return;
    }
    const QString text = m_spoken->text().trimmed();
    if (text.isEmpty()) {
        m_status->setText(tr("Write how the word is spoken first."));
        return;
    }
    readaloud::Session &session = readaloud::Session::shared();
    if (session.state() != readaloud::Session::Idle)
        session.stop();
    // the respelling is read as it is: the project's list is not applied to it
    const pronunciation::List keep = session.pronunciations();
    session.setPronunciations({});
    QString err;
    const bool ok = session.start(text, 0, readaloud::Config::instance().get(), &err);
    session.setPronunciations(keep);
    m_status->setText(ok ? QString() : err);
}

} // namespace qb
