#include "darstellung/rohmaus.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <vector>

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
    RohMausStatus status;

    // Abfrage 1: Was sagt die Fenster-Bibliothek?
    status.unterstuetzt = glfwRawMouseMotionSupported() != 0;
    if (GLFWwindow* fenster = glfwGetCurrentContext()) {
        status.bibliothekAktiv = glfwGetInputMode(fenster, GLFW_RAW_MOUSE_MOTION_WERT) != 0;
    }

    // Abfrage 2: Was sagt Windows? Ist für unser Fenster eine Maus als
    // "Raw Input"-Gerät angemeldet (Geräteklasse 1, Gerät 2 = Maus)?
    UINT anzahl = 0;
    GetRegisteredRawInputDevices(nullptr, &anzahl, sizeof(RAWINPUTDEVICE));
    if (anzahl > 0) {
        std::vector<RAWINPUTDEVICE> geraete(anzahl);
        const UINT gelesen = GetRegisteredRawInputDevices(geraete.data(), &anzahl, sizeof(RAWINPUTDEVICE));
        if (gelesen != static_cast<UINT>(-1)) {
            for (UINT i = 0; i < gelesen; ++i) {
                const RAWINPUTDEVICE& g = geraete[i];
                const bool istMaus = g.usUsagePage == 0x01 && g.usUsage == 0x02;
                const bool unserFenster = g.hwndTarget == static_cast<HWND>(fensterGriff);
                if (istMaus && unserFenster) status.windowsAngemeldet = true;
            }
        }
    }
    return status;
}

} // namespace milly
