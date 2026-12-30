#include "ui/AiEngineBar.h"

#include "core/Addons.h"
#include "core/AiEngine.h"
#include "core/VoiceEngine.h"
#include "ui/AiDownloads.h"

#include <QLabel>
#include <QSet>
#include <QVBoxLayout>

namespace qb {

namespace {
// what was tried in this run of the program (with the folder it was looked for in): a page that is opened again does not try for ever;
// "Repair Parts" in the Add-on Manager and the next start of the program do
QSet<QString> &tried()
{
    static QSet<QString> t;
    return t;
}
QString tryKey(const QString &engine) { return engine + QLatin1Char('|') + addons::bundledFolder(); }
} // namespace

AiEngineBar::AiEngineBar(const QString &engineId, QWidget *parent) : QWidget(parent), m_engine(engineId)
{
    setObjectName(QStringLiteral("aiEngineBar"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_state = new QLabel(this);
    m_state->setObjectName(QStringLiteral("aiEngineState"));
    m_state->setWordWrap(true);
    lay->addWidget(m_state);
    connect(&AiDownloads::instance(), &AiDownloads::finished, this, &AiEngineBar::onFinished);
    connect(&AiDownloads::instance(), &AiDownloads::changed, this, &AiEngineBar::refresh);
    connect(&ai::Engine::instance(), &ai::Engine::stateChanged, this, &AiEngineBar::refresh);
    refresh();
}

QString AiEngineBar::stateText() const { return m_state->text(); }

void AiEngineBar::refresh()
{
    const ai::PackageState p = ai::package(m_engine);
    const bool hand = m_engine == ai::handwritingEngineId(), voice = m_engine == ai::voiceEngineId();
    const bool there = p.installed && p.fitsRuntime && addons::isIntact(m_engine);
    AiDownloads &d = AiDownloads::instance();
    QString text;
    if (there && !p.enabled) {
        text = hand    ? tr("The handwriting engine is switched off. Its tick is under Help > Add-ons and Updates > Add-on Manager.")
               : voice ? tr("The engine of the small voices is switched off. Its tick is under Help > Add-ons and Updates > Add-on Manager.")
                       : tr("The AI engine is switched off. Its tick is under Help > Add-ons and Updates > Add-on Manager.");
    } else if (!there) {
        const bool possible = !addons::bundledFolder().isEmpty() && !tried().contains(tryKey(m_engine));
        if (!d.puttingBack(m_engine) && possible) {
            tried().insert(tryKey(m_engine));
            m_problem.clear();
            d.installEngine(m_engine);   // (its answer comes later, with finished())
        }
        if (d.puttingBack(m_engine))
            text = hand    ? tr("The handwriting engine is missing or damaged. It is being put back in place...")
                   : voice ? tr("The engine of the small voices is missing or damaged. It is being put back in place...")
                           : tr("The AI engine is missing or damaged. It is being put back in place...");
        else
            text = hand    ? tr("The handwriting engine is missing. Help > Add-ons and Updates > Add-on Manager > Repair Parts puts it back.")
                   : voice ? tr("The engine of the small voices is missing. Help > Add-ons and Updates > Add-on Manager > Repair Parts puts it back.")
                           : tr("The AI engine is missing. Help > Add-ons and Updates > Add-on Manager > Repair Parts puts it back.");
        if (!d.puttingBack(m_engine) && !m_problem.isEmpty())
            text += QLatin1Char('\n') + m_problem;
    } else if (!hand && !voice && ai::Engine::instance().restartNeeded()) {
        text = tr("The new engine is used after Quillbinder is started again.");
    }
    if (there)
        m_problem.clear();
    m_state->setText(text);
    setVisible(!text.isEmpty());
}

void AiEngineBar::onFinished(const QString &what, bool ok, const QString &message)
{
    if (what != m_engine)
        return;
    if (ok)
        tried().remove(tryKey(m_engine));
    else
        m_problem = message;
    refresh();
    if (ok)
        emit changed();
}

} // namespace qb
