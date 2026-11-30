// Neustart des eigenen Programms (nach einem eingespielten Update, M5d Schritt 17)
// sowie Single-Instance-Schutz (Windows-Mutex auf dem normierten Programmordner).
#include "darstellung/update_start.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <string>

namespace milly {

namespace {

HANDLE g_instanzMutex = nullptr;

// Ermittelt den vollen Pfad der laufenden .exe (unterstützt auch lange Pfade >= MAX_PATH bis 32768 Zeichen).
std::wstring ermittleEigenenExePfad() {
    for (DWORD kap = 512; kap <= 32768; kap *= 2) {
        std::wstring buf(kap, L'\0');
        const DWORD laenge = GetModuleFileNameW(nullptr, buf.data(), kap);
        if (laenge == 0) return {};
        if (laenge < kap) {
            buf.resize(laenge);
            return buf;
        }
    }
    return {};
}

// Bildet aus dem normierten Ordner der laufenden .exe einen stabilen, kurzen Hex-Hash für den Mutex-Namen.
std::wstring berechneInstanzMutexName() {
    std::wstring ordner = ermittleEigenenExePfad();
    if (ordner.empty()) ordner = L".";
    const std::size_t strich = ordner.find_last_of(L"\\/");
    if (strich != std::wstring::npos) ordner.resize(strich);

    const DWORD vollBedarf = GetFullPathNameW(ordner.c_str(), 0, nullptr, nullptr);
    if (vollBedarf > 1 && vollBedarf <= 32768) {
        std::wstring voll(vollBedarf, L'\0');
        const DWORD vollLen = GetFullPathNameW(ordner.c_str(), vollBedarf, voll.data(), nullptr);
        if (vollLen > 0 && vollLen < vollBedarf) {
            voll.resize(vollLen);
            ordner = std::move(voll);
        }
    }

    for (wchar_t& c : ordner) {
        if (c == L'/') c = L'\\';
        else c = static_cast<wchar_t>(std::towlower(c));
    }
    while (ordner.size() > 3 && ordner.back() == L'\\') ordner.pop_back();

    // Zwei 64-Bit-FNV-1a-Hashes (128 Bit gesamt) -> kollisionsfrei und ohne Zusatz-Abhängigkeiten.
    std::uint64_t h1 = 14695981039346656037ULL;
    std::uint64_t h2 = 1099511628211ULL ^ 0x9E3779B97F4A7C15ULL;
    for (wchar_t c : ordner) {
        const std::uint64_t v = static_cast<std::uint64_t>(c);
        h1 ^= v;
        h1 *= 1099511628211ULL;
        h2 ^= (v + 0x517CC1B727220A95ULL);
        h2 *= 1099511628211ULL;
    }
    wchar_t hex[40] = {};
    std::swprintf(hex, sizeof hex / sizeof hex[0], L"%016llx%016llx",
                  static_cast<unsigned long long>(h1), static_cast<unsigned long long>(h2));
    return std::wstring(L"Local\\Milly_Instanz_") + hex;
}

bool istLeerzeichen(wchar_t c) {
    return c == L' ' || c == L'\t';
}

// Entfernt interne Neustart-Optionen ("--nach-update" und "--warte-pid <ZAHL>") aus einer Kommandozeile.
std::wstring entferneInterneNeustartFlags(std::wstring zeile) {
    auto entferneToken = [&](const std::wstring& token, bool mitWert) {
        std::size_t pos = 0;
        while ((pos = zeile.find(token, pos)) != std::wstring::npos) {
            const bool linksOk = (pos == 0 || istLeerzeichen(zeile[pos - 1]));
            std::size_t ende = pos + token.size();
            const bool rechtsOk = (ende == zeile.size() || istLeerzeichen(zeile[ende]));
            if (!linksOk || !rechtsOk) {
                pos = ende;
                continue;
            }
            if (mitWert) {
                std::size_t wertStart = ende;
                while (wertStart < zeile.size() && istLeerzeichen(zeile[wertStart])) ++wertStart;
                std::size_t wertEnde = wertStart;
                while (wertEnde < zeile.size() && !istLeerzeichen(zeile[wertEnde])) ++wertEnde;
                if (wertEnde > wertStart) ende = wertEnde;
            }
            std::size_t loeschStart = pos;
            if (loeschStart > 0 && istLeerzeichen(zeile[loeschStart - 1])) --loeschStart;
            zeile.erase(loeschStart, ende - loeschStart);
        }
    };
    entferneToken(L"--nach-update", false);
    entferneToken(L"--warte-pid", true);
    return zeile;
}

} // namespace

void warteAufElternProzess(std::uint32_t pid, int maxWarteMs) {
    if (pid == 0 || pid == static_cast<std::uint32_t>(GetCurrentProcessId())) return;
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (h == nullptr) return; // Prozess existiert bereits nicht mehr oder keine Rechte -> sofort weiter
    const DWORD ms = maxWarteMs > 0 ? static_cast<DWORD>(maxWarteMs) : 0u;
    WaitForSingleObject(h, ms);
    CloseHandle(h);
}

bool sperreSpielInstanz(bool warteAufVorgaenger) {
    if (g_instanzMutex != nullptr) return true;
    const std::wstring name = berechneInstanzMutexName();
    HANDLE h = CreateMutexW(nullptr, TRUE, name.c_str());
    if (h == nullptr) return true; // Fail-open bei ungewöhnlichen OS-Rechten
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        const DWORD warteMs = warteAufVorgaenger ? 6000u : 0u;
        const DWORD erg = WaitForSingleObject(h, warteMs);
        if (erg == WAIT_OBJECT_0 || erg == WAIT_ABANDONED) {
            g_instanzMutex = h;
            return true;
        }
        CloseHandle(h);
        return false;
    }
    g_instanzMutex = h;
    return true;
}

void gibSpielInstanzFrei() {
    if (g_instanzMutex != nullptr) {
        ReleaseMutex(g_instanzMutex);
        CloseHandle(g_instanzMutex);
        g_instanzMutex = nullptr;
    }
}

bool starteProgrammNeu(const char* zusatz) {
    // Der Pfad ist der, unter dem das Programm gestartet wurde: Dort liegt nach dem Update die neue Datei
    // (die alte, noch laufende wurde beiseitegeschoben).
    const std::wstring pfad = ermittleEigenenExePfad();
    if (pfad.empty()) return false;
    std::wstring zeile = entferneInterneNeustartFlags(GetCommandLineW());
    // Immer die eigene PID mitgeben, damit der neue Prozess vor Mutex-Sperre und Datei-Tausch abwartet,
    // bis dieser Prozess alle Handles (Milly.exe, werte\*.toml, assets\*) vollständig freigegeben hat.
    wchar_t pidZusatz[48] = {};
    std::swprintf(pidZusatz, sizeof pidZusatz / sizeof pidZusatz[0], L" --warte-pid %lu",
                  static_cast<unsigned long>(GetCurrentProcessId()));
    zeile += pidZusatz;
    if (zusatz && *zusatz) {
        zeile += L' ';
        for (const char* c = zusatz; *c; ++c) zeile += static_cast<wchar_t>(static_cast<unsigned char>(*c));
    }
    STARTUPINFOW start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION prozess{};
    if (!CreateProcessW(pfad.c_str(), zeile.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &prozess)) return false;
    CloseHandle(prozess.hThread);
    CloseHandle(prozess.hProcess);
    return true;
}

} // namespace milly
