// Koop-Client-Steuerung für die Darstellung (M6-Einschub):
// verwaltet ENet-Verbindung, Lobby, Client-Side-Prediction, sanfte Server-Korrektur,
// Snapshot-Interpolation und lokale Ragdolls.
#pragma once

#include "kern/bau.h"
#include "kern/eingabe.h"
#include "kern/netz.h"
#include "kern/spiel.h"
#include "kern/welt.h"

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace milly {

class KoopClient {
public:
    enum class Phase { Aus, Verbinden, Lobby, ImSpiel };

    KoopClient() = default;
    ~KoopClient() { trenne(); }

    bool verbinde(const std::string& adresse, std::uint16_t port, const std::string& name, const Loadout& loadout,
                  const std::string& ticket = {});
    void trenne();

    void sendeLoadout(const Loadout& loadout);
    // Spieler-Profil (v15): das eigene Aussehen. Vor dem Verbinden gemerkt (reist im Hallo mit); verbunden wird
    // eine Änderung sofort an den Server geschickt. Darf jedes Bild aufgerufen werden.
    void setzeAussehen(const AussehenNetz& aussehen);
    void setzeBereit(bool bereit);
    void sendeHardcore(bool hardcore);
    void starteRunde();
    void zurueckZurLobby();
    void setzeSoloPause(bool pausiert);
    void beendeRundeAufServer();
    void starteNochmalImSolo();

    // Verarbeitet ankommende Netz-Pakete. Muss jeden Frame aufgerufen werden.
    // Gibt Signale über die drei Flags zurück (werden beim Abfragen zurückgesetzt).
    void aktualisiereNetz(Welt* welt, double zeitSek);

    // Führt im Spiel einen 60-Hz-Client-Takt aus (Eingabe senden + lokale Vorhersage + Netz-Daten).
    void schrittImSpiel(Welt& welt, const Eingabe& eingabe);

    // Wendet einen bereits vor/mit RundeStart gepufferten ersten Snapshot direkt nach dem Welt-Bau an (Late-Join).
    bool wendeErstenSnapshotSofortAn(Welt& welt);

    // Aktualisiert renderServerTakt_ & renderServerTaktFrac_ vor den 60-Hz-Eingabetakten,
    // damit Schüsse exakt den gerenderten Server-Takt (inkl. Sub-Tick) melden.
    void aktualisiereRenderTakt(double zeitSek);

    // Interpoliert Gegner, Mitspieler und Granaten zeitbasiert für flüssige 165-330 FPS Darstellung
    // und merkt sich den exakt gerenderten Server-Takt für die Lag-Compensation beim Schießen.
    void interpoliereFuerBild(WeltZustand& zustand, double zeitSek);

    void setzeZuschauerPlatz(int platz) { zuschauerPlatz_ = platz; }
    std::uint8_t renderServerTaktFrac() const { return renderServerTaktFrac_; }

    Phase phase() const { return phase_; }
    bool aktiv() const { return phase_ != Phase::Aus; }
    bool imSpiel() const { return phase_ == Phase::ImSpiel; }
    bool allesFrei() const { return allesFrei_; }
    bool istSolo() const { return istSolo_; }
    bool mitKonto() const { return mitKonto_; }
    bool raumPrivat() const { return raumPrivat_; }
    const std::string& raumCode() const { return raumCode_; }
    int eigenerPlatz() const { return eigenerPlatz_; }
    int pingMs() const { return netz_.pingMs(); }
    bool bereit() const { return bereit_; }
    bool hardcore() const { return hardcore_; }
    const std::string& fehler() const { return fehler_; }
    const std::string& statusText() const { return statusText_; }
    const PaketLobbyZustand& lobby() const { return lobby_; }
    std::uint64_t rundenSaat() const { return rundenSaat_; }

    // Einmalige Signale für haupt.cpp:
    bool nehmeRundeGestartet();
    bool nehmeZurueckInLobby();
    bool nehmeVerbindungVerloren();
    bool nehmeFortschrittSync(PaketFortschrittSync& out);
    struct MitspielerWechsel {
        std::string name;
        bool beigetreten = true;
    };
    bool nehmeMitspielerWechsel(MitspielerWechsel& out);

private:
    struct VorhersagePunkt {
        std::uint32_t seq = 0;
        Vec3 ort;
    };
    struct SnapshotPunkt {
        double zeit = 0.0;
        PaketSnapshot snap;
    };

    void wendeSnapshotAn(Welt& welt, const PaketSnapshot& snap);
    void wendeEreignisseAn(Welt& welt, const PaketEreignis& ep);
    bool berechneInterpFenster(double zeitSek, const SnapshotPunkt*& a, const SnapshotPunkt*& b, float& t);

    NetzClient netz_;
    Phase phase_ = Phase::Aus;
    std::string adresse_;
    std::uint16_t port_ = NETZ_STANDARD_PORT;
    std::string name_ = "Spieler";
    std::string loadoutText_;
    AussehenNetz aussehen_;
    std::string ticket_;
    std::string fehler_;
    std::string statusText_;

    int eigenerPlatz_ = -1;
    bool allesFrei_ = false;
    bool istSolo_ = false;
    bool mitKonto_ = false;
    bool raumPrivat_ = false;
    std::string raumCode_;
    bool bereit_ = false;
    bool hardcore_ = false;
    std::uint64_t rundenSaat_ = 1;
    PaketLobbyZustand lobby_;
    std::deque<PaketFortschrittSync> fortschrittSyncQueue_;
    std::deque<MitspielerWechsel> mitspielerWechselQueue_;

    bool sigRundeGestartet_ = false;
    bool sigZurueckInLobby_ = false;
    bool sigGetrennt_ = false;

    std::uint32_t naechsteSeq_ = 1;
    std::uint32_t letzterServerTakt_ = 0;
    std::uint32_t renderServerTakt_ = 0;
    std::uint8_t renderServerTaktFrac_ = 0;
    int zuschauerPlatz_ = -1;
    bool hatServerUhr_ = false;
    double serverUhrVersatz_ = 0.0;
    std::uint32_t letzteWaffenAktionSeq_ = 0;
    std::uint32_t letzteSchussSeq_ = 0;
    bool warAmNachladen_ = false;
    std::array<VorhersagePunkt, 128> vorhersage_{};
    std::deque<ClientEingabeEintrag> eingabeVerlauf_;
    std::deque<SnapshotPunkt> snapPuffer_;
    std::vector<Vec3> gegnerLauf_; // M5e: letzte Laufrichtung je Gegner-Platz (nur fürs Aussehen)
    bool hatSnapshot_ = false;
    bool neuerSnapshotDa_ = false;
    PaketSnapshot letzterSnap_;
    // v14 (Grundgerüst 29.11.2026): letzter Welt-Block der neuen Feld-Ausrüstungen & Killserien (Paket FeldKsWelt).
    PaketFeldKsWelt letzteFeldKs_;
    std::vector<Ereignis> offeneNetzEreignisse_;
    std::vector<FortschrittsEreignis> offenerNetzFortschritt_;
};

} // namespace milly
