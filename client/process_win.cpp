// Application self-restart (after an applied update) and single-instance protection
// (Windows mutex on the normalized application directory).
#include "client/update_start.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <string>

namespace milly {

namespace {

HANDLE g_instanceMutex = nullptr;

// Returns the full path of the running .exe (supports long paths >= MAX_PATH up to 32768 chars).
std::wstring getSelfExePath() {
    for (DWORD cap = 512; cap <= 32768; cap *= 2) {
        std::wstring buf(cap, L'\0');
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), cap);
        if (len == 0) return {};
        if (len < cap) {
            buf.resize(len);
            return buf;
        }
    }
    return {};
}

// Builds a stable, short hex hash from the normalized directory of the running .exe for the mutex name.
std::wstring computeInstanceMutexName() {
    std::wstring dir = getSelfExePath();
    if (dir.empty()) dir = L".";
    const std::size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) dir.resize(slash);

    const DWORD fullNeed = GetFullPathNameW(dir.c_str(), 0, nullptr, nullptr);
    if (fullNeed > 1 && fullNeed <= 32768) {
        std::wstring full(fullNeed, L'\0');
        const DWORD fullLen = GetFullPathNameW(dir.c_str(), fullNeed, full.data(), nullptr);
        if (fullLen > 0 && fullLen < fullNeed) {
            full.resize(fullLen);
            dir = std::move(full);
        }
    }

    for (wchar_t& c : dir) {
        if (c == L'/') c = L'\\';
        else c = static_cast<wchar_t>(std::towlower(c));
    }
    while (dir.size() > 3 && dir.back() == L'\\') dir.pop_back();

    // Two 64-bit FNV-1a hashes (128 bits total) -> collision-free without extra dependencies.
    std::uint64_t h1 = 14695981039346656037ULL;
    std::uint64_t h2 = 1099511628211ULL ^ 0x9E3779B97F4A7C15ULL;
    for (wchar_t c : dir) {
        const std::uint64_t v = static_cast<std::uint64_t>(c);
        h1 ^= v;
        h1 *= 1099511628211ULL;
        h2 ^= (v + 0x517CC1B727220A95ULL);
        h2 *= 1099511628211ULL;
    }
    wchar_t hex[40] = {};
    std::swprintf(hex, sizeof hex / sizeof hex[0], L"%016llx%016llx",
                  static_cast<unsigned long long>(h1), static_cast<unsigned long long>(h2));
    return std::wstring(L"Local\\Milly_Instance_") + hex;
}

bool isWhitespace(wchar_t c) {
    return c == L' ' || c == L'\t';
}

// Strips internal restart options ("--after-update" and "--wait-pid <NUMBER>") from a command line.
std::wstring stripInternalRestartFlags(std::wstring line) {
    auto stripToken = [&](const std::wstring& token, bool withValue) {
        std::size_t pos = 0;
        while ((pos = line.find(token, pos)) != std::wstring::npos) {
            const bool leftOk = (pos == 0 || isWhitespace(line[pos - 1]));
            std::size_t end = pos + token.size();
            const bool rightOk = (end == line.size() || isWhitespace(line[end]));
            if (!leftOk || !rightOk) {
                pos = end;
                continue;
            }
            if (withValue) {
                std::size_t valStart = end;
                while (valStart < line.size() && isWhitespace(line[valStart])) ++valStart;
                std::size_t valEnd = valStart;
                while (valEnd < line.size() && !isWhitespace(line[valEnd])) ++valEnd;
                if (valEnd > valStart) end = valEnd;
            }
            std::size_t eraseStart = pos;
            if (eraseStart > 0 && isWhitespace(line[eraseStart - 1])) --eraseStart;
            line.erase(eraseStart, end - eraseStart);
        }
    };
    stripToken(L"--after-update", false);
    stripToken(L"--wait-pid", true);
    return line;
}

} // namespace

void waitForParentProcess(std::uint32_t pid, int maxWaitMs) {
    if (pid == 0 || pid == static_cast<std::uint32_t>(GetCurrentProcessId())) return;
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (h == nullptr) return; // Process already exited or no permissions -> continue immediately
    const DWORD ms = maxWaitMs > 0 ? static_cast<DWORD>(maxWaitMs) : 0u;
    WaitForSingleObject(h, ms);
    CloseHandle(h);
}

bool lockGameInstance(bool waitForPrevious) {
    if (g_instanceMutex != nullptr) return true;
    const std::wstring name = computeInstanceMutexName();
    HANDLE h = CreateMutexW(nullptr, TRUE, name.c_str());
    if (h == nullptr) return true; // Fail-open on unusual OS permissions
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        const DWORD waitMs = waitForPrevious ? 6000u : 0u;
        const DWORD res = WaitForSingleObject(h, waitMs);
        if (res == WAIT_OBJECT_0 || res == WAIT_ABANDONED) {
            g_instanceMutex = h;
            return true;
        }
        CloseHandle(h);
        return false;
    }
    g_instanceMutex = h;
    return true;
}

void releaseGameInstance() {
    if (g_instanceMutex != nullptr) {
        ReleaseMutex(g_instanceMutex);
        CloseHandle(g_instanceMutex);
        g_instanceMutex = nullptr;
    }
}

bool restartApplication(const char* extraArg) {
    // Path is where the application was launched from: after an update, the new file is there
    // (the old, still-running one was moving aside).
    const std::wstring path = getSelfExePath();
    if (path.empty()) return false;
    std::wstring line = stripInternalRestartFlags(GetCommandLineW());
    // Always pass our own PID so the new process waits before acquiring the mutex and swapping files
    // until this process has released all handles (Milly.exe, config/*.toml, assets/*).
    wchar_t pidExtra[48] = {};
    std::swprintf(pidExtra, sizeof pidExtra / sizeof pidExtra[0], L" --wait-pid %lu",
                  static_cast<unsigned long>(GetCurrentProcessId()));
    line += pidExtra;
    if (extraArg && *extraArg) {
        line += L' ';
        for (const char* c = extraArg; *c; ++c) line += static_cast<wchar_t>(static_cast<unsigned char>(*c));
    }
    STARTUPINFOW start{};
    start.cb = sizeof start;
    PROCESS_INFORMATION proc{};
    if (!CreateProcessW(path.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &proc)) return false;
    CloseHandle(proc.hThread);
    CloseHandle(proc.hProcess);
    return true;
}

} // namespace milly
