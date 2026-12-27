#pragma once
// Where the server's device key is kept: in one file in the data folder that only the server's user may read (as an SSH server keeps
// its key; the Translation Server does the same on a computer without a key store). A NAS has no key store, and a server has to start
// after a power cut without anybody there to type a passphrase. What it means for the writer is said in the manual: whoever can read the
// file can pass for this server.
#include "core/crypto/KeyStore.h"

namespace qbns {

class KeyFile : public qb::crypto::KeyStore
{
public:
    explicit KeyFile(const QString &path) : m_path(path) {}
    QString name() const override { return m_path; }
    Status write(const QString &entry, const QByteArray &secret, QString *error = nullptr) override;
    Status read(const QString &entry, QByteArray *secret, QString *error = nullptr) override;
    Status remove(const QString &entry, QString *error = nullptr) override;

    // writes `content` whole or not at all, readable by this user alone from the first byte on
    static bool writePrivate(const QString &path, const QByteArray &content, QString *error = nullptr);

private:
    QString m_path;
};

} // namespace qbns
