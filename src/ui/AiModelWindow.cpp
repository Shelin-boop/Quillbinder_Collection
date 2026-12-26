#include "ui/AiModelWindow.h"

#include "core/AiCatalog.h"
#include "core/AiModelInfo.h"
#include "core/ReadAloud.h"
#include "ui/AiDownloads.h"
#include "ui/ToolAiModels.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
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
        return AiModelWindow::tr("Read Aloud");
    if (m.is(QStringLiteral("asr")))
        return AiModelWindow::tr("Speech Transcription");
    if (m.is(QStringLiteral("handwriting")))
        return AiModelWindow::tr("Handwriting");
    if (m.is(QStringLiteral("wordlist")))
        return AiModelWindow::tr("Handwriting (word list)");
    if (m.is(QStringLiteral("translation")))
        return AiModelWindow::tr("Translation Helper");
    return m.kinds.value(0);
}

QString fitWord(const ai::Fit &f)
{
    switch (f.kind) {
    case ai::Fit::Fits: return AiModelWindow::tr("Fits");
    case ai::Fit::FitsAfterUnload: return AiModelWindow::tr("Fits later");
    case ai::Fit::TooLarge: return AiModelWindow::tr("Does not fit");
    default: break;
    }
    return AiModelWindow::tr("Not known");
}

QList<ai::CatalogModel> modelsFor(const QStringList &kinds)
{
    if (!kinds.isEmpty())
        return ai::Catalog::builtIn().ofKinds(kinds);
    QList<ai::CatalogModel> out;   // every function; the packs come with their model
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().models)
        if (!m.is(QStringLiteral("voicepack")) && !m.is(QStringLiteral("stylepack")))
            out << m;
    return out;
}

// One row of the table: a model of the program's catalog, or one that an add-on brings itself (0.111.0, issue #104: the window of
// all functions listed the program's models only, and the Translation Helper's were missing).
struct Row {
    QString id, title, function, state;
    QString summary, credit, license, licenseUrl;
    qint64 diskBytes = 0, memoryBytes = 0;
    bool installed = false;
    bool removable = false;   // it is there, or a part of it is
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
    r.state = r.installed ? AiModelWindow::tr("Downloaded") : !m.published() ? AiModelWindow::tr("Not published yet") : AiModelWindow::tr("Not downloaded");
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
    r.state = m.installed ? AiModelWindow::tr("Downloaded") : AiModelWindow::tr("Not downloaded");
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
    for (const ai::CatalogModel &m : modelsFor(kinds))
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

AiModelWindow::AiModelWindow(const QStringList &kinds, QWidget *parent) : QDialog(parent), m_kinds(kinds)
{
    setObjectName(QStringLiteral("aiModelWindow"));
    setWindowTitle(kinds.isEmpty() ? tr("All AI Models") : tr("AI Models"));
    setSizeGripEnabled(true);
    auto *lay = new QVBoxLayout(this);

    m_models = new QTreeWidget(this);
    m_models->setObjectName(QStringLiteral("aiWindowModels"));
    m_models->setRootIsDecorated(false);
    m_models->setAllColumnsShowFocus(true);
    m_models->setHeaderLabels({tr("Model"), tr("Function"), tr("Size on disk"), tr("Memory"), tr("This computer"), tr("State")});
    m_models->header()->setStretchLastSection(false);
    m_models->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 6; ++c)
        m_models->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    m_models->setMinimumHeight(120);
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
    row->addWidget(m_remove);
    row->addWidget(m_progress, 1);
    row->addWidget(m_cancel);
    lay->addLayout(row);
    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("aiWindowMessage"));
    m_message->setWordWrap(true);
    lay->addWidget(m_message);

    m_leftBox = new QGroupBox(tr("Files of removed models"), this);
    m_leftBox->setObjectName(QStringLiteral("aiWindowLeftovers"));
    auto *leftLay = new QVBoxLayout(m_leftBox);
    auto *leftText = new QLabel(tr("Models that this version of Quillbinder no longer offers left these files on the disk. "
                                   "Quillbinder no longer uses them. Tick the ones to remove; a file you put there yourself "
                                   "cannot be downloaded again."), m_leftBox);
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

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(buttons);

    connect(m_download, &QPushButton::clicked, this, &AiModelWindow::downloadSelected);
    connect(m_remove, &QPushButton::clicked, this, &AiModelWindow::removeSelected);
    connect(m_removeLeft, &QPushButton::clicked, this, &AiModelWindow::removeLeftovers);
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        if (ToolAiModels::isKey(m_running))
            ToolAiModels::instance().cancel(m_running);
        else
            AiDownloads::instance().cancel();
    });
    connect(m_models, &QTreeWidget::currentItemChanged, this, &AiModelWindow::showDetail);
    AiDownloads &d = AiDownloads::instance();
    connect(&d, &AiDownloads::progress, this, &AiModelWindow::onProgress);
    connect(&d, &AiDownloads::finished, this, &AiModelWindow::onFinished);
    // MODELS-8: while what was downloaded before is checked (in a thread of its own) the window says so; Cancel works
    connect(&d, &AiDownloads::checkingChanged, this, [this](const QString &, bool on) {
        m_message->setText(on ? tr("Checking what was downloaded...") : QString());
    });
    connect(&d, &AiDownloads::changed, this, &AiModelWindow::refresh);   // another window or page removed a model
    ToolAiModels &t = ToolAiModels::instance();
    connect(&t, &ToolAiModels::progress, this, &AiModelWindow::onProgress);
    connect(&t, &ToolAiModels::finished, this, &AiModelWindow::onFinished);
    connect(&t, &ToolAiModels::changed, this, &AiModelWindow::refresh);

    // a size that fits the small interface as well: never larger than the screen
    QSize want(820, 600);
    if (const QScreen *s = QGuiApplication::primaryScreen()) {
        const QRect a = s->availableGeometry();
        want = QSize(qMin(want.width(), a.width() * 9 / 10), qMin(want.height(), a.height() * 9 / 10));
    }
    resize(want);
    refresh();
    if (d.busy())
        setBusy(true, d.busyWith());
    else if (const QString key = t.busyWith(); !key.isEmpty())
        setBusy(true, key);
}

AiModelWindow::Counts AiModelWindow::counts()
{
    Counts c;
    for (const Row &r : rowsFor({})) {
        ++c.all;
        c.downloaded += r.installed ? 1 : 0;
    }
    return c;
}

AiModelWindow *AiModelWindow::open(const QStringList &kinds, QWidget *parent, const QString &select)
{
    static QHash<QString, QPointer<AiModelWindow>> windows;
    const QString key = kinds.join(QLatin1Char(','));
    AiModelWindow *w = windows.value(key);
    if (!w) {
        w = new AiModelWindow(kinds, parent ? parent->window() : nullptr);
        w->setAttribute(Qt::WA_DeleteOnClose);
        windows.insert(key, w);
        // (Android 0.100.0) a window opened from a dialog closes when the dialog ends, while the dialog is still whole: as
        // its child it was hidden in the dialog's own destruction, and Android then gave the focus back to the dialog half
        // gone (the system test's S-J10: Play in the pronunciation window without the engine, a crash in
        // QDialog::setDefault). It went with the dialog before as well.
        if (auto *owner = qobject_cast<QDialog *>(w->parentWidget()))
            QObject::connect(owner, &QDialog::finished, w, &QWidget::close);
    }
    w->refresh();
    if (!select.isEmpty())
        w->selectModel(select);
    // beside the page; a page in a modal window (File > Options) is blocked by it, or the window could not be used
    const QWidget *page = w->parentWidget();
    w->setWindowModality(page && page->isModal() ? Qt::WindowModal : Qt::NonModal);
    w->show();
    w->raise();
    w->activateWindow();
    return w;
}

QStringList AiModelWindow::modelIds() const
{
    QStringList ids;
    for (int i = 0; i < m_models->topLevelItemCount(); ++i)
        ids << m_models->topLevelItem(i)->data(0, Qt::UserRole).toString();
    return ids;
}

QString AiModelWindow::selectedModel() const
{
    const QTreeWidgetItem *it = m_models->currentItem();
    return it ? it->data(0, Qt::UserRole).toString() : QString();
}

void AiModelWindow::selectModel(const QString &id)
{
    for (int i = 0; i < m_models->topLevelItemCount(); ++i)
        if (m_models->topLevelItem(i)->data(0, Qt::UserRole).toString() == id)
            m_models->setCurrentItem(m_models->topLevelItem(i));
}

QString AiModelWindow::rowText(const QString &id, int column) const
{
    for (int i = 0; i < m_models->topLevelItemCount(); ++i)
        if (m_models->topLevelItem(i)->data(0, Qt::UserRole).toString() == id)
            return m_models->topLevelItem(i)->text(column);
    return QString();
}

int AiModelWindow::leftoverCount() const { return m_left->topLevelItemCount(); }
QString AiModelWindow::message() const { return m_message->text(); }
QString AiModelWindow::outdatedText() const { return m_outdated->isHidden() ? QString() : m_outdated->text(); }
bool AiModelWindow::isBusy() const { return AiDownloads::instance().busy() || ToolAiModels::instance().busy() || !m_running.isEmpty(); }

void AiModelWindow::refresh()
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
        it->setText(4, fitWord(r.fit));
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
            old << tr("The models of %1 are missing here: its version %2 is too old for this window. Update the add-on under Help > Add-ons "
                      "and Updates. Until then its models are under File > Options > %1.").arg(o.toolName, o.version);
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

void AiModelWindow::updateLeftoverButton()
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

void AiModelWindow::showDetail()
{
    Row m;
    const bool found = rowFor(selectedModel(), &m);
    const bool busy = isBusy();
    m_removeLeft->setEnabled(!busy && !leftoverTicked().isEmpty());
    if (!found) {
        m_detail->setText(tr("The catalog has no models for this function yet."));
        m_download->setEnabled(false);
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
    if (!m.fit.text.isEmpty())
        lines << QStringLiteral("<b>%1</b>").arg(m.fit.text.toHtmlEscaped());
    if (!m.problem.isEmpty() && m.fit.kind != ai::Fit::TooLarge)
        lines << QStringLiteral("<b>") + m.problem.toHtmlEscaped() + QStringLiteral("</b>");
    m_detail->setText(lines.join(QStringLiteral("<br>")));
    m_download->setEnabled(!busy && !m.installed && m.problem.isEmpty());
    m_remove->setEnabled(!busy && m.removable);
    m_remove->setText(m.installed ? tr("Remove") : tr("Remove Partial Download"));
}

void AiModelWindow::setBusy(bool on, const QString &what)
{
    m_running = on ? what : QString();
    m_progress->setVisible(on);
    m_cancel->setVisible(on);
    if (on) {
        m_progress->setValue(0);
        Row m;
        m_message->setText(tr("Downloading %1...").arg(rowFor(what, &m) ? m.title : what));
    }
    showDetail();
}

void AiModelWindow::downloadSelected()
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
    if (m->nonCommercial) {
        QMessageBox box(QMessageBox::Question, tr("Download"),
                        tr("%1 may be used for non-commercial purposes only (%2). Download it?").arg(m->title, m->license),
                        QMessageBox::Yes | QMessageBox::No, this);
        box.setObjectName(QStringLiteral("aiNonCommercial"));
        if (box.exec() != QMessageBox::Yes)
            return;
    }
    setBusy(true, m->id);
    AiDownloads::instance().download(m->id);
}

void AiModelWindow::removeSelected()
{
    Row row;
    if (!rowFor(selectedModel(), &row))
        return;
    if (m_confirm) {
        QMessageBox box(QMessageBox::Question, tr("Remove"),
                        tr("Remove %1 from this computer? It can be downloaded again.").arg(row.title),
                        QMessageBox::Yes | QMessageBox::No, this);
        box.setObjectName(QStringLiteral("aiRemoveAsk"));
        if (box.exec() != QMessageBox::Yes)
            return;
    }
    QString why;
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(row.id);
    if (!m) {
        const bool gone = ToolAiModels::instance().remove(row.id, &why);   // (its changed() tells the other windows and pages)
        m_message->setText(gone ? tr("%1 is removed.").arg(row.title) : why);
        if (gone)
            emit changed();
    } else if (ai::removeModel(*m, &why)) {
        readaloud::removeVoicePacksIfNoQwen();   // the last Qwen model takes the voice packs with it
        m_message->setText(tr("%1 is removed.").arg(m->title));
        emit changed();
        AiDownloads::instance().notifyChanged();
    } else {
        m_message->setText(why);
    }
    refresh();
}

QStringList AiModelWindow::leftoverTicked() const
{
    QStringList paths;
    for (int i = 0; i < m_left->topLevelItemCount(); ++i)
        if (m_left->topLevelItem(i)->checkState(0) == Qt::Checked)
            paths << m_left->topLevelItem(i)->data(0, Qt::UserRole).toString();
    return paths;
}

void AiModelWindow::setLeftoverTicked(const QString &label, bool on)
{
    for (int i = 0; i < m_left->topLevelItemCount(); ++i)
        if (m_left->topLevelItem(i)->text(0) == label)
            m_left->topLevelItem(i)->setCheckState(0, on ? Qt::Checked : Qt::Unchecked);
}

void AiModelWindow::removeLeftovers()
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

void AiModelWindow::onProgress(const QString &what, qint64 done, qint64 total)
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

void AiModelWindow::onFinished(const QString &what, bool ok, const QString &message)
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
