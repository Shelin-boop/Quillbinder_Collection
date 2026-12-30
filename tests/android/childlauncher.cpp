// The launcher of the test apps' second processes on Android (tests/android/childrun.h; test builds only). It is the program
// file a test's QProcess starts in place of a program (the app's library folder holds it as libqbchild.so, where Android lets an
// app start a file):
//   libqbchild.so <the program's arguments ...>      the program (Quillbinder) with these arguments
//   libqbchild.so --qb-harness <arguments ...>       a run of the test app itself (a sub-run of a case)
// It takes a free slot (child-<n>.lock), writes the arguments and its whole environment into the slot's args.txt, asks the
// test's process to start the slot's activity (start-<n>), passes on what the child prints, sends it a request to end
// (SIGTERM, SIGINT, SIGHUP) on, and ends when the child has ended: with its exit code, or by SIGKILL when the child left none
// (it was killed or crashed). Written for this test only; C++ without Qt.
// (0.113.0) QB_CHILD_STDIN=1: what the test writes to this launcher goes to the child's standard input, through a pipe in the slot's
// folder ("in"), and its end as well (v0113s: a device that takes its commands there).
// (0.113.0) An argument may be empty or hold a line break (v0113k): each has one line of args.txt, written by onOneLine() and read back by
// takeArguments() (childrun.cpp). And a start that Android lost is asked for again (v0113s: "slot 1 did not start within 60 s"), as is a child
// with QB_CHILD_STDIN=1 whose process ended before the test said anything to it (startAgain() below).
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

extern char **environ;

namespace {

volatile sig_atomic_t g_child = 0, g_asked = 0; // (g_asked: the test sent it a signal)

void forward(int sig)
{
    g_asked = 1;
    if (g_child > 0)
        ::kill(g_child, sig);
}

std::string readFile(const std::string &path)
{
    std::string s;
    if (FILE *f = std::fopen(path.c_str(), "r")) {
        char buf[256];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0)
            s.append(buf, n);
        std::fclose(f);
    }
    return s;
}

bool writeFile(const std::string &path, const std::string &text)
{
    const std::string tmp = path + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "w");
    if (!f)
        return false;
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    return ::rename(tmp.c_str(), path.c_str()) == 0;
}

// an argument as one line of args.txt that is never empty (childrun.cpp, takeArguments, reads it back)
std::string onOneLine(const std::string &arg)
{
    if (arg.empty())
        return "\\e";
    std::string line;
    for (const char c : arg)
        line += c == '\\' ? std::string("\\\\") : c == '\n' ? std::string("\\n") : c == '\r' ? std::string("\\r") : std::string(1, c);
    return line;
}

bool alive(long pid) { return pid > 0 && ::kill(pid, 0) == 0; }

void sleepMs(int ms)
{
    timespec t{ms / 1000, (ms % 1000) * 1000000L};
    ::nanosleep(&t, nullptr);
}

// what the child printed since `at`: on to this launcher's own output (fd 1) or error output (fd 2)
long relay(const std::string &file, long at, int fd = 1)
{
    FILE *f = std::fopen(file.c_str(), "r");
    if (!f)
        return at;
    std::fseek(f, at, SEEK_SET);
    char buf[8192];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        ssize_t off = 0;
        while (off < ssize_t(n)) {
            const ssize_t w = ::write(fd, buf + off, n - off);
            if (w <= 0)
                break;
            off += w;
        }
        at += long(n);
    }
    std::fclose(f);
    return at;
}

} // namespace

int main(int argc, char **argv)
{
    const char *ctlEnv = std::getenv("QB_CHILD_CTL");
    if (!ctlEnv || !*ctlEnv) {
        std::fprintf(stderr, "libqbchild.so: QB_CHILD_CTL is not set (not started by the test app)\n");
        return 127;
    }
    const std::string ctl = ctlEnv;
    // a free slot: its lock made by this launcher, or a lock whose launcher has ended
    // (0.111.0) QB_CHILD_PAUSES=1: the fifth, which Android puts away as it does the program itself; the others keep running then
    const char *pauses = std::getenv("QB_CHILD_PAUSES");
    const int from = pauses && *pauses == '1' ? 5 : 1, to = from == 5 ? 5 : 4;
    int slot = 0;
    for (int tries = 0; tries < 600 && !slot; ++tries) {
        for (int n = from; n <= to && !slot; ++n) {
            const std::string lock = ctl + "/child-" + std::to_string(n) + ".lock";
            const int fd = ::open(lock.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
            if (fd >= 0) {
                const std::string me = std::to_string(::getpid()) + "\n";
                (void)!::write(fd, me.data(), me.size());
                ::close(fd);
                slot = n;
            } else if (!alive(std::atol(readFile(lock).c_str()))) {
                ::unlink(lock.c_str());
            }
        }
        if (!slot)
            sleepMs(100);
    }
    if (!slot) {
        std::fprintf(stderr, "libqbchild.so: every slot stayed busy for 60 s\n");
        return 127;
    }
    const std::string dir = ctl + "/child-" + std::to_string(slot), lock = dir + ".lock";
    ::mkdir(dir.c_str(), 0700);
    for (const char *f : {"/pid", "/rc", "/out.log", "/err.log", "/args.used", "/failed", "/args.txt", "/in"})
        ::unlink((dir + f).c_str());
    const char *input = std::getenv("QB_CHILD_STDIN");
    const bool feeds = input && *input == '1' && ::mkfifo((dir + "/in").c_str(), 0600) == 0;
    // the arguments: the environment first ("--env" NAME=VALUE, as the app's arguments file has it), then the program's own
    std::string args;
    // (0.111.0: whether Qt stops when Android puts the program away is the child's own: Qt sets this variable from the activity's entry in
    // the manifest before main(), and the test app's own, which never stops, went over it. So the fifth was not put away at all)
    for (char **e = environ; *e; ++e)
        if (!std::strchr(*e, '\n') && std::strncmp(*e, "QB_CS_LOG=", 10) != 0 && std::strncmp(*e, "QT_BLOCK_EVENT_LOOPS_WHEN_SUSPENDED=", 36) != 0)
            args += std::string("--env\n") + onOneLine(*e) + "\n";
    int first = 1;
    if (argc > 1 && std::strcmp(argv[1], "--qb-harness") == 0)
        first = 2;
    else
        args += "--qb-program\n";
    for (int i = first; i < argc; ++i)
        args += onOneLine(argv[i]) + "\n";
    writeFile(dir + "/launcher", std::to_string(::getpid()) + "\n");
    writeFile(dir + "/args.txt", args);
    int starts = 0;
startAgain:
    ++starts;
    writeFile(ctl + "/start-" + std::to_string(slot), "start\n");
    long child = 0;
    for (int waited = 0; waited < 60000 && child <= 0; waited += 50) {
        sleepMs(50);
        // (0.113.0) No child after 10 s: it is asked once more, with its arguments. After several second processes ended one after the other, Android
        // starts the activity of an earlier one again as well, in the same process; Qt ends a process that gets a second activity, and the arguments
        // were taken by then (v0113s, the runs of 2026-12-29, twice at the same place). A start that comes too often finds no arguments and ends.
        if (waited == 10000 || waited == 25000 || waited == 40000) {
            const bool taken = ::access((dir + "/args.txt").c_str(), F_OK) != 0;
            std::fprintf(stderr, "libqbchild.so: slot %d: no child after %d s, its arguments %s; asked once more\n", slot, waited / 1000,
                         taken ? "were taken" : "lie there");
            if (taken)
                writeFile(dir + "/args.txt", args);
            writeFile(ctl + "/start-" + std::to_string(slot), "start\n");
        }
        child = std::atol(readFile(dir + "/pid").c_str());
        if (child <= 0 && !readFile(dir + "/failed").empty())
            break;
    }
    if (child <= 0) {
        std::fprintf(stderr, "libqbchild.so: slot %d did not start within 60 s %s\n", slot, readFile(dir + "/failed").c_str());
        ::unlink(lock.c_str());
        return 127;
    }
    g_child = child;
    struct sigaction sa;
    std::memset(&sa, 0, sizeof sa);
    sa.sa_handler = forward;
    for (int sig : {SIGTERM, SIGINT, SIGHUP, SIGQUIT, SIGUSR1, SIGUSR2})
        ::sigaction(sig, &sa, nullptr);
    // a crash a test asks for (kill -SEGV, -ABRT ... of the process it started) is the child's: passed on once; a fault of this
    // launcher itself then ends it as usual (SA_RESETHAND)
    sa.sa_flags = SA_RESETHAND;
    for (int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL})
        ::sigaction(sig, &sa, nullptr);
    long at = 0, errAt = 0;
    int in = -1; // (the child's end of the pipe is opened by it after it wrote its number: asked again until it is there)
    bool ended = !feeds;
    if (feeds)
        std::signal(SIGPIPE, SIG_IGN);
    bool spokenTo = false;
    while (alive(child)) {
        at = relay(dir + "/out.log", at);
        errAt = relay(dir + "/err.log", errAt, 2);
        if (!ended && in < 0 && (in = ::open((dir + "/in").c_str(), O_WRONLY | O_NONBLOCK)) >= 0)
            ::fcntl(in, F_SETFL, 0); // (a command is written whole)
        pollfd p{0, POLLIN, 0};
        if (ended || in < 0 || ::poll(&p, 1, 20) <= 0) {
            if (ended || in < 0)
                sleepMs(20);
            continue;
        }
        char buf[8192];
        const ssize_t n = ::read(0, buf, sizeof buf);
        spokenTo = true;
        bool lost = false;
        for (ssize_t off = 0; off < n && !lost;) {
            const ssize_t w = ::write(in, buf + off, size_t(n - off));
            if (w > 0)
                off += w;
            else
                lost = errno != EINTR;
        }
        if (n == 0 || lost || (n < 0 && errno != EINTR)) {
            ::close(in);
            ended = true;
        }
    }
    sleepMs(50);
    relay(dir + "/out.log", at);
    relay(dir + "/err.log", errAt, 2);
    const std::string rc = readFile(dir + "/rc");
    // (0.113.0) A device of v0113s that ended before the test said a word to it, and left no code: Android had started the activity of an earlier
    // second process of this slot again, that one took the arguments, and Qt ended the process when the new activity came into it as well (the
    // runs of 2026-12-29, "three devices" after a part with five devices). After a pause, in which Android is done with the old one, it is
    // started once more. Only for these: a program that a test lets crash must not run twice.
    if (feeds && rc.empty() && !spokenTo && !g_asked && starts < 4) {
        std::fprintf(stderr, "libqbchild.so: slot %d: its process ended before anything was said to it; started again (%d)\n", slot, starts);
        if (in >= 0)
            ::close(in);
        g_child = 0;
        sleepMs(3000);
        for (const char *f : {"/pid", "/rc", "/out.log", "/err.log", "/args.used", "/failed"})
            ::unlink((dir + f).c_str());
        writeFile(dir + "/args.txt", args);
        goto startAgain;
    }
    ::unlink(lock.c_str());
    if (rc.empty()) {
        // killed or crashed: a launcher that ends the same way, as QProcess would see the child itself
        std::signal(SIGKILL, SIG_DFL);
        ::kill(::getpid(), SIGKILL);
    }
    return std::atoi(rc.c_str());
}
