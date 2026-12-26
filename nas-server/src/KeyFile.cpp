#include "KeyFile.h"

#include <QFile>
#include <QSaveFile>

namespace qbns {

bool KeyFile::writePrivate(const QString &path, const QByteArray &content, QString *error)
{
    QSaveFile f(path);
    f.setDirectWriteFallback(false);
    // (the rights first, then the content: it is never in a file that others may read)
    if (f.open(QIODevice::WriteOnly) && f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) && f.write(content) == content.size()
        && f.commit())
        return true;
    if (error)
        *error = path + QStringLiteral(": ") + f.errorString();
    return false;
}

KeyFile::Status KeyFile::write(const QString &, const QByteArray &secret, QString *error)
{
    return writePrivate(m_path, secret, error) ? Status::Ok : Status::Failed;
}

KeyFile::Status KeyFile::read(const QString &, QByteArray *secret, QString *error)
{
    QFile f(m_path);
    if (!f.exists())
        return Status::NotFound;
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = m_path + QStringLiteral(": ") + f.errorString();
        return Status::Failed;
    }
    // (rights that a copy of the folder widened are closed again)
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    *secret = f.readAll();
    return Status::Ok;
}

KeyFile::Status KeyFile::remove(const QString &, QString *)
{
    return !QFile::exists(m_path) || QFile::remove(m_path) ? Status::Ok : Status::Failed;
}

} // namespace qbns
