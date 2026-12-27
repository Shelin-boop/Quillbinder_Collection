#include "PagePassword.h"

#include "KeyFile.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPasswordDigestor>
#include <QRandomGenerator>

namespace qbns {

namespace {
constexpr int kRounds = 100000;
QByteArray randomBytes(int n)
{
    QByteArray b(n, Qt::Uninitialized);
    for (char &c : b)
        c = char(QRandomGenerator::system()->bounded(256));
    return b;
}
QByteArray hashOf(const QString &password, const QByteArray &salt)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password.normalized(QString::NormalizationForm_C).toUtf8(), salt, kRounds, 32);
}
} // namespace

bool sameBytes(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char d = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        d |= static_cast<unsigned char>(a.at(i) ^ b.at(i));
    return d == 0;
}

QByteArray randomToken() { return randomBytes(32).toHex(); }

QString PagePassword::make()
{
    static const char letters[] = "abcdefghjkmnpqrstuvwxyz23456789"; // (no i, l, o, 0, 1)
    QString p;
    for (int i = 0; i < 16; ++i) {
        if (i && i % 4 == 0)
            p += QLatin1Char('-');
        p += QLatin1Char(letters[QRandomGenerator::system()->bounded(int(sizeof letters) - 1)]);
    }
    return p;
}

void PagePassword::take(const QString &password)
{
    m_salt = randomBytes(16);
    m_hash = hashOf(password, m_salt);
}

bool PagePassword::save(bool used, QString *error) const
{
    return KeyFile::writePrivate(m_file, QJsonDocument(QJsonObject{{QStringLiteral("v"), 1},
                                                                   {QStringLiteral("salt"), QString::fromLatin1(m_salt.toHex())},
                                                                   {QStringLiteral("hash"), QString::fromLatin1(m_hash.toHex())},
                                                                   {QStringLiteral("used"), used}})
                                             .toJson(), error);
}

QString PagePassword::prepare(const QString &fromSettings, bool *tooShort, QString *error)
{
    if (tooShort)
        *tooShort = !fromSettings.isEmpty() && fromSettings.size() < kMinLength;
    if (fromSettings.size() >= kMinLength) {
        m_made = false;
        take(fromSettings);
        return QString();
    }
    m_made = true;
    QFile f(m_file);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        m_salt = QByteArray::fromHex(o.value(QStringLiteral("salt")).toString().toLatin1());
        m_hash = QByteArray::fromHex(o.value(QStringLiteral("hash")).toString().toLatin1());
        m_used = o.value(QStringLiteral("used")).toBool() && m_salt.size() == 16 && m_hash.size() == 32;
        if (m_used)
            return QString();
    }
    const QString password = make();
    take(password);
    save(false, error); // (when it cannot be written it is good until the next start, which makes another)
    return password;
}

bool PagePassword::check(const QString &given) const
{
    return m_hash.size() == 32 && given.size() <= 200 && sameBytes(hashOf(given, m_salt), m_hash);
}

void PagePassword::used()
{
    if (!m_made || m_used)
        return;
    m_used = save(true, nullptr);
}

qint64 LoginLimit::waitMs(const QHostAddress &from, qint64 now)
{
    auto old = [now](qint64 t) { return now - t > kSpanMs; };
    m_all.removeIf(old);
    for (auto it = m_wrong.begin(); it != m_wrong.end();) {
        it->removeIf(old);
        it = it->isEmpty() ? m_wrong.erase(it) : std::next(it);
    }
    qint64 wait = 0;
    const QList<qint64> own = m_wrong.value(from.toString());
    if (own.size() >= kPerAddress)
        wait = own.last() + kWaitMs - now;
    if (m_all.size() >= kInAll)
        wait = qMax(wait, m_all.last() + kWaitMs - now);
    return qMax<qint64>(0, wait);
}

void LoginLimit::wrong(const QHostAddress &from, qint64 now)
{
    m_wrong[from.toString()].append(now);
    m_all.append(now);
}

} // namespace qbns
