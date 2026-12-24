#pragma once
// Where the server's key is kept: in the system's key store. A computer without one (a plain window manager) gets a file in the server's
// folder that only this user may read, as an SSH server keeps its key: a server must be able to start without a question. Which of the
// two it is does not change by itself: a server whose key is in the file goes on with the file.
#include "core/crypto/KeyStore.h"

namespace qbts {

class ServerKeys : public qb::crypto::KeyStore
{
public:
    ServerKeys(const QString &dir, qb::crypto::KeyStore &system) : m_file(dir + QStringLiteral("/server.key")), m_system(system) {}
    QString name() const override { return m_system.name(); }
    Status write(const QString &entry, const QByteArray &secret, QString *error = nullptr) override;
    Status read(const QString &entry, QByteArray *secret, QString *error = nullptr) override;
    Status remove(const QString &entry, QString *error = nullptr) override;

private:
    QString m_file;
    qb::crypto::KeyStore &m_system;
};

} // namespace qbts
