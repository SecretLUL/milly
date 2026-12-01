// Neustart des eigenen Programms und Single-Instance-Schutz unter Linux/POSIX.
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

int g_instanzLockFd = -1;

std::string ermittleEigenenExePfad() {
    char buf[PATH_MAX] = {};
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return std::string(buf);
    }
    return {};
}

std::string berechneInstanzLockPfad() {
    std::string ordner = ermittleEigenenExePfad();
    if (!ordner.empty()) {
        const std::size_t strich = ordner.find_last_of('/');
        if (strich != std::string::npos) ordner.resize(strich);
    }
    if (ordner.empty()) {
        char cwd[PATH_MAX] = {};
        if (getcwd(cwd, sizeof(cwd)) != nullptr) ordner = cwd;
        else ordner = ".";
    }

    while (ordner.size() > 1 && ordner.back() == '/') ordner.pop_back();

    // Zwei 64-Bit-FNV-1a-Hashes (128 Bit gesamt), passend zur Windows-Variante.
    std::uint64_t h1 = 14695981039346656037ULL;
    std::uint64_t h2 = 1099511628211ULL ^ 0x9E3779B97F4A7C15ULL;
    for (unsigned char c : ordner) {
        const std::uint64_t v = static_cast<std::uint64_t>(c);
        h1 ^= v;
        h1 *= 1099511628211ULL;
        h2 ^= (v + 0x517CC1B727220A95ULL);
        h2 *= 1099511628211ULL;
    }
    char pfad[128] = {};
    std::snprintf(pfad, sizeof pfad, "/tmp/milly_instanz_%016llx%016llx.lock",
                  static_cast<unsigned long long>(h1), static_cast<unsigned long long>(h2));
    return std::string(pfad);
}

std::vector<std::string> leseEigeneArgumente() {
    std::vector<std::string> args;
    std::ifstream ein("/proc/self/cmdline", std::ios::binary);
    if (!ein) return args;
    std::string daten((std::istreambuf_iterator<char>(ein)), std::istreambuf_iterator<char>());
    std::size_t start = 0;
    while (start < daten.size()) {
        const std::size_t ende = daten.find('\0', start);
        if (ende == std::string::npos) {
            args.push_back(daten.substr(start));
            break;
        }
        args.push_back(daten.substr(start, ende - start));
        start = ende + 1;
    }
    return args;
}

} // namespace

void warteAufElternProzess(std::uint32_t pid, int maxWarteMs) {
    if (pid == 0 || pid == static_cast<std::uint32_t>(getpid())) return;
    const auto frist = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxWarteMs > 0 ? maxWarteMs : 0);
    while (std::chrono::steady_clock::now() < frist) {
        if (kill(static_cast<pid_t>(pid), 0) != 0 && errno == ESRCH) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
}

bool sperreSpielInstanz(bool warteAufVorgaenger) {
    if (g_instanzLockFd >= 0) return true;
    const std::string pfad = berechneInstanzLockPfad();
    const int fd = open(pfad.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd < 0) return true; // Fail-open bei ungewöhnlichen Dateirechten

    const auto frist = std::chrono::steady_clock::now() + std::chrono::milliseconds(warteAufVorgaenger ? 6000 : 0);
    for (;;) {
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
            g_instanzLockFd = fd;
            return true;
        }
        if (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR) {
            close(fd);
            return true;
        }
        if (std::chrono::steady_clock::now() >= frist) {
            close(fd);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
}

void gibSpielInstanzFrei() {
    if (g_instanzLockFd >= 0) {
        flock(g_instanzLockFd, LOCK_UN);
        close(g_instanzLockFd);
        g_instanzLockFd = -1;
    }
}

bool starteProgrammNeu(const char* zusatz) {
    const std::string pfad = ermittleEigenenExePfad();
    if (pfad.empty()) return false;

    const std::vector<std::string> rohArgs = leseEigeneArgumente();
    std::vector<std::string> neuArgs;
    neuArgs.push_back(rohArgs.empty() ? pfad : rohArgs[0]);
    for (std::size_t i = 1; i < rohArgs.size(); ++i) {
        if (rohArgs[i] == "--nach-update") continue;
        if (rohArgs[i] == "--warte-pid") {
            if (i + 1 < rohArgs.size()) ++i;
            continue;
        }
        neuArgs.push_back(rohArgs[i]);
    }
    neuArgs.push_back("--warte-pid");
    neuArgs.push_back(std::to_string(static_cast<unsigned long>(getpid())));
    if (zusatz && *zusatz) {
        neuArgs.emplace_back(zusatz);
    }

    std::vector<char*> argv;
    argv.reserve(neuArgs.size() + 1);
    for (std::string& a : neuArgs) argv.push_back(a.data());
    argv.push_back(nullptr);

    const pid_t kind = fork();
    if (kind < 0) return false;
    if (kind == 0) {
        execv(pfad.c_str(), argv.data());
        _exit(127);
    }
    return true;
}

} // namespace milly
