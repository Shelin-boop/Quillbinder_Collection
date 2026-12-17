#include "core/Dictionaries.h"

#include "core/Addons.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

namespace qb {
namespace dictionaries {

namespace {
QString tr(const char *s) { return QCoreApplication::translate("qb::dictionaries", s); }
} // namespace

const QList<Entry> &all()
{
    // the sizes are those of the packages of 0.100.0 (LibreOffice's files at libreoffice-25.8.7.3, unchanged)
    static const QList<Entry> list = {
        {QStringLiteral("dictionary-es"), QStringLiteral("es_ES"), QStringLiteral("es"), QStringLiteral("Spanish"), 251275},
        {QStringLiteral("dictionary-fr"), QStringLiteral("fr_FR"), QStringLiteral("fr"), QStringLiteral("French"), 347169},
        {QStringLiteral("dictionary-id"), QStringLiteral("id_ID"), QStringLiteral("id"), QStringLiteral("Indonesian"), 180017},
        {QStringLiteral("dictionary-it"), QStringLiteral("it_IT"), QStringLiteral("it"), QStringLiteral("Italian"), 373901},
        {QStringLiteral("dictionary-nl"), QStringLiteral("nl_NL"), QStringLiteral("nl"), QStringLiteral("Dutch"), 639793},
        {QStringLiteral("dictionary-pl"), QStringLiteral("pl_PL"), QStringLiteral("pl"), QStringLiteral("Polish"), 1184374},
        {QStringLiteral("dictionary-pt"), QStringLiteral("pt_BR"), QStringLiteral("pt"), QStringLiteral("Portuguese (Brazil)"), 1395140},
        {QStringLiteral("dictionary-ru"), QStringLiteral("ru_RU"), QStringLiteral("ru"), QStringLiteral("Russian"), 603375},
        {QStringLiteral("dictionary-tr"), QStringLiteral("tr_TR"), QStringLiteral("tr"), QStringLiteral("Turkish"), 14547531},
    };
    return list;
}

const Entry *forSpell(const QString &spell)
{
    for (const Entry &e : all())
        if (e.spell == spell)
            return &e;
    return nullptr;
}

const Entry *forUi(const QString &code)
{
    for (const Entry &e : all())
        if (e.ui == code)
            return &e;
    return nullptr;
}

const Entry *forId(const QString &id)
{
    for (const Entry &e : all())
        if (e.id == id)
            return &e;
    return nullptr;
}

bool installed(const QString &id)
{
    return QFileInfo::exists(addons::addonsRoot() + QLatin1Char('/') + id + QLatin1String("/manifest.json"));
}

bool switchedOff(const QString &id)
{
    if (!installed(id))
        return false;
    for (const addons::Installed &in : addons::installedAddons())
        if (in.manifest.id == id)
            return !in.enabled;
    return false;
}

QString sizeText(qint64 bytes)
{
    const double mb = double(bytes) / (1000.0 * 1000.0);
    return tr("%1 MB").arg(mb < 10 ? QString::number(mb, 'f', 1) : QString::number(qRound(mb)));
}

QString languageName(const Entry &e)
{
    // the names of the nine languages, so that they can be translated
    static const char *const names[] = {QT_TRANSLATE_NOOP("qb::dictionaries", "Spanish"), QT_TRANSLATE_NOOP("qb::dictionaries", "French"),
                                        QT_TRANSLATE_NOOP("qb::dictionaries", "Indonesian"), QT_TRANSLATE_NOOP("qb::dictionaries", "Italian"),
                                        QT_TRANSLATE_NOOP("qb::dictionaries", "Dutch"), QT_TRANSLATE_NOOP("qb::dictionaries", "Polish"),
                                        QT_TRANSLATE_NOOP("qb::dictionaries", "Portuguese (Brazil)"), QT_TRANSLATE_NOOP("qb::dictionaries", "Russian"),
                                        QT_TRANSLATE_NOOP("qb::dictionaries", "Turkish")};
    for (const char *n : names)
        if (e.name == QLatin1String(n))
            return QCoreApplication::translate("qb::dictionaries", n);
    return e.name;
}

QString question(const Entry &e)
{
    return QCoreApplication::translate("qb::dictionaries", "Download the %1 dictionary (%2)?")
        .arg(languageName(e), sizeText(e.bytes));
}

} // namespace dictionaries
} // namespace qb
