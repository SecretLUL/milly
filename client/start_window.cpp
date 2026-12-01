// Milly.exe: the player launcher. No console window; errors appear as message boxes.
// Double-clicking opens the main menu. Launch options work just like milly.exe (see milly.exe --help).
#include "client/message.h"
#include "client/start.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdlib>
#include <string>
#include <vector>

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    milly::setWindowedApp(true);

    // The game looks for assets/ and config/ next to itself: switch to the executable's directory
    // (important for shortcuts and launching from another directory, including long paths >= MAX_PATH).
    std::wstring exePath;
    for (DWORD cap = 512; cap <= 32768; cap *= 2) {
        exePath.assign(cap, L'\0');
        const DWORD len = GetModuleFileNameW(nullptr, exePath.data(), cap);
        if (len == 0) {
            exePath.clear();
            break;
        }
        if (len < cap) {
            exePath.resize(len);
            break;
        }
        exePath.clear();
    }
    if (!exePath.empty()) {
        const std::size_t slash = exePath.find_last_of(L"\\/");
        if (slash != std::wstring::npos) SetCurrentDirectoryW(exePath.substr(0, slash).c_str());
    }

    std::vector<std::string> args;
    for (int i = 0; i < __argc; ++i) args.emplace_back(__argv[i] ? __argv[i] : "");
    if (args.empty()) args.emplace_back("Milly.exe");
    // "--after-update" and "--wait-pid <PID>" are appended by the app itself when restarting
    // for/after an update: they do not count as user-supplied launch options.
    std::size_t userArgs = 0;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--after-update") continue;
        if (args[i] == "--wait-pid") {
            if (i + 1 < args.size()) ++i;
            continue;
        }
        ++userArgs;
    }
    if (userArgs == 0) {
        // Double-click launch: open main menu; record inputs and write outputs to output\game.
        args.insert(args.end(), {"--main-menu", "--record", "--output", "output\\game"});
    }
    std::vector<char*> ptrs;
    for (std::string& s : args) ptrs.push_back(s.data());
    ptrs.push_back(nullptr);
    return millyMain(static_cast<int>(args.size()), ptrs.data());
}
