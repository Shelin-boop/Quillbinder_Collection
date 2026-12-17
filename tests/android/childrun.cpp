// The test apps' second processes on Android (tests/android/childrun.h).
#include "childrun.h"

#include <QDir>
#include <QJniEnvironment>
#include <QSettings>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>

#include <atomic>
#include <csignal>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace qbchild {

namespace {

std::string readFile(const std::string &path)
{
    std::ifstream f(path);
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s;
}

void writeFile(const std::string &path, const std::string &text)
{
    const std::string tmp = path + ".tmp";
    if (FILE *f = std::fopen(tmp.c_str(), "w")) {
        std::fputs(text.c_str(), f);
        std::fflush(f);
        ::fsync(::fileno(f));
        std::fclose(f);
        ::rename(tmp.c_str(), path.c_str());
    }
}

std::string slotDir(int slot) { return controlDir() + "/child-" + std::to_string(slot); }

QString g_launcher;
int g_slot = 0;   // this process's slot, once it took its arguments (0: the app's own first process)

} // namespace

std::string controlDir()
{
    static std::string dir;
    if (dir.empty()) {
        std::string name = readFile("/proc/self/cmdline");
        name = name.substr(0, name.find('\0'));
        name = name.substr(0, name.find(':'));
        dir = "/data/user/0/" + name + "/files/qbchild";
    }
    return dir;
}

int slotOf(int argc, char **argv)
{
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], "--qb-child") == 0)
            return std::atoi(argv[i + 1]);
    return 0;
}

bool takeArguments(int slot, std::vector<std::string> &lines)
{
    g_slot = slot;
    const std::string dir = slotDir(slot);
    if (::rename((dir + "/args.txt").c_str(), (dir + "/args.used").c_str()) != 0)
        return false;
    std::ifstream file(dir + "/args.used");
    std::string line;
    while (std::getline(file, line)) {
        while (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty())
            lines.push_back(line);
    }
    writeFile(dir + "/pid", std::to_string(::getpid()) + "\n");
    // a launcher ended from outside (QProcess::kill): its child ends with it, as a program started by it would
    const long launcher = std::atol(readFile(dir + "/launcher").c_str());
    if (launcher > 0)
        std::thread([launcher] {
            while (::kill(launcher, 0) == 0 || errno != ESRCH)
                ::usleep(100000);
            ::kill(::getpid(), SIGKILL);
        }).detach();
    // what it prints: into its slot's files (standard output, error output), which the launcher passes on to its own (line by line,
    // so that nothing waits in a buffer)
    if (std::freopen((dir + "/out.log").c_str(), "a", stdout))
        std::setvbuf(stdout, nullptr, _IOLBF, 0);
    if (std::freopen((dir + "/err.log").c_str(), "a", stderr))
        std::setvbuf(stderr, nullptr, _IONBF, 0);
    return true;
}

void adoptHome(const QByteArray &ownHome, bool program)
{
    const QByteArray home = qgetenv("HOME");
    const bool ownOne = !home.isEmpty() && home != ownHome;
    QByteArray config = qgetenv("XDG_CONFIG_HOME"), data = qgetenv("XDG_DATA_HOME");
    if (config.isEmpty() && ownOne)
        config = home + "/.config";
    if (data.isEmpty() && ownOne)
        data = home + "/.local/share";
    if (!config.isEmpty()) {
        QDir().mkpath(QString::fromLocal8Bit(config));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, QString::fromLocal8Bit(config));
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, QString::fromLocal8Bit(config));
    }
    if (!data.isEmpty() && qgetenv("QB_DATA_DIR").isEmpty())
        qputenv("QB_DATA_DIR", data + "/Quillbinder");
    qunsetenv("QT_QPA_PLATFORM");
    if (program && qgetenv("QB_CS_DRIVER").isEmpty())
        qputenv("QB_CS_DRIVER", "1");
}

int ownSlot() { return g_slot; }

void end(int slot, int rc)
{
    std::fflush(stdout);
    std::fflush(stderr);
    writeFile(slotDir(slot) + "/rc", std::to_string(rc) + "\n");
    ::_exit(rc);
}

void startServer()
{
    static std::atomic<bool> started{false};
    if (started.exchange(true))
        return;
    const std::string ctl = controlDir();
    // a fresh folder: the slots of an earlier start of the app are over. (Android 0.106.0, the Android phase) without std::system: its
    // fork of the whole app (bionic's posix_spawn, with ART's signal chain logging in the child) now and then stood or killed the app
    // at its start on Android 16 (the system test's runs stood with an empty log, or gave no list of cases)
    std::error_code ec;
    std::filesystem::remove_all(ctl, ec);
    ::mkdir((ctl.substr(0, ctl.rfind('/'))).c_str(), 0700);
    ::mkdir(ctl.c_str(), 0700);
    const QJniObject context(QNativeInterface::QAndroidApplication::context());
    const QJniObject info = context.callObjectMethod("getApplicationInfo", "()Landroid/content/pm/ApplicationInfo;");
    const QString libs = info.isValid() ? info.getObjectField<jstring>("nativeLibraryDir").toString() : QString();
    g_launcher = libs + QStringLiteral("/libqbchild.so");
    qputenv("QB_CHILD_CTL", QByteArray::fromStdString(ctl));
    qputenv("QB_CHILD_LAUNCHER", g_launcher.toLocal8Bit());
    std::thread([ctl] {
        for (;;) {
            for (int slot = 1; slot <= 4; ++slot) {
                const std::string request = ctl + "/start-" + std::to_string(slot);
                if (::access(request.c_str(), F_OK) != 0)
                    continue;
                ::unlink(request.c_str());
                const QJniObject ctx(QNativeInterface::QAndroidApplication::context());
                const jboolean ok = QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/ChildActivity", "start",
                                                                           "(Landroid/content/Context;I)Z", ctx.object(), jint(slot));
                if (!ok)
                    writeFile(ctl + "/child-" + std::to_string(slot) + "/failed", "the activity could not be started\n");
            }
            ::usleep(25000);
        }
    }).detach();
}

QString launcherPath() { return g_launcher.isEmpty() ? qEnvironmentVariable("QB_CHILD_LAUNCHER") : g_launcher; }

qint64 childOf(qint64 pid)
{
    const std::string ctl = controlDir();
    for (int slot = 1; slot <= 4; ++slot) {
        const std::string dir = ctl + "/child-" + std::to_string(slot);
        if (std::atoll(readFile(dir + "/launcher").c_str()) == pid) {
            const qint64 child = std::atoll(readFile(dir + "/pid").c_str());
            return child > 0 ? child : pid;
        }
    }
    return pid;
}

} // namespace qbchild

// (Android 0.106.0) the program itself (src/main.cpp) ends its process with _exit on Android; in a second process of a test app its
// exit code goes to the slot first, as qbchild::end does (src/main.cpp calls this when it is there)
extern "C" void qb_android_ending(int rc)
{
    if (qbchild::ownSlot() > 0)
        qbchild::end(qbchild::ownSlot(), rc);
}
