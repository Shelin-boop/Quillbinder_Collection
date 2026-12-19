// The full test on Android (Android 0.100.0): the test app's main. packaging/android/android-tests.sh writes, before each
// start, /sdcard/Download/qbsuites/next-args.txt: the suite's name on the first line (qb_m6_tests), then its arguments,
// one per line, and "--env" lines followed by NAME=VALUE. The launcher opens the suite's library of the app, runs it with
// those arguments (its output into results/<suite>.log), and writes its exit code into results/<suite>.rc.
//
// Android 0.106.0 (item 340): a suite may start the program or itself again as a second process (tests/android/childrun.h): the
// launcher started as "--qb-child <n>" reads its slot's arguments instead ("--qb-program": the program's own main(); "--qb-suite
// <name>": that suite), and ends through its slot with the exit code. The app's first process answers the second processes'
// launchers, and the suite it runs finds its own name in QB_SUITE_NAME (tests/qbtest_child.h).
#include "../childrun.h"

#include <QByteArray>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <dlfcn.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {
const char kDir[] = "/sdcard/Download/qbsuites";

// (Android 0.106.0, item 340) the suites' build folder is the app's own (tests/android/suites/CMakeLists.txt): filled before a suite
// runs, with what the script put into <shared storage>/qbsuites/build and the fake engines of the app's library folder
// (Android 0.109.0) copied by the app itself, without a shell: a process forked by std::system() at the app's start hung or crashed
// now and then (three suites in run 50529774147 never wrote a line in 600 s; the system test's app ended at its start)
void copyOver(const QString &from, const QString &to)
{
    QFile::remove(to);
    QFile::copy(from, to);
}

void fillBuildFolder()
{
    const QString own = QString::fromStdString(qbchild::controlDir().substr(0, qbchild::controlDir().rfind('/')) + "/build");
    const QString libDir = QFileInfo(qbchild::launcherPath()).absolutePath();
    QDir().mkpath(own + QStringLiteral("/tests/fake-ai-engine"));
    QDir().mkpath(own + QStringLiteral("/tests/fake-voice-engine"));
    const QString shared = QString::fromLatin1(kDir) + QStringLiteral("/build");
    QDirIterator it(shared, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        const QString target = own + f.mid(shared.size());
        QDir().mkpath(QFileInfo(target).absolutePath());
        copyOver(f, target);
    }
    copyOver(libDir + QStringLiteral("/libqbai.so"), own + QStringLiteral("/tests/fake-ai-engine/libqbai.so.1"));
    copyOver(libDir + QStringLiteral("/libqbvoice.so"), own + QStringLiteral("/tests/fake-voice-engine/libqbvoice.so.1"));
}
}

int qb_program_main(int argc, char **argv);   // the program's own main() (src/main.cpp, renamed in this app)

int main(int argc, char **argv)
{
    // (Android 0.109.0) the model check's service (ModelCheckService, android:process=":modelcheck") starts this app's main with the
    // program's argument: the program's own main() runs the check, as in the app. Before, the service's process ran the suite of
    // next-args.txt a second time (its output over the suite's log), and the check never answered (v0100g)
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--check-asr-model-service") == 0)
            return qb_program_main(argc, argv);
    std::vector<std::string> lines;
    const int slot = qbchild::slotOf(argc, argv);
    const QByteArray ownHome = qgetenv("HOME");
    if (slot > 0) {
        if (!qbchild::takeArguments(slot, lines))
            ::_exit(0);   // (a start Android repeated after the run was over)
    } else {
        qbchild::startServer();
        fillBuildFolder();
        std::ifstream file(std::string(kDir) + "/next-args.txt");
        std::string line;
        while (std::getline(file, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            if (!line.empty())
                lines.push_back(line);
        }
    }
    if (lines.empty())
        return 2;
    // a second process: the program, or a suite (its output goes to the slot's file, which the launcher passes on)
    bool program = false;
    std::string suite;
    if (slot > 0) {
        std::vector<std::string> rest;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (lines[i] == "--qb-program")
                program = true;
            else if (lines[i] == "--qb-suite" && i + 1 < lines.size())
                suite = lines[++i];
            else
                rest.push_back(lines[i]);
        }
        lines.swap(rest);
        lines.insert(lines.begin(), suite);
    } else {
        suite = lines[0];
        const std::string base = std::string(kDir) + "/results/" + suite;
        std::FILE *out = std::freopen((base + ".log").c_str(), "w", stdout);
        if (out) {
            std::setvbuf(stdout, nullptr, _IONBF, 0);
            ::dup2(::fileno(stdout), 2);
        }
        ::setenv("QB_SUITE_NAME", suite.c_str(), 1);
    }
    const std::string base = std::string(kDir) + "/results/" + suite;
    std::vector<char *> args;
    args.push_back(argc > 0 ? argv[0] : const_cast<char *>("qb_suites"));
    for (std::size_t i = 1; i < lines.size(); ++i) {
        if (lines[i] == "--env" && i + 1 < lines.size()) {
            const std::string &pair = lines[++i];
            const std::size_t eq = pair.find('=');
            if (eq != std::string::npos && eq > 0)
                ::setenv(pair.substr(0, eq).c_str(), pair.c_str() + eq + 1, 1);
            continue;
        }
        args.push_back(lines[i].data());
    }
    int n = int(args.size());
    args.push_back(nullptr);
    int rc = 3;
    if (slot > 0)
        qbchild::adoptHome(ownHome, program);
    if (program) {
        rc = qb_program_main(n, args.data());
        qbchild::end(slot, rc);
    }
    void *h = ::dlopen(("lib" + suite + ".so").c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (!h) {
        std::printf("launcher: the suite's library cannot be opened: %s\n", ::dlerror());
    } else if (auto run = reinterpret_cast<int (*)(int, char **)>(::dlsym(h, "qb_suite_run"))) {
        rc = run(n, args.data());
    } else {
        std::printf("launcher: the suite's library has no qb_suite_run\n");
    }
    std::fflush(stdout);
    if (slot > 0)
        qbchild::end(slot, rc);
    if (std::FILE *f = std::fopen((base + ".rc").c_str(), "w")) {
        std::fprintf(f, "%d\n", rc);
        std::fclose(f);
    }
    ::_exit(rc);
}
