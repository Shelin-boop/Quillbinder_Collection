#include "OptionsPage.h"

#include "Languages.h"
#include "TranslateTool.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QRegularExpression>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>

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
        auto *aiNote = new QLabel(tr("Made by an AI model on this computer."), row);
        aiNote->setObjectName(QStringLiteral("aiNote"));
        h->addWidget(aiNote);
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
    // 2.1: the writer's own translation server, a strong computer that translates for this one. The program's window finds and pairs it.
    if (m_tool->hostHasServer()) {
        auto *box = new QGroupBox(tr("Translation server"), m_w);
        box->setObjectName(QStringLiteral("tpServerBox"));
        box->setToolTip(tr("A strong computer of yours can translate for this one: the program Quillbinder Translation Server runs there. "
                           "Your text goes to that computer only, always encrypted, and is kept nowhere there. Proofreading and the "
                           "lists of a word stay on this computer."));
        auto *sl = new QHBoxLayout(box);
        auto *texts = new QVBoxLayout;
        m_useServer = new QCheckBox(tr("Translate on my own server"), box);
        m_useServer->setObjectName(QStringLiteral("tpUseServer"));
        m_useServer->setToolTip(box->toolTip());
        texts->addWidget(m_useServer);
        m_serverText = new QLabel(box);
        m_serverText->setObjectName(QStringLiteral("tpServerInfo"));
        m_serverText->setTextFormat(Qt::PlainText);
        m_serverText->setWordWrap(true);
        m_serverText->setContentsMargins(22, 0, 0, 0);
        texts->addWidget(m_serverText);
        sl->addLayout(texts, 1);
        auto *setUp = new QPushButton(tr("Set Up..."), box);
        setUp->setObjectName(QStringLiteral("tpServerSetUp"));
        setUp->setToolTip(tr("Finds the server in your network, pairs this device with it and tests the connection."));
        sl->addWidget(setUp, 0, Qt::AlignTop);
        connect(setUp, &QPushButton::clicked, this, [this] {
            const bool had = !m_tool->server().isEmpty();
            m_tool->host()->showTranslationServer(m_w->window());
            refreshServer();
            if (!had && !m_tool->server().isEmpty())
                m_useServer->setChecked(true);   // (who has just paired it wants to use it)
        });
        m_useServer->setChecked(m_tool->serverOn());
        refreshServer();
        l->addWidget(box);
    }
    l->addWidget(modelGroup(QStringLiteral("model"), tr("Model"),
                            tr("Hy-MT3 7B is the standard model: it translates best and does nothing else. Hy-MT3 7B small is almost as "
                               "good, needs less memory and is slower: the standard model on a computer with 8 GB. A text to proofread "
                               "goes to the Qwen3 model you have downloaded. Qwen3 1.7B and Qwen3 4B translate and proofread, and get "
                               "the meaning wrong more often. One model is loaded at a time."),
                            TranslateTool::modelOrder(), true));
    // 2.1: Hy-MT3 runs in the program's AI engine. The program puts a missing engine back by itself; its line says how far it is, or what
    // is wrong, and is shown while Hy-MT3 is chosen and the engine is missing (refresh)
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
        if (m_progressOf != id) {   // (2.2: begun in the program's list of all AI models: the line follows)
            m_progressOf = id;
            refresh();
        }
        Line &line = m_tool->isDictionary(id) ? m_dictionaryLine : m_modelLine;
        line.bar->setRange(0, 1000);
        line.bar->setValue(total > 0 ? int(1000 * done / total) : 0);
        const CatalogModel *m = m_tool->store()->model(id);
        line.text->setText(tr("%1: %2 of %3 MB").arg(m ? m->title : id).arg(done / 1000000).arg(total / 1000000));
    });
    connect(m_tool->store(), &ModelStore::changed, this, &OptionsPage::refresh);   // (2.2: removed in that list)
    connect(m_tool->store(), &ModelStore::finished, this, [this](const QString &id, bool ok, const QString &message) {
        m_progressOf.clear();
        Line &line = m_tool->isDictionary(id) ? m_dictionaryLine : m_modelLine;
        line.message = ok ? QString() : message;
        line.messageOf = id;
        refresh();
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
        g->addWidget(titleWidget, row++, 0);
        g->addWidget(info, row++, 0);
        g->addWidget(r.state, row++, 0);
        m_rows.insert(m.id, r);
    }
    Line &line = choosable ? m_modelLine : m_dictionaryLine;
    line = makeLine(box, choosable ? QStringLiteral("tpDownload") : QStringLiteral("tpDictionaryDownload"));
    connect(line.button, &QPushButton::clicked, this, [this, choosable] {
        ModelStore *store = m_tool->store();
        if (store->busy())
            store->cancel();
        else if (const QString id = choosable ? missingModel() : missingDictionary(); !id.isEmpty())
            startDownload(id);
    });
    g->addWidget(line.widget, row++, 0);
    g->setColumnStretch(0, 1);
    return box;
}

OptionsPage::Line OptionsPage::makeLine(QWidget *parent, const QString &name)
{
    Line line;
    line.widget = new QWidget(parent);
    line.widget->setObjectName(name + QStringLiteral("Line"));
    auto *g = new QGridLayout(line.widget);
    g->setContentsMargins(0, 4, 0, 0);
    line.text = new QLabel(line.widget);
    line.text->setObjectName(name + QStringLiteral("Text"));
    line.text->setTextFormat(Qt::PlainText);
    line.text->setWordWrap(true);
    line.button = new QPushButton(line.widget);
    line.button->setObjectName(name);
    line.button->setToolTip(tr("Every model and dictionary is also in File > Options > General > AI Models: there you can remove it or take its "
                               "files from a folder, for a computer without internet."));
    line.bar = new QProgressBar(line.widget);
    line.bar->setObjectName(name + QStringLiteral("Bar"));
    line.bar->setTextVisible(false);
    line.bar->setMaximumHeight(8);
    line.bar->setVisible(false);
    g->addWidget(line.text, 0, 0);
    g->addWidget(line.button, 0, 1);
    g->addWidget(line.bar, 1, 0, 1, 2);
    g->setColumnStretch(0, 1);
    return line;
}

// (2.4) the model the page offers for download: the chosen one; and, when that is there and only translates, one that proofreads
QString OptionsPage::missingModel(bool *forProofreading) const
{
    ModelStore *store = m_tool->store();
    if (forProofreading)
        *forProofreading = false;
    const QString chosen = chosenHere().isEmpty() ? m_tool->standardModel() : chosenHere();
    if (!store->isInstalled(chosen))
        return chosen;
    if (!onlyTranslator())
        return QString();
    QString best;
    for (const QString &proof : {QStringLiteral("qwen3-4b"), QStringLiteral("qwen3-1.7b")}) {
        if (!store->model(proof))
            continue;
        if (store->isInstalled(proof))
            return QString();
        if (best.isEmpty() && store->downloadProblem(proof).isEmpty())
            best = proof;
    }
    if (forProofreading)
        *forProofreading = !best.isEmpty();
    return best;
}

QString OptionsPage::missingDictionary() const
{
    for (const CatalogModel &m : m_tool->store()->models())
        if (m_tool->isDictionary(m.id) && !m_tool->store()->isInstalled(m.id))
            return m.id;
    return QString();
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

void OptionsPage::refresh()
{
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
    }
    refreshLine(m_modelLine, false);
    refreshLine(m_dictionaryLine, true);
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

// the line under the models (or under the dictionaries): what can be downloaded now, or what is being downloaded
void OptionsPage::refreshLine(Line &line, bool dictionaries)
{
    if (!line.widget)
        return;
    ModelStore *store = m_tool->store();
    const QString job = store->busyWith();
    const bool mine = !job.isEmpty() && m_tool->isDictionary(job) == dictionaries;
    bool forProofreading = false;
    const QString id = mine ? job : dictionaries ? missingDictionary() : missingModel(&forProofreading);
    const CatalogModel *m = store->model(id);
    line.widget->setVisible(m);
    line.bar->setVisible(mine);
    if (!m)
        return;
    if (mine) {
        if (m_progressOf != job) {
            line.bar->setRange(0, 0);
            line.text->setText(m->title);
        }
        line.button->setText(tr("Stop"));
        line.button->setEnabled(true);
        return;
    }
    const QString problem = store->downloadProblem(id);
    QString text = tr("%1, %2").arg(m->title, sizeText(m));
    if (forProofreading)
        text = tr("The chosen model only translates. For proofreading: %1, %2.").arg(m->title, sizeText(m));
    if (!line.message.isEmpty() && line.messageOf == id)
        text = QStringLiteral("%1: %2").arg(m->title, line.message);
    else if (!problem.isEmpty())
        text = problem;
    line.text->setText(text);
    line.button->setText(tr("Download"));
    line.button->setEnabled(problem.isEmpty() && !store->busy());
}

void OptionsPage::refreshServer()
{
    const bool there = !m_tool->server().isEmpty();
    m_useServer->setEnabled(there);
    if (!there)
        m_useServer->setChecked(false);
    m_serverText->setText(there ? m_tool->serverTitle() : tr("No server is set up."));
}

bool OptionsPage::acceptLicense(TranslateTool *tool, const QString &id, QWidget *parent)
{
    const CatalogModel *m = tool->store()->model(id);
    if (!m)
        return false;
    const QString key = QStringLiteral("accepted/") + id;
    if ((m->nonCommercial || m->askLicense) && !tool->setting(key, false).toBool()) {
        QMessageBox box(QMessageBox::Question, tool->name(),
                        m->nonCommercial ? tr("%1 may be used for non-commercial purposes only (license %2).").arg(m->title, m->license)
                                         : tr("%1 comes under the license %2.").arg(m->title, m->license),
                        QMessageBox::Cancel, parent);
        box.setObjectName(QStringLiteral("tpLicenseAsk"));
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
                return false;
        }
        tool->setSetting(key, true);
    }
    return true;
}

void OptionsPage::startDownload(const QString &id)
{
    if (!acceptLicense(m_tool, id, m_w))
        return;
    (m_tool->isDictionary(id) ? m_dictionaryLine : m_modelLine).message.clear();
    m_tool->store()->download(id);
    refresh();
    // a group without a choice yet takes it (a chat model is in both)
    for (const Row &r : m_rows.values(id))
        if (r.choose && r.choose->group() && !r.choose->group()->checkedButton())
            r.choose->setChecked(true);
}

void OptionsPage::apply()
{
    for (auto it = m_groups.begin(); it != m_groups.end(); ++it)
        if (QAbstractButton *b = it.value()->checkedButton())
            // (2.1) who chose none keeps the standard model, whichever that is
            if (const QString id = b->property("modelId").toString(); id != m_tool->standardModel() || !m_tool->setting(it.key()).toString().isEmpty())
                m_tool->setSetting(it.key(), id);
    if (m_useServer)
        m_tool->setSetting(QStringLiteral("server"), m_useServer->isChecked());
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
    m_tool->settingsApplied();
}

} // namespace tp
