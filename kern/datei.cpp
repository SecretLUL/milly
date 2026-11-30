#include "kern/datei.h"

#include <filesystem>
#include <fstream>

namespace milly {

AtomarFehler schreibeDateiAtomar(const std::string& pfad, const std::string& inhalt, const char* endung,
                                 std::error_code* ecAus) {
    namespace fs = std::filesystem;
    const std::string tmp = pfad + endung;
    {
        std::ofstream aus(tmp, std::ios::binary | std::ios::trunc);
        if (!aus) return AtomarFehler::Anlegen;
        aus.write(inhalt.data(), static_cast<std::streamsize>(inhalt.size()));
        aus.flush();
        if (!aus) return AtomarFehler::Schreiben;
    }
    std::error_code ec;
    fs::rename(tmp, pfad, ec);
    if (ec) {
#ifdef _WIN32
        fs::remove(pfad, ec);
        ec.clear();
        fs::rename(tmp, pfad, ec);
#endif
    }
    if (ec) {
        std::error_code wegEc;
        fs::remove(tmp, wegEc);
        if (ecAus) *ecAus = ec;
        return AtomarFehler::Ersetzen;
    }
    return AtomarFehler::Keiner;
}

} // namespace milly
