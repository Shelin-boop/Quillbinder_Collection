#include "ui/AiModelForm.h"
#include "ui/AboutDialog.h"

#include "core/AiCatalog.h"
#include "core/AiModelInfo.h"
#include "ui/AiDownloads.h"
#include "ui/AiDownloadRow.h"
#include "core/ReadAloud.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QVBoxLayout>
#include <algorithm>

namespace qb {

namespace {
QString megabytes(qint64 bytes)
{
    if (bytes >= 1024LL * 1024 * 1024)
        return QStringLiteral("%1 GB").arg(QLocale().toString(double(bytes) / (1024.0 * 1024 * 1024), 'f', 1));
    return QStringLiteral("%1 MB").arg(QLocale().toString(qMax<qint64>(1, (bytes + 512 * 1024) / (1024 * 1024))));
}

// the key of a model's engine: its engine id, or its first kind for a model without an engine (a word list)
QString engineKey(const ai::CatalogModel &m) { return m.engine.isEmpty() ? QLatin1String("kind:") + m.kinds.value(0) : m.engine; }

QString engineLabel(const QString &key)
{
    if (key == QLatin1String("whisper"))
        return AiModelForm::tr("Whisper");
    if (key == QLatin1String("pocket-tts"))
        return AiModelForm::tr("Pocket TTS");
    if (key == QLatin1String("qwen3-tts"))
        return AiModelForm::tr("Qwen3-TTS");
    if (key == QLatin1String("phonon"))
        return AiModelForm::tr("Phonon");
    if (key == QLatin1String("onnx"))
        return AiModelForm::tr("Line model (ONNX)");
    if (key == QLatin1String("kind:wordlist"))
        return AiModelForm::tr("Word list");
    return key.startsWith(QLatin1String("kind:")) ? key.mid(5) : key;
}

QString languageLabel(const QString &code)
{
    if (code == QLatin1String("*"))
        return AiModelForm::tr("All languages");
    const QLocale l(code);
    return l.language() == QLocale::C ? code : QLocale::languageToString(l.language());
}

bool offers(const ai::CatalogModel &m, const QString &language)
{
    return language.isEmpty() || m.languages.contains(QStringLiteral("*")) || m.languages.contains(language);
}

QString notDownloaded() { return AiModelForm::tr("not downloaded"); }
} // namespace

AiModelForm::AiModelForm(const QStringList &kinds, QWidget *parent) : QWidget(parent), m_kinds(kinds)
{
    setObjectName(QStringLiteral("aiModelForm"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    auto makeRow = [this, lay](const QString &label, const char *name, QComboBox **box, QWidget **row) {
        *row = new QWidget(this);
        auto *h = new QHBoxLayout(*row);
        h->setContentsMargins(0, 0, 0, 0);
        auto *l = new QLabel(label, *row);
        l->setMinimumWidth(80);
        l->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        *box = new QComboBox(*row);
        (*box)->setObjectName(QLatin1String(name));
        // as wide as its longest line where there is room, never wider; in a narrow window down to 12 characters
        (*box)->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        (*box)->setMinimumContentsLength(12);
        (*box)->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        (*box)->setProperty("qbOwnWidth", true);   // (File > Options makes the other lists as wide as their contents, without a way back)
        l->setBuddy(*box);
        h->addWidget(l);
        h->addWidget(*box, 1);
        h->addStretch(0);
        lay->addWidget(*row);
    };
    makeRow(tr("Engine:"), "aiFormEngine", &m_engine, &m_engineRow);
    makeRow(tr("Language:"), "aiFormLanguage", &m_language, &m_languageRow);
    makeRow(tr("Size:"), "aiFormSize", &m_size, &m_sizeRow);
    m_size->setMinimumContentsLength(26); // ("Pocket TTS, English, 244 MB" was cut after the language; the page stays below 480 px, v0100t)
    m_row = new AiDownloadRow(this);
    m_row->label()->setObjectName(QStringLiteral("aiFormState"));
    if (m_kinds.contains(QStringLiteral("tts")))
        m_row->setCompanions({QStringLiteral("voicepack"), QStringLiteral("stylepack")});
    lay->addWidget(m_row);

    connect(m_engine, &QComboBox::activated, this, [this] {
        if (m_filling)
            return;
        fillLanguages(m_language->currentData().toString());
        fillSizes(QString());
        emit engineChosen(m_engine->currentData().toString());
        chosen();
    });
    connect(m_language, &QComboBox::activated, this, [this] {
        if (m_filling)
            return;
        fillSizes(QString());
        chosen();
    });
    connect(m_size, &QComboBox::activated, this, [this] {
        if (m_filling)
            return;
        if (!model().isEmpty())
            emit sizeChosen(model());
        chosen();
    });
    connect(&AiDownloads::instance(), &AiDownloads::changed, this, &AiModelForm::refresh);
    refresh();
}

void AiModelForm::setLanguageRowAllowed(bool on)
{
    m_languageAllowed = on;
    m_languageRow->setVisible(on && m_languageMatters);
}

void AiModelForm::setAutomaticEngine(bool on)
{
    m_auto = on;
    refresh();
}

QString AiModelForm::engineChoice() const { return m_engine->currentData().toString(); }

void AiModelForm::setEngineChoice(const QString &key)
{
    const int at = m_engine->findData(key);
    if (at < 0 || at == m_engine->currentIndex())
        return;
    m_filling = true;
    m_engine->setCurrentIndex(at);
    fillLanguages(m_language->currentData().toString());
    fillSizes(QString());
    m_filling = false;
    showState();
}

QString AiModelForm::model() const { return m_size->currentData().toString(); }

bool AiModelForm::rowVisible(Row r) const
{
    // (isHidden: a form not shown yet has no visible children)
    const QWidget *w = r == Row::Engine ? m_engineRow : r == Row::Language ? m_languageRow : m_sizeRow;
    return !w->isHidden();
}

QStringList AiModelForm::entries(Row r) const
{
    const QComboBox *b = r == Row::Engine ? m_engine : r == Row::Language ? m_language : m_size;
    QStringList out;
    for (int i = 0; i < b->count(); ++i)
        out << b->itemText(i);
    return out;
}

QString AiModelForm::stateText() const { return m_row->text(); }

void AiModelForm::choose(Row r, int index)
{
    QComboBox *b = r == Row::Engine ? m_engine : r == Row::Language ? m_language : m_size;
    if (index < 0 || index >= b->count())
        return;
    b->setCurrentIndex(index);
    emit b->activated(index);
}

void AiModelForm::setModel(const QString &id)
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
    if (!m)
        return;
    m_filling = true;
    fillEngines(m_engine->currentData().toString() == QLatin1String("auto") ? QStringLiteral("auto") : engineKey(*m));
    const QString current = m_language->currentData().toString();
    fillLanguages(m->languages.contains(current) || m->languages.value(0) == QLatin1String("*") ? current : m->languages.value(0));
    fillSizes(id);
    m_filling = false;
    showState();
}

void AiModelForm::refresh()
{
    const QString keep = model();
    m_filling = true;
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(keep);
    const QString wasEngine = m_engine->currentData().toString();
    fillEngines(wasEngine == QLatin1String("auto") ? wasEngine : m ? engineKey(*m) : QString());
    fillLanguages(m_language->currentData().toString());
    fillSizes(keep);
    m_filling = false;
    showState();
}

void AiModelForm::fillEngines(const QString &want)
{
    QStringList keys;
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds(m_kinds))
        if (!keys.contains(engineKey(m)))
            keys << engineKey(m);
    m_engine->clear();
    if (m_auto && keys.size() > 1)
        m_engine->addItem(tr("Automatic"), QStringLiteral("auto"));
    for (const QString &k : keys) {
        bool any = false;
        for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds(m_kinds))
            any = any || (engineKey(m) == k && ai::isInstalled(m));
        m_engine->addItem(any ? engineLabel(k) : engineLabel(k) + QStringLiteral(" (") + notDownloaded() + QLatin1Char(')'), k);
    }
    const int at = m_engine->findData(want);
    m_engine->setCurrentIndex(at >= 0 ? at : 0);
    m_engineRow->setVisible(m_engine->count() > 1);
}

void AiModelForm::fillLanguages(const QString &want)
{
    const QString engine = m_engine->currentData().toString();
    QStringList codes;
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds(m_kinds))
        if (engine == QLatin1String("auto") || engineKey(m) == engine)
            for (const QString &c : m.languages)
                if (!codes.contains(c))
                    codes << c;
    std::stable_sort(codes.begin(), codes.end(), [](const QString &a, const QString &b) {
        if (a == QLatin1String("*") || b == QLatin1String("*"))
            return b == QLatin1String("*") && a != QLatin1String("*");
        return QString::localeAwareCompare(languageLabel(a), languageLabel(b)) < 0;
    });
    m_language->clear();
    for (const QString &c : codes) {
        bool any = false;
        for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds(m_kinds))
            any = any || ((engine == QLatin1String("auto") || engineKey(m) == engine) && offers(m, c) && ai::isInstalled(m));
        m_language->addItem(any ? languageLabel(c) : languageLabel(c) + QStringLiteral(" (") + notDownloaded() + QLatin1Char(')'), c);
    }
    int at = m_language->findData(want);
    if (at < 0)   // the program's own language when the function has it
        at = m_language->findData(QLocale().name().section(QLatin1Char('_'), 0, 0));
    m_language->setCurrentIndex(at >= 0 ? at : 0);
    // (0.114.0) a menu only where the choice makes a difference: the one speech model knows every language of the list
    m_languageMatters = false;
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds(m_kinds))
        if (engine == QLatin1String("auto") || engineKey(m) == engine)
            for (const QString &c : std::as_const(codes))
                m_languageMatters = m_languageMatters || !offers(m, c);
    m_languageRow->setVisible(m_languageAllowed && m_languageMatters);
}

void AiModelForm::fillSizes(const QString &wantModel)
{
    const QString engine = m_engine->currentData().toString();
    const QString language = m_language->currentData().toString();
    QList<ai::CatalogModel> list;
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().ofKinds(m_kinds))
        if ((engine == QLatin1String("auto") || engineKey(m) == engine) && offers(m, language))
            list << m;
    if (engine != QLatin1String("auto"))   // (Automatic: the catalog's order, the main engine's model first)
    std::stable_sort(list.begin(), list.end(), [](const ai::CatalogModel &a, const ai::CatalogModel &b) { return a.memoryMB < b.memoryMB; });
    m_size->clear();
    for (const ai::CatalogModel &m : list) {
        QString text = QStringLiteral("%1, %2").arg(m.title, megabytes(m.downloadBytes()));
        if (!ai::isInstalled(m))
            text += QStringLiteral(", ") + notDownloaded();
        m_size->addItem(text, m.id);
    }
    const int at = m_size->findData(wantModel);
    m_size->setCurrentIndex(at >= 0 ? at : 0);
    m_sizeRow->setVisible(m_size->count() > 1);
}

void AiModelForm::showState()
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(model());
    if (!m) {
        m_row->setModels({});
        m_row->setText(tr("The catalog has no models for this function yet."));
        return;
    }
    const ai::Fit fit = ai::fitsThisComputer(*m);
    const QString full = QStringLiteral("%1: %2. %3").arg(m->title, ai::isInstalled(*m) ? tr("downloaded") : tr("not downloaded yet"), fit.text);
    // 0.100.0 (item 143): one short line; the whole text is the tool tip
    m_row->setModels({m->id});
    m_row->setText(aboutdialog::oneLine(full));
    m_row->label()->setToolTip(full);
    qint64 extra = 0;
    if (m->engine == QLatin1String("qwen3-tts") && !ai::isInstalled(*m)) { // the voices of the Read Aloud language follow the model
        const ai::CatalogModel *pack = readaloud::voicePackModel(readaloud::effectiveLanguage(readaloud::Config::instance().get()));
        if (pack && pack->published() && !ai::isInstalled(*pack))
            extra = pack->downloadBytes();
    }
    m_row->setExtraBytes(extra);
}

void AiModelForm::chosen()
{
    showState();
    const QString id = model();
    if (id.isEmpty())
        return;
    emit modelChosen(id);
}

} // namespace qb
