#include "ui/AiEngineBar.h"

#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "ui/AiDownloads.h"

#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

namespace qb {

AiEngineBar::AiEngineBar(const QString &engineId, QWidget *parent) : QWidget(parent), m_engine(engineId)
{
    setObjectName(QStringLiteral("aiEngineBar"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    auto *row = new QHBoxLayout;
    m_state = new QLabel(this);
    m_state->setObjectName(QStringLiteral("aiEngineState"));
    m_state->setWordWrap(true);
    m_install = new QPushButton(tr("Install the Engine"), this);
    m_install->setObjectName(QStringLiteral("aiInstallEngine"));
    m_install->setToolTip(tr("Downloads the engine of this version from the project's release page and installs it"));
    m_fromFile = new QPushButton(tr("Install from File..."), this);
    m_fromFile->setObjectName(QStringLiteral("aiInstallEngineFile"));
    m_fromFile->setToolTip(tr("Installs the engine from a package file (for a computer without a connection)"));
    row->addWidget(m_state, 1);
    row->addWidget(m_install);
    row->addWidget(m_fromFile);
    lay->addLayout(row);
    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("aiEngineMessage"));
    m_message->setWordWrap(true);
    m_message->setVisible(false);
    lay->addWidget(m_message);
    auto *progressRow = new QHBoxLayout;
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("aiEngineProgress"));
    m_progress->setRange(0, 1000);
    m_progress->setVisible(false);
    m_cancel = new QPushButton(tr("Cancel"), this);
    m_cancel->setObjectName(QStringLiteral("aiEngineCancel"));
    m_cancel->setVisible(false);
    progressRow->addWidget(m_progress, 1);
    progressRow->addWidget(m_cancel);
    lay->addLayout(progressRow);

    connect(m_cancel, &QPushButton::clicked, this, [] { AiDownloads::instance().cancel(); });
    connect(&AiDownloads::instance(), &AiDownloads::progress, this, &AiEngineBar::onProgress);
    connect(m_install, &QPushButton::clicked, this, &AiEngineBar::installEngine);
    connect(m_fromFile, &QPushButton::clicked, this, &AiEngineBar::chooseFile);
    connect(&AiDownloads::instance(), &AiDownloads::finished, this, &AiEngineBar::onFinished);
    connect(&ai::Engine::instance(), &ai::Engine::stateChanged, this, &AiEngineBar::refresh);
    refresh();
}

QString AiEngineBar::message() const { return m_message->text(); }

void AiEngineBar::refresh()
{
    const ai::PackageState p = ai::package(m_engine);
    const bool hand = m_engine == ai::handwritingEngineId();
    QString state;
    if (!p.installed)
        state = hand ? tr("The handwriting engine is not installed.") : tr("The AI engine is not installed.");
    else if (!p.fitsRuntime)
        state = tr("The installed engine %1 was made for another version of Quillbinder: install it again.").arg(p.version);
    else if (!p.enabled)
        state = tr("The engine %1 is switched off (Help > Add-ons and Updates > Manage Add-ons).").arg(p.version);
    else
        state = hand ? tr("The handwriting engine %1 is installed.").arg(p.version) : tr("The AI engine %1 is installed.").arg(p.version);
    if (!hand && ai::Engine::instance().restartNeeded())
        state += QLatin1Char(' ') + tr("The new engine is used after Quillbinder is started again.");
    m_state->setText(state);
    m_install->setText(p.usable() ? tr("Install Again") : tr("Install the Engine"));
    const AiDownloads &d = AiDownloads::instance();
    const bool busy = d.busy();
    m_install->setEnabled(!busy);
    m_fromFile->setEnabled(!busy);
    const bool mine = busy && d.busyWith() == m_engine;
    m_progress->setVisible(mine);
    m_cancel->setVisible(mine);
    if (mine) {
        m_message->setText(tr("Downloading the engine..."));
        m_message->setVisible(true);
    } else if (busy) {
        // the buttons are off because of another job: say which
        const ai::CatalogModel *m = ai::Catalog::builtIn().model(d.busyWith());
        m_message->setText(tr("Another download is running (%1). The buttons work again when it is finished.")
                               .arg(m ? m->title : d.busyWith()));
        m_message->setVisible(true);
    }
}

void AiEngineBar::onProgress(const QString &what, qint64 done, qint64 total)
{
    if (what != m_engine)
        return;
    if (!m_progress->isVisible())
        refresh();
    if (total > 0) {
        m_progress->setRange(0, 1000);
        m_progress->setValue(int(qBound<qint64>(0, done * 1000 / total, qint64(1000))));
    } else {
        m_progress->setRange(0, 0);   // the size is not known
    }
}

void AiEngineBar::installEngine()
{
    m_message->setText(tr("Downloading the engine..."));
    m_message->setVisible(true);
    m_install->setEnabled(false);
    m_fromFile->setEnabled(false);
    AiDownloads::instance().installEngine(m_engine);
    refresh();   // (the progress and Cancel, when the job started)
}

void AiEngineBar::onFinished(const QString &what, bool ok, const QString &message)
{
    if (what != m_engine) {   // another job ended: the buttons that were off because of it come back
        refresh();
        if (!AiDownloads::instance().busy())
            m_message->setVisible(false);
        return;
    }
    m_message->setText(message);
    m_message->setVisible(true);
    refresh();
    if (ok)
        emit changed();
}

void AiEngineBar::chooseFile()
{
    const QString f = QFileDialog::getOpenFileName(this, tr("Install the Engine from a File"), QDir::homePath(),
                                                   tr("Quillbinder packages (*.qbpkg)"));
    if (!f.isEmpty())
        installEngineFromFile(f);
}

bool AiEngineBar::installEngineFromFile(const QString &file)
{
    QString why;
    bool unsignedPackage = false;
    bool ok = AiDownloads::installEngineFile(m_engine, file, false, &why, &unsignedPackage);
    if (!ok && unsignedPackage) {
        QMessageBox box(QMessageBox::Warning, tr("Install the Engine"),
                        tr("This package is not signed by the Quillbinder project, so it cannot be told whether it is "
                           "the project's own. Install it only when you trust where it comes from."),
                        QMessageBox::NoButton, this);
        box.setObjectName(QStringLiteral("aiUnsignedEngine"));
        QPushButton *yes = box.addButton(tr("Install Anyway"), QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != yes) {
            m_message->setText(tr("The engine was not installed."));
            m_message->setVisible(true);
            return false;
        }
        ok = AiDownloads::installEngineFile(m_engine, file, true, &why);
    }
    m_message->setText(ok ? tr("The engine is installed.") : why);
    m_message->setVisible(true);
    refresh();
    if (ok)
        emit changed();
    return ok;
}

} // namespace qb
