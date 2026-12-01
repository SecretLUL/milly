// Queries whether raw mouse input is actually arriving (without OS mouse acceleration).
// The answer comes from two real queries, not a hardcoded string.
#pragma once

namespace milly {

struct RawMouseStatus {
    bool supported = false;         // PC supports raw mouse input
    bool libraryActive = false;     // Window library (GLFW in raylib) enabled it
    bool windowsRegistered = false; // Windows delivers raw mouse input to our window

    bool active() const { return supported && libraryActive && windowsRegistered; }
};

// windowHandle: the native window handle (from raylib: GetWindowHandle()).
RawMouseStatus queryRawMouse(void* windowHandle);

} // namespace milly
