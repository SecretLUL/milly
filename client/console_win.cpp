#include "client/console.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace milly {

void setConsoleUtf8() {
    SetConsoleOutputCP(CP_UTF8);
}

} // namespace milly
