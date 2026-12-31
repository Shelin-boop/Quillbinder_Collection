#include "ui/AiModelList.h"

#include "core/AiCatalog.h"
#include "core/AiModelInfo.h"
#include "core/PathSafety.h"
#include "core/ReadAloud.h"
#include "ui/AiDownloadRow.h"
#include "ui/AiDownloads.h"
#include "ui/ToolAiModels.h"
#include "ui/ToolHost.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace qb {

namespace {
QString megabytes(qint64 bytes)
{
    if (bytes >= 1024LL * 1024 * 1024)
        return QStringLiteral("%1 GB").arg(QLocale().toString(double(bytes) / (1024.0 * 1024 * 1024), 'f', 1));
    return QStringLiteral("%1 MB").arg(QLocale().toString(qMax<qint64>(1, (bytes + 512 * 1024) / (1024 * 1024))));
}

QString functionName(const ai::CatalogModel &m)
{
    if (m.is(QStringLiteral("tts")))
        return AiModelList::tr("Read Aloud");
    if (m.is(QStringLiteral("asr")))
        return AiModelList::tr("Speech Transcription");
    if (m.is(QStringLiteral("handwriting")))
        return AiModelList::tr("Handwriting");
    if (m.is(QStringLiteral("wordlist")))
        return AiModelList::tr("Handwriting (word list)");
    if (m.is(QStringLiteral("voicepack")))
        return AiModelList::tr("Read Aloud (voices)");
    if (m.is(QStringLiteral("stylepack")))
        return AiModelList::tr("Read Aloud (styles)");
    return m.kinds.value(0);
}

QString fitWord(const ai::Fit &f)
{
    switch (f.kind) {
    case ai::Fit::Fits: return AiModelList::tr("Fits");
    case ai::Fit::FitsAfterUnload: return AiModelList::tr("Fits later");
    case ai::Fit::TooLarge: return AiModelList::tr("Does not fit");
    default: break;
    }
    return AiModelList::tr("Not known");
}

// One row of the table: a model of the program's catalog, or one that an add-on brings itself (0.111.0, issue #104: the window of
// all functions listed the program's models only, and the Translation Helper's were missing).
struct Row {
    QString id, title, function, state;
    QString summary, credit, license, licenseUrl;
    qint64 diskBytes = 0, memoryBytes = 0;
    bool installed = false;
    bool removable = false;   // it is there, or a part of it is
    bool fromFolder = true;   // its files can be taken from a folder
    ai::Fit fit;
    QString problem;          // why it cannot be downloaded now
};

Row rowOf(const ai::CatalogModel &m, bool withProblem)
{
    Row r;
    r.id = m.id;
    r.title = m.title;
    r.function = functionName(m);
    r.summary = m.summary;
    r.credit = m.credit;
    r.license = m.license;
    r.licenseUrl = m.licenseUrl;
    r.installed = ai::isInstalled(m);
    r.removable = r.installed || QFileInfo::exists(ai::modelDir(m.id));
    r.state = r.installed ? AiModelList::tr("Downloaded") : !m.published() ? AiModelList::tr("Not published yet") : AiModelList::tr("Not downloaded");
    r.diskBytes = r.installed ? qMax<qint64>(ai::sizeOnDisk(m), 1) : m.downloadBytes();
    r.memoryBytes = qint64(m.memoryMB) * 1024 * 1024;
    r.fit = ai::fitsThisComputer(m);
    if (withProblem && !r.installed)
        r.problem = ai::downloadProblem(m);
    return r;
}

Row rowOf(const ToolAiModels::Entry &e)
{
    const tools::AiModel &m = e.model;
    Row r;
    r.id = e.key;
    r.title = m.title;
    r.function = m.function.isEmpty() ? e.toolName : m.function;
    r.summary = m.summary;
    r.credit = m.credit;
    r.license = m.license;
    r.licenseUrl = m.licenseUrl;
    r.installed = m.installed;
    r.removable = m.installed || m.partial;
    r.fromFolder = e.fromFolder;
    r.state = m.installed ? AiModelList::tr("Downloaded") : AiModelList::tr("Not downloaded");
    r.diskBytes = m.diskBytes;
    r.memoryBytes = m.memoryBytes;
    r.problem = m.problem;
    // the program's rule for the memory holds for every model, and the add-on may have a stricter one of its own
    if (!m.tooLarge.isEmpty()) {
        r.fit.kind = ai::Fit::TooLarge;
        r.fit.text = m.tooLarge;
    } else if (m.memoryBytes > 0) {
        ai::CatalogModel need;
        need.memoryMB = int(m.memoryBytes / (1024 * 1024));
        r.fit = ai::fitsThisComputer(need);
    }
    if (!r.installed && r.problem.isEmpty() && r.fit.kind == ai::Fit::TooLarge)
        r.problem = r.fit.text;
    return r;
}

QList<Row> rowsFor(const QStringList &kinds)
{
    QList<Row> out;
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds(kinds))
        out << rowOf(m, false);
    if (kinds.isEmpty())
        for (const ToolAiModels::Entry &e : ToolAiModels::instance().all())
            out << rowOf(e);
    return out;
}

bool rowFor(const QString &id, Row *row)
{
    if (const ai::CatalogModel *m = ai::Catalog::builtIn().model(id)) {
        *row = rowOf(*m, true);
        return true;
    }
    ToolAiModels::Entry e;
    if (!ToolAiModels::instance().find(id, &e))
        return false;
    *row = rowOf(e);
    return true;
}
} // namespace

AiModelList::AiModelList(const QStringList &kinds, QWidget *parent) : QWidget(parent), m_kinds(kinds)
{
    setObjectName(QStringLiteral("aiModelList"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);

    m_models = new QTreeWidget(this);
    m_models->setObjectName(QStringLiteral("aiWindowModels"));
    m_models->setRootIsDecorated(false);
    m_models->setAllColumnsShowFocus(true);
    m_models->setHeaderLabels({tr("Model"), tr("Function"), tr("Size on disk"), tr("Memory"), tr("This computer"), tr("State")});
    m_models->header()->setStretchLastSection(false);
    m_models->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 6; ++c)
        m_models->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    m_models->setMinimumHeight(240);
    lay->addWidget(m_models, 1);
    m_outdated = new QLabel(this);
    m_outdated->setObjectName(QStringLiteral("aiWindowOutdated"));
    m_outdated->setTextFormat(Qt::PlainText);
    m_outdated->setWordWrap(true);
    m_outdated->setVisible(false);
    lay->addWidget(m_outdated);

    m_detail = new QLabel(this);
    m_detail->setObjectName(QStringLiteral("aiWindowDetail"));
    m_detail->setWordWrap(true);
    m_detail->setOpenExternalLinks(true);
    m_detail->setTextFormat(Qt::RichText);
    lay->addWidget(m_detail);

    auto *row = new QHBoxLayout;
    m_download = new QPushButton(tr("Download"), this);
    m_download->setObjectName(QStringLiteral("aiWindowDownload"));
    m_folder = new QPushButton(tr("From Folder..."), this);
    m_folder->setObjectName(QStringLiteral("aiWindowFolder"));
    m_folder->setToolTip(tr("Takes the files of this model from a folder, for a computer without a connection: the files as another "
                            "computer has downloaded them. Each one is checked."));
    m_remove = new QPushButton(tr("Remove"), this);
    m_remove->setObjectName(QStringLiteral("aiWindowRemove"));
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("aiWindowProgress"));
    m_progress->setRange(0, 1000);
    m_progress->setVisible(false);
    m_cancel = new QPushButton(tr("Cancel"), this);
    m_cancel->setObjectName(QStringLiteral("aiWindowCancel"));
    m_cancel->setToolTip(tr("Stops the download; what was fetched is kept, and the next download goes on from there"));
    m_cancel->setVisible(false);
    row->addWidget(m_download);
    row->addWidget(m_folder);
    row->addWidget(m_remove);
    row->addWidget(m_progress, 1);
    row->addWidget(m_cancel);
    lay->addLayout(row);
    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("aiWindowMessage"));
    m_message->setWordWrap(true);
    lay->addWidget(m_message);

    // what writing tools offer here (tool interface 1.9): "Transcription Model...", a model file of the writer's own
    if (kinds.isEmpty()) {
        auto *tools = new QHBoxLayout;
        for (const tools::Command &c : toolhost::host().allCommands()) {
            if (c.place != QLatin1String("ai-models") || !ToolAiModels::inUse(c.key.section(QLatin1Char('.'), 0, 0)))
                continue;
            QString text = c.text;
            auto *b = new QPushButton(text.remove(QLatin1Char('&')), this);
            b->setObjectName(QStringLiteral("aiTool:") + c.key);
            b->setToolTip(c.toolTip);
            const QString key = c.key;
            connect(b, &QPushButton::clicked, this, [key] { toolhost::host().runCommand(key); });
            tools->addWidget(b);
        }
        tools->addStretch(1);
        lay->addLayout(tools);
    }

    m_leftBox = new QGroupBox(tr("Files of removed models"), this);
    m_leftBox->setObjectName(QStringLiteral("aiWindowLeftovers"));
    auto *leftLay = new QVBoxLayout(m_leftBox);
    auto *leftText = new QLabel(tr("Quillbinder no longer uses these files. Tick the ones to remove."), m_leftBox);
    leftText->setToolTip(tr("They belong to models that this version of Quillbinder no longer offers. A file you put there yourself cannot be downloaded again."));
    leftText->setWordWrap(true);
    leftLay->addWidget(leftText);
    m_left = new QTreeWidget(m_leftBox);
    m_left->setObjectName(QStringLiteral("aiWindowLeftoverList"));
    m_left->setRootIsDecorated(false);
    m_left->setHeaderLabels({tr("Name"), tr("Size")});
    m_left->header()->setStretchLastSection(false);
    m_left->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_left->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_left->setMaximumHeight(110);
    connect(m_left, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *, int column) {
        if (column == 0 && !m_refreshingLeft)
            updateLeftoverButton();
    });
    leftLay->addWidget(m_left);
    m_removeLeft = new QPushButton(tr("Remove These Files"), m_leftBox);
    m_removeLeft->setObjectName(QStringLiteral("aiWindowRemoveLeftovers"));
    leftLay->addWidget(m_removeLeft, 0, Qt::AlignRight);
    lay->addWidget(m_leftBox);

    connect(m_download, &QPushButton::clicked, this, &AiModelList::downloadSelected);
    connect(m_folder, &QPushButton::clicked, this, &AiModelList::chooseFolder);
    connect(m_remove, &QPushButton::clicked, this, &AiModelList::removeSelected);
    connect(m_removeLeft, &QPushButton::clicked, this, &AiModelList::removeLeftovers);
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        if (ToolAiModels::isKey(m_running))
            ToolAiModels::instance().cancel(m_running);
        else
            AiDownloads::instance().cancel();
    });
    connect(m_models, &QTreeWidget::currentItemChanged, this, &AiModelList::showDetail);
    AiDownloads &d = AiDownloads::instance();
    connect(&d, &AiDownloads::progress, this, &AiModelList::onProgress);
    connect(&d, &AiDownloads::finished, this, &AiModelList::onFinished);
    // MODELS-8: while what was downloaded before is checked (in a thread of its own) the window says so; Cancel works
    connect(&d, &AiDownloads::checkingChanged, this, [this](const QString &, bool on) {
        m_message->setText(on ? tr("Checking what was downloaded...") : QString());
    });
    connect(&d, &AiDownloads::changed, this, &AiModelList::refresh);   // another window or page removed a model
    ToolAiModels &t = ToolAiModels::instance();
    connect(&t, &ToolAiModels::progress, this, &AiModelList::onProgress);
    connect(&t, &ToolAiModels::finished, this, &AiModelList::onFinished);
    connect(&t, &ToolAiModels::changed, this, &AiModelList::refresh);

    refresh();
    if (d.busy())
        setBusy(true, d.busyWith());
    else if (const QString key = t.busyWith(); !key.isEmpty())
        setBusy(true, key);
}

QStringList AiModelList::modelIds() const
{
    QStringList ids;
    for (int i = 0; i < m_models->topLevelItemCount(); ++i)
        ids << m_models->topLevelItem(i)->data(0, Qt::UserRole).toString();
    return ids;
}

QString AiModelList::selectedModel() const
{
    const QTreeWidgetItem *it = m_models->currentItem();
    return it ? it->data(0, Qt::UserRole).toString() : QString();
}

void AiModelList::selectModel(const QString &id)
{
    for (int i = 0; i < m_models->topLevelItemCount(); ++i)
        if (m_models->topLevelItem(i)->data(0, Qt::UserRole).toString() == id)
            m_models->setCurrentItem(m_models->topLevelItem(i));
    if (m_models->currentItem())
        m_models->scrollToItem(m_models->currentItem());
}

QString AiModelList::rowText(const QString &id, int column) const
{
    for (int i = 0; i < m_models->topLevelItemCount(); ++i)
        if (m_models->topLevelItem(i)->data(0, Qt::UserRole).toString() == id)
            return m_models->topLevelItem(i)->text(column);
    return QString();
}

int AiModelList::leftoverCount() const { return m_left->topLevelItemCount(); }
QString AiModelList::message() const { return m_message->text(); }
QString AiModelList::outdatedText() const { return m_outdated->isHidden() ? QString() : m_outdated->text(); }
bool AiModelList::isBusy() const { return AiDownloads::instance().busy() || ToolAiModels::instance().busy() || !m_running.isEmpty(); }

void AiModelList::refresh()
{
    const QString keep = selectedModel();
    m_models->clear();
    for (const Row &r : rowsFor(m_kinds)) {
        auto *it = new QTreeWidgetItem(m_models);
        it->setText(0, r.title);
        it->setData(0, Qt::UserRole, r.id);
        it->setText(1, r.function);
        it->setText(2, megabytes(r.diskBytes));
        it->setText(3, r.memoryBytes > 0 ? megabytes(r.memoryBytes) : QStringLiteral("-"));
        it->setText(4, r.memoryBytes > 0 ? fitWord(r.fit) : QStringLiteral("-"));
        it->setToolTip(4, r.fit.text);
        it->setText(5, r.state);
        if (r.id == keep)
            m_models->setCurrentItem(it);
    }
    if (!m_models->currentItem() && m_models->topLevelItemCount() > 0)
        m_models->setCurrentItem(m_models->topLevelItem(0));

    // an add-on that was built before it could name its models here
    QStringList old;
    if (m_kinds.isEmpty())
        for (const ToolAiModels::Outdated &o : ToolAiModels::instance().outdated())
            old << tr("The models of %1 are missing here: its version %2 is too old for this list. Help > Add-ons and Updates > Add-on Manager > "
                      "Repair Parts brings the program's own version.").arg(o.toolName, o.version);
    m_outdated->setText(old.join(QLatin1Char('\n')));
    m_outdated->setVisible(!old.isEmpty());

    m_refreshingLeft = true;
    m_left->clear();
    const QList<ai::RemovedFile> left = ai::removedModelFiles();
    for (const ai::RemovedFile &r : left) {
        auto *it = new QTreeWidgetItem(m_left);
        it->setText(0, r.label);
        it->setToolTip(0, QDir::toNativeSeparators(r.path));
        it->setData(0, Qt::UserRole, r.path);
        it->setData(1, Qt::UserRole, r.size);
        it->setText(1, megabytes(r.size));
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(0, Qt::Checked);
    }
    m_refreshingLeft = false;
    m_leftBox->setVisible(!left.isEmpty());
    updateLeftoverButton();
    showDetail();
}

void AiModelList::updateLeftoverButton()
{
    qint64 total = 0;
    int ticked = 0;
    for (int i = 0; i < m_left->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *it = m_left->topLevelItem(i);
        if (it->checkState(0) == Qt::Checked) {
            total += it->data(1, Qt::UserRole).toLongLong();
            ++ticked;
        }
    }
    m_removeLeft->setText(ticked == 0 ? tr("Remove These Files") : tr("Remove These Files (%1)").arg(megabytes(total)));
    m_removeLeft->setEnabled(ticked > 0 && !isBusy());
}

void AiModelList::showDetail()
{
    Row m;
    const bool found = rowFor(selectedModel(), &m);
    const bool busy = isBusy();
    m_removeLeft->setEnabled(!busy && !leftoverTicked().isEmpty());
    if (!found) {
        m_detail->setText(tr("The catalog has no models for this function yet."));
        m_download->setEnabled(false);
        m_folder->setEnabled(false);
        m_remove->setEnabled(false);
        return;
    }
    QStringList lines;
    if (!m.summary.isEmpty())
        lines << m.summary.toHtmlEscaped();
    if (!m.credit.isEmpty())
        lines << m.credit.toHtmlEscaped();
    if (!m.license.isEmpty())
        lines << tr("License: %1").arg(m.licenseUrl.isEmpty() ? m.license.toHtmlEscaped()
                                                             : QStringLiteral("<a href=\"%1\">%2</a>").arg(m.licenseUrl.toHtmlEscaped(), m.license.toHtmlEscaped()));
    if (m.memoryBytes > 0 && !m.fit.text.isEmpty())
        lines << QStringLiteral("<b>%1</b>").arg(m.fit.text.toHtmlEscaped());
    if (!m.problem.isEmpty() && m.fit.kind != ai::Fit::TooLarge)
        lines << QStringLiteral("<b>") + m.problem.toHtmlEscaped() + QStringLiteral("</b>");
    m_detail->setText(lines.join(QStringLiteral("<br>")));
    m_download->setEnabled(!busy && !m.installed && m.problem.isEmpty());
    m_folder->setEnabled(!busy && !m.installed && m.fromFolder && m.problem.isEmpty());
    m_remove->setEnabled(!busy && m.removable);
    m_remove->setText(m.installed ? tr("Remove") : tr("Remove Partial Download"));
}

void AiModelList::setBusy(bool on, const QString &what, bool fromFolder)
{
    m_running = on ? what : QString();
    m_progress->setVisible(on);
    m_cancel->setVisible(on);
    if (on) {
        m_progress->setValue(0);
        Row m;
        const QString title = rowFor(what, &m) ? m.title : what;
        m_message->setText(fromFolder ? tr("The files of %1 are checked and copied...").arg(title) : tr("Downloading %1...").arg(title));
    }
    showDetail();
}

void AiModelList::downloadSelected()
{
    const QString id = selectedModel();
    if (isBusy())
        return;
    if (ToolAiModels::isKey(id)) {   // the add-on downloads it itself and asks its license question first
        QString why;
        ToolAiModels &t = ToolAiModels::instance();
        if (!t.download(id, this, &why))
            m_message->setText(why);
        else if (t.busyWith() == id)
            setBusy(true, id);
        return;
    }
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
    if (!m)
        return;
    if (!AiDownloadRow::licenseAccepted(m->id, this))
        return;
    setBusy(true, m->id);
    AiDownloads::instance().download(m->id);
}

void AiModelList::chooseFolder()
{
    // (Android: a file window without a folder begins in the system's own; what a browser fetched is in Download)
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder With the Model's Files"),
                                                          QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    if (!dir.isEmpty())
        importSelected(dir);
}

void AiModelList::importSelected(const QString &folder)
{
    const QString id = selectedModel();
    if (isBusy() || id.isEmpty())
        return;
    if (ToolAiModels::isKey(id)) {
        QString why;
        if (ToolAiModels::instance().importFolder(id, folder, &why))
            setBusy(true, id, true);
        else
            m_message->setText(why);
        return;
    }
    setBusy(true, id, true);
    AiDownloads::instance().importFolder(id, folder);
}

void AiModelList::removeSelected()
{
    Row row;
    if (!rowFor(selectedModel(), &row))
        return;
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(row.id);
    const bool voices = m && m->is(QStringLiteral("voicepack")), styles = m && m->is(QStringLiteral("stylepack"));
    if (m_confirm) {
        QString text = tr("Remove %1 from this computer? It can be downloaded again.").arg(row.title);
        if (voices || styles)
            text += QLatin1String("\n\n") + tr("Read Aloud fetches it again by itself when it needs it for Qwen3-TTS.");
        QMessageBox box(QMessageBox::Question, tr("Remove"), text, QMessageBox::Yes | QMessageBox::No, this);
        box.setObjectName(QStringLiteral("aiRemoveAsk"));
        if (box.exec() != QMessageBox::Yes)
            return;
    }
    QString why;
    if (!m) {
        const bool gone = ToolAiModels::instance().remove(row.id, &why);   // (its changed() tells the other windows and pages)
        m_message->setText(gone ? tr("%1 is removed.").arg(row.title) : why);
        if (gone)
            emit changed();
    } else if (ai::removeModel(*m, &why)) {
        // a pack's sound files lie unpacked in a folder of their own
        for (const QString &l : m->languages)
            if (voices || styles)
                pathsafety::removeTree(voices ? readaloud::voicesDir(l) : readaloud::stylesDir(l));
        readaloud::removeVoicePacksIfNoQwen();   // the last Qwen model takes the voice packs with it
        m_message->setText(tr("%1 is removed.").arg(m->title));
        emit changed();
        AiDownloads::instance().notifyChanged();
    } else {
        m_message->setText(why);
    }
    refresh();
}

QStringList AiModelList::leftoverTicked() const
{
    QStringList paths;
    for (int i = 0; i < m_left->topLevelItemCount(); ++i)
        if (m_left->topLevelItem(i)->checkState(0) == Qt::Checked)
            paths << m_left->topLevelItem(i)->data(0, Qt::UserRole).toString();
    return paths;
}

void AiModelList::setLeftoverTicked(const QString &label, bool on)
{
    for (int i = 0; i < m_left->topLevelItemCount(); ++i)
        if (m_left->topLevelItem(i)->text(0) == label)
            m_left->topLevelItem(i)->setCheckState(0, on ? Qt::Checked : Qt::Unchecked);
}

void AiModelList::removeLeftovers()
{
    const QStringList paths = leftoverTicked();
    if (paths.isEmpty())
        return;
    if (m_confirm) {
        // the files cannot be downloaded again (a model file the writer copied there, or a folder of their own): ask, name them
        QStringList names;
        qint64 total = 0;
        for (int i = 0; i < m_left->topLevelItemCount(); ++i) {
            const QTreeWidgetItem *it = m_left->topLevelItem(i);
            if (it->checkState(0) != Qt::Checked)
                continue;
            if (names.size() < 8)
                names << it->text(0);
            total += it->data(1, Qt::UserRole).toLongLong();
        }
        if (paths.size() > names.size())
            names << tr("and %1 more").arg(paths.size() - names.size());
        QMessageBox box(QMessageBox::Question, tr("Remove These Files"),
                        tr("Remove these files for good (%1)?\n\n%2\n\nThey cannot be downloaded again if you made them yourself.")
                            .arg(megabytes(total), names.join(QLatin1Char('\n'))),
                        QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::No);
        box.setObjectName(QStringLiteral("aiRemoveLeftoversAsk"));
        if (box.exec() != QMessageBox::Yes)
            return;
    }
    QStringList failed;
    int removed = 0;
    for (const QString &path : paths) {
        QString why;
        if (ai::removeRemovedFile(path, &why))
            ++removed;
        else
            failed << why;
    }
    m_message->setText(failed.isEmpty() ? tr("The files of removed models are removed.") : failed.join(QLatin1Char(' ')));
    if (removed > 0) {
        emit changed();
        AiDownloads::instance().notifyChanged();
    }
    refresh();
}

void AiModelList::onProgress(const QString &what, qint64 done, qint64 total)
{
    if (m_running.isEmpty())
        setBusy(true, what);
    else if (what != m_running)
        return;   // the program and an add-on each have a download (begun on their pages): the first one is shown until it ends
    if (total > 0) {
        m_progress->setRange(0, 1000);
        m_progress->setValue(int(qBound<qint64>(0, done * 1000 / total, qint64(1000))));
    } else {
        m_progress->setRange(0, 0);   // the size is not known
    }
}

void AiModelList::onFinished(const QString &what, bool ok, const QString &message)
{
    const bool shownGoesOn = what != m_running && !m_running.isEmpty()
                             && (m_running == AiDownloads::instance().busyWith() || m_running == ToolAiModels::instance().busyWith());
    if (!shownGoesOn) {
        setBusy(false);
        m_progress->setRange(0, 1000);
    }
    m_message->setText(message);
    refresh();
    if (ok)
        emit changed();
}

} // namespace qb
