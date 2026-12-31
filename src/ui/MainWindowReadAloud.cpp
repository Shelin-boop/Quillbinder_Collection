// 0.99.0 (item 114): Read Aloud in the main window: the switch of its toolbar and the toolbar itself (ReadAloudController.h).
#include "ui/MainWindow.h"

#include "core/AiModelInfo.h"
#include "ui/GripBar.h"
#include "ui/OptionsDialog.h"
#include "ui/ReadAloudController.h"
#include "ui/Theme.h"

#include <QAction>
#include <QFileInfo>
#include <QMenu>

namespace qb {

void MainWindow::createReadAloudActions()
{
    auto *ac = new QAction(tr("&Read Aloud"), this);
    ac->setObjectName(QStringLiteral("showBarReadAloud"));
    ac->setIconText(tr("Read Aloud"));
    ac->setCheckable(true);
    ac->setChecked(readaloud::Config::instance().get().barShown);
    a.insert(QStringLiteral("showBarReadAloud"), ac);
    addAction(ac);
    connect(ac, &QAction::toggled, this, [this](bool on) {
        if (m_applyingBars)
            return;
        if (m_readAloud)
            m_readAloud->setBarShown(on);
        else {
            readaloud::Settings s = readaloud::Config::instance().get();
            s.barShown = on;
            readaloud::Config::instance().set(s);
        }
        applyBarVisibility();
    });
}

void MainWindow::createReadAloudBar()
{
    // 0.100.0: the list of the AI models has the files that models of 0.99.0 left behind (Pocket TTS, the other sizes of Qwen3-TTS)
    ai::setRemovedFilesProvider([] {
        QList<ai::RemovedFile> out;
        for (const readaloud::RemovedFile &f : readaloud::removedModelFiles()) {
            const QString name = QFileInfo(f.path).fileName();
            out.append({f.path, f.size, f.model.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(f.model, name)});
        }
        return out;
    });
    m_readAloud = new readaloud::Controller(this, [this]() -> TextEditor * { return handwritingEditor(); });
    GripBar *bar = m_readAloud->createBar();
    m_readAloudBar = bar;
    addToolBar(Qt::TopToolBarArea, bar);
    bar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(bar, &QWidget::customContextMenuRequested, this, [this, bar](const QPoint &pos) {
        QMenu m;
        m.setObjectName(QStringLiteral("barsMenu"));
        fillBarsMenuFor(&m, bar); // (0.106.0)
        m.exec(bar->mapToGlobal(pos));
    });
    connect(m_readAloud, &readaloud::Controller::settingsRequested, this,
            [this] { OptionsDialog::run(this, [](OptionsDialog &d) { d.showSection(OptionsDialog::SReadAloud, tr("Voice")); }); });
    connect(m_readAloud, &readaloud::Controller::message, this, [this](const QString &text) { showStatusNote(text, 8000); });
    // 0.103.1 (item 225): Preparing Voice, Playing Voice: in the bottom line from Play to the end
    connect(m_readAloud, &readaloud::Controller::statusChanged, this, [this](const QString &text) { setReadAloudStatus(text); });
    connect(&readaloud::Config::instance(), &readaloud::Config::changed, this, [this] { applyBarVisibility(); });
    bar->setVisible(readaloud::Config::instance().get().barShown);
}

} // namespace qb
