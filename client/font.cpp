#include "client/font.h"

#include <algorithm>
#include <filesystem>

namespace milly {

namespace {

const SchriftFamilie FAMILIEN[SCHRIFT_ANZAHL] = {
    // A: sachlich-industriell (an Straßen- und Werksschilder angelehnt), schmal, sehr gut lesbar.
    {"Barlow Semi Condensed", "BarlowSemiCondensed-Medium.ttf", "BarlowSemiCondensed-SemiBold.ttf", 1.04f},
    // B: technisch-kantig mit offenen Ecken, schmal und leicht.
    {"Rajdhani", "Rajdhani-Medium.ttf", "Rajdhani-Bold.ttf", 1.12f},
    // C: breit und eckig mit abgeschrägten Ecken, wirkt am meisten nach „Militär-Technik“.
    {"Chakra Petch", "ChakraPetch-Medium.ttf", "ChakraPetch-SemiBold.ttf", 0.98f},
};

const char* const ORDNER = "assets/fonts/";

bool gibtEs(const std::string& pfad) {
    std::error_code fehler;
    return std::filesystem::is_regular_file(pfad, fehler);
}

} // namespace

const SchriftFamilie& schriftFamilie(int kandidat) {
    return FAMILIEN[std::clamp(kandidat, 0, SCHRIFT_ANZAHL - 1)];
}

bool schriftMitgeliefert(int kandidat, bool fett) {
    const SchriftFamilie& f = schriftFamilie(kandidat);
    return gibtEs(std::string(ORDNER) + (fett ? f.fett : f.normal));
}

std::string schriftDatei(int kandidat, bool fett) {
    const SchriftFamilie& f = schriftFamilie(kandidat);
    const std::string eigene = std::string(ORDNER) + (fett ? f.fett : f.normal);
    if (gibtEs(eigene)) return eigene;
#ifdef _WIN32
    const std::string ersatz = fett ? "C:/Windows/Fonts/segoeuib.ttf" : "C:/Windows/Fonts/segoeui.ttf";
    if (gibtEs(ersatz)) return ersatz;
#else
    const char* const linuxKandidaten[] = {
        fett ? "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
             : "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        fett ? "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"
             : "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        fett ? "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf"
             : "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
    };
    for (const char* pfad : linuxKandidaten) {
        if (gibtEs(pfad)) return pfad;
    }
#endif
    return {};
}

} // namespace milly
