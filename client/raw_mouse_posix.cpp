#include "client/raw_mouse.h"

// Die Fenster-Bibliothek GLFW steckt in raylib. Ihre Kopfdatei liefert raylib
// nicht mit aus, deshalb werden die drei benötigten Funktionen hier genannt.
extern "C" {
struct GLFWwindow;
GLFWwindow* glfwGetCurrentContext(void);
int glfwGetInputMode(GLFWwindow* window, int mode);
int glfwRawMouseMotionSupported(void);
}

namespace milly {

namespace {
constexpr int GLFW_RAW_MOUSE_MOTION_WERT = 0x00033005;
}

RohMausStatus frageRoheMausAb(void* fensterGriff) {
    (void)fensterGriff;
    RohMausStatus status;

    // Unter Linux (X11/XInput2 bzw. Wayland) verwaltet GLFW die rohe Mausbewegung direkt.
    status.unterstuetzt = glfwRawMouseMotionSupported() != 0;
    if (GLFWwindow* fenster = glfwGetCurrentContext()) {
        status.bibliothekAktiv = glfwGetInputMode(fenster, GLFW_RAW_MOUSE_MOTION_WERT) != 0;
    }
    status.windowsAngemeldet = status.bibliothekAktiv;
    return status;
}

} // namespace milly
