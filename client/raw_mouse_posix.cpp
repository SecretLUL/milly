#include "client/raw_mouse.h"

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
    (void)windowHandle;
    RawMouseStatus status;

    // On Linux (X11/XInput2 or Wayland), GLFW manages raw mouse motion directly.
    status.supported = glfwRawMouseMotionSupported() != 0;
    if (GLFWwindow* window = glfwGetCurrentContext()) {
        status.libraryActive = glfwGetInputMode(window, GLFW_RAW_MOUSE_MOTION_VALUE) != 0;
    }
    status.windowsRegistered = status.libraryActive;
    return status;
}

} // namespace milly
