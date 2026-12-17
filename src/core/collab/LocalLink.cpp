#include "core/collab/LocalLink.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <vector>
#endif

#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace qb {
namespace collab {

using net::Frame;
using net::Link;

// LIVESYNC-3: whether the other end of a connected local socket runs as the same user (SO_PEERCRED); true where the
// system cannot tell (the socket itself is owner-only there)
static bool peerIsSelf(QLocalSocket *s)
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const qintptr fd = s->socketDescriptor();
    if (fd < 0)
        return true;
    struct ucred cr;
    socklen_t len = sizeof(cr);
    if (::getsockopt(static_cast<int>(fd), SOL_SOCKET, SO_PEERCRED, &cr, &len) != 0)
        return false;
    return cr.uid == ::geteuid();
#elif defined(Q_OS_WIN)
    // Windows 0.100.0 (audit WINwincode-3): named pipes are one namespace for every user of the computer, and another account
    // could create this pipe first: the process at the other end must run as this process's user (its token's SID)
    const HANDLE pipe = reinterpret_cast<HANDLE>(s->socketDescriptor());
    if (!pipe || pipe == INVALID_HANDLE_VALUE)
        return false;
    ULONG pid = 0;
    if (!::GetNamedPipeServerProcessId(pipe, &pid))
        return false;
    if (pid == ::GetCurrentProcessId() && !::GetNamedPipeClientProcessId(pipe, &pid))   // this end is the server
        return false;
    auto userSid = [](HANDLE process, std::vector<char> *buf) {
        HANDLE token = nullptr;
        if (!::OpenProcessToken(process, TOKEN_QUERY, &token))
            return false;
        DWORD need = 0;
        ::GetTokenInformation(token, TokenUser, nullptr, 0, &need);
        buf->resize(need ? need : 1);
        const bool ok = need && ::GetTokenInformation(token, TokenUser, buf->data(), need, &need);
        ::CloseHandle(token);
        return ok;
    };
    std::vector<char> own, other;
    if (!userSid(::GetCurrentProcess(), &own))
        return false;
    const HANDLE proc = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc)
        return false;
    const bool got = userSid(proc, &other);
    ::CloseHandle(proc);
    return got && ::EqualSid(reinterpret_cast<TOKEN_USER *>(own.data())->User.Sid,
                             reinterpret_cast<TOKEN_USER *>(other.data())->User.Sid);
#else
    Q_UNUSED(s);
    return true;
#endif
}

#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
// a folder of the user's own for the socket: made 0700, refused when it is a link or belongs to someone else
static bool privateSocketDir(const QString &dir, bool make)
{
    if (dir.isEmpty())
        return false;
    if (make) {
        QDir().mkpath(dir);
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    struct stat st;
    if (::lstat(QFile::encodeName(dir).constData(), &st) != 0)
        return false;
    return S_ISDIR(st.st_mode) && st.st_uid == ::geteuid() && (st.st_mode & 077) == 0;
}
#endif

LocalLink::LocalLink(QLocalSocket *socket, QObject *parent) : Link(parent), m_sock(socket)
{
    socket->setParent(this);
    connect(socket, &QLocalSocket::readyRead, this, &LocalLink::onReadyRead);
    connect(socket, &QLocalSocket::disconnected, this, &LocalLink::onGone);
    connect(socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError e) {
        if (m_state == State::Connecting || e == QLocalSocket::PeerClosedError)
            onGone();
    });
    connect(socket, &QLocalSocket::connected, this, [this, socket] {
        if (!peerIsSelf(socket)) { // LIVESYNC-3: a service of another user is not ours
            close(QStringLiteral("WRONG_PEER"));
            return;
        }
        setState(State::Ready);
    });
    if (socket->state() == QLocalSocket::ConnectedState)
        m_state = peerIsSelf(socket) ? State::Ready : State::Closed;
}

LocalLink::~LocalLink() = default;

LocalLink *LocalLink::connectTo(const QString &name, QObject *parent)
{
    auto *s = new QLocalSocket;
    auto *l = new LocalLink(s, parent);
    s->connectToServer(name);
    return l;
}

QString LocalLink::serverName(const QString &dataDir)
{
    const QByteArray h = QCryptographicHash::hash(dataDir.toUtf8(), QCryptographicHash::Sha256).toHex().left(20);
    const QString name = QStringLiteral("qb-ls-") + QString::fromLatin1(h);
#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
    // AU-24: the socket is in the user's own runtime folder (XDG_RUNTIME_DIR, owner only), never in the shared temporary folder
    // where another user could find it, take its name or wait in front of it. (A path must fit into a socket address.)
    const QString run = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!run.isEmpty() && QFileInfo(run).isDir()) {
        const QString path = QDir(run).filePath(name);
        if (path.toUtf8().size() < 100 && privateSocketDir(run, false))
            return path;
    }
    // LIVESYNC-3: without a usable runtime folder (no logind, su, a folder that someone else made first) the socket
    // still never goes to the shared temporary folder: it goes to a private folder of the user's own
    const QStringList own = {QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/qb-ls"),
                             QDir::homePath() + QStringLiteral("/.qb-ls")};
    for (const QString &d : own) {
        const QString path = QDir(d).filePath(name);
        if (path.toUtf8().size() < 100 && privateSocketDir(d, true))
            return path;
    }
#endif
    return name;
}

QString LocalLink::legacyServerName(const QString &dataDir)
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
    const QByteArray h = QCryptographicHash::hash(dataDir.toUtf8(), QCryptographicHash::Sha256).toHex().left(20);
    const QString path = QDir::temp().filePath(QStringLiteral("qb-ls-") + QString::fromLatin1(h));
    return path == serverName(dataDir) ? QString() : path;
#else
    Q_UNUSED(dataDir);
    return QString();
#endif
}

net::PeerInfo LocalLink::peer() const
{
    net::PeerInfo p;
    p.deviceId = QStringLiteral("local");
    p.address = QStringLiteral("local");
    p.trust = net::PeerInfo::Trust::Paired;
    return p;
}

void LocalLink::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    emit stateChanged(s);
}

bool LocalLink::send(const Frame &frame)
{
    if (m_state != State::Ready || !m_sock)
        return false;
    const QByteArray bytes = net::encodeFrame(frame);
    if (bytes.isEmpty())
        return false;
    m_sock->write(bytes);
    return true;
}

void LocalLink::onReadyRead()
{
    if (!m_sock)
        return;
    const QList<Frame> frames = m_reader.feed(m_sock->readAll());
    if (m_reader.error() != net::FrameError::None) {
        close(net::frameErrorCode(m_reader.error()));
        return;
    }
    QPointer<LocalLink> self(this);
    for (const Frame &f : frames) {
        if (!self || m_state != State::Ready)
            return;
        emit frameReceived(f);
    }
}

void LocalLink::onGone()
{
    if (m_state == State::Closed)
        return;
    setState(State::Closed);
    emit closed(code);
}

void LocalLink::close(const QString &c)
{
    if (m_state == State::Closed)
        return;
    code = c;
    if (m_sock) {
        m_sock->flush();
        m_sock->disconnectFromServer();
        if (m_sock->state() != QLocalSocket::UnconnectedState)
            m_sock->abort();
    }
    onGone();
}

// ---------------------------------------------------------------- server

LocalServer::LocalServer(QObject *parent) : QObject(parent)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *s = m_server.nextPendingConnection()) {
            if (!peerIsSelf(s)) { // LIVESYNC-3
                s->abort();
                s->deleteLater();
                continue;
            }
            emit newLink(new LocalLink(s, this));
        }
    });
}

bool LocalServer::isServed(const QString &name, int timeoutMs)
{
    QLocalSocket s;
    s.connectToServer(name);
    const bool ok = s.waitForConnected(timeoutMs) && peerIsSelf(&s);
    s.abort();
    return ok;
}

bool LocalServer::listen(const QString &name, QString *error)
{
    if (m_server.isListening())
        return true;
    if (isServed(name)) {
        if (error)
            *error = QStringLiteral("another service already answers on this socket");
        return false;
    }
    QLocalServer::removeServer(name); // the socket of a service that crashed
    if (!m_server.listen(name)) {
        if (error)
            *error = m_server.errorString();
        return false;
    }
#ifdef Q_OS_UNIX
    // only its owner may open the socket (UserAccessOption does it already; this makes sure of it for a name given as a path)
    QFile::setPermissions(m_server.fullServerName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    return true;
}

void LocalServer::close() { m_server.close(); }

} // namespace collab
} // namespace qb
