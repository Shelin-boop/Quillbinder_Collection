// Other apps of the tablet (Android 0.106.0): see OtherApps.h.
#include "core/OtherApps.h"

#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>

namespace qb {
namespace otherapps {

QList<App> launchable()
{
    QList<App> out;
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return out;
    const QString lines = QJniObject::callStaticObjectMethod("io/github/shelin_boop/quillbinder/Apps", "launchable",
                                                             "(Landroid/content/Context;)Ljava/lang/String;", context.object())
                              .toString();
    for (const QString &line : lines.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const int tab = int(line.indexOf(QLatin1Char('\t')));
        if (tab > 0)
            out.append({line.left(tab), line.mid(tab + 1)});
    }
    return out;
}

bool start(const QString &package)
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid() || package.trimmed().isEmpty())
        return false;
    return QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/Apps", "start",
                                                  "(Landroid/content/Context;Ljava/lang/String;)Z", context.object(),
                                                  QJniObject::fromString(package.trimmed()).object<jstring>());
}

} // namespace otherapps
} // namespace qb
