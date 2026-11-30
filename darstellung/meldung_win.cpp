#include "darstellung/diagnose.h"
#include "darstellung/meldung.h"
#include "darstellung/text.h"
#include "darstellung/update_start.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <dbghelp.h>

#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

namespace milly {

namespace {

bool g_fensterProgramm = false;
HWND g_fenster = nullptr;

// Alles, was der Absturzbericht braucht, liegt in festen Feldern: Nach einem Absturz ist der Speicher des
// Programms vielleicht beschädigt, dann darf der Bericht nichts mehr anfordern.
char g_ordner[MAX_PATH] = "";
char g_kopf[256] = "";
constexpr std::size_t NOTIZ_PLATZ = 64 * 1024;
char g_notizen[NOTIZ_PLATZ];
std::size_t g_notizLaenge = 0;
CRITICAL_SECTION g_notizSperre;
bool g_sperreBereit = false;
volatile LONG g_berichtLaeuft = 0;

std::wstring alsBreit(const std::string& text) {
    if (text.empty()) return L"";
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring breit(static_cast<std::size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), breit.data(), n);
    return breit;
}

void zeigeFenster(const wchar_t* text, const wchar_t* titel, UINT art) {
    WaechterPauseGuard pauseGuard;
    // Ein Vollbild-Fenster würde die Meldung verdecken: erst verkleinern.
    if (g_fenster && IsWindow(g_fenster)) ShowWindow(g_fenster, SW_MINIMIZE);
    MessageBoxW(nullptr, text, titel, art | MB_OK | MB_TOPMOST | MB_SETFOREGROUND);
}

const char* nameDerAusnahme(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "Zugriff auf ungueltigen Speicher (Access Violation)";
    case EXCEPTION_STACK_OVERFLOW: return "Stapel uebergelaufen (Stack Overflow)";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "Ungueltiger Befehl (Illegal Instruction)";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "Division durch null";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "Feldgrenze ueberschritten";
    case EXCEPTION_IN_PAGE_ERROR: return "Speicherseite nicht lesbar (In Page Error)";
    case EXCEPTION_PRIV_INSTRUCTION: return "Gesperrter Befehl (Privileged Instruction)";
    case 0xE06D7363: return "Nicht abgefangener C++-Fehler (Exception)";
    case 0xE0000001: return "Programm hat sich selbst abgebrochen (terminate)";
    case 0xE0000002: return "Programmabbruch durch SIGABRT (abort)";
    case 0xE0000003: return "Aufruf einer rein virtuellen Funktion (purecall)";
    case 0xE0000004: return "Ungueltiger CRT-Parameter (invalid_parameter)";
    case 0xC0000409: return "Sicherheitspruefung fehlgeschlagen (Stack Buffer Overrun / fastfail)";
    default: return "Unbekannter Fehler";
    }
}

void schreibe(HANDLE datei, const char* text) {
    DWORD geschrieben = 0;
    WriteFile(datei, text, static_cast<DWORD>(std::strlen(text)), &geschrieben, nullptr);
}

void schreibeF(HANDLE datei, const char* format, ...) {
    char zeile[1024];
    va_list argumente;
    va_start(argumente, format);
    std::vsnprintf(zeile, sizeof zeile, format, argumente);
    va_end(argumente);
    schreibe(datei, zeile);
}

// „milly.exe + 0x1234 [Funktion (Datei:Zeile)]“: Mit dieser Angabe und der Symboldatei findet man die Stelle im Code.
void schreibeAdresse(HANDLE datei, DWORD64 adresse) {
    char buf[320] = {};
    formatiereAdresseMitSymbol(static_cast<std::uint64_t>(adresse), buf, sizeof buf);
    schreibe(datei, buf);
}

LONG WINAPI absturzFilter(EXCEPTION_POINTERS* info) {
    // Stürzt der Bericht selbst ab (oder ein zweiter Thread gleichzeitig), nicht noch einmal anfangen.
    if (InterlockedExchange(&g_berichtLaeuft, 1) != 0) return EXCEPTION_EXECUTE_HANDLER;

    SYSTEMTIME zeit;
    GetLocalTime(&zeit);
    CreateDirectoryA(g_ordner, nullptr);
    char basis[MAX_PATH + 64];
    std::snprintf(basis, sizeof basis, "%s\\absturz_%04u-%02u-%02u_%02u%02u%02u", g_ordner[0] ? g_ordner : ".",
                  zeit.wYear, zeit.wMonth, zeit.wDay, zeit.wHour, zeit.wMinute, zeit.wSecond);
    char textDatei[MAX_PATH + 80], abbildDatei[MAX_PATH + 80];
    std::snprintf(textDatei, sizeof textDatei, "%s.txt", basis);
    std::snprintf(abbildDatei, sizeof abbildDatei, "%s.dmp", basis);

    const DWORD code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
    const DWORD64 ort =
        info && info->ExceptionRecord ? reinterpret_cast<DWORD64>(info->ExceptionRecord->ExceptionAddress) : 0;

    HANDLE datei = CreateFileA(textDatei, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (datei != INVALID_HANDLE_VALUE) {
        schreibe(datei, "\xEF\xBB\xBF"); // UTF-8-Marke: So zeigt der Editor die Umlaute des Protokolls richtig
        schreibe(datei, "Milly - Absturzbericht\r\n");
        schreibeF(datei, "Zeit: %02u.%02u.%04u %02u:%02u:%02u\r\n", zeit.wDay, zeit.wMonth, zeit.wYear, zeit.wHour,
                  zeit.wMinute, zeit.wSecond);
        if (g_kopf[0]) schreibeF(datei, "%s\r\n", g_kopf);
        {
            char kontextBuf[1400] = {};
            fuegeDiagnoseKontextAn(kontextBuf, sizeof kontextBuf);
            if (kontextBuf[0]) schreibe(datei, kontextBuf);
        }
        schreibeF(datei, "Fehler: %s (Code 0x%08lx)\r\n", nameDerAusnahme(code), static_cast<unsigned long>(code));
        if (code == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2) {
            const ULONG_PTR art = info->ExceptionRecord->ExceptionInformation[0];
            schreibeF(datei, "Zugriff: %s an Adresse 0x%016llx\r\n", art == 0 ? "Lesen" : art == 1 ? "Schreiben" : "Ausfuehren",
                      static_cast<unsigned long long>(info->ExceptionRecord->ExceptionInformation[1]));
        }
        schreibe(datei, "Stelle: ");
        schreibeAdresse(datei, ort);
        schreibe(datei, "\r\n\r\nAufrufkette (innen zuerst):\r\n");
        if (info && info->ContextRecord) {
            // Die Kette vom Absturzort aus ablaufen (mit einer Kopie der Register; StackWalk verändert sie).
            CONTEXT kontext = *info->ContextRecord;
            STACKFRAME64 rahmen{};
            rahmen.AddrPC.Offset = kontext.Rip;
            rahmen.AddrPC.Mode = AddrModeFlat;
            rahmen.AddrFrame.Offset = kontext.Rbp;
            rahmen.AddrFrame.Mode = AddrModeFlat;
            rahmen.AddrStack.Offset = kontext.Rsp;
            rahmen.AddrStack.Mode = AddrModeFlat;
            const HANDLE prozess = GetCurrentProcess();
            initSymboleEinmalig();
            for (int i = 0; i < 48; ++i) {
                if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, prozess, GetCurrentThread(), &rahmen, &kontext, nullptr,
                                 SymFunctionTableAccess64, SymGetModuleBase64, nullptr) ||
                    rahmen.AddrPC.Offset == 0) {
                    break;
                }
                schreibeF(datei, "  %2d  ", i);
                schreibeAdresse(datei, rahmen.AddrPC.Offset);
                schreibe(datei, "\r\n");
            }
        }
        schreibe(datei, "\r\nLetzte Zeilen des Protokolls:\r\n");
        // Ohne die Sperre: Hält sie der abgestürzte Thread gerade, würde der Bericht sonst für immer warten.
        const std::size_t laenge = g_notizLaenge < NOTIZ_PLATZ ? g_notizLaenge : NOTIZ_PLATZ;
        DWORD geschrieben = 0;
        WriteFile(datei, g_notizen, static_cast<DWORD>(laenge), &geschrieben, nullptr);
        schreibe(datei, "\r\n");
        CloseHandle(datei);
    }

    // Speicherabbild (klein): Damit lässt sich der Absturz später mit den Symbolen des Baus genau ansehen.
    HANDLE abbild = CreateFileA(abbildDatei, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (abbild != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION ausnahme{};
        ausnahme.ThreadId = GetCurrentThreadId();
        ausnahme.ExceptionPointers = info;
        ausnahme.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), abbild, MiniDumpNormal, info ? &ausnahme : nullptr,
                          nullptr, nullptr);
        CloseHandle(abbild);
    }

    // Anonymen Bericht in den Ausgang stellen und ggf. stillen Upload-Prozess starten.
    stelleCrashBerichtInAusgangUndSende(textDatei);

    std::printf("\nABSTURZ: %s. Bericht: %s\n", nameDerAusnahme(code), textDatei);
    std::fflush(stdout);
    if (g_fensterProgramm) {
        wchar_t breit[MAX_PATH + 720];
        wchar_t pfadBreit[MAX_PATH + 80];
        MultiByteToWideChar(CP_ACP, 0, textDatei, -1, pfadBreit, MAX_PATH + 80);
        if (diagnoseUploadErlaubt()) {
            swprintf(breit, sizeof breit / sizeof breit[0],
                     L"Milly ist leider abgestürzt.\n\nEin Bericht wurde gespeichert:\n%ls\n\n"
                     L"Ein anonymer Fehlerbericht wurde automatisch zur Analyse an Ammar gesendet.\n"
                     L"Dein Spielstand ist davon nicht betroffen.",
                     pfadBreit);
        } else {
            swprintf(breit, sizeof breit / sizeof breit[0],
                     L"Milly ist leider abgestürzt.\n\nEin Bericht wurde gespeichert:\n%ls\n\n"
                     L"Dein Spielstand ist davon nicht betroffen. Schick die Datei bitte an Ammar, "
                     L"damit der Fehler behoben werden kann.",
                     pfadBreit);
        }
        zeigeFenster(breit, L"Milly – Absturz", MB_ICONERROR);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

// Ein nicht abgefangener C++-Fehler oder ein Selbstabbruch: als eigene Ausnahme melden, damit der Bericht entsteht.
void beiAbbruch() {
    RaiseException(0xE0000001, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::abort();
}

void beiSignalAbort(int) {
    RaiseException(0xE0000002, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::_Exit(3);
}

void __cdecl beiPureCall() {
    RaiseException(0xE0000003, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::_Exit(3);
}

void __cdecl beiUngueltigParam(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, std::uintptr_t) {
    RaiseException(0xE0000004, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::_Exit(3);
}

} // namespace

void setzeFensterProgramm(bool an) {
    g_fensterProgramm = an;
}

bool istFensterProgramm() {
    return g_fensterProgramm;
}

void setzeMeldungsFenster(void* fenster) {
    g_fenster = static_cast<HWND>(fenster);
}

void entferneImmerImVordergrund(void* fenster) {
    HWND hwnd = static_cast<HWND>(fenster);
    if (hwnd && IsWindow(hwnd)) {
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
}

void meldeFehler(const std::string& text) {
    std::printf("FEHLER: %s\n", text.c_str());
    std::fflush(stdout);
    absturzNotiz(("FEHLER: " + text).c_str());
    if (g_fensterProgramm) zeigeFenster(alsBreit(Tw(text)).c_str(), L"Milly – Fehler", MB_ICONERROR);
}

void meldeHinweisFenster(const std::string& titel, const std::string& text) {
    std::printf("HINWEIS (%s): %s\n", titel.c_str(), text.c_str());
    std::fflush(stdout);
    absturzNotiz(("HINWEIS: " + text).c_str());
    if (g_fensterProgramm) {
        const std::wstring wTitel = titel.empty() ? L"Milly – Hinweis" : alsBreit(titel);
        zeigeFenster(alsBreit(Tw(text)).c_str(), wTitel.c_str(), MB_ICONWARNING);
    }
}

void meldeFehlerF(const char* format, ...) {
    char text[4096];
    va_list argumente;
    va_start(argumente, format);
    std::vsnprintf(text, sizeof text, format, argumente);
    va_end(argumente);
    meldeFehler(text);
}

void richteAbsturzberichtEin(const std::string& ordner) {
    if (!g_sperreBereit) {
        InitializeCriticalSection(&g_notizSperre);
        g_sperreBereit = true;
    }
    // Ganzen Pfad merken: Der Bericht soll auch dann am richtigen Ort landen, wenn das Arbeitsverzeichnis wechselt.
    char voll[MAX_PATH] = "";
    if (GetFullPathNameA(ordner.empty() ? "." : ordner.c_str(), sizeof voll, voll, nullptr) == 0) {
        std::snprintf(voll, sizeof voll, "%s", ordner.c_str());
    }
    std::snprintf(g_ordner, sizeof g_ordner, "%s", voll);
#if defined(__SANITIZE_ADDRESS__)
    // AddressSanitizer meldet Abstürze selbst und braucht dafür den eigenen Filter.
#else
    SetUnhandledExceptionFilter(absturzFilter);
    std::set_terminate(beiAbbruch);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::signal(SIGABRT, beiSignalAbort);
    _set_purecall_handler(beiPureCall);
    _set_invalid_parameter_handler(beiUngueltigParam);
    initSymboleEinmalig();
    // Platz für den Bericht, falls der Stapel übergelaufen ist.
    ULONG reserve = 64 * 1024;
    SetThreadStackGuarantee(&reserve);
#endif
}

void absturzNotiz(const char* zeile) {
    if (!g_sperreBereit || !zeile) return;
    const std::size_t n = std::strlen(zeile);
    if (n + 2 >= NOTIZ_PLATZ) return;
    EnterCriticalSection(&g_notizSperre);
    if (g_notizLaenge + n + 2 > NOTIZ_PLATZ) {
        // Voll: das älteste Viertel wegwerfen (bis zum nächsten Zeilenanfang).
        std::size_t weg = NOTIZ_PLATZ / 4;
        if (weg < n + 2) weg = n + 2;
        while (weg < g_notizLaenge && g_notizen[weg - 1] != '\n') ++weg;
        if (weg > g_notizLaenge) weg = g_notizLaenge;
        std::memmove(g_notizen, g_notizen + weg, g_notizLaenge - weg);
        g_notizLaenge -= weg;
    }
    std::memcpy(g_notizen + g_notizLaenge, zeile, n);
    g_notizLaenge += n;
    g_notizen[g_notizLaenge++] = '\r';
    g_notizen[g_notizLaenge++] = '\n';
    LeaveCriticalSection(&g_notizSperre);
}

void absturzKopfzeile(const char* zeile) {
    std::snprintf(g_kopf, sizeof g_kopf, "%s", zeile ? zeile : "");
}

void stuerzeAbsichtlichAb() {
    volatile int* nichts = nullptr;
    *nichts = 17; // absichtlich: Schreiben an Adresse 0
    std::abort();
}

bool istAbsturzBerichtAktiv() {
    return InterlockedCompareExchange(&g_berichtLaeuft, 0, 0) != 0;
}

std::size_t kopiereAbsturzNotizen(char* ziel, std::size_t groesse) {
    if (!ziel || groesse == 0) return 0;
    ziel[0] = '\0';
    if (!g_sperreBereit) return 0;
    EnterCriticalSection(&g_notizSperre);
    const std::size_t verfuegbar = g_notizLaenge < NOTIZ_PLATZ ? g_notizLaenge : NOTIZ_PLATZ;
    const std::size_t maxKopie = groesse - 1;
    std::size_t start = 0;
    std::size_t len = verfuegbar;
    if (verfuegbar > maxKopie) {
        start = verfuegbar - maxKopie;
        while (start < verfuegbar && g_notizen[start] != '\n') ++start;
        if (start < verfuegbar) ++start;
        len = verfuegbar - start;
    }
    if (len > 0) std::memcpy(ziel, g_notizen + start, len);
    ziel[len] = '\0';
    LeaveCriticalSection(&g_notizSperre);
    return len;
}

} // namespace milly
