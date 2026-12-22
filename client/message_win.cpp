#include "client/diagnostics.h"
#include "client/message.h"
#include "client/text.h"
#include "client/update_start.h"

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

bool g_windowedApp = false;
HWND g_window = nullptr;

// Everything the crash report needs lives in fixed buffers: after a crash the program's heap
// may be corrupted, so the crash handler must not allocate.
char g_dir[MAX_PATH] = "";
char g_header[256] = "";
constexpr std::size_t NOTE_CAPACITY = 64 * 1024;
char g_notes[NOTE_CAPACITY];
std::size_t g_noteLength = 0;
CRITICAL_SECTION g_noteLock;
bool g_lockReady = false;
volatile LONG g_reportActive = 0;

std::wstring toWide(const std::string& text) {
    if (text.empty()) return L"";
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), n);
    return wide;
}

void showWindowBox(const wchar_t* text, const wchar_t* title, UINT kind) {
    WatchdogPauseGuard pauseGuard;
    // A fullscreen window would cover the message: minimize it first.
    if (g_window && IsWindow(g_window)) ShowWindow(g_window, SW_MINIMIZE);
    MessageBoxW(nullptr, text, title, kind | MB_OK | MB_TOPMOST | MB_SETFOREGROUND);
}

const char* exceptionName(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "Invalid memory access (Access Violation)";
    case EXCEPTION_STACK_OVERFLOW: return "Stack overflow (Stack Overflow)";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "Illegal instruction (Illegal Instruction)";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "Integer division by zero";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "Array bounds exceeded";
    case EXCEPTION_IN_PAGE_ERROR: return "Memory page unreadable (In Page Error)";
    case EXCEPTION_PRIV_INSTRUCTION: return "Privileged instruction";
    case 0xE06D7363: return "Uncaught C++ exception";
    case 0xE0000001: return "Process terminated itself (std::terminate)";
    case 0xE0000002: return "Process aborted via SIGABRT (abort)";
    case 0xE0000003: return "Pure virtual function call (purecall)";
    case 0xE0000004: return "Invalid CRT parameter (invalid_parameter)";
    case 0xC0000409: return "Security check failed (Stack Buffer Overrun / fastfail)";
    default: return "Unknown error";
    }
}

void writeRaw(HANDLE file, const char* text) {
    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(std::strlen(text)), &written, nullptr);
}

void writeFmt(HANDLE file, const char* format, ...) {
    char line[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    writeRaw(file, line);
}

// "milly.exe + 0x1234 [Function (file:line)]": lets us locate the crash site using the PDB symbol file.
void writeAddress(HANDLE file, DWORD64 address) {
    char buf[320] = {};
    formatAddressWithSymbol(static_cast<std::uint64_t>(address), buf, sizeof buf);
    writeRaw(file, buf);
}

LONG WINAPI crashFilter(EXCEPTION_POINTERS* info) {
    // Do not re-enter if the crash handler itself faults or a second thread crashes simultaneously.
    if (InterlockedExchange(&g_reportActive, 1) != 0) return EXCEPTION_EXECUTE_HANDLER;

    SYSTEMTIME now;
    GetLocalTime(&now);
    CreateDirectoryA(g_dir, nullptr);
    char base[MAX_PATH + 64];
    std::snprintf(base, sizeof base, "%s\\crash_%04u-%02u-%02u_%02u%02u%02u", g_dir[0] ? g_dir : ".",
                  now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    char textFile[MAX_PATH + 80], dumpFile[MAX_PATH + 80];
    std::snprintf(textFile, sizeof textFile, "%s.txt", base);
    std::snprintf(dumpFile, sizeof dumpFile, "%s.dmp", base);

    const DWORD code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
    const DWORD64 addr =
        info && info->ExceptionRecord ? reinterpret_cast<DWORD64>(info->ExceptionRecord->ExceptionAddress) : 0;

    HANDLE file = CreateFileA(textFile, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        writeRaw(file, "\xEF\xBB\xBF"); // UTF-8 BOM so Windows editors display log characters properly
        writeRaw(file, "Milly - Crash Report\r\n");
        writeFmt(file, "Time: %04u-%02u-%02u %02u:%02u:%02u\r\n", now.wYear, now.wMonth, now.wDay, now.wHour,
                 now.wMinute, now.wSecond);
        if (g_header[0]) writeFmt(file, "%s\r\n", g_header);
        {
            char contextBuf[1400] = {};
            appendDiagnosticsContext(contextBuf, sizeof contextBuf);
            if (contextBuf[0]) writeRaw(file, contextBuf);
        }
        writeFmt(file, "Error: %s (Code 0x%08lx)\r\n", exceptionName(code), static_cast<unsigned long>(code));
        if (code == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2) {
            const ULONG_PTR accessKind = info->ExceptionRecord->ExceptionInformation[0];
            writeFmt(file, "Access: %s at address 0x%016llx\r\n",
                     accessKind == 0 ? "Read" : accessKind == 1 ? "Write" : "Execute",
                     static_cast<unsigned long long>(info->ExceptionRecord->ExceptionInformation[1]));
        }
        writeRaw(file, "Location: ");
        writeAddress(file, addr);
        writeRaw(file, "\r\n\r\nCall stack (innermost first):\r\n");
        if (info && info->ContextRecord) {
            // Walk the stack from the crash site (using a copy of the registers, as StackWalk modifies them).
            CONTEXT ctx = *info->ContextRecord;
            STACKFRAME64 frame{};
            frame.AddrPC.Offset = ctx.Rip;
            frame.AddrPC.Mode = AddrModeFlat;
            frame.AddrFrame.Offset = ctx.Rbp;
            frame.AddrFrame.Mode = AddrModeFlat;
            frame.AddrStack.Offset = ctx.Rsp;
            frame.AddrStack.Mode = AddrModeFlat;
            const HANDLE process = GetCurrentProcess();
            initSymbolsOnce();
            for (int i = 0; i < 48; ++i) {
                if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &ctx, nullptr,
                                 SymFunctionTableAccess64, SymGetModuleBase64, nullptr) ||
                    frame.AddrPC.Offset == 0) {
                    break;
                }
                writeFmt(file, "  %2d  ", i);
                writeAddress(file, frame.AddrPC.Offset);
                writeRaw(file, "\r\n");
            }
        }
        writeRaw(file, "\r\nRecent log lines:\r\n");
        // Without locking: if the crashed thread holds the lock, locking here would deadlock forever.
        const std::size_t len = g_noteLength < NOTE_CAPACITY ? g_noteLength : NOTE_CAPACITY;
        DWORD written = 0;
        WriteFile(file, g_notes, static_cast<DWORD>(len), &written, nullptr);
        writeRaw(file, "\r\n");
        CloseHandle(file);
    }

    // Minidump: allows inspecting the crash with matching build symbols later.
    HANDLE dump = CreateFileA(dumpFile, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (dump != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION exc{};
        exc.ThreadId = GetCurrentThreadId();
        exc.ExceptionPointers = info;
        exc.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump, MiniDumpNormal, info ? &exc : nullptr,
                          nullptr, nullptr);
        CloseHandle(dump);
    }

    // Queue anonymous report in outbox and launch silent uploader if enabled.
    queueCrashReportAndSend(textFile);

    std::printf("\nCRASH: %s. Report: %s\n", exceptionName(code), textFile);
    std::fflush(stdout);
    if (g_windowedApp) {
        wchar_t wide[MAX_PATH + 720];
        wchar_t pathWide[MAX_PATH + 80];
        MultiByteToWideChar(CP_ACP, 0, textFile, -1, pathWide, MAX_PATH + 80);
        if (diagnosticsUploadAllowed()) {
            swprintf(wide, sizeof wide / sizeof wide[0],
                     L"Milly has crashed unexpectedly.\n\nA crash report was saved to:\n%ls\n\n"
                     L"An anonymous diagnostic report was sent automatically for analysis.\n"
                     L"Your save data is not affected.",
                     pathWide);
        } else {
            swprintf(wide, sizeof wide / sizeof wide[0],
                     L"Milly has crashed unexpectedly.\n\nA crash report was saved to:\n%ls\n\n"
                     L"Your save data is not affected. Please attach this file when reporting the issue "
                     L"on GitHub so it can be fixed.",
                     pathWide);
        }
        showWindowBox(wide, L"Milly - Crash", MB_ICONERROR);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

// Uncaught C++ exception or abort: raise a synthetic SEH exception so a crash report is written.
void onTerminate() {
    RaiseException(0xE0000001, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::abort();
}

void onSignalAbort(int) {
    RaiseException(0xE0000002, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::_Exit(3);
}

void __cdecl onPureCall() {
    RaiseException(0xE0000003, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::_Exit(3);
}

void __cdecl onInvalidParam(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, std::uintptr_t) {
    RaiseException(0xE0000004, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::_Exit(3);
}

} // namespace

void setWindowedApp(bool on) {
    g_windowedApp = on;
}

bool isWindowedApp() {
    return g_windowedApp;
}

void setMessageWindow(void* window) {
    g_window = static_cast<HWND>(window);
}

void clearAlwaysOnTop(void* window) {
    HWND hwnd = static_cast<HWND>(window);
    if (hwnd && IsWindow(hwnd)) {
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
}

void waitForDwmVblank() {
    using DwmFlushFn = HRESULT(WINAPI*)();
    static DwmFlushFn fn = []() -> DwmFlushFn {
        HMODULE mod = LoadLibraryW(L"dwmapi.dll");
        return mod ? reinterpret_cast<DwmFlushFn>(GetProcAddress(mod, "DwmFlush")) : nullptr;
    }();
    if (fn) fn();
}

void sleepPreciseMicroseconds(long long usec) {
    if (usec <= 0) return;
    // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION (0x00000002) uses the Windows 10/11
    // ~0.5 ms high-resolution kernel timer, avoiding Windows 11's 15.625 ms Sleep() throttling.
    static HANDLE hTimer = []() -> HANDLE {
        constexpr DWORD HIGH_RES_FLAG = 0x00000002u;
        return CreateWaitableTimerExW(nullptr, nullptr, HIGH_RES_FLAG, TIMER_ALL_ACCESS);
    }();
    if (hTimer) {
        LARGE_INTEGER dueTime{};
        dueTime.QuadPart = -(usec * 10LL); // relative 100 ns intervals
        if (SetWaitableTimer(hTimer, &dueTime, 0, nullptr, nullptr, FALSE)) {
            WaitForSingleObject(hTimer, INFINITE);
            return;
        }
    }
    SwitchToThread();
}

void reportError(const std::string& text) {
    std::printf("ERROR: %s\n", text.c_str());
    std::fflush(stdout);
    crashNote(("ERROR: " + text).c_str());
    if (g_windowedApp) showWindowBox(toWide(Tw(text)).c_str(), L"Milly - Error", MB_ICONERROR);
}

void showNoticeDialog(const std::string& title, const std::string& text) {
    std::printf("NOTICE (%s): %s\n", title.c_str(), text.c_str());
    std::fflush(stdout);
    crashNote(("NOTICE: " + text).c_str());
    if (g_windowedApp) {
        const std::wstring wTitle = title.empty() ? L"Milly - Notice" : toWide(title);
        showWindowBox(toWide(Tw(text)).c_str(), wTitle.c_str(), MB_ICONWARNING);
    }
}

void reportErrorF(const char* format, ...) {
    char text[4096];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    reportError(text);
}

void initCrashReport(const std::string& dir) {
    if (!g_lockReady) {
        InitializeCriticalSection(&g_noteLock);
        g_lockReady = true;
    }
    // Store full path so the report still lands in the right place if the working directory changes.
    char full[MAX_PATH] = "";
    if (GetFullPathNameA(dir.empty() ? "." : dir.c_str(), sizeof full, full, nullptr) == 0) {
        std::snprintf(full, sizeof full, "%s", dir.c_str());
    }
    std::snprintf(g_dir, sizeof g_dir, "%s", full);
#if defined(__SANITIZE_ADDRESS__)
    // AddressSanitizer reports crashes itself and needs its own exception filter.
#else
    SetUnhandledExceptionFilter(crashFilter);
    std::set_terminate(onTerminate);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::signal(SIGABRT, onSignalAbort);
    _set_purecall_handler(onPureCall);
    _set_invalid_parameter_handler(onInvalidParam);
    initSymbolsOnce();
    // Reserve stack space for the crash report in case of a stack overflow.
    ULONG reserve = 64 * 1024;
    SetThreadStackGuarantee(&reserve);
#endif
}

void crashNote(const char* line) {
    if (!g_lockReady || !line) return;
    const std::size_t n = std::strlen(line);
    if (n + 2 >= NOTE_CAPACITY) return;
    EnterCriticalSection(&g_noteLock);
    if (g_noteLength + n + 2 > NOTE_CAPACITY) {
        // Full: discard the oldest quarter (up to the next line start).
        std::size_t drop = NOTE_CAPACITY / 4;
        if (drop < n + 2) drop = n + 2;
        while (drop < g_noteLength && g_notes[drop - 1] != '\n') ++drop;
        if (drop > g_noteLength) drop = g_noteLength;
        std::memmove(g_notes, g_notes + drop, g_noteLength - drop);
        g_noteLength -= drop;
    }
    std::memcpy(g_notes + g_noteLength, line, n);
    g_noteLength += n;
    g_notes[g_noteLength++] = '\r';
    g_notes[g_noteLength++] = '\n';
    LeaveCriticalSection(&g_noteLock);
}

void crashHeader(const char* line) {
    std::snprintf(g_header, sizeof g_header, "%s", line ? line : "");
}

void triggerIntentionalCrash() {
    volatile int* nothing = nullptr;
    *nothing = 17; // intentional: write to address 0
    std::abort();
}

bool isCrashReportActive() {
    return InterlockedCompareExchange(&g_reportActive, 0, 0) != 0;
}

std::size_t copyCrashNotes(char* dest, std::size_t size) {
    if (!dest || size == 0) return 0;
    dest[0] = '\0';
    if (!g_lockReady) return 0;
    EnterCriticalSection(&g_noteLock);
    const std::size_t available = g_noteLength < NOTE_CAPACITY ? g_noteLength : NOTE_CAPACITY;
    const std::size_t maxCopy = size - 1;
    std::size_t start = 0;
    std::size_t len = available;
    if (available > maxCopy) {
        start = available - maxCopy;
        while (start < available && g_notes[start] != '\n') ++start;
        if (start < available) ++start;
        len = available - start;
    }
    if (len > 0) std::memcpy(dest, g_notes + start, len);
    dest[len] = '\0';
    LeaveCriticalSection(&g_noteLock);
    return len;
}

} // namespace milly
