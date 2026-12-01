#include "client/diagnose.h"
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

bool g_fensterProgramm = false;
void* g_fenster = nullptr;

char g_ordner[PATH_MAX] = "";
char g_kopf[256] = "";
constexpr std::size_t NOTIZ_PLATZ = 64 * 1024;
char g_notizen[NOTIZ_PLATZ];
std::size_t g_notizLaenge = 0;
std::mutex g_notizSperre;
std::atomic<int> g_berichtLaeuft{0};

const char* signalName(int sig) {
    switch (sig) {
    case SIGSEGV: return "Zugriff auf ungueltigen Speicher (SIGSEGV)";
    case SIGBUS: return "Bus-Fehler (SIGBUS)";
    case SIGFPE: return "Rechenfehler / Division durch null (SIGFPE)";
    case SIGILL: return "Ungueltiger Befehl (SIGILL)";
    case SIGABRT: return "Programmabbruch (SIGABRT)";
    default: return "Unbekanntes Signal";
    }
}

void schreibeFd(int fd, const char* text) {
    if (fd < 0 || !text) return;
    const std::size_t n = std::strlen(text);
    std::size_t geschrieben = 0;
    while (geschrieben < n) {
        const ssize_t r = write(fd, text + geschrieben, n - geschrieben);
        if (r <= 0) break;
        geschrieben += static_cast<std::size_t>(r);
    }
}

void absturzSignalHandler(int sig) {
    if (g_berichtLaeuft.exchange(1, std::memory_order_acq_rel) != 0) {
        _exit(128 + sig);
    }

    const std::time_t jetzt = std::time(nullptr);
    std::tm tm{};
    localtime_r(&jetzt, &tm);

    if (g_ordner[0]) mkdir(g_ordner, 0755);
    char textDatei[PATH_MAX + 96] = {};
    std::snprintf(textDatei, sizeof textDatei, "%s/absturz_%04d-%02d-%02d_%02d%02d%02d.txt",
                  g_ordner[0] ? g_ordner : ".", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);

    const int fd = open(textDatei, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd >= 0) {
        schreibeFd(fd, "Milly - Absturzbericht (Linux)\n");
        char zeile[512] = {};
        std::snprintf(zeile, sizeof zeile, "Zeit: %02d.%02d.%04d %02d:%02d:%02d\n",
                      tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900, tm.tm_hour, tm.tm_min, tm.tm_sec);
        schreibeFd(fd, zeile);
        if (g_kopf[0]) {
            schreibeFd(fd, g_kopf);
            schreibeFd(fd, "\n");
        }
        char kontextBuf[1400] = {};
        fuegeDiagnoseKontextAn(kontextBuf, sizeof kontextBuf);
        if (kontextBuf[0]) schreibeFd(fd, kontextBuf);

        std::snprintf(zeile, sizeof zeile, "Grund: %s (Signal %d)\n\nAufrufkette:\n", signalName(sig), sig);
        schreibeFd(fd, zeile);

        void* frames[48] = {};
        const int nFrames = backtrace(frames, 48);
        if (nFrames > 0) backtrace_symbols_fd(frames, nFrames, fd);

        if (g_notizLaenge > 0) {
            schreibeFd(fd, "\nLetzte Protokollzeilen:\n");
            const std::size_t laenge = g_notizLaenge < NOTIZ_PLATZ ? g_notizLaenge : NOTIZ_PLATZ;
            std::size_t geschrieben = 0;
            while (geschrieben < laenge) {
                const ssize_t r = write(fd, g_notizen + geschrieben, laenge - geschrieben);
                if (r <= 0) break;
                geschrieben += static_cast<std::size_t>(r);
            }
        }
        close(fd);
    }

    char meldung[PATH_MAX + 160] = {};
    std::snprintf(meldung, sizeof meldung, "\n[Milly] Absturz (%s). Bericht gespeichert: %s\n",
                  signalName(sig), textDatei);
    schreibeFd(STDERR_FILENO, meldung);

    // Standard-Signalverhalten wiederherstellen und erneut auslösen.
    std::signal(sig, SIG_DFL);
    raise(sig);
    _exit(128 + sig);
}

void terminateBehandler() {
    absturzNotiz("FEHLER: std::terminate wurde aufgerufen.");
    std::abort();
}

} // namespace

void setzeFensterProgramm(bool an) {
    g_fensterProgramm = an;
}

bool istFensterProgramm() {
    return g_fensterProgramm;
}

void setzeMeldungsFenster(void* fenster) {
    g_fenster = fenster;
}

void entferneImmerImVordergrund(void* fenster) {
    (void)fenster;
}

void meldeFehler(const std::string& text) {
    std::fprintf(stderr, "FEHLER: %s\n", text.c_str());
    std::fflush(stderr);
    absturzNotiz(("FEHLER: " + text).c_str());
}

void meldeHinweisFenster(const std::string& titel, const std::string& text) {
    std::fprintf(stderr, "HINWEIS (%s): %s\n", titel.c_str(), text.c_str());
    std::fflush(stderr);
    absturzNotiz(("HINWEIS: " + text).c_str());
}

void meldeFehlerF(const char* format, ...) {
    char text[2048];
    va_list argumente;
    va_start(argumente, format);
    std::vsnprintf(text, sizeof text, format, argumente);
    va_end(argumente);
    meldeFehler(text);
}

void richteAbsturzberichtEin(const std::string& ordner) {
    std::snprintf(g_ordner, sizeof g_ordner, "%s", ordner.c_str());
#if !defined(__SANITIZE_ADDRESS__)
    std::set_terminate(terminateBehandler);
    struct sigaction sa{};
    sa.sa_handler = absturzSignalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESETHAND;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    sigaction(SIGFPE, &sa, nullptr);
    sigaction(SIGILL, &sa, nullptr);
    sigaction(SIGABRT, &sa, nullptr);
#endif
}

void absturzNotiz(const char* zeile) {
    if (!zeile || !*zeile) return;
    std::lock_guard<std::mutex> sperre(g_notizSperre);
    const std::size_t n = std::strlen(zeile);
    if (n + 2 >= NOTIZ_PLATZ) return;
    if (g_notizLaenge + n + 1 >= NOTIZ_PLATZ) {
        const std::size_t behalten = NOTIZ_PLATZ / 2;
        if (g_notizLaenge > behalten) {
            std::memmove(g_notizen, g_notizen + (g_notizLaenge - behalten), behalten);
            g_notizLaenge = behalten;
        } else {
            g_notizLaenge = 0;
        }
    }
    std::memcpy(g_notizen + g_notizLaenge, zeile, n);
    g_notizLaenge += n;
    g_notizen[g_notizLaenge++] = '\n';
}

void absturzKopfzeile(const char* zeile) {
    if (!zeile) return;
    std::snprintf(g_kopf, sizeof g_kopf, "%s", zeile);
}

[[noreturn]] void stuerzeAbsichtlichAb() {
    volatile int* nullZeiger = nullptr;
    *nullZeiger = 42;
    std::abort();
}

bool istAbsturzBerichtAktiv() {
    return g_berichtLaeuft.load(std::memory_order_acquire) != 0;
}

std::size_t kopiereAbsturzNotizen(char* ziel, std::size_t groesse) {
    if (!ziel || groesse == 0) return 0;
    std::lock_guard<std::mutex> sperre(g_notizSperre);
    const std::size_t n = g_notizLaenge < (groesse - 1) ? g_notizLaenge : (groesse - 1);
    if (n > 0) std::memcpy(ziel, g_notizen + (g_notizLaenge - n), n);
    ziel[n] = '\0';
    return n;
}

} // namespace milly
