#include "ui/AiModelWindow.h"

#include "core/AiCatalog.h"
#include "core/AiModelInfo.h"
#include "core/ReadAloud.h"
#include "ui/AiDownloads.h"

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
                                   "Nothing uses them."), m_leftBox);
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
    connect(m_cancel, &QPushButton::clicked, this, [] { AiDownloads::instance().cancel(); });
    connect(m_models, &QTreeWidget::currentItemChanged, this, &AiModelWindow::showDetail);
    AiDownloads &d = AiDownloads::instance();
    connect(&d, &AiDownloads::progress, this, &AiModelWindow::onProgress);
    connect(&d, &AiDownloads::finished, this, &AiModelWindow::onFinished);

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
bool AiModelWindow::isBusy() const { return AiDownloads::instance().busy() || m_progress->isVisible(); }

void AiModelWindow::refresh()
{
    const QString keep = selectedModel();
    m_models->clear();
    for (const ai::CatalogModel &m : modelsFor(m_kinds)) {
        auto *it = new QTreeWidgetItem(m_models);
        it->setText(0, m.title);
        it->setData(0, Qt::UserRole, m.id);
        const bool installed = ai::isInstalled(m);
        it->setText(1, functionName(m));
        it->setText(2, megabytes(installed ? qMax<qint64>(ai::sizeOnDisk(m), 1) : m.downloadBytes()));
        it->setText(3, m.memoryMB > 0 ? megabytes(qint64(m.memoryMB) * 1024 * 1024) : QStringLiteral("-"));
        const ai::Fit fit = ai::fitsThisComputer(m);
        it->setText(4, fitWord(fit));
        it->setToolTip(4, fit.text);
        it->setText(5, installed ? tr("Downloaded") : !m.published() ? tr("Not published yet") : tr("Not downloaded"));
        if (m.id == keep)
            m_models->setCurrentItem(it);
    }
    if (!m_models->currentItem() && m_models->topLevelItemCount() > 0)
        m_models->setCurrentItem(m_models->topLevelItem(0));

    m_left->clear();
    const QList<ai::RemovedFile> left = ai::removedModelFiles();
    qint64 total = 0;
    for (const ai::RemovedFile &r : left) {
        auto *it = new QTreeWidgetItem(m_left);
        it->setText(0, r.label);
        it->setToolTip(0, QDir::toNativeSeparators(r.path));
        it->setData(0, Qt::UserRole, r.path);
        it->setText(1, megabytes(r.size));
        total += r.size;
    }
    m_leftBox->setVisible(!left.isEmpty());
    m_removeLeft->setText(left.isEmpty() ? tr("Remove These Files") : tr("Remove These Files (%1)").arg(megabytes(total)));
    showDetail();
}

void AiModelWindow::showDetail()
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(selectedModel());
    const bool busy = isBusy();
    m_removeLeft->setEnabled(!busy);
    if (!m) {
        m_detail->setText(tr("The catalog has no models for this function yet."));
        m_download->setEnabled(false);
        m_remove->setEnabled(false);
        return;
    }
    const bool installed = ai::isInstalled(*m);
    QStringList lines;
    if (!m->summary.isEmpty())
        lines << m->summary.toHtmlEscaped();
    if (!m->credit.isEmpty())
        lines << m->credit.toHtmlEscaped();
    if (!m->license.isEmpty())
        lines << tr("License: %1").arg(m->licenseUrl.isEmpty() ? m->license.toHtmlEscaped()
                                                              : QStringLiteral("<a href=\"%1\">%2</a>").arg(m->licenseUrl.toHtmlEscaped(), m->license.toHtmlEscaped()));
    const ai::Fit fit = ai::fitsThisComputer(*m);
    lines << QStringLiteral("<b>%1</b>").arg(fit.text.toHtmlEscaped());
    const QString problem = installed ? QString() : ai::downloadProblem(*m);
    if (!problem.isEmpty() && fit.kind != ai::Fit::TooLarge)
        lines << QStringLiteral("<b>") + problem.toHtmlEscaped() + QStringLiteral("</b>");
    m_detail->setText(lines.join(QStringLiteral("<br>")));
    m_download->setEnabled(!busy && !installed && problem.isEmpty());
    m_remove->setEnabled(!busy && (installed || QFileInfo::exists(ai::modelDir(m->id))));
    m_remove->setText(installed ? tr("Remove") : tr("Remove Partial Download"));
}

void AiModelWindow::setBusy(bool on, const QString &what)
{
    m_progress->setVisible(on);
    m_cancel->setVisible(on);
    if (on) {
        m_progress->setValue(0);
        const ai::CatalogModel *m = ai::Catalog::builtIn().model(what);
        m_message->setText(tr("Downloading %1...").arg(m ? m->title : what));
    }
    showDetail();
}

void AiModelWindow::downloadSelected()
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(selectedModel());
    if (!m || AiDownloads::instance().busy())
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
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(selectedModel());
    if (!m)
        return;
    if (m_confirm) {
        QMessageBox box(QMessageBox::Question, tr("Remove"),
                        tr("Remove %1 from this computer? It can be downloaded again.").arg(m->title),
                        QMessageBox::Yes | QMessageBox::No, this);
        box.setObjectName(QStringLiteral("aiRemoveAsk"));
        if (box.exec() != QMessageBox::Yes)
            return;
    }
    QString why;
    if (ai::removeModel(*m, &why)) {
        readaloud::removeVoicePacksIfNoQwen();   // the last Qwen model takes the voice packs with it
        m_message->setText(tr("%1 is removed.").arg(m->title));
        emit changed();
    } else {
        m_message->setText(why);
    }
    refresh();
}

void AiModelWindow::removeLeftovers()
{
    QStringList failed;
    int removed = 0;
    for (int i = 0; i < m_left->topLevelItemCount(); ++i) {
        const QString path = m_left->topLevelItem(i)->data(0, Qt::UserRole).toString();
        QString why;
        if (ai::removeRemovedFile(path, &why))
            ++removed;
        else
            failed << why;
    }
    m_message->setText(failed.isEmpty() ? tr("The files of removed models are removed.") : failed.join(QLatin1Char(' ')));
    if (removed > 0)
        emit changed();
    refresh();
}

void AiModelWindow::onProgress(const QString &, qint64 done, qint64 total)
{
    if (!m_progress->isVisible())
        setBusy(true, AiDownloads::instance().busyWith());
    if (total > 0) {
        m_progress->setRange(0, 1000);
        m_progress->setValue(int(qBound<qint64>(0, done * 1000 / total, qint64(1000))));
    } else {
        m_progress->setRange(0, 0);   // the size is not known
    }
}

void AiModelWindow::onFinished(const QString &, bool ok, const QString &message)
{
    setBusy(false);
    m_progress->setRange(0, 1000);
    m_message->setText(message);
    refresh();
    if (ok)
        emit changed();
}

} // namespace qb
