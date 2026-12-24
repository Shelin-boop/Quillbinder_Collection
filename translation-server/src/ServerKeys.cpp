#include "ServerKeys.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace qbts {

bool ServerKeys::goesToFile(Status s) const
{
    return s == Status::NoBackend || (s == Status::Failed && !QFileInfo::exists(m_identity));
}

ServerKeys::Status ServerKeys::write(const QString &entry, const QByteArray &secret, QString *error)
{
    if (!QFileInfo::exists(m_file)) {
        const Status s = m_system.write(entry, secret, error);
        if (!goesToFile(s))
            return s;
    }
    QSaveFile f(m_file);
    f.setDirectWriteFallback(false);
    // (the rights first, then the key: it is never in a file that others may read)
    if (!f.open(QIODevice::WriteOnly) || !f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) || f.write(secret) != secret.size()
        || !f.commit()) {
        if (error)
            *error = f.errorString();
        return Status::Failed;
    }
    if (error)
        error->clear();
    return Status::Ok;
}

ServerKeys::Status ServerKeys::read(const QString &entry, QByteArray *secret, QString *error)
{
    QFile f(m_file);
    if (!f.exists()) {
        const Status s = m_system.read(entry, secret, error);
        return goesToFile(s) ? Status::NotFound : s;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return Status::Failed;
    }
    *secret = f.readAll();
    return Status::Ok;
}

ServerKeys::Status ServerKeys::remove(const QString &entry, QString *error)
{
    if (!QFileInfo::exists(m_file))
        return m_system.remove(entry, error);
    return QFile::remove(m_file) ? Status::Ok : Status::Failed;
}

} // namespace qbts
