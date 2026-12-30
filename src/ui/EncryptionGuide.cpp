#include "ui/EncryptionGuide.h"

#include "AppInfo.h"
#include "core/crypto/ProjectKeys.h"
#include "ui/Language.h"
#include "ui/ManualWindow.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QPointer>
#include <QUrl>

namespace qb::encryptionguide {

namespace {

QPointer<ManualWindow> s_window;

QString say(const char *text) { return QCoreApplication::translate("qb::encryptionguide", text); }

} // namespace

ManualWindow *show(QWidget *parent, std::function<void()> decrypt)
{
    if (!s_window) {
        QFile f(language::docResource(QStringLiteral("encryption-guide.md")));
        QString md = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        md.replace(QLatin1String("{{APP}}"), QLatin1String(QB_APP_NAME)).replace(QLatin1String("{{VERSION}}"), QLatin1String(QB_APP_VERSION));
        md.replace(QLatin1String("{{WINDOWS}}"), crypto::projectkeys::gpgCommands(QStringLiteral("windows")).trimmed()).replace(QLatin1String("{{LINUX}}"), crypto::projectkeys::gpgCommands(QStringLiteral("linux")).trimmed());
        s_window = new ManualWindow(applyLabel(md), say(QT_TRANSLATE_NOOP("qb::encryptionguide", "Encryption of Projects")), QStringLiteral("encryptionGuide"), QSize(980, 760), parent);
        s_window->setSearchHint(say(QT_TRANSLATE_NOOP("qb::encryptionguide", "Search this guide (Ctrl+F)")));
        ManualWindow *window = s_window;
        window->setLinkHandler([window, decrypt = std::move(decrypt)](const QUrl &url) {
            if (url.scheme() == QLatin1String("qb-do") && url.path() == QLatin1String("decrypt")) {
                if (decrypt)
                    decrypt();
            } else if (url.scheme() == QLatin1String("qb-copy")) {
                QGuiApplication::clipboard()->setText(crypto::projectkeys::gpgCommands(url.path()));
                window->showNote(say(QT_TRANSLATE_NOOP("qb::encryptionguide", "The commands are on the clipboard. Change the two folders in them before you press Enter.")));
            } else {
                return false;
            }
            return true;
        });
    }
    s_window->show();
    s_window->raise();
    s_window->activateWindow();
    return s_window;
}

void close()
{
    if (s_window)
        s_window->close();
}

} // namespace qb::encryptionguide
