#include "Autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace qbts {
namespace autostart {

namespace {

// a word of the Exec line, quoted as the desktop entry specification asks (the file's own escapes for backslashes come on top)
QString quoted(const QString &word)
{
    QString out;
    for (const QChar c : word) {
        if (QStringLiteral("\"`$").contains(c))
            out += QStringLiteral("\\\\");
        else if (c == QLatin1Char('\\'))
            out += QStringLiteral("\\\\\\");
        else if (c == QLatin1Char('%'))
            out += QLatin1Char('%');
        out += c;
    }
    return QLatin1Char('"') + out + QLatin1Char('"');
}

QString program()
{
    const QString image = qEnvironmentVariable("APPIMAGE");
    return image.isEmpty() ? QCoreApplication::applicationFilePath() : image;
}

QByteArray content()
{
    return QStringLiteral("[Desktop Entry]\n"
                          "Type=Application\n"
                          "Name=Quillbinder Translation Server\n"
                          "Exec=%1 --background\n"
                          "Icon=quillbinder-translation-server\n"
                          "Terminal=false\n"
                          "X-GNOME-Autostart-enabled=true\n")
        .arg(quoted(program()))
        .toUtf8();
}

} // namespace

QString file()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/quillbinder-translation-server.desktop");
}

bool isOn() { return QFileInfo::exists(file()); }

bool set(bool on, QString *error)
{
    if (!on) {
        QFile f(file());
        if (!f.exists() || f.remove())
            return true;
        if (error)
            *error = f.errorString();
        return false;
    }
    QDir().mkpath(QFileInfo(file()).path());
    QSaveFile f(file());
    if (f.open(QIODevice::WriteOnly) && f.write(content()) > 0 && f.commit())
        return true;
    if (error)
        *error = f.errorString();
    return false;
}

void refresh()
{
    QFile f(file());
    if (f.open(QIODevice::ReadOnly) && f.readAll() != content()) {
        f.close();
        set(true);
    }
}

} // namespace autostart
} // namespace qbts
