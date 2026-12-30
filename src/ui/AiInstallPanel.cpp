#include "ui/AiInstallPanel.h"

#include "ui/AiDownloads.h"
#include "ui/AiEngineBar.h"
#include "ui/AiModelForm.h"

#include <QVBoxLayout>

namespace qb {

AiInstallPanel::AiInstallPanel(const QString &engineId, const QStringList &kinds, QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("aiInstallPanel"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_bar = new AiEngineBar(engineId, this);
    lay->addWidget(m_bar);
    m_form = new AiModelForm(kinds, this);
    lay->addWidget(m_form);
    connect(&AiDownloads::instance(), &AiDownloads::changed, this, &AiInstallPanel::changed); // (an engine or a model, here or elsewhere)
}

QString AiInstallPanel::engineId() const { return m_bar->engineId(); }
QStringList AiInstallPanel::kinds() const { return m_form->kinds(); }

void AiInstallPanel::refresh()
{
    m_bar->refresh();
    m_form->refresh();
}

} // namespace qb
