// Spieler-Profil (30.11.2026): die Profilkarte (Banner als Hintergrund, Profilbild, Name, Level, Status).
// Sie steht oben rechts im Hauptmenü und auf der Profil-Seite; gezeichnet wird sie in profile_menu.cpp.
#pragma once

#include "client/profile_graphics.h"
#include "core/build.h"
#include "core/values.h"

#include <imgui.h>

#include <string>

namespace milly {

struct ProfilKarte {
    const Werte* werte = nullptr;
    Aussehen aussehen;                        // nur bild und banner zählen
    const ProfilTexturen* texturen = nullptr; // Banner-Texturen des Zeichners
    std::string name;
    std::string status;                       // zweite Zeile, z. B. „Online“ oder „Offline-Stand“
    bool statusGut = false;                   // grüner statt grauer Punkt
    int level = 0;                            // 0 = keine Plakette
    float rechtsFrei = 0.0f;                  // so viel Platz bleibt rechts für einen Knopf (Text wird dort abgeschnitten)
};

// Höhe der Karte im Hauptmenü bei diesem Maßstab.
float profilKarteHoehe(float mass);
// Zeichnet die Karte in das Rechteck a-b. hervorhebung 0..1: Rahmen in der Akzentfarbe (Maus darüber).
void zeichneProfilKarte(ImDrawList* d, ImVec2 a, ImVec2 b, const ProfilKarte& karte, float hervorhebung = 0.0f);

} // namespace milly
