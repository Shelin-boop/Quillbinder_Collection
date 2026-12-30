#include "ui/AiDownloadRow.h"

#include "core/AiCatalog.h"
#include "ui/AiDownloads.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace qb {

namespace {
QString megabytes(qint64 bytes)
{
    if (bytes >= 1024LL * 1024 * 1024)
        return QStringLiteral("%1 GB").arg(QLocale().toString(double(bytes) / (1024.0 * 1024 * 1024), 'f', 1));
    return QStringLiteral("%1 MB").arg(QLocale().toString(qMax<qint64>(1, (bytes + 512 * 1024) / (1024 * 1024))));
}

QString titleOf(const QString &id)
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
    return m ? m->title : id;
}
} // namespace

AiDownloadRow::AiDownloadRow(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("aiDownloadRow"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    auto *row = new QHBoxLayout;
    m_state = new QLabel(this);
    m_state->setObjectName(QStringLiteral("aiRowState"));
    m_state->setWordWrap(true);
    m_download = new QPushButton(tr("Download"), this);
    m_download->setObjectName(QStringLiteral("aiRowDownload"));
    row->addWidget(m_state, 1);
    row->addWidget(m_download, 0, Qt::AlignTop);
    lay->addLayout(row);
    auto *progress = new QHBoxLayout;
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("aiRowProgress"));
    m_progress->setRange(0, 1000);
    m_progress->hide();
    m_cancel = new QPushButton(tr("Cancel"), this);
    m_cancel->setObjectName(QStringLiteral("aiRowCancel"));
    m_cancel->setToolTip(tr("Stops the download; what was fetched is kept, and the next download goes on from there"));
    m_cancel->hide();
    progress->addWidget(m_progress, 1);
    progress->addWidget(m_cancel);
    lay->addLayout(progress);
    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("aiRowMessage"));
    m_message->setWordWrap(true);
    m_message->hide();
    lay->addWidget(m_message);

    connect(m_download, &QPushButton::clicked, this, &AiDownloadRow::download);
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        m_queue.clear();
        AiDownloads::instance().cancel();
    });
    AiDownloads &d = AiDownloads::instance();
    connect(&d, &AiDownloads::started, this, &AiDownloadRow::refresh);   // (Cancel from the start: a server may take its time to answer)
    connect(&d, &AiDownloads::progress, this, &AiDownloadRow::onProgress);
    connect(&d, &AiDownloads::finished, this, &AiDownloadRow::onFinished);
    connect(&d, &AiDownloads::changed, this, &AiDownloadRow::refresh);
    connect(&d, &AiDownloads::checkingChanged, this, [this](const QString &what, bool on) {
        if (shows(what))
            setMessage(on ? tr("Checking what was downloaded...") : tr("Downloading %1...").arg(titleOf(what)));
    });
    refresh();
}

void AiDownloadRow::setModels(const QStringList &ids)
{
    if (ids == m_models)
        return;
    m_models = ids;
    m_queue.clear();   // (a download that runs goes on; what would have followed it was for the choice before)
    setMessage(QString());
    refresh();
}

QStringList AiDownloadRow::missing() const
{
    QStringList out;
    for (const QString &id : m_models)
        if (const ai::CatalogModel *m = ai::Catalog::builtIn().model(id); m && !ai::isInstalled(*m))
            out << id;
    return out;
}

void AiDownloadRow::setText(const QString &text)
{
    m_state->setText(text);
}

QString AiDownloadRow::text() const { return m_state->text(); }
QString AiDownloadRow::message() const { return m_message->text(); }

void AiDownloadRow::setExtraBytes(qint64 bytes)
{
    m_extra = bytes;
    refresh();
}

void AiDownloadRow::setMessage(const QString &text)
{
    m_waiting = false;
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
}

bool AiDownloadRow::shows(const QString &what) const
{
    if (what.isEmpty())
        return false;
    if (m_models.contains(what))
        return true;
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(what);
    if (m)
        for (const QString &k : m_companions)
            if (m->is(k))
                return true;
    return false;
}

void AiDownloadRow::refresh()
{
    const AiDownloads &d = AiDownloads::instance();
    const QStringList todo = missing();
    qint64 bytes = m_extra;
    QString problem;
    for (const QString &id : todo) {
        const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
        bytes += m->downloadBytes();
        if (problem.isEmpty())
            problem = ai::downloadProblem(*m);
    }
    const bool mine = d.busy() && shows(d.busyWith());
    m_download->setText(todo.isEmpty() ? tr("Download") : tr("Download (%1)").arg(megabytes(bytes)));
    m_download->setVisible(!todo.isEmpty() && !mine);
    m_download->setEnabled(!d.busy() && problem.isEmpty());
    m_download->setToolTip(problem);
    m_progress->setVisible(mine);
    m_cancel->setVisible(mine);
    if (mine && (m_message->text().isEmpty() || m_waiting)) {
        setMessage(tr("Downloading %1...").arg(titleOf(d.busyWith())));
    } else if (d.busy() && !mine && !todo.isEmpty()) {   // the button is off because of another download: say which
        setMessage(tr("Another download is running (%1). The button works again when it is finished.").arg(titleOf(d.busyWith())));
        m_waiting = true;
    } else if (m_waiting) {
        setMessage(QString());
    }
}

bool AiDownloadRow::licenseAccepted(const QString &modelId, QWidget *parent)
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(modelId);
    if (!m || !m->nonCommercial)
        return true;
    QMessageBox box(QMessageBox::Question, tr("Download"),
                    tr("%1 may be used for non-commercial purposes only (%2). Download it?").arg(m->title, m->license),
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.setObjectName(QStringLiteral("aiNonCommercial"));
    return box.exec() == QMessageBox::Yes;
}

void AiDownloadRow::download()
{
    if (AiDownloads::instance().busy())
        return;
    const QStringList todo = missing();
    for (const QString &id : todo)
        if (!licenseAccepted(id, this))
            return;
    m_queue = todo;
    next();
}

void AiDownloadRow::next()
{
    if (m_queue.isEmpty() || AiDownloads::instance().busy())
        return;
    const QString id = m_queue.takeFirst();
    m_progress->setRange(0, 1000);
    m_progress->setValue(0);
    setMessage(tr("Downloading %1...").arg(titleOf(id)));
    AiDownloads::instance().download(id);
    refresh();
}

void AiDownloadRow::onProgress(const QString &what, qint64 done, qint64 total)
{
    if (!shows(what)) {
        if (!m_waiting && !m_download->isHidden())
            refresh();   // (another page began a download)
        return;
    }
    if (m_progress->isHidden())
        refresh();
    if (total > 0) {
        m_progress->setRange(0, 1000);
        m_progress->setValue(int(qBound<qint64>(0, done * 1000 / total, qint64(1000))));
    } else {
        m_progress->setRange(0, 0);   // the size is not known
    }
}

void AiDownloadRow::onFinished(const QString &what, bool ok, const QString &message)
{
    if (!shows(what)) {
        refresh();
        return;
    }
    m_progress->setRange(0, 1000);
    m_progress->setValue(0);
    // (what comes along with a model, Read Aloud's voices: their page tells itself why they are missing, not twice)
    setMessage(ok || m_models.contains(what) ? message : QString());
    refresh();
    if (!ok) {
        m_queue.clear();
        return;
    }
    emit changed();
    if (!m_queue.isEmpty())   // (a moment later: the slots of finished() have run)
        QTimer::singleShot(0, this, &AiDownloadRow::next);
}

} // namespace qb
