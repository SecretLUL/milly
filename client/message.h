// Player-facing error messages and crash reporting.
//
// Two executables are built from the same sources: `milly.exe` (with console, for tests and tools)
// and `Milly.exe` (windowed, the player launcher). An error message is always printed to the console;
// only `Milly.exe` additionally shows a message box. This prevents automated tests from hanging on
// a modal dialog.
#pragma once

#include <cstddef>
#include <string>

namespace milly {

// Set by `Milly.exe` on startup: messages are shown as a dialog window.
void setWindowedApp(bool on);
bool isWindowedApp();

// The game window (raylib: GetWindowHandle). Minimized before a message box so the dialog is not
// hidden behind a fullscreen window. nullptr = no window exists (yet).
void setMessageWindow(void* window);
// Ensures on Windows that the window does not stay stuck as "always on top" (WS_EX_TOPMOST),
// so Alt+Tab in borderless/windowed mode cleanly brings other windows to the front.
void clearAlwaysOnTop(void* window);
// Synchronizes windowed/borderless OpenGL V-Sync presentation to Windows DWM composition.
void waitForDwmVblank();
// Sub-millisecond sleep using Windows 10/11 CREATE_WAITABLE_TIMER_HIGH_RESOLUTION (immune to 15.625 ms Sleep throttling).
void sleepPreciseMicroseconds(long long usec);

// Fatal error after which the game cannot continue: printed to console, and in `Milly.exe` also shown
// as a dialog. Text is UTF-8 and may contain multiple lines.
void reportError(const std::string& text);
// Same as reportError, with printf formatting.
void reportErrorF(const char* format, ...);

// Crash report: on crash, writes `crash_<date>_<time>.txt` (what, where, recent log lines) and
// a `.dmp` file for debugging into this directory. `Milly.exe` then shows a dialog with the path.
// Under AddressSanitizer the handler is skipped (ASan reports crashes itself).
void initCrashReport(const std::string& dir);
// Record a log line for the crash report (keeps roughly the last 48,000 characters).
void crashNote(const char* line);
// A header line placed at the very top of the crash report (e.g. version). Max 200 characters.
void crashHeader(const char* line);
// For testing: intentionally crash (write to address 0).
[[noreturn]] void triggerIntentionalCrash();

// Helpers for the freeze watchdog (client/diagnostics_win.cpp):
bool isCrashReportActive();
std::size_t copyCrashNotes(char* dest, std::size_t size);

} // namespace milly
