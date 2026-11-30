#include "darstellung/diagnose.h"

#include "darstellung/konto_client.h"
#include "darstellung/meldung.h"
#include "kern/diagnose_speicher.h"
#include "kern/konto_api.h"
#include "kern/text_hilfe.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define PSAPI_VERSION 2
#include <windows.h>
#include <bcrypt.h>
#include <dbghelp.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <vector>

namespace milly {

namespace {

inline constexpr int MAX_STACK_FRAMES = 48;
inline constexpr int MAX_FREEZE_PRO_SITZUNG = 3;
inline constexpr ULONGLONG FREEZE_COOLDOWN_MS = 60000ULL;
inline constexpr ULONGLONG FREEZE_PROBE_ABSTAND_MS = 500ULL;
inline constexpr std::size_t MAX_UPLOAD_BERICHT_BYTES = 48 * 1024;
inline constexpr int MAX_GESENDETE_BEHALTEN = 20;

// Konfiguration & Basisdaten in festen Puffern, damit der Absturzfilter ohne Heap darauf zugreifen kann.
char g_berichtOrdner[MAX_PATH] = "ergebnisse";
char g_ausgangOrdner[MAX_PATH] = "ergebnisse\\diagnose_ausgang";
char g_gesendetOrdner[MAX_PATH] = "";
char g_apiUrl[256] = "";
char g_versionStr[128] = "Entwicklung";
char g_programmStr[64] = "milly.exe";
char g_sitzungId[16] = "00000000";
char g_gpuStr[192] = "unbekannt";
char g_openglStr[128] = "unbekannt";
char g_grafikStr[192] = "";
char g_osStr[128] = "Windows";
char g_peInfoStr[96] = "";
unsigned g_protokollVersion = 0;

std::atomic<bool> g_uploadErlaubt{false};
std::atomic<int> g_freezeSchwelleMs{8000};
std::atomic<bool> g_ladeModus{false};
std::atomic<int> g_pauseTiefe{0};

// Lock-free Herzschlag & Phasen-Zustand (vom Hauptthread aktualisiert, vom Watchdog / Crash-Handler gelesen).
std::atomic<const char*> g_phase{"start"};
std::atomic<const char*> g_szene{"unbekannt"};
std::atomic<const char*> g_modus{"offline"};
std::atomic<int> g_welle{0};
std::atomic<std::uint64_t> g_takt{0};
std::atomic<int> g_gegner{0};
std::atomic<int> g_frameMsX100{0};
std::atomic<bool> g_fokus{true};
std::atomic<bool> g_minimiert{false};
std::atomic<ULONGLONG> g_herzschlagMs{0};

// Watchdog- & Symbol-Zustand.
std::atomic<int> g_symStatus{0}; // 0 = nicht init, 1 = laeuft, 2 = bereit
CRITICAL_SECTION g_dbgHelpSperre;
bool g_dbgHelpSperreBereit = false;

HANDLE g_hauptThread = nullptr;
DWORD g_hauptThreadId = 0;
HANDLE g_waechterThread = nullptr;
HANDLE g_stopEvent = nullptr;
std::atomic<bool> g_waechterStopp{false};
std::atomic<bool> g_sitzungGestartet{false};

// Async-Upload-Thread (sauber bei Beenden einsammelbar).
std::mutex g_uploadMutex;
std::thread g_uploadThread;
std::atomic<bool> g_uploadLaeuft{false};

// Puffer ausschließlich für den einmaligen Absturz-Berichtspfad (g_berichtLaeuft == 1).
char g_crashLeseBuf[60 * 1024];

void sicherKopiere(char* ziel, std::size_t groesse, const char* quelle) {
    if (!ziel || groesse == 0) return;
    if (!quelle) {
        ziel[0] = '\0';
        return;
    }
    std::snprintf(ziel, groesse, "%s", quelle);
}

void erzeugeOrdnerRekursivA(const char* pfad) {
    if (!pfad || !*pfad) return;
    char buf[MAX_PATH];
    std::snprintf(buf, sizeof buf, "%s", pfad);
    for (std::size_t i = 0; buf[i] != '\0'; ++i) {
        if ((buf[i] == '\\' || buf[i] == '/') && i > 0 && buf[i - 1] != ':') {
            const char alt = buf[i];
            buf[i] = '\0';
            CreateDirectoryA(buf, nullptr);
            buf[i] = alt;
        }
    }
    CreateDirectoryA(buf, nullptr);
}

void waehleZufallsSitzungId() {
    std::uint8_t bytes[4] = {};
    if (BCryptGenRandom(nullptr, bytes, sizeof bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        const ULONGLONG t = GetTickCount64() ^ (static_cast<ULONGLONG>(GetCurrentProcessId()) * 2654435761ULL);
        bytes[0] = static_cast<std::uint8_t>(t);
        bytes[1] = static_cast<std::uint8_t>(t >> 8);
        bytes[2] = static_cast<std::uint8_t>(t >> 16);
        bytes[3] = static_cast<std::uint8_t>(t >> 24);
    }
    std::snprintf(g_sitzungId, sizeof g_sitzungId, "%02x%02x%02x%02x",
                  static_cast<unsigned>(bytes[0]), static_cast<unsigned>(bytes[1]),
                  static_cast<unsigned>(bytes[2]), static_cast<unsigned>(bytes[3]));
}

void ermittleSystemBasisEinmalig() {
    static std::atomic<bool> erledigt{false};
    if (erledigt.exchange(true)) return;

    waehleZufallsSitzungId();

    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW osv{};
    osv.dwOSVersionInfoSize = sizeof osv;
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
        if (fn && fn(&osv) == 0) {
            const bool win11 = osv.dwMajorVersion == 10 && osv.dwBuildNumber >= 22000;
            std::snprintf(g_osStr, sizeof g_osStr, "Windows %lu.%lu Build %lu%s",
                          static_cast<unsigned long>(win11 ? 11 : osv.dwMajorVersion),
                          static_cast<unsigned long>(osv.dwMinorVersion),
                          static_cast<unsigned long>(osv.dwBuildNumber),
                          win11 ? " (Win11)" : "");
        }
    }

    DWORD peTimestamp = 0;
    DWORD peImageSize = 0;
    if (HMODULE mod = GetModuleHandleA(nullptr)) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(mod);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const auto* nt =
                reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const char*>(mod) + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                peTimestamp = nt->FileHeader.TimeDateStamp;
                peImageSize = nt->OptionalHeader.SizeOfImage;
            }
        }
    }
    std::snprintf(g_peInfoStr, sizeof g_peInfoStr, "ts=0x%08lx size=0x%lx",
                  static_cast<unsigned long>(peTimestamp), static_cast<unsigned long>(peImageSize));
}

void formatiereAdresseOhneLock(DWORD64 adresse, char* ziel, std::size_t groesse, bool mitSymbolen) {
    char modulBuf[160] = {};
    HMODULE modul = nullptr;
    char pfad[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(adresse), &modul) &&
        modul) {
        GetModuleFileNameA(modul, pfad, sizeof pfad);
        const char* name = std::strrchr(pfad, '\\');
        name = name ? name + 1 : pfad;
        std::snprintf(modulBuf, sizeof modulBuf, "%s + 0x%llx", name,
                      static_cast<unsigned long long>(adresse - reinterpret_cast<DWORD64>(modul)));
    } else {
        std::snprintf(modulBuf, sizeof modulBuf, "0x%016llx", static_cast<unsigned long long>(adresse));
    }

    if (mitSymbolen && g_symStatus.load() == 2) {
        alignas(SYMBOL_INFO) char symMem[sizeof(SYMBOL_INFO) + 256] = {};
        auto* sym = reinterpret_cast<SYMBOL_INFO*>(symMem);
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 255;
        DWORD64 symDisp = 0;
        if (SymFromAddr(GetCurrentProcess(), adresse, &symDisp, sym)) {
            IMAGEHLP_LINE64 line{};
            line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);
            DWORD lineDisp = 0;
            if (SymGetLineFromAddr64(GetCurrentProcess(), adresse, &lineDisp, &line) && line.FileName) {
                const char* fn = std::strrchr(line.FileName, '\\');
                fn = fn ? fn + 1 : line.FileName;
                std::snprintf(ziel, groesse, "%s [%s (%s:%lu)]", modulBuf, sym->Name, fn,
                              static_cast<unsigned long>(line.LineNumber));
                return;
            }
            std::snprintf(ziel, groesse, "%s [%s+0x%llx]", modulBuf, sym->Name,
                          static_cast<unsigned long long>(symDisp));
            return;
        }
    }
    std::snprintf(ziel, groesse, "%s", modulBuf);
}

void loescheSitzungsMarkerIntern() {
    if (g_berichtOrdner[0] == '\0') return;
    char pfad[MAX_PATH + 32];
    std::snprintf(pfad, sizeof pfad, "%s\\sitzung_aktiv.txt", g_berichtOrdner);
    DeleteFileA(pfad);
}

bool istPidLebendeMilly(DWORD pid) {
    if (pid == 0 || pid == GetCurrentProcessId()) return false;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    DWORD exitCode = 0;
    const bool nochAktiv = GetExitCodeProcess(h, &exitCode) && exitCode == STILL_ACTIVE;
    if (!nochAktiv) {
        CloseHandle(h);
        return false;
    }
    wchar_t bild[MAX_PATH] = {};
    DWORD len = MAX_PATH;
    bool istMilly = true;
    if (QueryFullProcessImageNameW(h, 0, bild, &len) && len > 0) {
        std::wstring s(bild, len);
        for (wchar_t& c : s) {
            if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
        }
        istMilly = (s.find(L"milly") != std::wstring::npos);
    }
    CloseHandle(h);
    return istMilly;
}

bool erfasseFremdThreadStack(HANDLE thread, DWORD64* frames, int maxFrames, int* anzahlOut, double* cpuMsOut) {
    *anzahlOut = 0;
    *cpuMsOut = 0.0;
    FILETIME ct{}, et{}, kt{}, ut{};
    if (GetThreadTimes(thread, &ct, &et, &kt, &ut)) {
        const ULONGLONG k = (static_cast<ULONGLONG>(kt.dwHighDateTime) << 32) | kt.dwLowDateTime;
        const ULONGLONG u = (static_cast<ULONGLONG>(ut.dwHighDateTime) << 32) | ut.dwLowDateTime;
        *cpuMsOut = static_cast<double>(k + u) * 1.0e-4;
    }
    if (SuspendThread(thread) == static_cast<DWORD>(-1)) return false;

    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    int n = 0;
    if (GetThreadContext(thread, &ctx)) {
        STACKFRAME64 rahmen{};
        rahmen.AddrPC.Offset = ctx.Rip;
        rahmen.AddrPC.Mode = AddrModeFlat;
        rahmen.AddrFrame.Offset = ctx.Rbp;
        rahmen.AddrFrame.Mode = AddrModeFlat;
        rahmen.AddrStack.Offset = ctx.Rsp;
        rahmen.AddrStack.Mode = AddrModeFlat;
        const HANDLE prozess = GetCurrentProcess();
        for (int i = 0; i < maxFrames; ++i) {
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, prozess, thread, &rahmen, &ctx, nullptr,
                             SymFunctionTableAccess64, SymGetModuleBase64, nullptr) ||
                rahmen.AddrPC.Offset == 0) {
                break;
            }
            frames[n++] = rahmen.AddrPC.Offset;
        }
    }
    ResumeThread(thread);
    *anzahlOut = n;
    return n > 0;
}

std::string erstelleVersionText() {
    std::string v = g_versionStr[0] ? std::string(g_versionStr) : std::string("Entwicklung");
    v += " | ";
    v += g_programmStr;
    v += " | v";
    v += std::to_string(g_protokollVersion);
    if (g_peInfoStr[0]) {
        v += " | ";
        v += g_peInfoStr;
    }
    return v;
}

void schreibeFreezeBericht(ULONGLONG freezeDauerMs, double cpuDeltaMs,
                           const DWORD64* frames1, int n1,
                           const DWORD64* frames2, int n2) {
    const char* art = cpuDeltaMs >= 250.0
                          ? "CPU-Aktiv (Endlosschleife / hohe CPU-Last)"
                          : (cpuDeltaMs <= 30.0
                                 ? "Blockiert (Deadlock / Warten auf GPU, Treiber, Audio oder Netz)"
                                 : "Stark stockend / teilweise aktiv");

    char kontext[1400] = {};
    fuegeDiagnoseKontextAn(kontext, sizeof kontext);

    char notizPuffer[24 * 1024] = {};
    const std::size_t notizLen = kopiereAbsturzNotizen(notizPuffer, sizeof notizPuffer);

    std::ostringstream aus;
    SYSTEMTIME zeit{};
    GetLocalTime(&zeit);

    aus << "Milly - Freeze-Bericht\r\n"
        << "Zeit: ";
    {
        char tb[48];
        std::snprintf(tb, sizeof tb, "%02u.%02u.%04u %02u:%02u:%02u",
                      zeit.wDay, zeit.wMonth, zeit.wYear, zeit.wHour, zeit.wMinute, zeit.wSecond);
        aus << tb << "\r\n";
    }
    aus << kontext << "\r\n"
        << "Freeze-Dauer bis Erkennung: " << static_cast<unsigned long long>(freezeDauerMs) << " ms\r\n"
        << "Freeze-Art: " << art << " (CPU-Zeit in 500 ms: " << static_cast<int>(cpuDeltaMs + 0.5) << " ms)\r\n\r\n";

    auto schreibeProbe = [&](const char* titel, const DWORD64* frames, int anzahl) {
        aus << titel << " (" << anzahl << " Frames, innen zuerst):\r\n";
        if (anzahl <= 0) {
            aus << "  (kein Stacktrace verfuegbar)\r\n";
            return;
        }
        for (int i = 0; i < anzahl; ++i) {
            char addrBuf[320] = {};
            formatiereAdresseMitSymbol(static_cast<std::uint64_t>(frames[i]), addrBuf, sizeof addrBuf);
            char nr[16];
            std::snprintf(nr, sizeof nr, "  %2d  ", i);
            aus << nr << addrBuf << "\r\n";
        }
    };

    schreibeProbe("Probe 1", frames1, n1);
    aus << "\r\n";
    schreibeProbe("Probe 2 (+500 ms)", frames2, n2);
    aus << "\r\nLetzte Zeilen des Protokolls:\r\n";
    if (notizLen > 0) aus.write(notizPuffer, static_cast<std::streamsize>(notizLen));
    aus << "\r\n";

    const std::string rohText = aus.str();
    const std::string sauber = anonymisiereDiagnoseText(rohText);

    char zeitStem[32];
    std::snprintf(zeitStem, sizeof zeitStem, "%04u-%02u-%02u_%02u%02u%02u",
                  zeit.wYear, zeit.wMonth, zeit.wDay, zeit.wHour, zeit.wMinute, zeit.wSecond);

    // 1. Lokale Lesedatei im Berichtsordner schreiben.
    erzeugeOrdnerRekursivA(g_berichtOrdner);
    {
        char lokalPfad[MAX_PATH + 64];
        std::snprintf(lokalPfad, sizeof lokalPfad, "%s\\freeze_%s.txt", g_berichtOrdner, zeitStem);
        std::ofstream f(lokalPfad, std::ios::binary | std::ios::trunc);
        if (f) {
            f << "\xEF\xBB\xBF" << sauber;
        }
    }

    // 2. Ausgangsdatei für anonymen Upload anlegen (nur wenn Diagnose-Upload erlaubt).
    if (diagnoseUploadErlaubt() && g_ausgangOrdner[0]) {
        erzeugeOrdnerRekursivA(g_ausgangOrdner);
        char outPfad[MAX_PATH + 64];
        std::snprintf(outPfad, sizeof outPfad, "%s\\freeze_%s_%s.txt", g_ausgangOrdner, zeitStem, g_sitzungId);
        std::ofstream f(outPfad, std::ios::binary | std::ios::trunc);
        if (f) {
            f << "typ=freeze\n"
              << "version=" << erstelleVersionText() << "\n"
              << "sitzung=" << g_sitzungId << "\n"
              << "---\n"
              << sauber;
        }
        sendeAusstehendeDiagnosenAsync();
    }

    // Sitzungs-Marker entfernen, damit ein anschließender Task-Manager-Abbruch keinen zweiten Bericht erzeugt.
    loescheSitzungsMarkerIntern();
}

DWORD WINAPI waechterThreadFunktion(LPVOID) {
    int berichteInSitzung = 0;
    ULONGLONG cooldownBisMs = 0;
    ULONGLONG letzterGesehenHerzschlagMs = g_herzschlagMs.load();
    ULONGLONG haengtSeitMs = GetTickCount64();

    while (!g_waechterStopp.load()) {
        const DWORD waitRes = WaitForSingleObject(g_stopEvent, 250);
        if (waitRes == WAIT_OBJECT_0 || g_waechterStopp.load()) break;

        const ULONGLONG jetztMs = GetTickCount64();
        const ULONGLONG aktuellerHerzschlag = g_herzschlagMs.load();
        if (aktuellerHerzschlag != letzterGesehenHerzschlagMs) {
            letzterGesehenHerzschlagMs = aktuellerHerzschlag;
            haengtSeitMs = aktuellerHerzschlag;
            continue;
        }

        // Pause bei Debugger, aktivem Absturzbericht, modalen Dialogen oder Fenster-Ziehen/Systemmenü.
        if (IsDebuggerPresent() || istAbsturzBerichtAktiv() || g_pauseTiefe.load() > 0) {
            haengtSeitMs = jetztMs;
            continue;
        }
        GUITHREADINFO gti{};
        gti.cbSize = sizeof gti;
        if (g_hauptThreadId != 0 && GetGUIThreadInfo(g_hauptThreadId, &gti) &&
            (gti.flags & (GUI_INMOVESIZE | GUI_INMENUMODE)) != 0) {
            haengtSeitMs = jetztMs;
            continue;
        }

        if (berichteInSitzung >= MAX_FREEZE_PRO_SITZUNG || jetztMs < cooldownBisMs) {
            continue;
        }

        const int basisSchwelle = std::max(g_freezeSchwelleMs.load(), 200);
        const int schwelle = (basisSchwelle >= 4000 && g_ladeModus.load())
                                 ? std::max(basisSchwelle * 3, 25000)
                                 : basisSchwelle;
        const ULONGLONG diffMs = (jetztMs >= haengtSeitMs) ? (jetztMs - haengtSeitMs) : 0ULL;
        if (diffMs < static_cast<ULONGLONG>(schwelle)) continue;

        if (!g_hauptThread) continue;

        DWORD64 frames1[MAX_STACK_FRAMES] = {};
        DWORD64 frames2[MAX_STACK_FRAMES] = {};
        int n1 = 0, n2 = 0;
        double cpu1 = 0.0, cpu2 = 0.0;

        if (!erfasseFremdThreadStack(g_hauptThread, frames1, MAX_STACK_FRAMES, &n1, &cpu1)) {
            haengtSeitMs = GetTickCount64();
            continue;
        }

        const DWORD waitProbe = WaitForSingleObject(g_stopEvent, static_cast<DWORD>(FREEZE_PROBE_ABSTAND_MS));
        if (waitProbe == WAIT_OBJECT_0 || g_waechterStopp.load() || istAbsturzBerichtAktiv()) break;

        // Hat der Hauptthread während der 500 ms wieder weitergearbeitet? Dann nur kurzer Ruckler -> kein Freeze.
        if (g_herzschlagMs.load() != aktuellerHerzschlag) {
            letzterGesehenHerzschlagMs = g_herzschlagMs.load();
            haengtSeitMs = GetTickCount64();
            continue;
        }

        erfasseFremdThreadStack(g_hauptThread, frames2, MAX_STACK_FRAMES, &n2, &cpu2);
        const double cpuDeltaMs = std::max(0.0, cpu2 - cpu1);
        const ULONGLONG gesamtHaengtMs = GetTickCount64() - haengtSeitMs;

        schreibeFreezeBericht(gesamtHaengtMs, cpuDeltaMs, frames1, n1, frames2, n2);
        ++berichteInSitzung;
        cooldownBisMs = GetTickCount64() + FREEZE_COOLDOWN_MS;
        haengtSeitMs = GetTickCount64();
    }
    return 0;
}

std::string kuerzeFuerUpload(const std::string& text) {
    if (text.size() <= MAX_UPLOAD_BERICHT_BYTES) return text;
    // Behält Kopf/Stacktrace am Anfang (~20 KB) und das neueste Ende des Protokolls (~26 KB).
    const std::size_t kopfBytes = std::min<std::size_t>(20 * 1024, MAX_UPLOAD_BERICHT_BYTES / 2);
    const std::size_t schwanzBytes = MAX_UPLOAD_BERICHT_BYTES - kopfBytes - 64;
    std::string gekuerzt = text.substr(0, kopfBytes);
    gekuerzt += "\n... [aeltere Zeilen gekuerzt] ...\n";
    gekuerzt += text.substr(text.size() - schwanzBytes);
    return gekuerzt;
}

bool istDateiAelterAls14Tage(const std::filesystem::path& p) {
    std::error_code ec;
    const auto ftime = std::filesystem::last_write_time(p, ec);
    if (ec) return false;
    const auto jetzt = std::filesystem::file_time_type::clock::now();
    const auto alter = jetzt - ftime;
    return alter > std::chrono::hours(24 * 14);
}

void rotiereGesendetOrdner(const std::filesystem::path& ordner) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(ordner, ec)) return;
    std::vector<fs::path> dateien;
    for (const auto& eintrag : fs::directory_iterator(ordner, ec)) {
        if (ec) break;
        if (eintrag.is_regular_file(ec) && eintrag.path().extension() == ".txt") {
            dateien.push_back(eintrag.path());
        }
    }
    if (static_cast<int>(dateien.size()) <= MAX_GESENDETE_BEHALTEN) return;
    std::sort(dateien.begin(), dateien.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });
    const std::size_t zuLoeschen = dateien.size() - static_cast<std::size_t>(MAX_GESENDETE_BEHALTEN);
    for (std::size_t i = 0; i < zuLoeschen; ++i) fs::remove(dateien[i], ec);
}

} // namespace

// ---------------------------------------------------------------------------
// Öffentliche API
// ---------------------------------------------------------------------------

void richteDiagnoseEin(const DiagnoseKonfig& konfig) {
    ermittleSystemBasisEinmalig();
    if (!g_dbgHelpSperreBereit) {
        InitializeCriticalSection(&g_dbgHelpSperre);
        g_dbgHelpSperreBereit = true;
    }
    sicherKopiere(g_berichtOrdner, sizeof g_berichtOrdner,
                  konfig.berichtOrdner.empty() ? "ergebnisse" : konfig.berichtOrdner.c_str());
    sicherKopiere(g_ausgangOrdner, sizeof g_ausgangOrdner,
                  konfig.ausgangOrdner.empty() ? "ergebnisse\\diagnose_ausgang" : konfig.ausgangOrdner.c_str());
    sicherKopiere(g_gesendetOrdner, sizeof g_gesendetOrdner,
                  konfig.gesendetOrdner.empty() ? "ergebnisse\\diagnose_gesendet" : konfig.gesendetOrdner.c_str());
    sicherKopiere(g_apiUrl, sizeof g_apiUrl, konfig.apiUrl.c_str());
    g_uploadErlaubt.store(konfig.uploadErlaubt);
    g_freezeSchwelleMs.store(std::max(konfig.freezeSchwelleMs, 200));
    g_herzschlagMs.store(GetTickCount64());
}

void setzeDiagnoseUploadErlaubt(bool erlaubt) {
    g_uploadErlaubt.store(erlaubt);
}

void setzeDiagnoseVersion(const std::string& version, const std::string& programmName, unsigned protokoll) {
    ermittleSystemBasisEinmalig();
    sicherKopiere(g_versionStr, sizeof g_versionStr, version.empty() ? "Entwicklung" : version.c_str());
    sicherKopiere(g_programmStr, sizeof g_programmStr, programmName.empty() ? "milly.exe" : programmName.c_str());
    g_protokollVersion = protokoll;
}

void aktualisiereDiagnoseSystem(const std::string& gpu, const std::string& opengl, const std::string& grafikKurz) {
    sicherKopiere(g_gpuStr, sizeof g_gpuStr, gpu.empty() ? "unbekannt" : gpu.c_str());
    sicherKopiere(g_openglStr, sizeof g_openglStr, opengl.empty() ? "unbekannt" : opengl.c_str());
    sicherKopiere(g_grafikStr, sizeof g_grafikStr, grafikKurz.c_str());
}

void waechterPhase(const char* phase) {
    if (phase) g_phase.store(phase, std::memory_order_relaxed);
}

void waechterHerzschlag(const char* phase, const char* szene, const char* modus, int welle, std::uint64_t takt,
                        int gegner, float frameMs, bool fokus, bool minimiert) {
    if (phase) g_phase.store(phase, std::memory_order_relaxed);
    if (szene) g_szene.store(szene, std::memory_order_relaxed);
    if (modus) g_modus.store(modus, std::memory_order_relaxed);
    g_welle.store(welle, std::memory_order_relaxed);
    g_takt.store(takt, std::memory_order_relaxed);
    g_gegner.store(gegner, std::memory_order_relaxed);
    g_frameMsX100.store(static_cast<int>(frameMs * 100.0f), std::memory_order_relaxed);
    g_fokus.store(fokus, std::memory_order_relaxed);
    g_minimiert.store(minimiert, std::memory_order_relaxed);
    g_herzschlagMs.store(GetTickCount64(), std::memory_order_release);
}

void setzeWaechterLadeModus(bool aktiv) {
    g_ladeModus.store(aktiv);
    g_herzschlagMs.store(GetTickCount64(), std::memory_order_release);
}

WaechterPauseGuard::WaechterPauseGuard() {
    g_pauseTiefe.fetch_add(1);
    g_herzschlagMs.store(GetTickCount64(), std::memory_order_release);
}

WaechterPauseGuard::~WaechterPauseGuard() {
    g_herzschlagMs.store(GetTickCount64(), std::memory_order_release);
    g_pauseTiefe.fetch_sub(1);
}

void starteFreezeWaechter() {
    ermittleSystemBasisEinmalig();
    if (g_waechterThread != nullptr) return;
    initSymboleEinmalig();

    g_hauptThreadId = GetCurrentThreadId();
    HANDLE dup = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &dup,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0)) {
        return;
    }
    g_hauptThread = dup;
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_stopEvent) {
        CloseHandle(g_hauptThread);
        g_hauptThread = nullptr;
        return;
    }
    g_waechterStopp.store(false);
    g_herzschlagMs.store(GetTickCount64());
    g_waechterThread = CreateThread(nullptr, 0, waechterThreadFunktion, nullptr, 0, nullptr);
    if (!g_waechterThread) {
        CloseHandle(g_stopEvent);
        CloseHandle(g_hauptThread);
        g_stopEvent = nullptr;
        g_hauptThread = nullptr;
    }
}

void stoppeFreezeWaechter() {
    if (g_waechterThread) {
        g_waechterStopp.store(true);
        if (g_stopEvent) SetEvent(g_stopEvent);
        WaitForSingleObject(g_waechterThread, 3000);
        CloseHandle(g_waechterThread);
        g_waechterThread = nullptr;
    }
    if (g_stopEvent) {
        CloseHandle(g_stopEvent);
        g_stopEvent = nullptr;
    }
    if (g_hauptThread) {
        CloseHandle(g_hauptThread);
        g_hauptThread = nullptr;
    }

    // Eventuell noch laufenden Hintergrund-Upload sauber einsammeln.
    std::thread joinThread;
    {
        std::lock_guard<std::mutex> lock(g_uploadMutex);
        if (g_uploadThread.joinable()) joinThread = std::move(g_uploadThread);
    }
    if (joinThread.joinable()) joinThread.join();
}

void pruefeVorherigeSitzungUndMarkiereStart() {
    ermittleSystemBasisEinmalig();
    namespace fs = std::filesystem;
    erzeugeOrdnerRekursivA(g_berichtOrdner);
    const fs::path markerPfad = fs::path(g_berichtOrdner) / "sitzung_aktiv.txt";

    std::error_code ec;
    if (fs::exists(markerPfad, ec)) {
        std::ifstream ein(markerPfad, std::ios::binary);
        DWORD altPid = 0;
        std::string altStart, altSitzung = "00000000", altVersion = "unbekannt";
        std::string zeile;
        while (std::getline(ein, zeile)) {
            const std::size_t eq = zeile.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = kuerzeRand(zeile.substr(0, eq));
            const std::string v = kuerzeRand(zeile.substr(eq + 1));
            if (k == "pid") altPid = static_cast<DWORD>(std::strtoul(v.c_str(), nullptr, 10));
            else if (k == "start_utc") altStart = v;
            else if (k == "sitzung") altSitzung = v;
            else if (k == "version") altVersion = v;
        }
        ein.close();

        if (!istPidLebendeMilly(altPid)) {
            const auto markerZeit = fs::last_write_time(markerPfad, ec);
            bool hatPassendenBericht = false;
            if (!ec) {
                for (const auto& eintrag : fs::directory_iterator(g_berichtOrdner, ec)) {
                    if (ec) break;
                    if (!eintrag.is_regular_file(ec)) continue;
                    const std::string name = eintrag.path().filename().string();
                    const bool istBericht = name.rfind("absturz_", 0) == 0 || name.rfind("freeze_", 0) == 0 ||
                                            name.rfind("ausnahme_", 0) == 0;
                    if (!istBericht || eintrag.path().extension() != ".txt") continue;
                    const auto bZeit = fs::last_write_time(eintrag.path(), ec);
                    if (!ec && bZeit + std::chrono::seconds(2) >= markerZeit) {
                        hatPassendenBericht = true;
                        break;
                    }
                }
            }

            if (!hatPassendenBericht) {
                erzeugeOrdnerRekursivA(g_ausgangOrdner);
                SYSTEMTIME st{};
                GetLocalTime(&st);
                char outPfad[MAX_PATH + 64];
                std::snprintf(outPfad, sizeof outPfad, "%s\\unerwartetes_ende_%04u-%02u-%02u_%02u%02u%02u_%s.txt",
                              g_ausgangOrdner, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                              altSitzung.c_str());

                char kontext[1400] = {};
                fuegeDiagnoseKontextAn(kontext, sizeof kontext);

                std::ofstream aus(outPfad, std::ios::binary | std::ios::trunc);
                if (aus) {
                    aus << "typ=unerwartetes_ende\n"
                        << "version=" << altVersion << "\n"
                        << "sitzung=" << altSitzung << "\n"
                        << "---\n"
                        << "Milly - Unerwartetes Sitzungsende (ohne Absturzbericht)\r\n"
                        << "Vorherige Sitzung-ID: " << altSitzung << "\r\n"
                        << "Startzeit der Vor-Sitzung (UTC): " << (altStart.empty() ? "unbekannt" : altStart) << "\r\n"
                        << "Moegliche Ursachen: GPU-Treiber-Reset (TDR), __fastfail, Stack-Korruption oder Task-Manager.\r\n\r\n"
                        << "Aktuelles System:\r\n"
                        << kontext << "\r\n";
                }
            }
        }
    }

    SYSTEMTIME utc{};
    GetSystemTime(&utc);
    char utcStr[32];
    std::snprintf(utcStr, sizeof utcStr, "%04u-%02u-%02uT%02u:%02u:%02uZ",
                  utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond);
    std::ofstream marker(markerPfad, std::ios::binary | std::ios::trunc);
    if (marker) {
        marker << "pid=" << static_cast<unsigned long>(GetCurrentProcessId()) << "\n"
               << "start_utc=" << utcStr << "\n"
               << "sitzung=" << g_sitzungId << "\n"
               << "version=" << erstelleVersionText() << "\n";
        g_sitzungGestartet.store(true);
    }
}

void beendeDiagnoseSitzungSauber() {
    if (g_sitzungGestartet.exchange(false)) {
        loescheSitzungsMarkerIntern();
    }
}

void sendeAusstehendeDiagnosenAsync() {
    if (!g_uploadErlaubt.load() || g_apiUrl[0] == '\0') return;
    if (g_uploadLaeuft.exchange(true)) return;

    const std::string ausgang = g_ausgangOrdner;
    const std::string api = g_apiUrl;

    std::lock_guard<std::mutex> lock(g_uploadMutex);
    if (g_uploadThread.joinable()) g_uploadThread.join();
    g_uploadThread = std::thread([ausgang, api]() {
        (void)sendeAusstehendeDiagnosenSynchron(ausgang, api);
        g_uploadLaeuft.store(false);
    });
}

bool sendeAusstehendeDiagnosenSynchron(const std::string& ausgangOrdner, const std::string& apiUrl) {
    namespace fs = std::filesystem;
    if (ausgangOrdner.empty() || apiUrl.empty()) return false;
    std::error_code ec;
    if (!fs::exists(ausgangOrdner, ec)) return true;

    std::vector<fs::path> dateien;
    for (const auto& eintrag : fs::directory_iterator(ausgangOrdner, ec)) {
        if (ec) break;
        if (eintrag.is_regular_file(ec) && eintrag.path().extension() == ".txt") {
            dateien.push_back(eintrag.path());
        }
    }
    if (dateien.empty()) return true;

    std::sort(dateien.begin(), dateien.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });

    const fs::path gesendetPfad =
        g_gesendetOrdner[0] ? fs::path(g_gesendetOrdner)
                            : (fs::path(ausgangOrdner).parent_path() / "diagnose_gesendet");
    bool alleOk = true;
    int gesendet = 0;

    for (const fs::path& pfad : dateien) {
        if (gesendet >= 10) break;
        if (istDateiAelterAls14Tage(pfad)) {
            fs::remove(pfad, ec);
            continue;
        }

        std::ifstream ein(pfad, std::ios::binary);
        if (!ein) continue;
        std::string inhalt((std::istreambuf_iterator<char>(ein)), std::istreambuf_iterator<char>());
        ein.close();

        std::string typ = "absturz";
        std::string version = "unbekannt";
        std::string sitzung = "00000000";
        std::string bericht = inhalt;

        const std::size_t trenn = inhalt.find("\n---\n");
        const std::size_t trennCr = (trenn == std::string::npos) ? inhalt.find("\r\n---\r\n") : trenn;
        if (trennCr != std::string::npos) {
            const std::size_t offset = (trenn != std::string::npos) ? 5 : 7;
            std::istringstream kopf(inhalt.substr(0, trennCr));
            std::string z;
            while (std::getline(kopf, z)) {
                const std::size_t eq = z.find('=');
                if (eq == std::string::npos) continue;
                const std::string k = kuerzeRand(z.substr(0, eq));
                const std::string v = kuerzeRand(z.substr(eq + 1));
                if (k == "typ" && !v.empty()) typ = v;
                else if (k == "version" && !v.empty()) version = v;
                else if (k == "sitzung" && !v.empty()) sitzung = v;
            }
            bericht = inhalt.substr(trennCr + offset);
        }

        std::string sauber = anonymisiereDiagnoseText(bericht);
        sauber = kuerzeFuerUpload(sauber);
        if (sauber.empty()) {
            fs::remove(pfad, ec);
            continue;
        }

        const std::string body = "{\"typ\":\"" + jsonEscape(typ) + "\",\"version\":\"" + jsonEscape(version) +
                                 "\",\"sitzung\":\"" + jsonEscape(sitzung) + "\",\"bericht\":\"" + jsonEscape(sauber) +
                                 "\"}";
        // Streng anonym: kein Bearer-Token senden!
        const HttpAntwort ant = httpAnfrage(apiUrl, "POST", "/api/diagnose", body, "");
        if (ant.verbunden && ant.statusCode == 200) {
            std::unordered_map<std::string, std::string> felder;
            if (jsonParseFlach(ant.koerper, felder) && felder["ok"] == "true") {
                fs::create_directories(gesendetPfad, ec);
                const fs::path ziel = gesendetPfad / pfad.filename();
                std::ofstream kopie(ziel, std::ios::binary | std::ios::trunc);
                if (kopie) kopie.write(inhalt.data(), static_cast<std::streamsize>(inhalt.size()));
                kopie.close();
                fs::remove(pfad, ec);
                rotiereGesendetOrdner(gesendetPfad);
                ++gesendet;
                continue;
            }
        }
        if (ant.verbunden && (ant.statusCode == 400 || ant.statusCode == 413)) {
            fs::remove(pfad, ec);
            continue;
        }
        alleOk = false;
        break; // Offline, Timeout, 429 oder 5xx -> beim nächsten Start erneut versuchen.
    }
    return alleOk;
}

void meldeAusnahmeBericht(const char* quelle, const char* meldung) {
    ermittleSystemBasisEinmalig();
    char kontext[1400] = {};
    fuegeDiagnoseKontextAn(kontext, sizeof kontext);

    char notizPuffer[24 * 1024] = {};
    const std::size_t notizLen = kopiereAbsturzNotizen(notizPuffer, sizeof notizPuffer);

    SYSTEMTIME st{};
    GetLocalTime(&st);

    std::ostringstream aus;
    aus << "Milly - Ausnahmebericht\r\n";
    char tb[48];
    std::snprintf(tb, sizeof tb, "Zeit: %02u.%02u.%04u %02u:%02u:%02u\r\n",
                  st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute, st.wSecond);
    aus << tb << kontext << "\r\n"
        << "Quelle: " << (quelle ? quelle : "unbekannt") << "\r\n"
        << "Meldung: " << (meldung ? meldung : "(keine)") << "\r\n\r\n"
        << "Letzte Zeilen des Protokolls:\r\n";
    if (notizLen > 0) aus.write(notizPuffer, static_cast<std::streamsize>(notizLen));
    aus << "\r\n";

    const std::string sauber = anonymisiereDiagnoseText(aus.str());
    char stem[32];
    std::snprintf(stem, sizeof stem, "%04u-%02u-%02u_%02u%02u%02u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    erzeugeOrdnerRekursivA(g_berichtOrdner);
    {
        char lokalPfad[MAX_PATH + 64];
        std::snprintf(lokalPfad, sizeof lokalPfad, "%s\\ausnahme_%s.txt", g_berichtOrdner, stem);
        std::ofstream f(lokalPfad, std::ios::binary | std::ios::trunc);
        if (f) f << "\xEF\xBB\xBF" << sauber;
    }

    loescheSitzungsMarkerIntern();

    if (diagnoseUploadErlaubt() && g_ausgangOrdner[0]) {
        erzeugeOrdnerRekursivA(g_ausgangOrdner);
        char outPfad[MAX_PATH + 64];
        std::snprintf(outPfad, sizeof outPfad, "%s\\ausnahme_%s_%s.txt", g_ausgangOrdner, stem, g_sitzungId);
        std::ofstream f(outPfad, std::ios::binary | std::ios::trunc);
        if (f) {
            f << "typ=ausnahme\n"
              << "version=" << erstelleVersionText() << "\n"
              << "sitzung=" << g_sitzungId << "\n"
              << "---\n"
              << sauber;
        }
        (void)sendeAusstehendeDiagnosenSynchron(g_ausgangOrdner, g_apiUrl);
    }
}

void fuegeDiagnoseKontextAn(char* ziel, std::size_t groesse) {
    if (!ziel || groesse == 0) return;
    ermittleSystemBasisEinmalig();

    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);

    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    const BOOL hatRam = GlobalMemoryStatusEx(&ms);
    const unsigned long long ramGesamtMb =
        hatRam ? static_cast<unsigned long long>(ms.ullTotalPhys / (1024ULL * 1024ULL)) : 0ULL;
    const unsigned long long ramFreiMb =
        hatRam ? static_cast<unsigned long long>(ms.ullAvailPhys / (1024ULL * 1024ULL)) : 0ULL;

    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof pmc;
    const BOOL hatProc = GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc);
    const unsigned long long procMb =
        hatProc ? static_cast<unsigned long long>(pmc.WorkingSetSize / (1024ULL * 1024ULL)) : 0ULL;

    const char* phase = g_phase.load(std::memory_order_relaxed);
    const char* szene = g_szene.load(std::memory_order_relaxed);
    const char* modus = g_modus.load(std::memory_order_relaxed);
    const int welle = g_welle.load(std::memory_order_relaxed);
    const std::uint64_t takt = g_takt.load(std::memory_order_relaxed);
    const int gegner = g_gegner.load(std::memory_order_relaxed);
    const int frameMsX100 = g_frameMsX100.load(std::memory_order_relaxed);
    const bool fokus = g_fokus.load(std::memory_order_relaxed);
    const bool minimiert = g_minimiert.load(std::memory_order_relaxed);

    std::snprintf(ziel, groesse,
                  "Sitzung: %s | Version: %s | PE: %s\r\n"
                  "System: %s | CPU-Kerne: %lu | RAM: %llu MB frei / %llu MB gesamt | Prozess-RAM: %llu MB\r\n"
                  "GPU: %s | OpenGL: %s%s%s\r\n"
                  "Kontext: Phase=%s | Szene=%s | Modus=%s | Welle=%d | Takt=%llu | Gegner=%d | Frame=%.2f ms | Fokus=%s%s\r\n",
                  g_sitzungId, g_versionStr, g_peInfoStr[0] ? g_peInfoStr : "?",
                  g_osStr, static_cast<unsigned long>(si.dwNumberOfProcessors),
                  ramFreiMb, ramGesamtMb, procMb,
                  g_gpuStr, g_openglStr,
                  g_grafikStr[0] ? " | Grafik: " : "", g_grafikStr[0] ? g_grafikStr : "",
                  phase ? phase : "?", szene ? szene : "?", modus ? modus : "?",
                  welle, static_cast<unsigned long long>(takt), gegner,
                  static_cast<double>(frameMsX100) / 100.0,
                  fokus ? "ja" : "nein", minimiert ? " (minimiert)" : "");
}

bool diagnoseUploadErlaubt() {
    return g_uploadErlaubt.load() && g_apiUrl[0] != '\0';
}

void stelleCrashBerichtInAusgangUndSende(const char* lokalTextDatei) {
    ermittleSystemBasisEinmalig();
    loescheSitzungsMarkerIntern();

    if (!diagnoseUploadErlaubt() || !lokalTextDatei || !lokalTextDatei[0] || !g_ausgangOrdner[0]) return;
    erzeugeOrdnerRekursivA(g_ausgangOrdner);

    HANDLE ein = CreateFileA(lokalTextDatei, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (ein == INVALID_HANDLE_VALUE) return;

    DWORD gesamt = 0;
    while (gesamt < sizeof(g_crashLeseBuf) - 1) {
        DWORD n = 0;
        if (!ReadFile(ein, g_crashLeseBuf + gesamt,
                      static_cast<DWORD>(sizeof(g_crashLeseBuf) - 1 - gesamt), &n, nullptr) ||
            n == 0) {
            break;
        }
        gesamt += n;
    }
    CloseHandle(ein);
    g_crashLeseBuf[gesamt] = '\0';

    // UTF-8-BOM für den reinen Textkörper beim Hochladen entfernen.
    const char* koerper = g_crashLeseBuf;
    DWORD koerperLen = gesamt;
    if (koerperLen >= 3 && static_cast<unsigned char>(koerper[0]) == 0xEF &&
        static_cast<unsigned char>(koerper[1]) == 0xBB && static_cast<unsigned char>(koerper[2]) == 0xBF) {
        koerper += 3;
        koerperLen -= 3;
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    char outPfad[MAX_PATH + 64];
    std::snprintf(outPfad, sizeof outPfad, "%s\\absturz_%04u-%02u-%02u_%02u%02u%02u_%s.txt",
                  g_ausgangOrdner, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, g_sitzungId);

    HANDLE aus = CreateFileA(outPfad, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (aus != INVALID_HANDLE_VALUE) {
        char kopf[512];
        const int kopfLen = std::snprintf(kopf, sizeof kopf,
                                          "typ=absturz\nversion=%s | %s | v%u | %s\nsitzung=%s\n---\n",
                                          g_versionStr, g_programmStr, g_protokollVersion,
                                          g_peInfoStr[0] ? g_peInfoStr : "?", g_sitzungId);
        DWORD geschr = 0;
        if (kopfLen > 0) WriteFile(aus, kopf, static_cast<DWORD>(kopfLen), &geschr, nullptr);
        if (koerperLen > 0) WriteFile(aus, koerper, koerperLen, &geschr, nullptr);
        CloseHandle(aus);
    }

    if (!diagnoseUploadErlaubt()) return;

    wchar_t exePfad[MAX_PATH] = {};
    const DWORD exeLen = GetModuleFileNameW(nullptr, exePfad, MAX_PATH);
    if (exeLen == 0 || exeLen >= MAX_PATH) return;

    wchar_t wAusgang[MAX_PATH] = {};
    wchar_t wUrl[256] = {};
    MultiByteToWideChar(CP_ACP, 0, g_ausgangOrdner, -1, wAusgang, MAX_PATH);
    MultiByteToWideChar(CP_UTF8, 0, g_apiUrl, -1, wUrl, 256);

    wchar_t cmd[MAX_PATH * 2 + 512];
    std::swprintf(cmd, sizeof cmd / sizeof cmd[0],
                  L"\"%ls\" --sende-diagnose \"%ls\" --diagnose-url \"%ls\"",
                  exePfad, wAusgang, wUrl);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exePfad, cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr,
                       &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

bool initSymboleEinmalig() {
    const int status = g_symStatus.load();
    if (status == 2) return true;
    int erwartet = 0;
    if (!g_symStatus.compare_exchange_strong(erwartet, 1)) {
        return g_symStatus.load() == 2;
    }
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    const BOOL ok = SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    g_symStatus.store(ok ? 2 : 0);
    return ok != FALSE;
}

void formatiereAdresseMitSymbol(std::uint64_t adresse, char* ziel, std::size_t groesse) {
    if (!ziel || groesse == 0) return;
    if (istAbsturzBerichtAktiv()) {
        // Im Absturzfall niemals auf eine potenziell gehaltene Sperre warten; falls frei, mit PDB-Symbolen auflösen.
        const bool sperreGenommen = g_dbgHelpSperreBereit && TryEnterCriticalSection(&g_dbgHelpSperre);
        formatiereAdresseOhneLock(static_cast<DWORD64>(adresse), ziel, groesse, sperreGenommen || !g_dbgHelpSperreBereit);
        if (sperreGenommen) LeaveCriticalSection(&g_dbgHelpSperre);
        return;
    }
    if (g_dbgHelpSperreBereit) EnterCriticalSection(&g_dbgHelpSperre);
    formatiereAdresseOhneLock(static_cast<DWORD64>(adresse), ziel, groesse, true);
    if (g_dbgHelpSperreBereit) LeaveCriticalSection(&g_dbgHelpSperre);
}

} // namespace milly
