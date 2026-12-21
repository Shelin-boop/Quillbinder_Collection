#include "st_android.h"

#include "childrun.h"

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <cstdio>
#include <unistd.h>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace cs_android {

namespace {
const char kArgsFile[] = "/sdcard/Download/qbst/next-args.txt";
const char kUsedFile[] = "/sdcard/Download/qbst/next-args.used";   // (the arguments once a start has taken them)

// (Android 0.109.0) a start without new arguments: Android started the app again after its process had ended (a case whose
// process Android ended while a program it started was in front: S-F04, S-F05 and S-F07 ran a second time in the full run of
// 2026-12-20 on 7d91b94, and their projects "already existed"). The case is not run again: a line in its log says so
void startedAgain()
{
    std::ifstream used(kUsedFile);
    std::string line, log;
    bool env = false;
    while (std::getline(used, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (env && line.rfind("QB_CS_LOG=", 0) == 0)
            log = line.substr(10);
        env = line == "--env";
    }
    if (!log.empty())
        if (FILE *f = std::fopen(log.c_str(), "a")) {
            std::fprintf(f, "\n!! Android started the app again (process %d) after the case's process had ended: the case is not run a second time\n",
                         int(::getpid()));
            std::fclose(f);
        }
    ::_exit(0);
}
}

namespace {
int g_slot = 0;
bool g_program = false;
}

int childSlot() { return g_slot; }
bool programMode() { return g_program; }

void arguments(int &argc, char **&argv)
{
    // the arguments the script left for this start (they stay alive as long as the program runs)
    static std::vector<std::string> lines;
    static std::vector<char *> pointers;
    // (Android 0.106.0) a second process: its slot's arguments, its output to the slot's file (tests/android/childrun.h)
    g_slot = qbchild::slotOf(argc, argv);
    const QByteArray ownHome = qgetenv("HOME");   // (Qt's: the app's own files)
    if (g_slot > 0) {
        if (!qbchild::takeArguments(g_slot, lines))
            ::_exit(0);   // a start Android repeated after the run was over: nothing to do
        // (the launcher writes its environment first, "--env" NAME=VALUE pairs, then "--qb-program" for the program)
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (lines[i] == "--env") {
                ++i;
                continue;
            }
            if (lines[i] == "--qb-program") {
                g_program = true;
                lines.erase(lines.begin() + std::ptrdiff_t(i));
            }
            break;
        }
        argc = 1;   // (not "--qb-child <n>")
    }
    if (g_slot == 0 && !QFileInfo::exists(QString::fromLatin1(kArgsFile)) && QFileInfo::exists(QString::fromLatin1(kUsedFile)))
        startedAgain();
    std::ifstream file(g_slot > 0 ? "" : kArgsFile);
    if (file) {
        std::string line;
        while (std::getline(file, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            if (!line.empty())
                lines.push_back(line);
        }
        file.close();
        // (the arguments serve one start: the script writes them before each start)
        std::remove(kUsedFile);
        std::rename(kArgsFile, kUsedFile);
    }
    pointers.push_back(argc > 0 ? argv[0] : const_cast<char *>("qb_system_test"));
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i] == "--env" && i + 1 < lines.size()) {
            const std::string &pair = lines[++i];
            const std::size_t eq = pair.find('=');
            // "NAME=" with nothing after it takes the variable away (a sub-run without QB_SKIP_FIRST_START, as the
            // Linux runner's subCase does with an empty value)
            if (eq != std::string::npos && eq > 0 && eq + 1 < pair.size())
                qputenv(pair.substr(0, eq).c_str(), QByteArray(pair.c_str() + eq + 1));
            else if (eq != std::string::npos && eq > 0)
                qunsetenv(pair.substr(0, eq).c_str());
            continue;
        }
        pointers.push_back(lines[i].data());
    }
    for (int i = 1; i < argc; ++i) // (arguments Android did hand over, if any)
        pointers.push_back(argv[i]);
    argc = int(pointers.size());
    pointers.push_back(nullptr);
    argv = pointers.data();

    // (Android 0.106.0) a second process with a home of its own (a sub-run's fresh home, a device of the Live Sync cases): its
    // settings and its data there, as HOME, XDG_CONFIG_HOME and XDG_DATA_HOME place them on Linux (Android's own folders do
    // not follow HOME; the program reads QB_DATA_DIR in a test build, core/Paths.h)
    if (g_slot > 0)
        qbchild::adoptHome(ownHome, g_program);
    const QByteArray log = g_slot > 0 ? QByteArray() : qgetenv("QB_CS_LOG");
    if (!log.isEmpty()) {
        QDir().mkpath(QFileInfo(QString::fromLocal8Bit(log)).absolutePath());
        // (line by line, so that a case that ends without a word still leaves what it printed)
        // (audit ANDROIDFLOW-5) one file, one descriptor: stderr is a copy of stdout's, so neither writes over the other
        if (std::freopen(log.constData(), "w", stdout)) {
            std::setvbuf(stdout, nullptr, _IOLBF, 0);
            ::dup2(::fileno(stdout), 2);
            std::setvbuf(stderr, nullptr, _IONBF, 0);
        }
    }
}

QString folder(const char *variable, const QString &standard)
{
    const QByteArray value = qgetenv(variable);
    return value.isEmpty() ? standard : QString::fromLocal8Bit(value);
}

} // namespace cs_android
