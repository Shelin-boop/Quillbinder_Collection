#include "KeyPlace.h"
#include "SetupPage.h"

#include "core/TestSwitches.h"

#include <QFile>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QUrl>

namespace qbns {

namespace {
constexpr int kLimitMs = 30000;
constexpr qint64 kMost = 4096; // (a key file has about 80 bytes)

// a name that the shell of smbclient, a path or an address line could take for something else is refused
bool plainText(const QString &s)
{
    for (const QChar c : s)
        if (c.unicode() < 32 || c.unicode() == 127 || c == QLatin1Char('"') || c == QLatin1Char('\\') || c == QLatin1Char('*') || c == QLatin1Char('?')
            || c == QLatin1Char('<') || c == QLatin1Char('>') || c == QLatin1Char('|'))
            return false;
    return true;
}
bool isName(const QString &host)
{
    if (host.isEmpty() || host.size() > 253 || host.startsWith(QLatin1Char('-')))
        return false;
    for (const QChar c : host)
        if (!c.isLetterOrNumber() && c != QLatin1Char('.') && c != QLatin1Char('-') && c != QLatin1Char('_'))
            return false;
    return true;
}
} // namespace

KeyPlace::KeyPlace(QObject *parent) : QObject(parent)
{
    m_limit.setSingleShot(true);
    connect(&m_limit, &QTimer::timeout, this, [this] { end(Result::NotReached); });
}

KeyPlace::~KeyPlace() { stop(); }

KeyPlace::Parts KeyPlace::parse(const QString &typed)
{
    Parts p;
    QString a = typed.trimmed();
    if (a.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)) {
        const QUrl u(a, QUrl::StrictMode);
        if (!u.isValid() || !isName(u.host()) || !u.userInfo().isEmpty() || u.path().size() < 2 || u.hasFragment())
            return p;
        p.kind = Parts::Http;
        p.host = u.host();
        p.path = u.path();
        p.address = u.toString(QUrl::FullyEncoded);
        return p;
    }
#ifdef QB_TEST_SWITCHES
    if (a.startsWith(QLatin1String("test:/"))) {
        p.kind = Parts::Local;
        p.path = a.mid(5);
        p.address = a;
        return p;
    }
#endif
    if (a.startsWith(QLatin1String("smb:"), Qt::CaseInsensitive))
        a = QUrl::fromPercentEncoding(a.mid(4).toUtf8());
    a.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!a.startsWith(QLatin1String("//")) || !plainText(a))
        return p;
    const QStringList l = a.mid(2).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (l.size() < 3 || !isName(l.at(0)) || l.at(1).startsWith(QLatin1Char('-')) || l.contains(QLatin1String("..")) || l.contains(QLatin1String(".")))
        return p;
    p.kind = Parts::Smb;
    p.host = l.at(0);
    p.share = l.at(1);
    p.path = l.mid(2).join(QLatin1Char('/'));
    p.address = QStringLiteral("smb://") + l.join(QLatin1Char('/'));
    return p;
}

KeyPlace::Result KeyPlace::check(const Parts &p)
{
    if (p.kind == Parts::None)
        return Result::NoAddress;
    if (p.kind == Parts::Local)
        return Result::Read;
    const QHostAddress ip(p.host);
    const bool home = ip.isNull() ? SetupPage::allowedHost(p.host.toUtf8()) : SetupPage::allowedFrom(ip);
    return home ? Result::Read : Result::NotAtHome;
}

void KeyPlace::stop()
{
    m_running = false;
    m_limit.stop();
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        QObject::connect(m_process, &QProcess::finished, m_process, &QObject::deleteLater);
        if (m_process->state() == QProcess::NotRunning)
            m_process->deleteLater();
        m_process = nullptr;
    }
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
}

void KeyPlace::end(Result r, const QByteArray &content)
{
    if (!m_running)
        return;
    stop();
    emit done(r, content);
}

void KeyPlace::read(const LockBox::Place &place)
{
    stop();
    m_running = true;
    m_limit.start(kLimitMs);
    const Parts p = parse(place.address);
    if (const Result r = check(p); r != Result::Read) {
        QMetaObject::invokeMethod(this, [this, r] { end(r); }, Qt::QueuedConnection);
        return;
    }
    if (p.kind == Parts::Local) {
        QFile f(p.path);
        const bool ok = f.open(QIODevice::ReadOnly);
        const QByteArray content = ok ? f.read(kMost + 1) : QByteArray();
        QMetaObject::invokeMethod(this, [this, ok, content] { end(ok ? Result::Read : Result::NoFile, content); }, Qt::QueuedConnection);
    } else if (p.kind == Parts::Http) {
        readHttp(p, place);
    } else {
        readSmb(p, place);
    }
}

void KeyPlace::readHttp(const Parts &p, const LockBox::Place &place)
{
    if (!m_net) {
        m_net = new QNetworkAccessManager(this);
        m_net->setProxy(QNetworkProxy::NoProxy);
        m_net->setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy); // (it could lead out of the home network)
        m_net->setAutoDeleteReplies(false);
    }
    QNetworkRequest q{QUrl(p.address)};
    q.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    q.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    q.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    q.setRawHeader("User-Agent", "Quillbinder-Server");
    if (!place.user.isEmpty())
        q.setRawHeader("Authorization", "Basic " + (place.user + QLatin1Char(':') + place.password).toUtf8().toBase64());
    m_reply = m_net->get(q);
    QNetworkReply *r = m_reply;
    connect(r, &QNetworkReply::readyRead, this, [this, r] {
        if (r->bytesAvailable() > kMost)
            end(Result::NoFile);
    });
    connect(r, &QNetworkReply::finished, this, [this, r] {
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 200 && r->error() == QNetworkReply::NoError)
            end(Result::Read, r->readAll());
        else
            end(status == 401 || status == 403 ? Result::NotLetIn : status ? Result::NoFile : Result::NotReached);
    });
}

void KeyPlace::readSmb(const Parts &p, const LockBox::Place &place)
{
    m_process = new QProcess(this);
    QProcess *q = m_process;
    QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
    e.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    QStringList a{QStringLiteral("//") + p.host + QLatin1Char('/') + p.share, QStringLiteral("--configfile=/dev/null"), QStringLiteral("--option=client min protocol=SMB2"),
                  QStringLiteral("--option=state directory=/tmp"), QStringLiteral("--option=lock directory=/tmp"), QStringLiteral("--option=cache directory=/tmp"),
                  QStringLiteral("--option=private dir=/tmp"), QStringLiteral("--stderr"), QStringLiteral("--timeout=15"),
                  QStringLiteral("-c"), QStringLiteral("get \"%1\" -").arg(p.path)};
    if (place.user.isEmpty()) {
        a << QStringLiteral("--no-pass");
    } else {
        // (the password goes along in the environment, which only this user's processes can read; a command line everybody can)
        a << QStringLiteral("--user") << place.user;
        e.insert(QStringLiteral("PASSWD"), place.password);
    }
    if (QB_TEST_ENV_SET("QB_TEST_NAS_SMB_PORT"))
        a << QStringLiteral("--port") << QB_TEST_ENV("QB_TEST_NAS_SMB_PORT");
    q->setProcessEnvironment(e);
    q->setStandardInputFile(QProcess::nullDevice());
    connect(q, &QProcess::readyReadStandardOutput, this, [this, q] {
        if (q->bytesAvailable() > kMost)
            end(Result::NoFile);
    });
    connect(q, &QProcess::errorOccurred, this, [this](QProcess::ProcessError er) {
        if (er == QProcess::FailedToStart)
            end(Result::Failed);
    });
    connect(q, &QProcess::finished, this, [this, q](int code, QProcess::ExitStatus) {
        const QByteArray out = q->readAllStandardOutput(), said = out + q->readAllStandardError();
        const auto has = [&](const char *t) { return said.contains(t); };
        if (code == 0 && !out.isEmpty() && !has("NT_STATUS_"))
            end(Result::Read, out);
        else if (has("NT_STATUS_LOGON_FAILURE") || has("NT_STATUS_ACCESS_DENIED") || has("NT_STATUS_ACCOUNT_") || has("NT_STATUS_WRONG_PASSWORD") || has("NT_STATUS_PASSWORD_"))
            end(Result::NotLetIn);
        else if (has("NT_STATUS_OBJECT_") || has("NT_STATUS_BAD_NETWORK_NAME") || has("NT_STATUS_NO_SUCH_FILE") || has("NT_STATUS_FILE_IS_A_DIRECTORY") || (code == 0 && out.isEmpty()))
            end(Result::NoFile);
        else if (has("NT_STATUS_"))
            end(Result::NotReached);
        else
            end(Result::Failed);
    });
    q->start(QStringLiteral("smbclient"), a);
}

} // namespace qbns
