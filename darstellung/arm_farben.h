// Farben der Arme in der Ich-Ansicht (Spieler-Profil, Schritt 2 – 30.11.2026): Ärmel, Manschette, Handschuh und
// Knöchelschutz folgen dem gewählten Charakter-Skin. Dies ist die EINE Stelle für diese vier Farben.
//
// So bleibt alles andere unberührt:
// - Die Waffenmodelle (darstellung/waffen/*.cpp) bauen ihre Hände weiter in den festen Standard-Farben
//   (ARM_STANDARD, in bauer.h als HANDSCHUH/KNOECHEL/AERMEL/MANSCHETTE). Diese vier Werte sind dort „Marken“:
//   Bauer::ton() hält Tarnmuster von ihnen fern, der Waffen-Prüfer und alle Waffen-Skins sehen nie etwas anderes.
// - Erst beim Zeichnen der Ich-Ansicht tauscht armFarbe(...) die Marken gegen die Farben des Skins. Mit dem
//   Standard-Skin ist das ein Tausch gegen sich selbst: Das Bild bleibt Bit für Bit wie vorher.
//
// Bewusst ohne raylib und ohne Werte: Die Waffen-Bibliothek (milly_waffenmodell) wird auch für milly_tests gebaut.
#pragma once

namespace milly {

struct ArmFarben {
    unsigned int aermel = 0x39422F;     // Standard-Skin „Spezialeinheit“: so sahen die Arme schon immer aus
    unsigned int manschette = 0x22261E;
    unsigned int handschuh = 0x26262A;
    unsigned int knoechel = 0x3A3D44;

    bool operator==(const ArmFarben&) const = default;
};

inline constexpr ArmFarben ARM_STANDARD{};

namespace arm_intern {
inline ArmFarben aktiv{}; // gilt für das Bild, das gerade gebaut wird (baueSpiel setzt es in jedem Bild neu)
}

// Die Arm-Farben des Spielers, aus dessen Augen das aktuelle Bild gezeichnet wird.
inline const ArmFarben& armFarben() {
    return arm_intern::aktiv;
}
inline void setzeArmFarben(const ArmFarben& farben) {
    arm_intern::aktiv = farben;
}

// Farbe eines Waffenmodell-Teils -> Farbe im Bild: Die vier Arm-Marken werden zum Skin, alles andere bleibt.
inline unsigned int armFarbe(unsigned int modellFarbe) {
    const ArmFarben& f = arm_intern::aktiv;
    if (modellFarbe == ARM_STANDARD.aermel) return f.aermel;
    if (modellFarbe == ARM_STANDARD.manschette) return f.manschette;
    if (modellFarbe == ARM_STANDARD.handschuh) return f.handschuh;
    if (modellFarbe == ARM_STANDARD.knoechel) return f.knoechel;
    return modellFarbe;
}

} // namespace milly
