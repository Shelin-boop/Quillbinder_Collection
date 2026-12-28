#include "ui/NasGuide.h"

#include "AppInfo.h"
#include "ui/Language.h"
#include "ui/ManualWindow.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QGuiApplication>
#include <QPointer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

namespace qb::nasguide {

namespace {

QPointer<ManualWindow> s_window;

QString say(const char *text) { return QCoreApplication::translate("qb::nasguide", text); }

QString read(const QString &resource)
{
    QFile f(resource);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

void copy(ManualWindow *window, const QString &what)
{
    QGuiApplication::clipboard()->setText(text(what));
    window->showNote(what == QLatin1String("sketch")
                         ? say(QT_TRANSLATE_NOOP("qb::nasguide", "The token's program is on the clipboard. Paste it into an empty sketch in the Arduino IDE."))
                         : say(QT_TRANSLATE_NOOP("qb::nasguide", "The compose text is on the clipboard. Paste it into a text editor, or into the Docker app of the NAS.")));
}

void save(ManualWindow *window, const QString &what)
{
    QString start = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (start.isEmpty() || !QDir(start).exists())
        start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString file = QFileDialog::getSaveFileName(window, say(QT_TRANSLATE_NOOP("qb::nasguide", "Save File")), QDir(start).filePath(fileName(what)));
    if (file.isEmpty())
        return;
    QSaveFile out(file);
    const QByteArray bytes = text(what).toUtf8();
    if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit())
        window->showNote(say(QT_TRANSLATE_NOOP("qb::nasguide", "Saved: %1")).arg(QDir::toNativeSeparators(file)));
    else
        window->showNote(say(QT_TRANSLATE_NOOP("qb::nasguide", "The file could not be saved: %1")).arg(out.errorString()));
}

} // namespace

QString fileName(const QString &what)
{
    if (what == QLatin1String("sketch"))
        return QStringLiteral("quillbinder-token.ino");
    if (what != QLatin1String("compose"))
        return QString();
    // (the text for the Docker app has its notes in the language of the guide)
    return language::docResource(QStringLiteral("nas-guide.md")).contains(QLatin1String("/i18n/de/")) ? QStringLiteral("compose-de.yaml") : QStringLiteral("compose.yaml");
}

QString text(const QString &what)
{
    const QString name = fileName(what);
    return name.isEmpty() ? QString() : read(QStringLiteral(":/nas/") + name);
}

ManualWindow *show(QWidget *parent)
{
    if (!s_window) {
        const QString resource = language::docResource(QStringLiteral("nas-guide.md"));
        QString md = read(resource);
        md.replace(QLatin1String("{{APP}}"), QLatin1String(QB_APP_NAME)).replace(QLatin1String("{{VERSION}}"), QLatin1String(QB_APP_VERSION));
        s_window = new ManualWindow(applyLabel(md), say(QT_TRANSLATE_NOOP("qb::nasguide", "NAS Server and Encryption Guide")), QStringLiteral("nasGuide"), QSize(980, 760), parent);
        s_window->setSearchHint(say(QT_TRANSLATE_NOOP("qb::nasguide", "Search this guide (Ctrl+F)")));
        ManualWindow *window = s_window;
        window->setLinkHandler([window](const QUrl &url) {
            if (url.scheme() == QLatin1String("qb-copy"))
                copy(window, url.path());
            else if (url.scheme() == QLatin1String("qb-save"))
                save(window, url.path());
            else
                return false;
            return true;
        });
    }
    s_window->show();
    s_window->raise();
    s_window->activateWindow();
    return s_window;
}

} // namespace qb::nasguide
