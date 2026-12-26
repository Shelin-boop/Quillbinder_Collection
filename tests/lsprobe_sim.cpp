// The small world of the random test of Live Sync: see lsprobe_sim.h.
#undef _FORTIFY_SOURCE // (its inline versions of the functions defined below would be in the way)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "lsprobe_sim.h"

#include <QEvent>
#include <QFile>
#include <QTimer>
#include <QTimerEvent>

#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <dirent.h>
#include <fcntl.h>
#include <linux/tcp.h>
#include <map>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/personality.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

// Qt's table of hooks (exported by QtCore for tools like GammaRay; qhooks_p.h names the places): 3 = an object was made, 4 = one goes
QT_BEGIN_NAMESPACE
extern Q_CORE_EXPORT quintptr qtHookData[];
QT_END_NAMESPACE

namespace {

std::atomic<bool> g_on{false};
std::atomic<qint64> g_ns{0};   // simulated nanoseconds since begin()
qint64 g_monoBase = 0, g_wallBase = 0; // the real clocks at begin()
pthread_t g_main;
std::atomic<quint64> g_random{1};

thread_local int t_life = -1;  // whose work this is (-1: the test's own)
thread_local int t_free = 0;   // the test's own work on the files

struct Life {
    int device;
    std::atomic<bool> dead{false};
    explicit Life(int d) : device(d) {}
};
std::deque<Life> g_lives;      // (never moved: read without a lock)
int g_lifeOf[sim::kMaxDevices];

std::mutex g_tagLock;
std::unordered_map<const QObject *, int> g_tags;

sim::Way g_way[sim::kMaxDevices][sim::kMaxDevices];
bool g_asleep[sim::kMaxDevices];
int g_street = 0;
std::atomic<qint64> g_calendar[sim::kMaxDevices]; // ms

struct Socket {
    int life = -1;     // whose it is
    int peer = -1;     // the device at the other end
    bool hanging = false; // a connection that never gets through
};
std::unordered_map<int, Socket> g_sockets;
std::mutex g_socketLock;
std::atomic<bool> g_justClosed{false};

struct Disk {
    std::string root;
    std::atomic<bool> full{false};
    std::atomic<int> dieAt{0};
    std::atomic<int> count{0};
    std::string image;
};
Disk g_disks[sim::kMaxDevices];

bool onMain() { return g_on.load(std::memory_order_relaxed) && pthread_equal(pthread_self(), g_main); }

long raw(long n, long a = 0, long b = 0, long c = 0, long d = 0, long e = 0, long f = 0) { return ::syscall(n, a, b, c, d, e, f); }

qint64 realNs(clockid_t id)
{
    timespec t{};
    raw(SYS_clock_gettime, id, long(&t));
    return qint64(t.tv_sec) * 1000000000LL + t.tv_nsec;
}

void advance(qint64 ns)
{
    if (ns > 0)
        g_ns += ns;
}

quint64 nextRandom()
{
    quint64 z = g_random.fetch_add(0x9e3779b97f4a7c15ULL) + 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

int deviceOfLife(int life) { return life >= 0 && life < int(g_lives.size()) ? g_lives[size_t(life)].device : -1; }

int deviceOfAddress(const sockaddr *a)
{
    if (!a)
        return -1;
    quint32 v4 = 0;
    if (a->sa_family == AF_INET)
        v4 = ntohl(reinterpret_cast<const sockaddr_in *>(a)->sin_addr.s_addr);
    else if (a->sa_family == AF_INET6 && IN6_IS_ADDR_V4MAPPED(&reinterpret_cast<const sockaddr_in6 *>(a)->sin6_addr))
        v4 = ntohl(reinterpret_cast<const in_addr *>(&reinterpret_cast<const sockaddr_in6 *>(a)->sin6_addr.s6_addr[12])->s_addr);
    const int d = int(v4 & 0xff) - 10;
    return (v4 >> 8) == 0x7f0000u + unsigned(g_street) && d >= 0 && d < sim::kMaxDevices ? d : -1;
}

bool silent(int a, int b)
{
    return (a >= 0 && g_asleep[a]) || (b >= 0 && g_asleep[b]) || (a >= 0 && b >= 0 && g_way[a][b] == sim::Way::Silent);
}

// another thread of the program works (a backup is packed, a file is encrypted): its time is real, so the clock waits for it
bool othersWork()
{
    DIR *d = ::opendir("/proc/self/task");
    if (!d)
        return false;
    const long self = raw(SYS_gettid);
    bool busy = false;
    while (dirent *e = ::readdir(d)) {
        const long id = std::strtol(e->d_name, nullptr, 10);
        if (id <= 0 || id == self)
            continue;
        char path[64], text[512];
        std::snprintf(path, sizeof path, "/proc/self/task/%ld/stat", id);
        const int fd = int(raw(SYS_openat, AT_FDCWD, long(path), O_RDONLY | O_CLOEXEC));
        if (fd < 0)
            continue;
        const long n = raw(SYS_read, fd, long(text), sizeof text - 1);
        raw(SYS_close, fd);
        if (n <= 0)
            continue;
        text[n] = 0;
        const char *p = std::strrchr(text, ')');
        if (p && (p[2] == 'R' || p[2] == 'D'))
            busy = true;
    }
    ::closedir(d);
    return busy;
}

// Something is on its way through the loopback interface: a connection that is being made or ended, bytes the other end has not got.
// (On a busy machine the kernel hands them over a moment later, and the clock must not run on meanwhile.)
bool inFlight()
{
    struct End {
        quint64 sent, received;
        bool waiting;
    };
    static std::map<std::pair<quint64, quint64>, End> ends; // (own place, the other's place)
    ends.clear();
    const auto place = [](const sockaddr_storage &a) {
        const auto *v4 = reinterpret_cast<const sockaddr_in *>(&a);
        return (quint64(v4->sin_addr.s_addr) << 16) | v4->sin_port;
    };
    std::lock_guard<std::mutex> l(g_socketLock);
    for (const auto &s : g_sockets) {
        if (s.second.hanging)
            continue;
        tcp_info i{};
        socklen_t n = sizeof i;
        if (raw(SYS_getsockopt, s.first, IPPROTO_TCP, TCP_INFO, long(&i), long(&n)) != 0)
            continue;
        enum { Established = 1, SynSent, SynReceived, FinWait1, FinWait2, TimeWait, Close, CloseWait, LastAck, Listen, Closing };
        if (i.tcpi_state == Listen || i.tcpi_state == Close)
            continue;
        if (i.tcpi_state == SynSent || i.tcpi_state == SynReceived || i.tcpi_state == FinWait1 || i.tcpi_state == Closing || i.tcpi_state == LastAck)
            return true;
        sockaddr_storage me{}, other{};
        socklen_t a = sizeof me, b = sizeof other;
        if (raw(SYS_getsockname, s.first, long(&me), long(&a)) != 0 || raw(SYS_getpeername, s.first, long(&other), long(&b)) != 0)
            continue;
        ends[{place(me), place(other)}] = End{i.tcpi_bytes_sent - i.tcpi_bytes_retrans, i.tcpi_bytes_received, i.tcpi_unacked > 0};
    }
    for (const auto &e : ends) {
        if (!e.second.waiting)
            continue;
        const auto o = ends.find({e.first.second, e.first.first});
        if (o != ends.end() && o->second.received < e.second.sent)
            return true;
    }
    return false;
}

// ---------------------------------------------------------------- the disk

int diskOf(const char *path)
{
    if (!path)
        return -1;
    for (int i = 0; i < sim::kMaxDevices; ++i)
        if (!g_disks[i].root.empty() && std::strncmp(path, g_disks[i].root.c_str(), g_disks[i].root.size()) == 0)
            return i;
    return -1;
}

void endConnections(int device)
{
    std::lock_guard<std::mutex> l(g_socketLock);
    for (const auto &s : g_sockets)
        if (deviceOfLife(s.second.life) == device)
            raw(SYS_shutdown, s.first, SHUT_RDWR);
}

void die(int device)
{
    Disk &k = g_disks[device];
    const int life = g_lifeOf[device];
    if (life < 0 || g_lives[size_t(life)].dead)
        return;
    k.dieAt = 0;
    g_lives[size_t(life)].dead = true;
    endConnections(device);
    if (!k.image.empty()) {
        sim::Free f;
        sim::removeTree(QFile::decodeName(k.image.c_str()));
        sim::copyTree(QFile::decodeName(k.root.c_str()), QFile::decodeName(k.image.c_str()));
    }
}

// A change of a device's disk is about to be made: 0 = go on, else the error it ends with
int beforeChange(const char *path, bool needsSpace)
{
    if (!g_on.load(std::memory_order_relaxed) || t_free)
        return 0;
    const int d = diskOf(path);
    if (d < 0)
        return 0;
    Disk &k = g_disks[d];
    const int life = g_lifeOf[d];
    if (life >= 0 && g_lives[size_t(life)].dead)
        return EIO; // (the program was killed: what is on the stack still runs, but nothing of it counts)
    if (onMain()) {
        const int n = ++k.count;
        if (k.dieAt > 0 && n >= k.dieAt) {
            die(d);
            return EIO;
        }
    }
    return needsSpace && k.full ? ENOSPC : 0;
}

int beforeWrite(int fd)
{
    if (!g_on.load(std::memory_order_relaxed) || t_free)
        return 0;
    char link[64], path[4096];
    std::snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
    const long n = raw(SYS_readlinkat, AT_FDCWD, long(link), long(path), sizeof path - 1);
    if (n <= 0 || path[0] != '/')
        return 0;
    path[n] = 0;
    return beforeChange(path, true);
}

int failed(int error)
{
    errno = error;
    return -1;
}

} // namespace

// ---------------------------------------------------------------- the system calls

extern "C" {

int clock_gettime(clockid_t id, struct timespec *t) noexcept
{
    if (!g_on.load(std::memory_order_relaxed) || (id != CLOCK_MONOTONIC && id != CLOCK_REALTIME && id != CLOCK_MONOTONIC_COARSE && id != CLOCK_REALTIME_COARSE &&
                                                  id != CLOCK_BOOTTIME && id != CLOCK_MONOTONIC_RAW))
        return int(raw(SYS_clock_gettime, id, long(t)));
    if (pthread_equal(pthread_self(), g_main))
        g_ns += 200; // (looking at the clock takes a moment too: a loop that waits for a time comes to its end)
    const bool wall = id == CLOCK_REALTIME || id == CLOCK_REALTIME_COARSE;
    qint64 ns = (wall ? g_wallBase : g_monoBase) + g_ns.load();
    if (wall && t_life >= 0)
        ns += g_calendar[deviceOfLife(t_life)].load() * 1000000;
    t->tv_sec = time_t(ns / 1000000000LL);
    t->tv_nsec = long(ns % 1000000000LL);
    return 0;
}

int gettimeofday(struct timeval *t, void *) noexcept
{
    timespec s{};
    clock_gettime(CLOCK_REALTIME, &s);
    if (t) {
        t->tv_sec = s.tv_sec;
        t->tv_usec = s.tv_nsec / 1000;
    }
    return 0;
}

time_t time(time_t *out) noexcept
{
    timespec s{};
    clock_gettime(CLOCK_REALTIME, &s);
    if (out)
        *out = s.tv_sec;
    return s.tv_sec;
}

int nanosleep(const struct timespec *want, struct timespec *left)
{
    if (!onMain())
        return int(raw(SYS_nanosleep, long(want), long(left)));
    if (othersWork()) {
        timespec moment{0, 200000};
        raw(SYS_nanosleep, long(&moment), 0);
    }
    advance(qint64(want->tv_sec) * 1000000000LL + want->tv_nsec);
    return 0;
}

int clock_nanosleep(clockid_t id, int flags, const struct timespec *want, struct timespec *left)
{
    if (!onMain() || (flags & TIMER_ABSTIME))
        return int(raw(SYS_clock_nanosleep, id, flags, long(want), long(left))) == 0 ? 0 : errno;
    return nanosleep(want, left);
}

int getentropy(void *buffer, size_t n) noexcept
{
    if (!g_on.load(std::memory_order_relaxed)) {
        raw(SYS_getrandom, long(buffer), long(n), 0);
        return 0;
    }
    auto *p = static_cast<unsigned char *>(buffer);
    for (size_t i = 0; i < n; i += 8) {
        const quint64 r = nextRandom();
        std::memcpy(p + i, &r, std::min<size_t>(8, n - i));
    }
    return 0;
}

char *getenv(const char *name) noexcept
{
    // (every device tells the others its own address; the switch is read each time it is told)
    if (t_life >= 0 && std::strcmp(name, "QB_LS_ADDRESS") == 0) {
        static char where[sim::kMaxDevices][24];
        char *w = where[deviceOfLife(t_life)];
        std::snprintf(w, sizeof where[0], "127.0.%d.%d", g_street, 10 + deviceOfLife(t_life));
        return w;
    }
    const size_t n = std::strlen(name);
    for (char **e = environ; e && *e; ++e)
        if (std::strncmp(*e, name, n) == 0 && (*e)[n] == '=')
            return *e + n + 1;
    return nullptr;
}

int ppoll(struct pollfd *fds, nfds_t n, const struct timespec *limit, const sigset_t *mask)
{
    if (!onMain())
        return int(raw(SYS_ppoll, long(fds), long(n), long(limit), long(mask), 8));
    static std::vector<pollfd> look;
    look.assign(fds, fds + n);
    {
        std::lock_guard<std::mutex> l(g_socketLock);
        for (pollfd &p : look) {
            const auto s = g_sockets.find(p.fd);
            if (s == g_sockets.end())
                continue;
            // (nothing is heard of it. The sockets of a program that was killed go once nothing of it is on the stack; until then what
            // comes there is for nobody, and would keep this loop awake: the time stood still in a window's wait for a snapshot)
            if ((s->second.life >= 0 && g_lives[size_t(s->second.life)].dead) || s->second.hanging || silent(deviceOfLife(s->second.life), s->second.peer))
                p.fd = -1;
        }
    }
    auto wait = [&](qint64 ns) {
        timespec t{time_t(ns / 1000000000LL), long(ns % 1000000000LL)};
        return int(raw(SYS_ppoll, long(look.data()), long(n), long(&t), long(mask), 8));
    };
    const bool atOnce = limit && limit->tv_sec == 0 && limit->tv_nsec == 0;
    int r = wait(0);
    if (r == 0 && !atOnce)
        r = wait(20000); // (what was just sent over the loopback interface arrives)
    if (r == 0 && !atOnce) {
        // (a connection that was closed is seen only at its other end: a moment more after each)
        const bool closed = g_justClosed.exchange(false);
        for (int tries = 0; r == 0 && tries < 50 && (inFlight() || (closed && tries < 2)); ++tries)
            r = wait(200000);
        if (r != 0) {
        } else if (othersWork())
            r = wait(1000000);
        else { // nobody has anything to do: it is the time of the next timer now
            advance(limit ? qint64(limit->tv_sec) * 1000000000LL + limit->tv_nsec : 10000000LL);
            // (a whole millisecond: how often the clock was looked at depends on the pieces in which data came, and must not add up)
            const qint64 now = g_ns.load();
            advance((1000000 - now % 1000000) % 1000000);
        }
    }
    for (nfds_t i = 0; i < n; ++i)
        fds[i].revents = look[i].fd < 0 ? short(0) : look[i].revents;
    return r;
}

// ---- the network

int socket(int domain, int type, int protocol) noexcept
{
    const int fd = int(raw(SYS_socket, domain, type, protocol));
    if (fd >= 0 && t_life >= 0 && (domain == AF_INET || domain == AF_INET6)) {
        std::lock_guard<std::mutex> l(g_socketLock);
        g_sockets[fd] = Socket{t_life, -1, false};
    }
    return fd;
}

int connect(int fd, const struct sockaddr *to, socklen_t size)
{
    const int me = deviceOfLife(t_life), other = deviceOfAddress(to);
    if (me >= 0 && other >= 0) {
        std::unique_lock<std::mutex> l(g_socketLock);
        Socket &s = g_sockets[fd];
        if (s.life < 0 || s.peer < 0) { // the first call for this socket
            if (g_lives[size_t(t_life)].dead || g_way[me][other] == sim::Way::Closed)
                return failed(ENETUNREACH);
            s.life = t_life;
            s.peer = other;
            if (silent(me, other)) {
                s.hanging = true;
                return failed(EINPROGRESS);
            }
            l.unlock();
            sockaddr_in from{};
            from.sin_family = AF_INET;
            from.sin_addr.s_addr = htonl(0x7f000000u + (unsigned(g_street) << 8) + 10u + unsigned(me));
            if (to->sa_family == AF_INET)
                raw(SYS_bind, fd, long(&from), sizeof from);
        } else if (s.hanging) {
            return failed(EALREADY);
        }
    }
    return int(raw(SYS_connect, fd, long(to), long(size)));
}

int accept4(int fd, struct sockaddr *from, socklen_t *size, int flags)
{
    sockaddr_storage who{};
    socklen_t n = sizeof who;
    const int got = int(raw(SYS_accept4, fd, long(&who), long(&n), flags));
    if (got < 0)
        return got;
    if (from && size) {
        std::memcpy(from, &who, std::min(*size, n));
        *size = n;
    }
    const int other = deviceOfAddress(reinterpret_cast<sockaddr *>(&who));
    std::lock_guard<std::mutex> l(g_socketLock);
    const auto listener = g_sockets.find(fd);
    if (listener != g_sockets.end())
        g_sockets[got] = Socket{listener->second.life, other, false};
    return got;
}

int close(int fd)
{
    if (g_on.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> l(g_socketLock);
        if (g_sockets.erase(fd))
            g_justClosed = true;
    }
    return int(raw(SYS_close, fd));
}

// ---- the disk

ssize_t write(int fd, const void *data, size_t n)
{
    if (const int e = beforeWrite(fd))
        return failed(e);
    return raw(SYS_write, fd, long(data), long(n));
}
ssize_t copy_file_range(int in, off64_t *inAt, int out, off64_t *outAt, size_t n, unsigned flags)
{
    if (const int e = beforeWrite(out))
        return failed(e);
    return raw(SYS_copy_file_range, in, long(inAt), out, long(outAt), long(n), flags);
}
ssize_t sendfile(int out, int in, off_t *at, size_t n) noexcept
{
    if (const int e = beforeWrite(out))
        return failed(e);
    return raw(SYS_sendfile, out, in, long(at), long(n));
}
int link(const char *from, const char *to) noexcept
{
    if (const int e = beforeChange(to, false))
        return failed(e);
    return int(raw(SYS_linkat, AT_FDCWD, long(from), AT_FDCWD, long(to), 0));
}
int linkat(int fromDir, const char *from, int toDir, const char *to, int flags) noexcept
{
    if (const int e = beforeChange(to, false))
        return failed(e);
    return int(raw(SYS_linkat, fromDir, long(from), toDir, long(to), flags));
}
int renameat2(int fromDir, const char *from, int toDir, const char *to, unsigned flags) noexcept
{
    if (const int e = beforeChange(to, false))
        return failed(e);
    return int(raw(SYS_renameat2, fromDir, long(from), toDir, long(to), flags));
}
int renameat(int fromDir, const char *from, int toDir, const char *to) noexcept { return renameat2(fromDir, from, toDir, to, 0); }
int rename(const char *from, const char *to) noexcept { return renameat2(AT_FDCWD, from, AT_FDCWD, to, 0); }
int unlinkat(int dir, const char *path, int flags) noexcept
{
    if (const int e = beforeChange(path, false))
        return failed(e);
    return int(raw(SYS_unlinkat, dir, long(path), flags));
}
int unlink(const char *path) noexcept { return unlinkat(AT_FDCWD, path, 0); }
int rmdir(const char *path) noexcept { return unlinkat(AT_FDCWD, path, AT_REMOVEDIR); }
int mkdirat(int dir, const char *path, mode_t mode) noexcept
{
    if (const int e = beforeChange(path, true))
        return failed(e);
    return int(raw(SYS_mkdirat, dir, long(path), mode));
}
int mkdir(const char *path, mode_t mode) noexcept
{
    return mkdirat(AT_FDCWD, path, mode);
}

int statfs64(const char *path, struct statfs64 *out) noexcept
{
    const int r = int(raw(SYS_statfs, long(path), long(out)));
    const int d = r == 0 && g_on.load(std::memory_order_relaxed) ? diskOf(path) : -1;
    if (d >= 0 && g_disks[d].full)
        out->f_bavail = out->f_bfree = 0;
    return r;
}

} // extern "C"

namespace sim {

// ---------------------------------------------------------------- the process

void prepareProcess(int, char **argv)
{
    if (qEnvironmentVariableIsSet("QB_LSPROBE_READY"))
        return;
    ::setenv("QB_LSPROBE_READY", "1", 1);
    ::setenv("QT_NO_CPU_FEATURE", "rdrnd rdseed", 1);
    ::setenv("QT_NO_GLIB", "1", 1);
    ::setenv("QT_HASH_SEED", "0", 1);
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    ::setenv("LC_ALL", "C.UTF-8", 1);
    // (glibc writes over freed memory: on 2026-12-26 a window kept its later changes to itself, because an answer to it was written with
    // an id that was freed already; without this it showed only now and then)
    ::setenv("MALLOC_PERTURB_", "85", 1);
    // (the same addresses in every run: the order in a set of pointers depends on them)
    ::personality(ADDR_NO_RANDOMIZE);
    ::execv("/proc/self/exe", argv);
    std::perror("the test could not start itself again");
    std::exit(98);
}

static void objectMade(QObject *o)
{
    if (t_life < 0)
        return;
    std::lock_guard<std::mutex> l(g_tagLock);
    g_tags[o] = t_life;
}
static void objectGone(QObject *o)
{
    std::lock_guard<std::mutex> l(g_tagLock);
    g_tags.erase(o);
}

void begin(quint64 seed)
{
    g_main = pthread_self();
    // (whole seconds: Qt rounds its timers to parts of the clock's second, so another part would make another run)
    const auto second = [](qint64 ns) { return (ns / 1000000000LL + 1) * 1000000000LL; };
    g_monoBase = second(realNs(CLOCK_MONOTONIC));
    g_wallBase = second(realNs(CLOCK_REALTIME));
    g_random = seed * 0x2545f4914f6cdd1dULL + 1;
    for (int &l : g_lifeOf)
        l = -1;
    qtHookData[3] = reinterpret_cast<quintptr>(&objectMade);
    qtHookData[4] = reinterpret_cast<quintptr>(&objectGone);
    g_on = true;
}

qint64 nowMs() { return g_ns.load() / 1000000; }
quint64 trail() { return g_random.load(); }
qint64 realMs() { return realNs(CLOCK_MONOTONIC) / 1000000; }

bool App::notify(QObject *receiver, QEvent *event)
{
    if (!onMain())
        return QGuiApplication::notify(receiver, event);
    int life = -1;
    {
        std::lock_guard<std::mutex> l(g_tagLock);
        const auto it = g_tags.find(receiver);
        if (it != g_tags.end())
            life = it->second;
    }
    if (life < 0)
        return QGuiApplication::notify(receiver, event);
    if (event->type() == QEvent::Timer && g_asleep[deviceOfLife(life)] && !g_lives[size_t(life)].dead) {
        advance(50000); // (it comes again after its time: the device sleeps; a timer without a time must not stop the clock)
        return true;
    }
    const As as(life);
    return QGuiApplication::notify(receiver, event);
}

// ---------------------------------------------------------------- the devices

int newLife(int device)
{
    g_lives.emplace_back(device);
    g_lifeOf[device] = int(g_lives.size()) - 1;
    g_disks[device].dieAt = 0;
    return g_lifeOf[device];
}
bool isDead(int life) { return life >= 0 && life < int(g_lives.size()) && g_lives[size_t(life)].dead; }
As::As(int life) : before(t_life) { t_life = life; }
As::~As() { t_life = before; }
void setStreet(int street) { g_street = street; }
QString addressOf(int device) { return QStringLiteral("127.0.%1.%2").arg(g_street).arg(10 + device); }
void setCalendarOffset(int device, qint64 ms) { g_calendar[device] = ms; }

// ---------------------------------------------------------------- the network

void setWay(int a, int b, Way w)
{
    if (a == b)
        return;
    g_way[a][b] = g_way[b][a] = w;
    if (w != Way::Closed)
        return;
    std::lock_guard<std::mutex> l(g_socketLock);
    for (const auto &s : g_sockets) {
        const int d = deviceOfLife(s.second.life);
        if ((d == a && s.second.peer == b) || (d == b && s.second.peer == a))
            raw(SYS_shutdown, s.first, SHUT_RDWR);
    }
}
Way way(int a, int b) { return g_way[a][b]; }
void setAsleep(int device, bool on) { g_asleep[device] = on; }
bool asleep(int device) { return g_asleep[device]; }

// ---------------------------------------------------------------- the disk

Free::Free() { ++t_free; }
Free::~Free() { --t_free; }

void setRoot(int device, const QString &folder)
{
    std::string r = QFile::encodeName(folder).toStdString();
    if (!r.empty() && r.back() != '/')
        r += '/';
    g_disks[device].root = r;
}
void setDiskFull(int device, bool on) { g_disks[device].full = on; }
bool diskFull(int device) { return g_disks[device].full; }
void dieAtChange(int device, int nth, const QString &image)
{
    Disk &k = g_disks[device];
    k.image = QFile::encodeName(image).toStdString();
    k.count = 0;
    k.dieAt = nth;
}
void dieNow(int device, const QString &image)
{
    g_disks[device].image = QFile::encodeName(image).toStdString();
    die(device);
}
int changes(int device) { return g_disks[device].count; }

static bool copyFileRaw(const std::string &from, const std::string &to, const struct stat &st)
{
    const int in = int(raw(SYS_openat, AT_FDCWD, long(from.c_str()), O_RDONLY | O_CLOEXEC));
    if (in < 0)
        return false;
    const int out = int(raw(SYS_openat, AT_FDCWD, long(to.c_str()), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, st.st_mode & 0777));
    bool ok = out >= 0;
    static thread_local std::vector<char> piece(1 << 18);
    while (ok) {
        const long n = raw(SYS_read, in, long(piece.data()), long(piece.size()));
        if (n == 0)
            break;
        ok = n > 0 && raw(SYS_write, out, long(piece.data()), n) == n;
    }
    if (out >= 0) {
        const timespec times[2] = {st.st_atim, st.st_mtim};
        raw(SYS_utimensat, out, 0, long(times), 0);
        raw(SYS_close, out);
    }
    raw(SYS_close, in);
    return ok;
}

static bool copyTreeRaw(const std::string &from, const std::string &to)
{
    struct stat st{};
    if (::lstat(from.c_str(), &st) != 0)
        return false;
    if (S_ISREG(st.st_mode))
        return copyFileRaw(from, to, st);
    if (!S_ISDIR(st.st_mode))
        return true; // (a socket: no part of what a disk keeps)
    raw(SYS_mkdirat, AT_FDCWD, long(to.c_str()), (st.st_mode & 0777) | 0700);
    DIR *d = ::opendir(from.c_str());
    if (!d)
        return false;
    bool ok = true;
    while (dirent *e = ::readdir(d)) {
        const std::string n = e->d_name;
        if (n != "." && n != "..")
            ok = copyTreeRaw(from + '/' + n, to + '/' + n) && ok;
    }
    ::closedir(d);
    return ok;
}

static void removeTreeRaw(const std::string &path)
{
    if (DIR *d = ::opendir(path.c_str())) {
        while (dirent *e = ::readdir(d)) {
            const std::string n = e->d_name;
            if (n == "." || n == "..")
                continue;
            const std::string p = path + '/' + n;
            struct stat st{};
            if (::lstat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode))
                removeTreeRaw(p);
            else
                raw(SYS_unlinkat, AT_FDCWD, long(p.c_str()), 0);
        }
        ::closedir(d);
    }
    raw(SYS_unlinkat, AT_FDCWD, long(path.c_str()), AT_REMOVEDIR);
}

static std::string plain(const QString &folder)
{
    std::string s = QFile::encodeName(folder).toStdString();
    while (s.size() > 1 && s.back() == '/')
        s.pop_back();
    return s;
}
bool copyTree(const QString &from, const QString &to) { return copyTreeRaw(plain(from), plain(to)); }
void removeTree(const QString &folder) { removeTreeRaw(plain(folder)); }

// ---------------------------------------------------------------- the loop

static std::atomic<qint64> g_alive{0};
static std::function<QByteArray()> g_where;
static int g_patience = 0;

bool run(qint64 ms, const std::function<bool()> &until)
{
    const qint64 end = nowMs() + ms;
    for (;;) {
        g_alive = realMs();
        if (until && until())
            return true;
        const qint64 left = end - nowMs();
        if (left <= 0)
            return false;
        // (one turn of the loop: what is there now, or the next timer)
        QEventLoop::ProcessEventsFlags f = QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents;
        QTimer *wake = nullptr;
        static QTimer *timer = new QTimer;
        wake = timer;
        wake->setSingleShot(true);
        wake->start(int(qMin<qint64>(left, 1000)));
        QCoreApplication::processEvents(f);
    }
}

static void onAlarm(int)
{
    // (called in the middle of whatever the program did: only plain output, then the end)
    const qint64 quiet = realMs() - g_alive.load();
    if (quiet < qint64(g_patience) * 1000) {
        ::alarm(1);
        return;
    }
    const QByteArray w = "\nHANGS: no turn of the test's loop for " + QByteArray::number(quiet / 1000) + " s; it was at: " + (g_where ? g_where() : QByteArray()) + "\n";
    raw(SYS_write, 1, long(w.constData()), long(w.size()));
    ::_exit(99);
}

void watch(int seconds, const std::function<QByteArray()> &where)
{
    g_patience = seconds;
    g_where = where;
    g_alive = realMs();
    std::signal(SIGALRM, onAlarm);
    ::alarm(1);
}

} // namespace sim
