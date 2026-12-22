#include "client/diagnostics.h"
#include "client/message.h"
#include "client/text.h"
#include "client/update_start.h"

#include <atomic>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <execinfo.h>
#include <fcntl.h>
#include <limits.h>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

namespace milly {

namespace {

bool g_windowedApp = false;
void* g_window = nullptr;

char g_dir[PATH_MAX] = "";
char g_header[256] = "";
constexpr std::size_t NOTE_CAPACITY = 64 * 1024;
char g_notes[NOTE_CAPACITY];
std::size_t g_noteLength = 0;
std::mutex g_noteLock;
std::atomic<int> g_reportActive{0};

const char* signalName(int sig) {
    switch (sig) {
    case SIGSEGV: return "Invalid memory access (SIGSEGV)";
    case SIGBUS: return "Bus error (SIGBUS)";
    case SIGFPE: return "Arithmetic error / division by zero (SIGFPE)";
    case SIGILL: return "Illegal instruction (SIGILL)";
    case SIGABRT: return "Process aborted (SIGABRT)";
    default: return "Unknown signal";
    }
}

void writeFd(int fd, const char* text) {
    if (fd < 0 || !text) return;
    const std::size_t n = std::strlen(text);
    std::size_t written = 0;
    while (written < n) {
        const ssize_t r = write(fd, text + written, n - written);
        if (r <= 0) break;
        written += static_cast<std::size_t>(r);
    }
}

void crashSignalHandler(int sig) {
    if (g_reportActive.exchange(1, std::memory_order_acq_rel) != 0) {
        _exit(128 + sig);
    }

    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);

    if (g_dir[0]) mkdir(g_dir, 0755);
    char textFile[PATH_MAX + 96] = {};
    std::snprintf(textFile, sizeof textFile, "%s/crash_%04d-%02d-%02d_%02d%02d%02d.txt",
                  g_dir[0] ? g_dir : ".", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);

    const int fd = open(textFile, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd >= 0) {
        writeFd(fd, "Milly - Crash Report (Linux)\n");
        char line[512] = {};
        std::snprintf(line, sizeof line, "Time: %04d-%02d-%02d %02d:%02d:%02d\n",
                      tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
        writeFd(fd, line);
        if (g_header[0]) {
            writeFd(fd, g_header);
            writeFd(fd, "\n");
        }
        char contextBuf[1400] = {};
        appendDiagnosticsContext(contextBuf, sizeof contextBuf);
        if (contextBuf[0]) writeFd(fd, contextBuf);

        std::snprintf(line, sizeof line, "Reason: %s (Signal %d)\n\nCall stack:\n", signalName(sig), sig);
        writeFd(fd, line);

        void* frames[48] = {};
        const int nFrames = backtrace(frames, 48);
        if (nFrames > 0) backtrace_symbols_fd(frames, nFrames, fd);

        if (g_noteLength > 0) {
            writeFd(fd, "\nRecent log lines:\n");
            const std::size_t len = g_noteLength < NOTE_CAPACITY ? g_noteLength : NOTE_CAPACITY;
            std::size_t written = 0;
            while (written < len) {
                const ssize_t r = write(fd, g_notes + written, len - written);
                if (r <= 0) break;
                written += static_cast<std::size_t>(r);
            }
        }
        close(fd);
    }

    char message[PATH_MAX + 160] = {};
    std::snprintf(message, sizeof message, "\n[Milly] Crash (%s). Report saved: %s\n",
                  signalName(sig), textFile);
    writeFd(STDERR_FILENO, message);

    // Restore default signal handler and re-raise.
    std::signal(sig, SIG_DFL);
    raise(sig);
    _exit(128 + sig);
}

void terminateHandler() {
    crashNote("ERROR: std::terminate was called.");
    std::abort();
}

} // namespace

void setWindowedApp(bool on) {
    g_windowedApp = on;
}

bool isWindowedApp() {
    return g_windowedApp;
}

void setMessageWindow(void* window) {
    g_window = window;
}

void clearAlwaysOnTop(void* window) {
    (void)window;
}

void waitForDwmVblank() {}

void sleepPreciseMicroseconds(long long usec) {
    if (usec <= 0) return;
    struct timespec ts{};
    ts.tv_sec = static_cast<time_t>(usec / 1000000LL);
    ts.tv_nsec = static_cast<long>((usec % 1000000LL) * 1000LL);
    nanosleep(&ts, nullptr);
}

void reportError(const std::string& text) {
    std::fprintf(stderr, "ERROR: %s\n", text.c_str());
    std::fflush(stderr);
    crashNote(("ERROR: " + text).c_str());
}

void showNoticeDialog(const std::string& title, const std::string& text) {
    std::fprintf(stderr, "NOTICE (%s): %s\n", title.c_str(), text.c_str());
    std::fflush(stderr);
    crashNote(("NOTICE: " + text).c_str());
}

void reportErrorF(const char* format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    reportError(text);
}

void initCrashReport(const std::string& dir) {
    std::snprintf(g_dir, sizeof g_dir, "%s", dir.c_str());
#if !defined(__SANITIZE_ADDRESS__)
    std::set_terminate(terminateHandler);
    struct sigaction sa{};
    sa.sa_handler = crashSignalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESETHAND;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    sigaction(SIGFPE, &sa, nullptr);
    sigaction(SIGILL, &sa, nullptr);
    sigaction(SIGABRT, &sa, nullptr);
#endif
}

void crashNote(const char* line) {
    if (!line || !*line) return;
    std::lock_guard<std::mutex> lock(g_noteLock);
    const std::size_t n = std::strlen(line);
    if (n + 2 >= NOTE_CAPACITY) return;
    if (g_noteLength + n + 1 >= NOTE_CAPACITY) {
        const std::size_t keep = NOTE_CAPACITY / 2;
        if (g_noteLength > keep) {
            std::memmove(g_notes, g_notes + (g_noteLength - keep), keep);
            g_noteLength = keep;
        } else {
            g_noteLength = 0;
        }
    }
    std::memcpy(g_notes + g_noteLength, line, n);
    g_noteLength += n;
    g_notes[g_noteLength++] = '\n';
}

void crashHeader(const char* line) {
    if (!line) return;
    std::snprintf(g_header, sizeof g_header, "%s", line);
}

[[noreturn]] void triggerIntentionalCrash() {
    volatile int* nullPtr = nullptr;
    *nullPtr = 42;
    std::abort();
}

bool isCrashReportActive() {
    return g_reportActive.load(std::memory_order_acquire) != 0;
}

std::size_t copyCrashNotes(char* dest, std::size_t size) {
    if (!dest || size == 0) return 0;
    std::lock_guard<std::mutex> lock(g_noteLock);
    const std::size_t n = g_noteLength < (size - 1) ? g_noteLength : (size - 1);
    if (n > 0) std::memcpy(dest, g_notes + (g_noteLength - n), n);
    dest[n] = '\0';
    return n;
}

} // namespace milly
