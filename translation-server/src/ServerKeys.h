#pragma once
// Where the server's key is kept: in the system's key store. A computer without one (a plain window manager) gets a file in the server's
// folder that only this user may read, as an SSH server keeps its key: a server must be able to start without a question. So does one
// whose key store is there and fails at the first key (a keyring that was never set up). Which of the two it is does not change by
// itself: a server whose key is in the file goes on with the file, and one that has a key in the store (device.json is written after
// it) never gets another key because the store does not answer, as every device would have to be paired again.
#include "core/crypto/KeyStore.h"

namespace qbts {

class ServerKeys : public qb::crypto::KeyStore
{
public:
    ServerKeys(const QString &dir, qb::crypto::KeyStore &system) : m_file(dir + QStringLiteral("/server.key")),
        m_identity(dir + QStringLiteral("/device.json")), m_system(system) {}
    QString name() const override { return m_system.name(); }
    Status write(const QString &entry, const QByteArray &secret, QString *error = nullptr) override;
    Status read(const QString &entry, QByteArray *secret, QString *error = nullptr) override;
    Status remove(const QString &entry, QString *error = nullptr) override;

private:
    bool goesToFile(Status s) const;
    QString m_file, m_identity;
    qb::crypto::KeyStore &m_system;
};

} // namespace qbts
