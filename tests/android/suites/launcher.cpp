// The full test on Android (Android 0.100.0): the test app's main. packaging/android/android-tests.sh writes, before each
// start, /sdcard/Download/qbsuites/next-args.txt: the suite's name on the first line (qb_m6_tests), then its arguments,
// one per line, and "--env" lines followed by NAME=VALUE. The launcher opens the suite's library of the app, runs it with
// those arguments (its output into results/<suite>.log), and writes its exit code into results/<suite>.rc.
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
}

int main(int argc, char **argv)
{
    std::vector<std::string> lines;
    std::ifstream file(std::string(kDir) + "/next-args.txt");
    std::string line;
    while (std::getline(file, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (!line.empty())
            lines.push_back(line);
    }
    if (lines.empty())
        return 2;
    const std::string suite = lines[0];
    const std::string base = std::string(kDir) + "/results/" + suite;
    std::FILE *out = std::freopen((base + ".log").c_str(), "w", stdout);
    if (out) {
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        ::dup2(::fileno(stdout), 2);
    }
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
    void *h = ::dlopen(("lib" + suite + ".so").c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (!h) {
        std::printf("launcher: the suite's library cannot be opened: %s\n", ::dlerror());
    } else if (auto run = reinterpret_cast<int (*)(int, char **)>(::dlsym(h, "qb_suite_run"))) {
        rc = run(n, args.data());
    } else {
        std::printf("launcher: the suite's library has no qb_suite_run\n");
    }
    std::fflush(stdout);
    if (std::FILE *f = std::fopen((base + ".rc").c_str(), "w")) {
        std::fprintf(f, "%d\n", rc);
        std::fclose(f);
    }
    ::_exit(rc);
}
