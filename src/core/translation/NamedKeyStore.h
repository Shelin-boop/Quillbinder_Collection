#pragma once
// 0.110.0: DeviceIdentity keeps its key in the key store under one name (Live Sync's). The translation server and the devices that use
// it have keys of their own, apart from Live Sync's: this store hands everything on under another name.
#include "core/crypto/KeyStore.h"

namespace qb {
namespace translation {

class NamedKeyStore : public crypto::KeyStore
{
public:
    NamedKeyStore(crypto::KeyStore &store, const QString &entry) : m_store(store), m_entry(entry) {}
    QString name() const override { return m_store.name(); }
    Status write(const QString &, const QByteArray &secret, QString *error = nullptr) override { return m_store.write(m_entry, secret, error); }
    Status read(const QString &, QByteArray *secret, QString *error = nullptr) override { return m_store.read(m_entry, secret, error); }
    Status remove(const QString &, QString *error = nullptr) override { return m_store.remove(m_entry, error); }

private:
    crypto::KeyStore &m_store;
    QString m_entry;
};

} // namespace translation
} // namespace qb
