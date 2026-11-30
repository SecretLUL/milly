#include "darstellung/konsole.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace milly {

void stelleKonsoleAufUtf8() {
    SetConsoleOutputCP(CP_UTF8);
}

} // namespace milly
