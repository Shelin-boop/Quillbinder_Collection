#pragma once
// A file for the work in between that nobody can read but the program that writes it (0.112.0). What an encrypted project needs outside
// its folder for a while (a transfer of Live Sync that is not whole yet, the ZIP file that an encrypted backup is made of) used to lie on
// the drive as plain text for that time: in the memory of the computer where the system has a folder for that, on the disk elsewhere (a
// server on a NAS has no such folder). A veiled file is encrypted with a key of its own that exists in this program's memory alone; when
// the program ends, however it ends, what is left of the file is worth nothing.
//
// The key protects the content, not its integrity (a changed file reads as nonsense): whatever is made of such a file is checked by its
// own means, a transfer by its hash and a backup by being read again.
#include <QByteArray>
#include <QFile>
#include <QIODevice>
#include <QList>
#include <QPair>
#include <QString>
#include <memory>

namespace qb {
namespace veil {

struct Key;

class File : public QIODevice
{
    Q_OBJECT
public:
    explicit File(const QString &path);
    ~File() override;

    QString fileName() const { return m_file.fileName(); }
    // WriteOnly | Truncate (or a path without a key yet): a new file with a new key. ReadOnly, Append, ReadWrite: the file that this
    // program wrote; false when it did not (its key is not there any more).
    bool open(OpenMode mode) override;
    void close() override;
    bool isSequential() const override { return false; }
    qint64 size() const override { return m_file.size(); }
    bool seek(qint64 pos) override;
    bool atEnd() const override { return m_at >= size(); }
    bool flush() { return m_file.flush(); }

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    // (bytes that were written already are not written a second time with the same key: the new ones stay in memory and are read from
    // there. It is meant for a few short ones, as a ZIP file patches its headers.)
    qint64 writeData(const char *data, qint64 maxSize) override;

private:
    QFile m_file;
    std::shared_ptr<Key> m_key;
    qint64 m_at = 0;
};

// the bytes of a file that this program wrote (0 when there is none, or its key is gone)
qint64 sizeOf(const QString &path);
// the file and its key go
bool remove(const QString &path);

} // namespace veil
} // namespace qb
