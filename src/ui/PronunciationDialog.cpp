#include "ui/PronunciationDialog.h"

#include "core/ReadAloud.h"
#include "ui/AiDownloads.h"
#include "ui/OptionsDialog.h"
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
    return {QStringLiteral("en"), QStringLiteral("de")}; // 0.108.0 (the user, 2026-12-17): English and German only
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
                              : tr("Read Aloud has no model yet: click to see where it is downloaded"));
}

void PronunciationDialog::play()
{
    refreshPlay();
    if (!readaloud::modelUsable()) {
        // 0.114.0: the download is on the page Read Aloud > Voice of the options (before, a window of its own opened). The options that
        // are open already lie behind this window: then it says where; else they open over it
        if (!OptionsDialog::shown())
            OptionsDialog::run(this, [](OptionsDialog &dlg) { dlg.showSection(OptionsDialog::SReadAloud); });
        refreshPlay();
        if (!readaloud::modelUsable())
            m_status->setText(tr("Read Aloud has no model yet. It is downloaded in File > Options > Read Aloud, page Voice."));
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
