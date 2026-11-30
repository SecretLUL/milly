// Autoritärer Multi-Raum-Spielserver (M6): verwaltet bis zu 12 parallele Solo- & Koop-Räume,
// je bis zu 10 Spieler, 60-Hz-Spielkern auf dem Industriegelände, 30-Hz-Snapshots,
// zuverlässige Ereignisse und (mit KontoSpeicher) 100 % cheat-sicheren Server-Fortschritt.
#pragma once

#include "core/build.h"
#include "core/progress.h"
#include "core/account.h"
#include "core/net.h"
#include "core/game.h"
#include "core/update.h"
#include "core/values.h"

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace milly {

// Nur für lokale Koop-Tests (standardmäßig alles aus; nie im Konto-/Live-Betrieb).
struct KoopTestOptionen {
    bool killserienBereit = false; // Alle 3 Killserien-Plätze & Feld-Ausrüstung beim Rundenstart sofort bereit
    bool testGegner = false;       // Feste Reihe stehender Test-Gegner vor dem Startbereich (Wellen pausiert)
};

class KoopServer {
public:
    KoopServer(std::shared_ptr<const Werte> werte, bool allesFrei = false,
               std::shared_ptr<KontoSpeicher> konten = nullptr);
    ~KoopServer();

    void setzeTestOptionen(KoopTestOptionen opt) { testOptionen_ = opt; }
    KoopTestOptionen testOptionen() const { return testOptionen_; }

    bool starte(std::uint16_t port = NETZ_STANDARD_PORT, std::string* fehler = nullptr);
    void stoppe();
    bool laeuft() const { return netz_.laeuft(); }
    std::uint16_t port() const { return netz_.port(); }

    // Verarbeitet ankommende Netz-Pakete und rechnet genau einen 60-Hz-Takt für alle aktiven Räume.
    void schritt();
    // Lauscht zwischen zwei Takten auf Pakete (beantwortet ENet-Pings sofort, ohne CPU-Last).
    void lausche(int warteMs);

    // Selbst-Updater (M5d, Schritt 17): Der Server gibt aus diesem Paket-Ordner Updates an die Spiele heraus.
    bool ladeUpdateQuelle(const std::string& ordner, std::string* fehler = nullptr);
    const UpdateQuelle& updateQuelle() const { return update_; }

    bool imSpiel() const;
    bool allesFrei() const { return allesFrei_; }
    bool mitKonten() const { return konten_ != nullptr; }
    int spielerAnzahl() const;
    int raumAnzahl() const { return static_cast<int>(raeume_.size()); }
    const Spiel* spiel() const;

    // Thread-sichere Liste der öffentlichen Koop-Räume für die HTTP-API.
    std::vector<OffenerRaumInfo> offeneRaeume() const;
    // Prüft thread-sicher, ob dieses Konto gerade in einer aktiven Lobby oder Runde ist.
    bool kontoAktiv(const std::string& kontoId) const;

private:
    struct ClientSlot {
        bool belegt = false;
        int clientId = -1;
        std::string name;
        std::string kontoId;
        bool hatKonto = false;
        Fortschritt fortschritt;
        bool fortschrittGeaendert = false;
        bool rundeGebucht = false;
        Loadout loadout;
        AussehenNetz aussehen; // v15: geprüftes Aussehen (Skin, Accessoires, Profilbild, Banner, Level)
        bool bereit = false;
        Eingabe eingabe;
        bool hatEingabe = false;
        std::uint32_t letzteEmpfangeneSeq = 0;
        std::uint32_t letzteVerarbeiteteSeq = 0;
        std::uint32_t lagTakt = 0;
        std::deque<ClientEingabeEintrag> eingabeQueue;
        int leereTakte = 0;
        int zuschauerPlatz = -1;
        float beigetretenBeiZeit = 0.0f; // Rundenzeit bei Beitritt (für genaue Spielzeit-Buchung bei Nachjoinern)
    };

    struct Raum {
        std::string code;
        bool istSolo = false;
        bool privat = false;
        bool hardcore = false;
        bool pausiert = false;
        float pauseSekunden = 0.0f;
        std::array<ClientSlot, MAX_KOOP_SPIELER> clients{};
        bool imSpiel = false;
        std::unique_ptr<Spiel> spiel;
        std::uint64_t rundenSaat = 1;
        std::uint64_t rundenZaehler = 0;
        int letzteGespeicherteWelle = 0;
        float endeWartezeit = 0.0f;
        // Anti-Exploit: Konten/Namen, die in dieser Kampf-Welle bereits am Boden/ausgeblutet waren und getrennt haben.
        std::vector<std::string> gesperrtDieseWelle;
        // Online-Solo, „Runde beenden“ aus der Pause: Die Welt läuft noch kurz weiter (damit das Rundenende beim
        // Spieler ankommt) und steht dann still, wie im Spiel ohne Server: Hinter der Auswertung schießt niemand
        // mehr auf den lebenden Spieler.
        bool vonHandBeendet = false;
        int takteNachEnde = 0;

        int spielerAnzahl() const;
        int maxSpieler() const { return istSolo ? 1 : MAX_KOOP_SPIELER; }
        int freierPlatz() const;
        int findePlatzFuerClient(int clientId) const;
        bool istRundeBeendet() const;
    };

    bool findeClient(int clientId, std::size_t* raumIdx, int* platz) const;
    Raum* findeRaumNachCode(const std::string& code);
    Raum* findeOffenenKoopRaum();
    Raum* erstelleRaum(bool istSolo, bool privat);
    std::string erzeugeRaumCode() const;
    void trenneDoppeltesKonto(const std::string& kontoId);
    void aktualisiereRaumListe();
    void raeumeAufraeumen();

    void behandleNachricht(const NetzServer::Nachricht& msg);
    void sendeLobbyZustand(const Raum& raum);
    AussehenNetz pruefeAussehen(const ClientSlot& c, const AussehenNetz& wunsch) const;
    void sendeFortschrittSync(const ClientSlot& c, const std::vector<std::string>& meldungen, bool rundeBeendet);
    void bucheRundenEndeFuerSpieler(Raum& raum, int platz, bool sendeSync);
    void speichereRaumZwischenstand(Raum& raum, bool sendeSync);
    void starteNeueRunde(Raum& raum);
    void zurueckZurLobby(Raum& raum);
    void schrittRaum(Raum& raum);
    void sendeRundenDaten(Raum& raum);
    void sendeSnapshotAnSpieler(Raum& raum, int platz, std::uint32_t sTakt, std::uint32_t fassMaske,
                                const std::vector<PaketSnapshot::GegnerEintrag>& lebendeGegner, bool zuverlaessig);
    void sendeSofortSnapshot(Raum& raum, int platz);
    static std::string spielerSperrSchluessel(const ClientSlot& c);
    static void merkeWellenSperre(Raum& raum, const ClientSlot& c);
    static bool hatWellenSperre(const Raum& raum, const ClientSlot& c);

    std::shared_ptr<const Werte> werte_;
    bool allesFrei_ = false;
    KoopTestOptionen testOptionen_{};
    std::shared_ptr<KontoSpeicher> konten_;
    NetzServer netz_;
    UpdateQuelle update_;
    std::vector<std::unique_ptr<Raum>> raeume_;
    std::uint64_t globaleRundenZaehler_ = 0;
    std::uint32_t taktZaehler_ = 0;
    std::size_t letzteSnapBytes_ = 0;
    float maxTaktMs_ = 0.0f;

    mutable std::mutex raumListeSperre_;
    std::vector<OffenerRaumInfo> offeneRaeumeCache_;
    std::vector<std::string> aktiveKontenCache_;
};

} // namespace milly
