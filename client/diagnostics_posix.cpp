// Absturz- & Freeze-Wächter sowie anonymer Diagnose-Upload für Linux/POSIX.
#include "client/account_client.h"
#include "client/diagnostics.h"
#include "client/message.h"
#include "core/diagnostics_memory.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>

namespace milly {

namespace {

std::mutex g_konfigSperre;
DiagnoseKonfig g_konfig;
std::string g_version;
std::string g_programmName = "milly";
unsigned g_protokoll = 0;
std::string g_gpu;
std::string g_opengl;
std::string g_grafikKurz;

std::atomic<bool> g_uploadErlaubt{false};
std::atomic<const char*> g_phase{"start"};
std::atomic<const char*> g_szene{""};
std::atomic<const char*> g_modus{""};
std::atomic<int> g_welle{0};
std::atomic<std::uint64_t> g_takt{0};
std::atomic<int> g_gegner{0};
std::atomic<int> g_frameMsZehntel{0};
std::atomic<bool> g_fokus{true};
std::atomic<bool> g_minimiert{false};
std::atomic<bool> g_ladeModus{false};
std::atomic<int> g_pauseTiefe{0};
std::atomic<std::int64_t> g_letzterHerzschlagMs{0};

std::atomic<bool> g_waechterStopp{false};
std::thread g_waechterThread;

std::int64_t jetztMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::string zeitStempelDatei() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[80] = {};
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d_%02d%02d%02d",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buf);
}

void schreibeHaengerBericht(std::int64_t stillstandMs) {
    std::string berichtOrdner;
    {
        std::lock_guard<std::mutex> lock(g_konfigSperre);
        berichtOrdner = g_konfig.berichtOrdner.empty() ? "output" : g_konfig.berichtOrdner;
    }
    std::error_code ec;
    std::filesystem::create_directories(berichtOrdner, ec);
    const std::string pfad = berichtOrdner + "/hang_" + zeitStempelDatei() + ".txt";
    std::ofstream aus(pfad, std::ios::binary | std::ios::trunc);
    if (!aus) return;
    aus << "Milly - Hang Report (Linux)\n";
    aus << "Stall duration: " << stillstandMs << " ms\n";
    char kontext[1400] = {};
    fuegeDiagnoseKontextAn(kontext, sizeof kontext);
    if (kontext[0]) aus << kontext;
    char notizen[8192] = {};
    if (kopiereAbsturzNotizen(notizen, sizeof notizen) > 0) {
        aus << "\nRecent log lines:\n" << notizen;
    }
}

void waechterSchleife() {
    bool gemeldet = false;
    while (!g_waechterStopp.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        if (g_waechterStopp.load(std::memory_order_acquire)) break;
        if (istAbsturzBerichtAktiv()) break;
        if (g_ladeModus.load(std::memory_order_acquire) || g_pauseTiefe.load(std::memory_order_acquire) > 0) {
            gemeldet = false;
            continue;
        }
        const std::int64_t letzter = g_letzterHerzschlagMs.load(std::memory_order_acquire);
        if (letzter <= 0) continue;
        int schwelleMs = 8000;
        {
            std::lock_guard<std::mutex> lock(g_konfigSperre);
            if (g_konfig.freezeSchwelleMs > 0) schwelleMs = g_konfig.freezeSchwelleMs;
        }
        const std::int64_t diff = jetztMs() - letzter;
        if (diff >= schwelleMs) {
            if (!gemeldet) {
                gemeldet = true;
                schreibeHaengerBericht(diff);
            }
        } else {
            gemeldet = false;
        }
    }
}

} // namespace

void richteDiagnoseEin(const DiagnoseKonfig& konfig) {
    std::lock_guard<std::mutex> lock(g_konfigSperre);
    g_konfig = konfig;
    g_uploadErlaubt.store(konfig.uploadErlaubt, std::memory_order_release);
}

void setzeDiagnoseUploadErlaubt(bool erlaubt) {
    std::lock_guard<std::mutex> lock(g_konfigSperre);
    g_konfig.uploadErlaubt = erlaubt;
    g_uploadErlaubt.store(erlaubt, std::memory_order_release);
}

void setzeDiagnoseVersion(const std::string& version, const std::string& programmName, unsigned protokoll) {
    std::lock_guard<std::mutex> lock(g_konfigSperre);
    g_version = version;
    g_programmName = programmName;
    g_protokoll = protokoll;
}

void aktualisiereDiagnoseSystem(const std::string& gpu, const std::string& opengl, const std::string& grafikKurz) {
    std::lock_guard<std::mutex> lock(g_konfigSperre);
    g_gpu = gpu;
    g_opengl = opengl;
    g_grafikKurz = grafikKurz;
}

void waechterPhase(const char* phase) {
    g_phase.store(phase ? phase : "", std::memory_order_release);
    g_letzterHerzschlagMs.store(jetztMs(), std::memory_order_release);
}

void waechterHerzschlag(const char* phase, const char* szene, const char* modus, int welle, std::uint64_t takt,
                        int gegner, float frameMs, bool fokus, bool minimiert) {
    g_phase.store(phase ? phase : "", std::memory_order_release);
    g_szene.store(szene ? szene : "", std::memory_order_release);
    g_modus.store(modus ? modus : "", std::memory_order_release);
    g_welle.store(welle, std::memory_order_relaxed);
    g_takt.store(takt, std::memory_order_relaxed);
    g_gegner.store(gegner, std::memory_order_relaxed);
    g_frameMsZehntel.store(static_cast<int>(frameMs * 10.0f), std::memory_order_relaxed);
    g_fokus.store(fokus, std::memory_order_relaxed);
    g_minimiert.store(minimiert, std::memory_order_relaxed);
    g_letzterHerzschlagMs.store(jetztMs(), std::memory_order_release);
}

void setzeWaechterLadeModus(bool aktiv) {
    g_ladeModus.store(aktiv, std::memory_order_release);
    if (!aktiv) g_letzterHerzschlagMs.store(jetztMs(), std::memory_order_release);
}

WaechterPauseGuard::WaechterPauseGuard() {
    g_pauseTiefe.fetch_add(1, std::memory_order_acq_rel);
}

WaechterPauseGuard::~WaechterPauseGuard() {
    g_pauseTiefe.fetch_sub(1, std::memory_order_acq_rel);
    g_letzterHerzschlagMs.store(jetztMs(), std::memory_order_release);
}

void starteFreezeWaechter() {
    if (g_waechterThread.joinable()) return;
    g_waechterStopp.store(false, std::memory_order_release);
    g_letzterHerzschlagMs.store(jetztMs(), std::memory_order_release);
    g_waechterThread = std::thread(waechterSchleife);
}

void stoppeFreezeWaechter() {
    g_waechterStopp.store(true, std::memory_order_release);
    if (g_waechterThread.joinable()) g_waechterThread.join();
}

void pruefeVorherigeSitzungUndMarkiereStart() {
    std::string berichtOrdner;
    {
        std::lock_guard<std::mutex> lock(g_konfigSperre);
        berichtOrdner = g_konfig.berichtOrdner;
    }
    if (berichtOrdner.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(berichtOrdner, ec);
    const std::string marker = berichtOrdner + "/session_active.txt";
    std::ofstream aus(marker, std::ios::binary | std::ios::trunc);
    if (aus) {
        aus << "pid=" << static_cast<unsigned long>(getpid()) << "\n";
        aus << "start=" << zeitStempelDatei() << "\n";
    }
}

void beendeDiagnoseSitzungSauber() {
    std::string berichtOrdner;
    {
        std::lock_guard<std::mutex> lock(g_konfigSperre);
        berichtOrdner = g_konfig.berichtOrdner;
    }
    if (berichtOrdner.empty()) return;
    std::error_code ec;
    std::filesystem::remove(berichtOrdner + "/session_active.txt", ec);
}

bool sendeAusstehendeDiagnosenSynchron(const std::string& ausgangOrdner, const std::string& apiUrl) {
    if (ausgangOrdner.empty() || apiUrl.empty()) return false;
    std::error_code ec;
    if (!std::filesystem::is_directory(ausgangOrdner, ec)) return true;

    std::string gesendetOrdner;
    {
        std::lock_guard<std::mutex> lock(g_konfigSperre);
        gesendetOrdner = g_konfig.gesendetOrdner;
    }

    bool alleOk = true;
    for (const auto& eintrag : std::filesystem::directory_iterator(ausgangOrdner, ec)) {
        if (!eintrag.is_regular_file(ec)) continue;
        if (eintrag.path().extension() != ".json") continue;
        std::ifstream ein(eintrag.path(), std::ios::binary);
        if (!ein) continue;
        std::string inhalt((std::istreambuf_iterator<char>(ein)), std::istreambuf_iterator<char>());
        ein.close();
        if (inhalt.empty()) continue;

        const HttpAntwort ant = httpAnfrage(apiUrl, "POST", "/api/diagnostics", inhalt, {});
        if (ant.verbunden && ant.statusCode >= 200 && ant.statusCode < 300) {
            if (!gesendetOrdner.empty()) {
                std::filesystem::create_directories(gesendetOrdner, ec);
                std::filesystem::rename(eintrag.path(),
                                        std::filesystem::path(gesendetOrdner) / eintrag.path().filename(), ec);
                if (ec) std::filesystem::remove(eintrag.path(), ec);
            } else {
                std::filesystem::remove(eintrag.path(), ec);
            }
        } else {
            alleOk = false;
        }
    }
    return alleOk;
}

void sendeAusstehendeDiagnosenAsync() {
    if (!diagnoseUploadErlaubt()) return;
    std::string ausgangOrdner;
    std::string apiUrl;
    {
        std::lock_guard<std::mutex> lock(g_konfigSperre);
        ausgangOrdner = g_konfig.ausgangOrdner;
        apiUrl = g_konfig.apiUrl;
    }
    if (ausgangOrdner.empty() || apiUrl.empty()) return;
    std::thread([ausgangOrdner, apiUrl]() { sendeAusstehendeDiagnosenSynchron(ausgangOrdner, apiUrl); }).detach();
}

void meldeAusnahmeBericht(const char* quelle, const char* meldung) {
    std::string berichtOrdner;
    {
        std::lock_guard<std::mutex> lock(g_konfigSperre);
        berichtOrdner = g_konfig.berichtOrdner.empty() ? "output" : g_konfig.berichtOrdner;
    }
    std::error_code ec;
    std::filesystem::create_directories(berichtOrdner, ec);
    const std::string pfad = berichtOrdner + "/exception_" + zeitStempelDatei() + ".txt";
    std::ofstream aus(pfad, std::ios::binary | std::ios::trunc);
    if (!aus) return;
    aus << "Milly - Exception Report (Linux)\n";
    aus << "Source: " << (quelle ? quelle : "") << "\n";
    aus << "Message: " << (meldung ? meldung : "") << "\n";
    char kontext[1400] = {};
    fuegeDiagnoseKontextAn(kontext, sizeof kontext);
    if (kontext[0]) aus << kontext;
}

void fuegeDiagnoseKontextAn(char* ziel, std::size_t groesse) {
    if (!ziel || groesse == 0) return;
    const char* phase = g_phase.load(std::memory_order_acquire);
    const char* szene = g_szene.load(std::memory_order_acquire);
    const char* modus = g_modus.load(std::memory_order_acquire);
    std::snprintf(ziel, groesse,
                  "Platform: Linux\nPhase: %s\nScene: %s\nMode: %s\nWave: %d | Tick: %llu | Enemies: %d\n"
                  "Frame: %.1f ms | Focused: %d | Minimized: %d\n",
                  phase ? phase : "", szene ? szene : "", modus ? modus : "",
                  g_welle.load(std::memory_order_relaxed),
                  static_cast<unsigned long long>(g_takt.load(std::memory_order_relaxed)),
                  g_gegner.load(std::memory_order_relaxed),
                  static_cast<double>(g_frameMsZehntel.load(std::memory_order_relaxed)) / 10.0,
                  g_fokus.load(std::memory_order_relaxed) ? 1 : 0,
                  g_minimiert.load(std::memory_order_relaxed) ? 1 : 0);
}

bool diagnoseUploadErlaubt() {
    return g_uploadErlaubt.load(std::memory_order_acquire);
}

void stelleCrashBerichtInAusgangUndSende(const char* lokalTextDatei) {
    (void)lokalTextDatei;
}

bool initSymboleEinmalig() {
    return true;
}

void formatiereAdresseMitSymbol(std::uint64_t adresse, char* ziel, std::size_t groesse) {
    if (!ziel || groesse == 0) return;
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(adresse)), &info) != 0 && info.dli_sname) {
        std::snprintf(ziel, groesse, "0x%llx [%s]", static_cast<unsigned long long>(adresse), info.dli_sname);
    } else {
        std::snprintf(ziel, groesse, "0x%llx", static_cast<unsigned long long>(adresse));
    }
}

} // namespace milly
