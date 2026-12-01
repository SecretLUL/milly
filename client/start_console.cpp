// milly.exe: console executable (tests, tools, launch scripts in tools/start).
// On Linux this executable also serves as the direct player launcher (./Milly -> main menu).
#include "client/start.h"

#ifndef _WIN32
#include <filesystem>
#include <limits.h>
#include <string>
#include <unistd.h>
#include <vector>
#endif

int main(int argc, char** argv) {
#ifndef _WIN32
    // If assets/ and config/ are not in the current directory, look next to the executable
    // (important when launched from a file manager, desktop shortcut, or another directory).
    std::error_code ec;
    if (!std::filesystem::is_directory("assets", ec) || !std::filesystem::is_directory("config", ec)) {
        char buf[PATH_MAX] = {};
        const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            const std::filesystem::path exeDir = std::filesystem::path(buf).parent_path();
            if (std::filesystem::is_directory(exeDir / "assets", ec) &&
                std::filesystem::is_directory(exeDir / "config", ec)) {
                std::filesystem::current_path(exeDir, ec);
            }
        }
    }

    std::vector<std::string> args;
    for (int i = 0; i < argc; ++i) args.emplace_back(argv[i] ? argv[i] : "");
    if (args.empty()) args.emplace_back("milly");
    std::size_t userArgs = 0;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--after-update") continue;
        if (args[i] == "--wait-pid") {
            if (i + 1 < args.size()) ++i;
            continue;
        }
        ++userArgs;
    }
    if (userArgs == 0) {
        // Direct launch without args: open main menu (same as Milly.exe on Windows).
        args.insert(args.end(), {"--main-menu", "--record", "--output", "output/game"});
    }
    std::vector<char*> ptrs;
    ptrs.reserve(args.size() + 1);
    for (std::string& s : args) ptrs.push_back(s.data());
    ptrs.push_back(nullptr);
    return millyMain(static_cast<int>(args.size()), ptrs.data());
#else
    return millyMain(argc, argv);
#endif
}
