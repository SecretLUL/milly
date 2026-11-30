// Fragt nach, ob wirklich rohe Mausdaten ankommen (ohne Windows-Mausbeschleunigung).
// Die Antwort kommt aus zwei echten Abfragen, nicht aus einem festen Text.
#pragma once

namespace milly {

struct RohMausStatus {
    bool unterstuetzt = false;       // der PC kann rohe Mausdaten liefern
    bool bibliothekAktiv = false;    // die Fenster-Bibliothek (GLFW in raylib) hat sie eingeschaltet
    bool windowsAngemeldet = false;  // Windows liefert unserem Fenster rohe Mausdaten

    bool aktiv() const { return unterstuetzt && bibliothekAktiv && windowsAngemeldet; }
};

// fensterGriff: der Windows-Griff des Spielfensters (von raylib: GetWindowHandle()).
RohMausStatus frageRoheMausAb(void* fensterGriff);

} // namespace milly
