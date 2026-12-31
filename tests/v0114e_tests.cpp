// 0.114.0: an encrypted file of one certain size was called damaged (core/crypto/OpenPgp.cpp, "the ways to pack";
// tools/crypto-patches/rnp-0.18.1-end-of-message.patch). What lies inside the encrypted packet ended exactly with a block of 32768 bytes, and the
// library never came to the integrity check behind it: one size in 32768, in every version since 0.99.0, packed or not.
//
//   old      messages of that size, as earlier versions made them, are read (in memory, from a file, for a backup's check), and a damaged one is not
//   new      no message of such a size is made any more, whichever way it is made
//   around   every size around the first blocks, both ways, and every short one
// GnuPG reads all of them, too (where it is installed).
//
//   ./qb_v0114e_tests /tmp/shots       (no window: the folder is not used)
// Exit code = number of failed checks.
#include "core/crypto/OpenPgp.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>

using namespace qb;
using namespace qb::crypto;

#define QS(x) QStringLiteral(x)

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

static QByteArray bytes(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static bool put(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

// how many bytes lie inside the encrypted packet, without its version, its prefix and its integrity check: read here from the finished message,
// not asked of the program. -1: not a message as Quillbinder writes them
static qint64 insideOf(const QByteArray &m)
{
    const auto at = [&m](qsizetype i) { return i < m.size() ? qint64(static_cast<unsigned char>(m.at(i))) : qint64(0); };
    qsizetype p = 0;
    while (p < m.size()) {
        const int b = int(at(p++));
        if ((b & 0xc0) != 0xc0)
            return -1;
        qint64 all = 0;
        for (bool more = true; more;) {
            const qint64 o = at(p);
            qint64 n;
            more = o >= 224 && o < 255;
            if (o < 192)
                n = o, p += 1;
            else if (o < 224)
                n = ((o - 192) << 8) + at(p + 1) + 192, p += 2;
            else if (o == 255)
                n = at(p + 1) << 24 | at(p + 2) << 16 | at(p + 3) << 8 | at(p + 4), p += 5;
            else
                n = qint64(1) << (o & 31), p += 1;
            all += n;
            p += n;
        }
        if ((b & 0x3f) == 18)
            return p == m.size() ? all - 41 : -1;
    }
    return -1;
}

static bool ends(const QByteArray &message) // exactly with a block: what 0.99.0 to 0.113 call damaged
{
    const qint64 n = insideOf(message);
    return n > 0 && n % 32768 == 0;
}

struct Text {
    const char *name;
    QByteArray all;
    bool packs;
};

static QList<Text> texts()
{
    QByteArray noise(200000, Qt::Uninitialized), letters;
    QRandomGenerator g(114);
    g.fillRange(reinterpret_cast<quint32 *>(noise.data()), noise.size() / 4);
    while (letters.size() < 200000)
        letters += QByteArray::number(g.generate(), 16);
    return {{"a picture", noise, false}, {"a text", letters, true}};
}

// a device that is read only forwards, or from its beginning again (a large file that Live Sync encrypts for other keys)
class Forwards : public QIODevice
{
public:
    explicit Forwards(const QByteArray &b) : m_b(b) { open(QIODevice::ReadOnly | QIODevice::Unbuffered); }
    bool isSequential() const override { return true; }
    bool reset() override
    {
        m_at = 0;
        ++again;
        return true;
    }
    int again = 0;

protected:
    qint64 readData(char *data, qint64 n) override
    {
        n = qMin<qint64>(n, m_b.size() - m_at);
        std::copy_n(m_b.constData() + m_at, n, data);
        m_at += n;
        return n;
    }
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    const QByteArray m_b;
    qint64 m_at = 0;
};

static KeyRing *ring;
static QString key, tmp;

static QByteArray made(const QByteArray &plain, bool asBefore, bool armored = false)
{
    writeAnySizeForTests(asBefore);
    Error e = Error::None;
    const QByteArray m = ring->encrypt(plain, {key}, &e, armored);
    writeAnySizeForTests(false);
    return e == Error::None ? m : QByteArray();
}

static bool reads(const QByteArray &message, const QByteArray &plain)
{
    Error e = Error::None;
    return ring->decrypt(message, &e) == plain && e == Error::None;
}

// the lengths of a text whose message ended exactly with the first, second, ... block, as earlier versions wrote it
static QList<qsizetype> edges(const Text &t, int blocks)
{
    QList<qsizetype> found;
    for (int k = 1; k <= blocks; ++k) {
        const qint64 aim = qint64(32768) * k;
        qsizetype lo = 1, hi = t.all.size();
        while (lo < hi) { // (longer texts make longer messages, but for a few bytes)
            const qsizetype mid = (lo + hi) / 2;
            if (insideOf(made(t.all.left(mid), true)) < aim)
                lo = mid + 1;
            else
                hi = mid;
        }
        for (qsizetype n = qMax<qsizetype>(1, lo - 40); n < qMin(lo + 40, t.all.size()); ++n)
            if (insideOf(made(t.all.left(n), true)) == aim) {
                found << n;
                break;
            }
    }
    return found;
}

// --- GnuPG, where it is ---
struct Gpg {
    QString program = QStandardPaths::findExecutable(QS("gpg"));
    QTemporaryDir home{QDir::tempPath() + QS("/qbgpg-XXXXXX")}; // (Windows has no /tmp)
    int run(const QString &file, const QStringList &args, QByteArray *out = nullptr) const
    {
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QS("GNUPGHOME"), QDir::toNativeSeparators(home.path()));
        env.insert(QS("LC_ALL"), QS("C"));
        p.setProcessEnvironment(env);
        p.start(file, args);
        p.closeWriteChannel();
        if (!p.waitForFinished(60000) || p.exitStatus() != QProcess::NormalExit)
            return -1;
        if (out)
            *out = p.readAllStandardOutput();
        return p.exitCode();
    }
    int operator()(const QStringList &args, QByteArray *out = nullptr) const
    {
        return run(program, QStringList{QS("--batch"), QS("--no-tty"), QS("--yes"), QS("--pinentry-mode"), QS("loopback"), QS("--passphrase"), QS("one two three")} + args, out);
    }
    bool take(const QByteArray &secret)
    {
        QFile::setPermissions(home.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        return put(tmp + QS("/key.asc"), secret) && (*this)({QS("--import"), tmp + QS("/key.asc")}) == 0;
    }
    bool reads(const QByteArray &message, const QByteArray &plain) const
    {
        QByteArray out;
        return put(tmp + QS("/for-gpg"), message) && (*this)({QS("--decrypt"), tmp + QS("/for-gpg")}, &out) == 0 && out == plain;
    }
    ~Gpg()
    {
        const QString conf = QStandardPaths::findExecutable(QS("gpgconf"));
        if (!program.isEmpty() && !conf.isEmpty())
            run(conf, {QS("--kill"), QS("all")});
    }
};

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_TEST_KEYSTORE", "memory");
    QCoreApplication app(argc, argv);
    tmp = home.path();
    check(available(), QS("this build has the encryption (tools/get-crypto.sh before configure)"));
    if (!available()) {
        std::printf("%d failure(s)\n", failures);
        return failures;
    }
    KeyRing r;
    ring = &r;
    Error e = Error::None;
    key = r.createKey(QS("Sizes"), QByteArrayLiteral("one two three"), &e);
    check(!key.isEmpty() && r.unlock(key, QByteArrayLiteral("one two three")) == Error::None, QS("(a key)"), errorText(e));
    Gpg gpg;
    const bool withGpg = !gpg.program.isEmpty() && gpg.take(r.exportSecretKey(key));
    if (!withGpg)
        std::printf("SKIP  GnuPG reads them, too (not installed here)\n");

    for (const Text &t : texts()) {
        const QString what = QLatin1String(t.name);
        const QList<qsizetype> at = edges(t, 3);
        QStringList l;
        for (qsizetype n : at)
            l << QString::number(n);
        check(at.size() == 3, QS("%1: the sizes that ended exactly with a block of 32768 bytes are found").arg(what), l.join(QLatin1Char(' ')));
        std::printf("      %s\n", qPrintable(l.join(QLatin1Char(' '))));
        for (qsizetype n : at) {
            const QByteArray plain = t.all.left(n), old = made(plain, true), now = made(plain, false);
            const QString size = QS("%1 of %2 bytes").arg(what).arg(n);
            // as 0.99.0 to 0.113 made it
            check(ends(old) && reads(old, plain), QS("%1 is read as earlier versions have written it").arg(size), errorText(e));
            const QString f = tmp + QS("/old.gpg"), back = tmp + QS("/back");
            QFile::remove(back);
            check(put(f, old) && isWholeMessage(f) && r.decryptFile(f, back) == Error::None && bytes(back) == plain, QS("... from file to file"));
            check(r.decryptFileSha256(f, &e) == QCryptographicHash::hash(plain, QCryptographicHash::Sha256) && e == Error::None, QS("... and when a backup is compared"), errorText(e));
            // its integrity check is made: one changed bit in the last 41 bytes (behind the last length), or one byte less, and it is not opened
            int opened = 0;
            for (int k = 1; k <= 41; ++k) {
                QByteArray hurt = old;
                hurt[hurt.size() - k] = char(hurt[hurt.size() - k] ^ 1);
                opened += !r.decrypt(hurt, &e).isEmpty() || e == Error::None;
                opened += !r.decrypt(old.chopped(k), &e).isEmpty() || e == Error::None;
            }
            for (int k = 1; k < 20; ++k) {
                QByteArray hurt = old;
                const qsizetype pos = 300 + (old.size() - 700) / 20 * k;
                hurt[pos] = char(hurt[pos] ^ 1);
                opened += !r.decrypt(hurt, &e).isEmpty() || e == Error::None;
            }
            check(opened == 0, QS("... and with one changed bit, or cut off, it is not opened"), QString::number(opened));
            // as it is made now
            check(!now.isEmpty() && !ends(now) && reads(now, plain), QS("%1 gets another size now, one that every version reads").arg(size), QString::number(insideOf(now)));
            check(now.size() < old.size() + 200, QS("... and takes no more room"), QS("%1 %2").arg(old.size()).arg(now.size()));
            const QByteArray armored = made(plain, false, true);
            check(armored.startsWith("-----BEGIN PGP MESSAGE-----") && armored.trimmed().endsWith("-----END PGP MESSAGE-----") && reads(armored, plain), QS("... as letters for a mail, too"));
            const QString from = tmp + QS("/plain"), to = tmp + QS("/new.gpg");
            put(from, plain);
            check(r.encryptFile(from, to, {key}) == Error::None && !ends(bytes(to)) && reads(bytes(to), plain), QS("... from file to file"), QString::number(insideOf(bytes(to))));
            QBuffer in;
            in.setData("before" + plain);
            in.open(QIODevice::ReadOnly);
            in.seek(6);
            check(r.encryptFrom(in, to, {key}) == Error::None && !ends(bytes(to)) && reads(bytes(to), plain), QS("... from where a device stands"), QString::number(insideOf(bytes(to))));
            if (!t.packs) { // (what is read only forwards is not packed)
                Forwards once(plain);
                check(r.encryptFrom(once, to, {key}) == Error::None && once.again == 1 && !ends(bytes(to)) && reads(bytes(to), plain), QS("... and from one that is read only forwards"), QString::number(once.again));
            }
            if (withGpg)
                check(gpg.reads(old, plain) && gpg.reads(now, plain) && gpg.reads(armored, plain) && gpg.reads(bytes(to), plain), QS("GnuPG reads all of them"));
        }
        // every size around
        int wrong = 0, wrongOld = 0, still = 0, tried = 0;
        for (qsizetype n : at)
            for (qsizetype i = n - 60; i < n + 60; ++i, ++tried) {
                const QByteArray plain = t.all.left(i), old = made(plain, true), now = made(plain, false);
                wrongOld += !reads(old, plain);
                wrong += !reads(now, plain);
                still += ends(now);
            }
        check(tried == 360 && wrongOld == 0 && wrong == 0 && still == 0, QS("%1: every size around them is read, and none is made that ends with a block").arg(what), QS("%1 %2 %3").arg(wrongOld).arg(wrong).arg(still));
        wrong = 0;
        for (qsizetype i = 0; i < 600; ++i)
            wrong += !reads(made(t.all.left(i), false), t.all.left(i));
        check(wrong == 0, QS("%1: every short one, too").arg(what), QString::number(wrong));
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
