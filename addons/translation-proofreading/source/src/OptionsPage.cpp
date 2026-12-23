#include "OptionsPage.h"

#include "DeepL.h"
#include "Languages.h"
#include "TranslateTool.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QCoreApplication>
#include <QEventLoop>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace tp {

namespace {
// 0.100.0 (item 143): a note of one line: the first sentence of a longer text, else the text cut at a word (the whole text is
// the tool tip)
QString oneLine(const QString &text, int max = 100)
{
    const QString plain = QString(text).remove(QRegularExpression(QStringLiteral("<[^>]*>"))).replace(QLatin1String("&gt;"), QLatin1String(">")).simplified();
    if (plain.size() <= max)
        return plain;
    const int dot = plain.indexOf(QRegularExpression(QStringLiteral("[.!?](\\s|$)")));
    if (dot > 0 && dot + 1 <= max)
        return plain.left(dot + 1);
    const int paren = plain.lastIndexOf(QStringLiteral(" ("), max);
    if (paren >= 30)
        return plain.left(paren);
    QString cut = plain.left(max - 3);
    const int space = cut.lastIndexOf(QLatin1Char(' '));
    if (space > max / 2)
        cut = cut.left(space);
    return cut + QStringLiteral("...");
}
} // namespace

OptionsPage::OptionsPage(TranslateTool *tool, QWidget *parent)
    : m_tool(tool)
{
    m_w = new QWidget(parent);
    m_w->setObjectName(QStringLiteral("tpOptions"));
    auto *l = new QVBoxLayout(m_w);
    // 0.100.0 (item 143): the explanation and the licenses are in Help > About, tab AI models; the page keeps the AI note and a
    // "Details..." link
    {
        auto *row = new QWidget(m_w);
        row->setObjectName(QStringLiteral("aiNoteRow"));
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        m_aiNote = new QLabel(row);
        m_aiNote->setObjectName(QStringLiteral("aiNote"));
        h->addWidget(m_aiNote);
        auto *details = new QPushButton(tr("Details..."), row);
        details->setObjectName(QStringLiteral("detailsLink"));
        details->setProperty("aboutPart", QStringLiteral("translation"));
        details->setFlat(true);
        details->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        details->setCursor(Qt::PointingHandCursor);
        QFont df = details->font();
        df.setUnderline(true);
        details->setFont(df);
        details->setToolTip(tr("More about this in Help > About, tab AI models"));
        connect(details, &QPushButton::clicked, details, [this] {
            // (the main window's own slot; a program without it shows nothing)
            if (m_tool->host() && m_tool->host()->window())
                QMetaObject::invokeMethod(m_tool->host()->window(), "showAboutPart", Q_ARG(QString, QStringLiteral("translation")));
        });
        h->addWidget(details);
        h->addStretch(1);
        l->addWidget(row);
    }
    const Machine machine = Machine::now();
    const QString computerText = machine.totalMB > 0
        ? tr("This computer has %1 GB of memory, %2 GB free now. A model that needs more "
             "than it can give is not offered for download, and is not loaded when too "
             "little memory is free.")
              .arg(machine.totalMB / 1024.0, 0, 'f', 1)
              .arg(machine.availableMB / 1024.0, 0, 'f', 1)
        : QString();
    auto *computer = new QLabel(oneLine(computerText), m_w);
    computer->setToolTip(computerText);
    computer->setObjectName(QStringLiteral("tpMachine"));
    computer->setWordWrap(true);
    computer->setVisible(machine.totalMB > 0);
    l->addWidget(computer);
    l->addWidget(modelGroup(QStringLiteral("model"), tr("Model"),
                            tr("Hy-MT3 7B is the standard model: it translates best and does nothing else. Hy-MT3 7B small is almost as "
                               "good, needs less memory and is slower: the standard model on a computer with 8 GB. A text to proofread "
                               "goes to the Qwen3 model you have downloaded. Qwen3 1.7B and Qwen3 4B translate and proofread, and get "
                               "the meaning wrong more often. One model is loaded at a time."),
                            {QStringLiteral("hy-mt3-7b"), QStringLiteral("hy-mt3-7b-small"), QStringLiteral("qwen3-4b"), QStringLiteral("qwen3-1.7b")}, true));
    // 2.1: Hy-MT3 runs in the program's AI engine, a package of its own: its line with the buttons that install it, shown while
    // Hy-MT3 is chosen and the engine is missing or older than the one that has llama.cpp (refresh)
    if (m_tool->hostHasRegistry() && m_tool->store()->model(QStringLiteral("hy-mt3-7b"))) {
        m_engineBox = new QWidget(m_w);
        m_engineBox->setObjectName(QStringLiteral("tpEngine"));
        auto *e = new QVBoxLayout(m_engineBox);
        e->setContentsMargins(0, 0, 0, 0);
        m_engineText = new QLabel(m_engineBox);
        m_engineText->setObjectName(QStringLiteral("tpEngineText"));
        m_engineText->setWordWrap(true);
        e->addWidget(m_engineText);
        if (QWidget *panel = m_tool->host()->aiPanel({}, m_engineBox)) {
            e->addWidget(panel);
            if (panel->metaObject()->indexOfSignal("changed()") >= 0)
                connect(panel, SIGNAL(changed()), this, SLOT(refresh()));
        }
        l->addWidget(m_engineBox);
    }
    for (QAbstractButton *b : m_groups.value(QStringLiteral("model"))->buttons())
        connect(b, &QAbstractButton::toggled, this, &OptionsPage::refresh);
    if (m_tool->canUseDeepL())
        l->addWidget(deepLGroup());
    QStringList dictionaries;
    for (const Language &lang : languages())
        if (lang.code != QLatin1String("en") && m_tool->store()->model(dictionaryIdFor(lang.code)))
            dictionaries << dictionaryIdFor(lang.code);
    auto *dict = modelGroup(QStringLiteral("dictionaries"), tr("Dictionaries"),
                            tr("What a single word means in each language: its word classes and meanings. English needs no download "
                               "(WordNet is built in). Each is a separate download under its own license, which is shown first."),
                            dictionaries, false);
    dict->setObjectName(QStringLiteral("tpDictionaries"));
    l->addWidget(dict);
    // models of the earlier versions: offered for removal (the update from 1.6)
    m_removedBox = new QGroupBox(tr("Models of earlier versions"), m_w);
    m_removedBox->setObjectName(QStringLiteral("tpRemovedModels"));
    auto *rb = new QVBoxLayout(m_removedBox);
    m_removedText = new QLabel(m_removedBox);
    m_removedText->setWordWrap(true);
    rb->addWidget(m_removedText);
    m_removedButton = new QPushButton(tr("Remove These Files"), m_removedBox);
    m_removedButton->setObjectName(QStringLiteral("tpRemoveOld"));
    rb->addWidget(m_removedButton);
    connect(m_removedButton, &QPushButton::clicked, this, [this] {
        // (TRANSLATION-10) one question, with what goes
        QStringList list;
        for (const auto &r : m_tool->removedModels()) {
            list << (r.isLink ? tr("- %1 (a link: only the link is removed)").arg(r.id)
                              : tr("- %1 (%2 MB)").arg(r.id).arg(r.bytes / 1000000));
        }
        if (list.isEmpty())
            return;
        QMessageBox box(QMessageBox::Question, m_tool->name(), tr("Remove these folders from the disk?"),
                        QMessageBox::Cancel, m_w);
        box.setInformativeText(list.join(QLatin1Char('\n')));
        QPushButton *remove = box.addButton(tr("Remove These Files"), QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != remove)
            return;
        QString error;
        if (!m_tool->removeRemovedModels(&error))
            QMessageBox::warning(m_w, m_tool->name(), error);
        refresh();
    });
    l->addWidget(m_removedBox);

    auto *rules = new QGroupBox(tr("Rules for the result"), m_w);
    auto *rl = new QVBoxLayout(rules);
    m_noDash = new QCheckBox(tr("No em-dashes (a dash between words becomes a comma; the models may not write one)"), rules);
    m_american = new QCheckBox(tr("American spelling (colour → color, realise → realize, towards → toward ...)"), rules);
    m_curly = new QCheckBox(tr("Curly quotes and apostrophes (“don’t”)"), rules);
    m_ellipsis = new QCheckBox(tr("Three periods (...) instead of the ellipsis character"), rules);
    for (QCheckBox *c : {m_noDash, m_american, m_curly, m_ellipsis}) {
        c->setChecked(true);
        rl->addWidget(c);
    }
    // 0.100.0 (item 143, the release's check with this part built): one line on the page, the whole text as the tool tip
    const QString ownText = tr("Your own replacements, one per line, as <i>old =&gt; new</i> (whole words; the case of "
                               "the first letter is kept):");
    auto *own = new QLabel(oneLine(ownText) + QLatin1Char(':'), rules);
    own->setToolTip(ownText);
    own->setWordWrap(true);
    rl->addWidget(own);
    m_replacements = new QPlainTextEdit(rules);
    m_replacements->setObjectName(QStringLiteral("tpReplacements"));
    m_replacements->setPlaceholderText(QStringLiteral("OK => okay\nalright => all right"));
    m_replacements->setMaximumHeight(90);
    rl->addWidget(m_replacements);
    m_replacementErrors = new QLabel(rules);
    m_replacementErrors->setVisible(false);
    rl->addWidget(m_replacementErrors);
    connect(m_replacements, &QPlainTextEdit::textChanged, this, [this] {
        QStringList errors;
        parseReplacements(m_replacements->toPlainText(), &errors);
        m_replacementErrors->setText(errors.join(QLatin1Char('\n')));
        m_replacementErrors->setVisible(!errors.isEmpty());
    });
    l->addWidget(rules);

    auto *speed = new QGroupBox(tr("Speed"), m_w);
    auto *sf = new QFormLayout(speed);
    if (m_tool->hostHasRegistry()) {
        // 1.6 (program 0.99.0): the cores and the time after which unused models are unloaded are the program's one setting for
        // all AI functions; there is no call to open its page from here, so the text names the place
        auto *shared = new QLabel(tr("Processor cores and unloading: File > Options > General > AI Models."), speed);
        shared->setToolTip(tr("The number of processor cores and the time after which a model that is not used is "
                              "unloaded are set for all AI functions together, in File > Options > General > AI Models."));
        shared->setObjectName(QStringLiteral("tpSharedSettings"));
        shared->setWordWrap(true);
        sf->addRow(shared);
    } else {
        m_threads = new QSpinBox(speed);
        m_threads->setRange(1, qMax(1, QThread::idealThreadCount()));
        m_threads->setToolTip(tr("One core is left free by default, so that the computer stays responsive; the work runs "
                                 "at a low priority."));
        sf->addRow(tr("Processor threads:"), m_threads);
        m_unload = new QSpinBox(speed);
        m_unload->setRange(0, 24 * 60);
        m_unload->setSuffix(tr(" minutes"));
        m_unload->setSpecialValueText(tr("never"));
        m_unload->setToolTip(tr("A model that was not used for this long is unloaded, so that it takes no memory. The next work "
                                "loads it again."));
        sf->addRow(tr("Unload models after:"), m_unload);
    }
    m_pause = new QSpinBox(speed);
    m_pause->setObjectName(QStringLiteral("tpTypingPause"));
    m_pause->setRange(100, 5000);
    m_pause->setSingleStep(100);
    m_pause->setSuffix(tr(" ms"));
    m_pause->setToolTip(tr("The pause in typing after which the text is translated or proofread again."));
    sf->addRow(tr("Pause in typing:"), m_pause);
    m_rest = new QSpinBox(speed);
    m_rest->setObjectName(QStringLiteral("tpRest"));
    m_rest->setRange(300, 5000);
    m_rest->setSingleStep(100);
    m_rest->setSuffix(tr(" ms"));
    m_rest->setToolTip(tr("How long the pointer rests on a clicked word of the input before words of a similar meaning appear."));
    sf->addRow(tr("Rest on a word:"), m_rest);
    l->addWidget(speed);

    l->addStretch(1);

    // the settings
    m_noDash->setChecked(m_tool->setting(QStringLiteral("noEmDash"), true).toBool());
    m_american->setChecked(m_tool->setting(QStringLiteral("american"), true).toBool());
    m_curly->setChecked(m_tool->setting(QStringLiteral("curlyQuotes"), true).toBool());
    m_ellipsis->setChecked(m_tool->setting(QStringLiteral("plainEllipsis"), true).toBool());
    m_replacements->setPlainText(m_tool->setting(QStringLiteral("replacements")).toString());
    if (m_threads)
        m_threads->setValue(m_tool->threads());
    m_pause->setValue(m_tool->setting(QStringLiteral("typingPause"), 700).toInt());
    m_rest->setValue(m_tool->setting(QStringLiteral("restMs"), 1000).toInt());
    if (m_unload)
        m_unload->setValue(m_tool->unloadMinutes());

    connect(m_tool->store(), &ModelStore::progress, this, [this](const QString &id, qint64 done, qint64 total) {
        for (const Row &r : m_rows.values(id)) {
            r.bar->setVisible(true);
            r.bar->setRange(0, 1000);
            r.bar->setValue(total > 0 ? int(1000 * done / total) : 0);
            r.state->setText(tr("Downloading: %1 of %2 MB").arg(done / 1000000).arg(total / 1000000));
        }
    });
    connect(m_tool->store(), &ModelStore::finished, this, [this](const QString &id, bool ok, const QString &message) {
        refresh();
        if (!ok)
            for (const Row &r : m_rows.values(id))
                r.state->setText(message);
    });
    refresh();
}

QWidget *OptionsPage::modelGroup(const QString &key, const QString &title, const QString &intro, const QStringList &ids, bool choosable)
{
    auto *box = new QGroupBox(title, m_w);
    auto *g = new QGridLayout(box);
    int row = 0;
    box->setToolTip(intro);   // (0.100.0, item 143: the explanation is the tool tip, not a paragraph of the page)
    auto *group = new QButtonGroup(box);
    if (choosable)
        m_groups.insert(key, group);
    const QString chosen = choosable ? m_tool->chosenModel() : QString();
    QList<CatalogModel> list;
    for (const QString &id : ids)
        if (const CatalogModel *c = m_tool->store()->model(id))
            list << *c;
    QLabel *plainTitle = nullptr;
    for (const CatalogModel &m : list) {
        Row r;
        QWidget *titleWidget = nullptr;
        if (choosable) {
            r.choose = new QRadioButton(m.title, box);
            r.choose->setObjectName(QStringLiteral("tpChoose:") + m.id);
            r.choose->setProperty("modelId", m.id);
            group->addButton(r.choose);
            r.choose->setChecked(m.id == chosen);
            titleWidget = r.choose;
        } else {
            plainTitle = new QLabel(QStringLiteral("<b>%1</b>").arg(m.title.toHtmlEscaped()), box);
            plainTitle->setObjectName(QStringLiteral("tpTitle:") + m.id);
            titleWidget = plainTitle;
        }
        // (2.1) the catalog's line in the add-on's language: the context tp::Catalog of the translation file
        const QString summary = QCoreApplication::translate("tp::Catalog", m.summary.toUtf8().constData());
        // (a model without a memory need has no %3: the numbering skips it, so the arguments are given by number)
        QString infoText = m.memoryMB > 0 ? tr("%1<br>%2 MB to download, about %3 MB of memory while working. License: "
                                               "<a href=\"%4\">%5</a>%6.")
                                          : tr("%1<br>%2 MB to download. License: <a href=\"%4\">%5</a>%6.");
        const QStringList values{summary.toHtmlEscaped(), QString::number(m.sizeMB), QString::number(m.memoryMB),
                                 m.licenseUrl.toHtmlEscaped(), m.license.toHtmlEscaped(),
                                 m.nonCommercial ? tr(" (non-commercial use only)") : QString()};
        QString filled;   // one pass: what was put in is not looked at again
        for (int i = 0; i < infoText.size(); ++i) {
            const QChar c = infoText.at(i);
            if (c == QLatin1Char('%') && i + 1 < infoText.size() && infoText.at(i + 1) >= QLatin1Char('1') && infoText.at(i + 1) <= QLatin1Char('6')) {
                filled += values.at(infoText.at(i + 1).unicode() - '1');
                ++i;
            } else {
                filled += c;
            }
        }
        // one line: what the model does; the sizes, the maker and the license are the tool tip and are listed in Help > About
        auto *info = new QLabel(oneLine(summary), box);
        info->setObjectName(QStringLiteral("tpInfo:") + m.id);
        info->setToolTip(filled);
        info->setTextFormat(Qt::PlainText);
        info->setContentsMargins(22, 0, 0, 0);
        r.state = new QLabel(box);
        r.state->setObjectName(QStringLiteral("tpState:") + m.id);
        r.state->setContentsMargins(22, 0, 0, 0);
        r.bar = new QProgressBar(box);
        r.bar->setVisible(false);
        r.bar->setTextVisible(false);
        r.bar->setMaximumHeight(8);
        r.download = new QPushButton(tr("Download"), box);
        r.download->setObjectName(QStringLiteral("tpDownload:") + m.id);
        r.remove = new QPushButton(tr("Remove"), box);
        r.folder = new QPushButton(tr("From Folder..."), box);
        r.folder->setToolTip(m.release.isEmpty()
                                 ? tr("Use the model's files from a folder (for a computer without internet): %1, from %2")
                                       .arg([&m] {
                                           QStringList names;
                                           for (const CatalogFile &f : m.files)
                                               names << f.asset;
                                           return names.join(QStringLiteral(", "));
                                       }(), m.source)
                                 : tr("Use the model's files from a folder (for a computer without internet): the files of "
                                      "the release \"%1\" of Quillbinder's repository.")
                                       .arg(m.release));
        const QString id = m.id;
        QRadioButton *choose = r.choose;
        connect(r.download, &QPushButton::clicked, this, [this, id, choose] {
            if (m_tool->store()->busyWith() == id) {
                m_tool->store()->cancel();
            } else {
                startDownload(id);
                // chosen in the group where the writer clicked; (2.1) but not a Qwen3 model beside a Hy-MT3 that is there: it is
                // downloaded for the proofreading, and Hy-MT3 goes on translating
                if (choose && m_tool->store()->busyWith() == id && !(onlyTranslator() && m_tool->store()->isInstalled(chosenHere())))
                    choose->setChecked(true);
            }
        });
        connect(r.remove, &QPushButton::clicked, this, [this, id] {
            QString error;
            if (!m_tool->store()->remove(id, &error))
                QMessageBox::warning(m_w, m_tool->name(), error);
            refresh();
        });
        connect(r.folder, &QPushButton::clicked, this, [this, id] { fromFolder(id); });
        g->addWidget(titleWidget, row, 0, 1, 1);
        g->addWidget(r.download, row, 1);
        g->addWidget(r.folder, row, 2);
        g->addWidget(r.remove, row, 3);
        ++row;
        g->addWidget(info, row++, 0, 1, 4);
        g->addWidget(r.bar, row++, 0, 1, 4);
        g->addWidget(r.state, row++, 0, 1, 4);
        m_rows.insert(m.id, r);
    }
    g->setColumnStretch(0, 1);
    return box;
}

// the model whose button is on (OK makes it the chosen one)
QString OptionsPage::chosenHere() const
{
    const QButtonGroup *g = m_groups.value(QStringLiteral("model"));
    const QAbstractButton *b = g ? g->checkedButton() : nullptr;
    return b ? b->property("modelId").toString() : QString();
}

bool OptionsPage::onlyTranslator() const
{
    const CatalogModel *m = m_tool->store()->model(chosenHere());
    return m && !m->is(QStringLiteral("corrector"));
}

// what a downloaded model does with the choice as it is on the page: " It translates." or " It proofreads.", when these are two models
QString OptionsPage::workOf(const QString &id) const
{
    ModelStore *store = m_tool->store();
    if (!m_rows.value(id).choose || !onlyTranslator() || !store->isInstalled(chosenHere()))
        return QString();
    if (id == chosenHere())
        return QLatin1Char(' ') + tr("It translates.");
    for (const QString &proof : {QStringLiteral("qwen3-4b"), QStringLiteral("qwen3-1.7b")})
        if (store->model(proof) && store->isInstalled(proof))
            return proof == id ? QLatin1Char(' ') + tr("It proofreads.") : QString();
    return QString();
}

// (2.1) how large a download is, before the click on Download: "5.1 GB"
static QString sizeText(const CatalogModel *m)
{
    const int mb = m ? m->sizeMB : 0;
    return mb >= 1000 ? QString::number(mb / 1000.0, 'f', 1) + QStringLiteral(" GB") : QString::number(mb) + QStringLiteral(" MB");
}

// 2.1. What DeepL does with the texts is said in the words of its own pages, read 2026-12-23 (deepl.com: the terms of DeepL Pro, 3.3.2
// and 8.3.11; the privacy policy): a paid plan's texts are not kept and not used; those of the free plan may be, and must hold no
// personal data.
QWidget *OptionsPage::deepLGroup()
{
    m_deepLBox = new QGroupBox(tr("DeepL (online)"), m_w);
    m_deepLBox->setObjectName(QStringLiteral("tpDeepL"));
    auto *g = new QGridLayout(m_deepLBox);
    m_deepL = new QCheckBox(tr("Translate with DeepL instead of a model on this computer"), m_deepLBox);
    m_deepL->setObjectName(QStringLiteral("tpDeepLOn"));
    g->addWidget(m_deepL, 0, 0, 1, 4);
    auto *what = new QLabel(tr("DeepL is a service on the internet: each text you send to it leaves this computer."), m_deepLBox);
    what->setObjectName(QStringLiteral("tpDeepLWhat"));
    what->setToolTip(tr("Your text goes to DeepL when you press Translate with DeepL or Translate Back, and never while you type. With "
                        "Context the sentences around it go along. Proofreading and the dictionaries stay on this computer."));
    what->setWordWrap(true);
    what->setContentsMargins(22, 0, 0, 0);
    g->addWidget(what, 1, 0, 1, 4);
    auto *label = new QLabel(tr("Your DeepL API key:"), m_deepLBox);
    label->setContentsMargins(22, 0, 0, 0);
    m_deepLKey = new QLineEdit(m_deepLBox);
    m_deepLKey->setObjectName(QStringLiteral("tpDeepLKey"));
    m_deepLKey->setEchoMode(QLineEdit::Password);
    m_deepLKey->setMaxLength(200);
    m_deepLKey->setToolTip(tr("From your account at deepl.com (API keys). It is kept where this device keeps its passwords "
                              "(File > Options > Encryption), not in a settings file."));
    label->setBuddy(m_deepLKey);
    m_deepLCheck = new QPushButton(tr("Check Key"), m_deepLBox);
    m_deepLCheck->setObjectName(QStringLiteral("tpDeepLCheck"));
    m_deepLCheck->setToolTip(tr("Asks DeepL how many characters of your plan are used. No text is sent."));
    m_deepLRemove = new QPushButton(tr("Remove Key"), m_deepLBox);
    m_deepLRemove->setObjectName(QStringLiteral("tpDeepLRemove"));
    g->addWidget(label, 2, 0);
    g->addWidget(m_deepLKey, 2, 1);
    g->addWidget(m_deepLCheck, 2, 2);
    g->addWidget(m_deepLRemove, 2, 3);
    g->setColumnStretch(1, 1);
    m_deepLState = new QLabel(m_deepLBox);
    m_deepLState->setObjectName(QStringLiteral("tpDeepLState"));
    m_deepLState->setWordWrap(true);
    m_deepLState->setContentsMargins(22, 0, 0, 0);
    g->addWidget(m_deepLState, 3, 0, 1, 4);
    m_deepLFree = new QLabel(m_deepLBox);
    m_deepLFree->setObjectName(QStringLiteral("tpDeepLFree"));
    m_deepLFree->setWordWrap(true);
    m_deepLFree->setMargin(6);
    m_deepLFree->setStyleSheet(QStringLiteral("QLabel { color: #2b1d00; background: #ffd978; border: 1px solid #b07800; border-radius: 4px; }"));
    g->addWidget(m_deepLFree, 4, 0, 1, 4);

    m_deepL->setChecked(m_tool->deepLOn());
    connect(m_deepL, &QCheckBox::clicked, this, [this](bool on) {
        if (on && !confirmDeepL())
            m_deepL->setChecked(false);
        refreshDeepL();
    });
    connect(m_deepLKey, &QLineEdit::textChanged, this, [this] {
        m_deepLRemoved = m_deepLRemoved && m_deepLKey->text().trimmed().isEmpty();
        m_deepLState->setProperty("checked", QString());
        refreshDeepL();
    });
    connect(m_deepLCheck, &QPushButton::clicked, this, &OptionsPage::checkDeepLKey);
    connect(m_deepLRemove, &QPushButton::clicked, this, [this] {
        m_deepLRemoved = true;
        m_deepL->setChecked(false);
        m_deepLKey->clear();
        m_deepLState->setProperty("checked", QString());
        refreshDeepL();
    });
    return m_deepLBox;
}

bool OptionsPage::freeKeyHere() const
{
    const QString typed = m_deepLKey->text().trimmed();
    return typed.isEmpty() ? m_tool->freeDeepLKey() : isFreeDeepLKey(typed);
}

void OptionsPage::refreshDeepL()
{
    const bool on = m_deepLBox && m_deepL->isChecked();
    m_aiNote->setText(on ? tr("Made by an AI model on this computer, or by DeepL (online).") : tr("Made by an AI model on this computer."));
    if (!m_deepLBox)
        return;
    const QString typed = m_deepLKey->text().trimmed();
    const bool kept = m_tool->hasDeepLKey() && !m_deepLRemoved, good = looksLikeDeepLKey(typed);
    const bool have = typed.isEmpty() ? kept : good;
    m_deepLKey->setPlaceholderText(kept ? tr("A key is kept. Type another one to replace it.") : QString());
    m_deepL->setEnabled(have || on);
    m_deepLCheck->setEnabled(have && !m_deepLCheck->property("running").toBool());
    m_deepLRemove->setEnabled(kept || !typed.isEmpty());
    const QString checked = m_deepLState->property("checked").toString();
    m_deepLState->setText(!checked.isEmpty()                    ? checked
                          : !typed.isEmpty() && !good           ? tr("This is not a key of DeepL.")
                          : !have                               ? tr("Needs a key of your own: a DeepL API plan at deepl.com/pro-api.")
                          : freeKeyHere()                       ? tr("A key of the free plan.")
                                                                : tr("A key of a paid plan: DeepL says that it does not keep these texts."));
    // the warning stays until a paid plan's key is there
    m_deepLFree->setVisible(!have || freeKeyHere());
    m_deepLFree->setText(tr("<b>Without a paid plan:</b> DeepL may keep every text you send for good and use it to train its translation. "
                            "Its terms allow no personal data then. Do not send what must stay private, such as an unpublished "
                            "manuscript."));
}

bool OptionsPage::confirmDeepL()
{
    const bool free = freeKeyHere();
    QMessageBox box(QMessageBox::Warning, tr("DeepL (online)"), tr("Translate with DeepL?"), QMessageBox::Cancel, m_w);
    box.setObjectName(QStringLiteral("tpDeepLConfirm"));
    QStringList text{tr("The texts you send leave this computer and go to DeepL over the internet, with Context the sentences around them "
                        "too. Nothing is sent while you type: only when you press Translate with DeepL or Translate Back.")};
    text << (free ? tr("Your key is one of the free plan: DeepL may keep every text for good and use it to train its translation. Its terms "
                       "allow no personal data. Do not send what must stay private.")
                  : tr("Your key is one of a paid plan: DeepL says that it does not keep these texts and does not train with them. It "
                       "charges for the characters you send."));
    box.setInformativeText(text.join(QStringLiteral("\n\n")));
    QPushButton *yes = box.addButton(tr("Use DeepL"), QMessageBox::AcceptRole);
    yes->setObjectName(QStringLiteral("tpDeepLYes"));
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == yes;
}

void OptionsPage::checkDeepLKey()
{
    QString error, key = m_deepLKey->text().trimmed();
    if (key.isEmpty())
        key = m_tool->deepLKey(&error);
    if (!looksLikeDeepLKey(key)) {
        m_deepLState->setProperty("checked", error);
        refreshDeepL();
        return;
    }
    m_tool->store()->prepareNetwork();
    m_deepLCheck->setProperty("running", true);
    m_deepLState->setProperty("checked", tr("Asking DeepL..."));
    refreshDeepL();
    const QString typed = m_deepLKey->text();
    connect(new DeepLUsage(key, this), &DeepLUsage::done, this, [this, typed](bool, const QString &text) {
        m_deepLCheck->setProperty("running", false);
        if (m_deepLKey->text() == typed)   // (another key by now: this answer is not about it)
            m_deepLState->setProperty("checked", text);
        refreshDeepL();
    });
}

void OptionsPage::refresh()
{
    refreshDeepL();
    ModelStore *store = m_tool->store();
    for (auto it = m_rows.begin(); it != m_rows.end(); ++it) {
        const Row &r = it.value();
        const bool installed = store->isInstalled(it.key());
        const bool loading = store->busyWith() == it.key();
        // 1.1: a model too large for this computer (or for the free disk space) is not offered
        const QString problem = installed || loading ? QString() : store->downloadProblem(it.key());
        r.state->setText(loading ? tr("Downloading ...")
                         : installed ? tr("Downloaded and checked.") + workOf(it.key())
                         : !problem.isEmpty() ? problem
                                              : tr("Not downloaded (%1).").arg(sizeText(store->model(it.key()))));
        r.bar->setVisible(loading);
        r.download->setText(loading ? tr("Stop") : tr("Download"));
        r.download->setEnabled(!installed && problem.isEmpty() && (loading || !store->busy()));
        r.remove->setEnabled(installed && !loading);
        r.folder->setEnabled(!installed && problem.isEmpty() && !store->busy());
    }
    if (m_engineBox) {
        const CatalogModel *here = store->model(chosenHere());
        m_engineText->setText(tr("Hy-MT3 needs the AI engine 1.4 or later."));
        m_engineBox->setVisible(here && here->type == QLatin1String("gguf") && !m_tool->languageEngineInstalled());
    }
    // the models of earlier versions that are still on the disk
    const auto removed = m_tool->removedModels();
    qint64 bytes = 0;
    for (const auto &r : removed)
        bytes += r.bytes;
    m_removedBox->setVisible(!removed.isEmpty());
    const QString removedText = tr("%n model(s) of earlier versions (CoEdIT and OPUS-MT) are not used any more and take %1 MB on the "
                                   "disk.", nullptr, int(removed.size()))
                                    .arg(bytes / 1000000);
    m_removedText->setText(oneLine(removedText));
    m_removedText->setToolTip(removedText);
}

void OptionsPage::startDownload(const QString &id)
{
    const CatalogModel *m = m_tool->store()->model(id);
    if (!m)
        return;
    const QString key = QStringLiteral("accepted/") + id;
    if ((m->nonCommercial || m->askLicense) && !m_tool->setting(key, false).toBool()) {
        QMessageBox box(QMessageBox::Question, m_tool->name(),
                        m->nonCommercial ? tr("%1 may be used for non-commercial purposes only (license %2).").arg(m->title, m->license)
                                         : tr("%1 comes under the license %2.").arg(m->title, m->license),
                        QMessageBox::Cancel, m_w);
        box.setInformativeText(tr("%1\n\nBy downloading it you accept its license: %2").arg(m->credit, m->licenseUrl));
        QPushButton *accept = box.addButton(tr("Accept and Download"), QMessageBox::AcceptRole);
        box.setDefaultButton(QMessageBox::Cancel);
#ifdef TP_TEST_SWITCHES
        const bool ask = !qEnvironmentVariableIsSet("QB_TP_ACCEPT_LICENSES"); // test builds only
#else
        const bool ask = true;
#endif
        if (ask) {
            box.exec();
            if (box.clickedButton() != accept)
                return;
        }
        m_tool->setSetting(key, true);
    }
    m_tool->store()->download(id);
    refresh();
    // a group without a choice yet takes it (a chat model is in both)
    for (const Row &r : m_rows.values(id))
        if (r.choose && r.choose->group() && !r.choose->group()->checkedButton())
            r.choose->setChecked(true);
}

void OptionsPage::fromFolder(const QString &id)
{
    const QString dir = QFileDialog::getExistingDirectory(m_w, tr("Folder with the model's files"));
    if (dir.isEmpty())
        return;
    // (2.1) in a thread of its own behind a window that says so: checking and copying gigabytes takes up to a minute
    QString error;
    bool ok = false;
    QProgressDialog wait(tr("The model's files are checked and copied..."), QString(), 0, 0, m_w);
    wait.setWindowTitle(m_tool->name());
    wait.setWindowModality(Qt::ApplicationModal);
    wait.setMinimumDuration(0);
    // (it cannot be closed: this page must stay until the thread is done)
    connect(&wait, &QProgressDialog::canceled, &wait, &QWidget::show);
    connect(&wait, &QDialog::rejected, &wait, &QWidget::show);
    wait.show();
    QEventLoop loop;
    std::unique_ptr<QThread> worker(QThread::create([&] { ok = m_tool->store()->importFolder(id, dir, &error); }));
    connect(worker.get(), &QThread::finished, &loop, &QEventLoop::quit);
    worker->start(QThread::LowPriority);
    loop.exec();
    worker->wait();
    wait.disconnect();
    wait.hide();
    if (!ok)
        QMessageBox::warning(m_w, m_tool->name(), tr("The model could not be taken from the folder: %1").arg(error));
    refresh();
}

void OptionsPage::apply()
{
    for (auto it = m_groups.begin(); it != m_groups.end(); ++it)
        if (QAbstractButton *b = it.value()->checkedButton())
            // (2.1) who chose none keeps the standard model, whichever that is
            if (const QString id = b->property("modelId").toString(); id != m_tool->standardModel() || !m_tool->setting(it.key()).toString().isEmpty())
                m_tool->setSetting(it.key(), id);
    m_tool->setSetting(QStringLiteral("noEmDash"), m_noDash->isChecked());
    m_tool->setSetting(QStringLiteral("american"), m_american->isChecked());
    m_tool->setSetting(QStringLiteral("curlyQuotes"), m_curly->isChecked());
    m_tool->setSetting(QStringLiteral("plainEllipsis"), m_ellipsis->isChecked());
    m_tool->setSetting(QStringLiteral("replacements"), m_replacements->toPlainText());
    if (m_threads)
        m_tool->setSetting(QStringLiteral("threads"), m_threads->value());
    m_tool->setSetting(QStringLiteral("typingPause"), m_pause->value());
    m_tool->setSetting(QStringLiteral("restMs"), m_rest->value());
    if (m_unload)
        m_tool->setSetting(QStringLiteral("unloadMinutes"), m_unload->value());
    if (m_deepLBox) {
        const QString typed = m_deepLKey->text().trimmed();
        // (another key while DeepL is on: one of the free plan in the place of a paid one is asked about like switching it on)
        bool on = m_deepL->isChecked();
        if (on && m_tool->deepLOn() && looksLikeDeepLKey(typed) && isFreeDeepLKey(typed) && !m_tool->freeDeepLKey())
            on = confirmDeepL();
        if (looksLikeDeepLKey(typed) || (typed.isEmpty() && m_deepLRemoved)) {
            QString error;
            if (m_tool->setDeepLKey(typed, &error)) {
                m_deepLKey->clear();
                m_deepLRemoved = false;
            } else if (!error.isEmpty()) {
                QMessageBox::warning(m_w, m_tool->name(),
                                     typed.isEmpty() ? tr("The key could not be removed: %1").arg(error)
                                                     : tr("The key could not be kept: %1\n\nIt is used until you close the program.").arg(error));
            }
        }
        m_deepL->setChecked(on && m_tool->hasDeepLKey());
        m_tool->setSetting(QStringLiteral("deepl"), m_deepL->isChecked());
        refreshDeepL();
    }
    m_tool->settingsApplied();
}

} // namespace tp
