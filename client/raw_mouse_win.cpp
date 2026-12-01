#include "client/raw_mouse.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <vector>

// The GLFW windowing library is bundled inside raylib. Its header is not shipped with raylib,
// so the three required functions are declared here.
extern "C" {
struct GLFWwindow;
GLFWwindow* glfwGetCurrentContext(void);
int glfwGetInputMode(GLFWwindow* window, int mode);
int glfwRawMouseMotionSupported(void);
}

namespace milly {

namespace {
constexpr int GLFW_RAW_MOUSE_MOTION_VALUE = 0x00033005;
}

RawMouseStatus queryRawMouse(void* windowHandle) {
    RawMouseStatus status;

    // Query 1: What does the windowing library report?
    status.supported = glfwRawMouseMotionSupported() != 0;
    if (GLFWwindow* window = glfwGetCurrentContext()) {
        status.libraryActive = glfwGetInputMode(window, GLFW_RAW_MOUSE_MOTION_VALUE) != 0;
    }

    // Query 2: What does Windows report? Is a mouse registered as a "Raw Input"
    // device for our window (usage page 1, usage 2 = mouse)?
    UINT count = 0;
    GetRegisteredRawInputDevices(nullptr, &count, sizeof(RAWINPUTDEVICE));
    if (count > 0) {
        std::vector<RAWINPUTDEVICE> devices(count);
        const UINT read = GetRegisteredRawInputDevices(devices.data(), &count, sizeof(RAWINPUTDEVICE));
        if (read != static_cast<UINT>(-1)) {
            for (UINT i = 0; i < read; ++i) {
                const RAWINPUTDEVICE& d = devices[i];
                const bool isMouse = d.usUsagePage == 0x01 && d.usUsage == 0x02;
                const bool ourWindow = d.hwndTarget == static_cast<HWND>(windowHandle);
                if (isMouse && ourWindow) status.windowsRegistered = true;
            }
        }
    }
    return status;
}

} // namespace milly
