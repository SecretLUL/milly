// Application self-restart and single-instance protection on Linux/POSIX.
#include "client/update_start.h"

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <limits.h>
#include <signal.h>
#include <string>
#include <sys/file.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace milly {

namespace {

int g_instanceLockFd = -1;

std::string getSelfExePath() {
    char buf[PATH_MAX] = {};
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return std::string(buf);
    }
    return {};
}

std::string computeInstanceLockPath() {
    std::string dir = getSelfExePath();
    if (!dir.empty()) {
        const std::size_t slash = dir.find_last_of('/');
        if (slash != std::string::npos) dir.resize(slash);
    }
    if (dir.empty()) {
        char cwd[PATH_MAX] = {};
        if (getcwd(cwd, sizeof(cwd)) != nullptr) dir = cwd;
        else dir = ".";
    }

    while (dir.size() > 1 && dir.back() == '/') dir.pop_back();

    // Two 64-bit FNV-1a hashes (128 bits total), matching the Windows variant.
    std::uint64_t h1 = 14695981039346656037ULL;
    std::uint64_t h2 = 1099511628211ULL ^ 0x9E3779B97F4A7C15ULL;
    for (unsigned char c : dir) {
        const std::uint64_t v = static_cast<std::uint64_t>(c);
        h1 ^= v;
        h1 *= 1099511628211ULL;
        h2 ^= (v + 0x517CC1B727220A95ULL);
        h2 *= 1099511628211ULL;
    }
    char path[128] = {};
    std::snprintf(path, sizeof path, "/tmp/milly_instance_%016llx%016llx.lock",
                  static_cast<unsigned long long>(h1), static_cast<unsigned long long>(h2));
    return std::string(path);
}

std::vector<std::string> readOwnArgs() {
    std::vector<std::string> args;
    std::ifstream in("/proc/self/cmdline", std::ios::binary);
    if (!in) return args;
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::size_t start = 0;
    while (start < data.size()) {
        const std::size_t end = data.find('\0', start);
        if (end == std::string::npos) {
            args.push_back(data.substr(start));
            break;
        }
        args.push_back(data.substr(start, end - start));
        start = end + 1;
    }
    return args;
}

} // namespace

void waitForParentProcess(std::uint32_t pid, int maxWaitMs) {
    if (pid == 0 || pid == static_cast<std::uint32_t>(getpid())) return;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxWaitMs > 0 ? maxWaitMs : 0);
    while (std::chrono::steady_clock::now() < deadline) {
        if (kill(static_cast<pid_t>(pid), 0) != 0 && errno == ESRCH) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
}

bool lockGameInstance(bool waitForPrevious) {
    if (g_instanceLockFd >= 0) return true;
    const std::string path = computeInstanceLockPath();
    const int fd = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd < 0) return true; // Fail-open on unusual file permissions

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(waitForPrevious ? 6000 : 0);
    for (;;) {
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
            g_instanceLockFd = fd;
            return true;
        }
        if (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR) {
            close(fd);
            return true;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            close(fd);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
}

void releaseGameInstance() {
    if (g_instanceLockFd >= 0) {
        flock(g_instanceLockFd, LOCK_UN);
        close(g_instanceLockFd);
        g_instanceLockFd = -1;
    }
}

bool restartApplication(const char* extraArg) {
    const std::string path = getSelfExePath();
    if (path.empty()) return false;

    const std::vector<std::string> rawArgs = readOwnArgs();
    std::vector<std::string> newArgs;
    newArgs.push_back(rawArgs.empty() ? path : rawArgs[0]);
    for (std::size_t i = 1; i < rawArgs.size(); ++i) {
        if (rawArgs[i] == "--after-update") continue;
        if (rawArgs[i] == "--wait-pid") {
            if (i + 1 < rawArgs.size()) ++i;
            continue;
        }
        newArgs.push_back(rawArgs[i]);
    }
    newArgs.push_back("--wait-pid");
    newArgs.push_back(std::to_string(static_cast<unsigned long>(getpid())));
    if (extraArg && *extraArg) {
        newArgs.emplace_back(extraArg);
    }

    std::vector<char*> argv;
    argv.reserve(newArgs.size() + 1);
    for (std::string& a : newArgs) argv.push_back(a.data());
    argv.push_back(nullptr);

    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        execv(path.c_str(), argv.data());
        _exit(127);
    }
    return true;
}

} // namespace milly
