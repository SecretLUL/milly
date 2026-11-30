#include "kern/koop_server.h"

#include "kern/karte.h"
#include "kern/takt.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <vector>

namespace milly {

namespace {

inline constexpr float SOLO_PAUSE_TIMEOUT_SEK = 900.0f; // 15 Minuten Inaktivität in Online-Solo-Pause

bool istEreignisFuerSpieler(const Ereignis& e, int platz) {
    if (e.spieler < 0) return true;
    switch (e.art) {
    case EreignisArt::Schuss:
    case EreignisArt::SchussGedaempft:
    case EreignisArt::SchrotSchuss:
    case EreignisArt::GranatAbschuss:
    case EreignisArt::Einschlag:
    case EreignisArt::Austritt:
    case EreignisArt::Explosion:
    case EreignisArt::GegnerSchuss:
    case EreignisArt::GegnerSchrot:
    case EreignisArt::GegnerMg:
    case EreignisArt::GegnerSchritt:
    case EreignisArt::GegnerLmg:
    case EreignisArt::GegnerMp:
    case EreignisArt::GegnerSniper:
    case EreignisArt::GegnerGranatwerfer:
    case EreignisArt::GegnerMesser:
    case EreignisArt::GegnerSchrittSchwer:
    case EreignisArt::GegnerSchrei:
    case EreignisArt::GegnerPistole:
    case EreignisArt::SchildTreffer:
    case EreignisArt::SchildFensterTreffer:
    case EreignisArt::GegnerTreffer:
    case EreignisArt::GegnerGestorben:
    case EreignisArt::GranateWurf:
    case EreignisArt::GranateAbprall:
    case EreignisArt::BlendKnall:
    case EreignisArt::RauchStart:
    case EreignisArt::HelmTreffer:
    case EreignisArt::HelmAb:
    case EreignisArt::WelleStart:
    case EreignisArt::WelleEnde:
    case EreignisArt::WellenRisikoAktiv:
    case EreignisArt::Zwischenziel:
    case EreignisArt::RundeVorbei:
    case EreignisArt::SpielerAmBoden:
    case EreignisArt::SpielerAufgehoben:
    case EreignisArt::SpielerAusgeblutet:
    case EreignisArt::MesserSchwung:
    case EreignisArt::MesserTreffer:
    case EreignisArt::MolotovBruch:
    case EreignisArt::C4Klebt:
    case EreignisArt::C4Zuenden:
    case EreignisArt::ClaymorePlatz:
    case EreignisArt::ClaymoreAusloesen:
    case EreignisArt::StimNutzen:
    case EreignisArt::FeldKistePlatz:
    case EreignisArt::FeldKisteNutzen:
    case EreignisArt::RaketeAbschuss:
    case EreignisArt::SpezialWelleAnkuendigung:
    case EreignisArt::AuftragStart:
    case EreignisArt::AuftragErledigt:
    case EreignisArt::AuftragGescheitert:
    case EreignisArt::BeuteSelten:
    case EreignisArt::UavAktiv:
    case EreignisArt::MoerserAnflug:
    case EreignisArt::MoerserEinschlag:
    case EreignisArt::OverdriveAktiv:
    case EreignisArt::Ping:
    case EreignisArt::PyroFlamme:
    case EreignisArt::PyroTankExplosion:
    case EreignisArt::GegnerDmr:
    case EreignisArt::PhantomTeleport:
    case EreignisArt::PhantomKatanaZiehen:
    case EreignisArt::PhantomKatanaHieb:
    case EreignisArt::SentryAufbau:
    case EreignisArt::SentryZiel:
    case EreignisArt::SentrySchuss:
    case EreignisArt::DrohneExplosion:
    case EreignisArt::EmpExplosion:
    case EreignisArt::VexAnkuendigung:
    case EreignisArt::VexLandung:
    case EreignisArt::VexPhaseWechsel:
    case EreignisArt::VexLaserWarnung:
    case EreignisArt::VexFackel:
    case EreignisArt::VexRaketenFaecher:
    case EreignisArt::VexStromausfallHack:
    case EreignisArt::VexSchildUeberladung:
    case EreignisArt::VexSchildBruch:
    case EreignisArt::VexModulZerstoert:
    case EreignisArt::VexExoSprung:
    case EreignisArt::VexLeibwaechterRuf:
    case EreignisArt::VexBesiegt:
    // Grundgerüst 29.11.2026: Welt-Ereignisse der neuen Feld-Ausrüstungen & Killserien hören/sehen alle.
    case EreignisArt::SanitaeterAufgestellt:
    case EreignisArt::SanitaeterAus:
    case EreignisArt::SpezialMagazinSchuss:
    case EreignisArt::AdrenalinAufstehen:
    case EreignisArt::StoerImpulsAnflug:
    case EreignisArt::StoerImpulsTreffer:
    case EreignisArt::NapalmAnforderung:
    case EreignisArt::NapalmEinschlag:
    case EreignisArt::NapalmBrennt:
    case EreignisArt::SpielerSentryAufbau:
    case EreignisArt::SpielerSentrySchuss:
    case EreignisArt::SpielerSentryKaputt:
    case EreignisArt::JaegerDrohneStart:
    case EreignisArt::JaegerDrohneExplosion:
    case EreignisArt::AnzugAn:
    case EreignisArt::AnzugAus:
    case EreignisArt::MinigunAnlauf:
    case EreignisArt::MinigunSchuss:
    case EreignisArt::MinigunAuslauf:
        return true;
    default:
        return e.spieler == platz;
    }
}

std::string grossbuchstaben(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string kleinbuchstaben(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

int KoopServer::Raum::spielerAnzahl() const {
    int n = 0;
    for (int p = 0; p < maxSpieler(); ++p) n += clients[static_cast<std::size_t>(p)].belegt ? 1 : 0;
    return n;
}

int KoopServer::Raum::freierPlatz() const {
    for (int p = 0; p < maxSpieler(); ++p) {
        if (!clients[static_cast<std::size_t>(p)].belegt) return p;
    }
    return -1;
}

int KoopServer::Raum::findePlatzFuerClient(int clientId) const {
    for (int p = 0; p < maxSpieler(); ++p) {
        if (clients[static_cast<std::size_t>(p)].belegt && clients[static_cast<std::size_t>(p)].clientId == clientId) {
            return p;
        }
    }
    return -1;
}

bool KoopServer::Raum::istRundeBeendet() const {
    return imSpiel && spiel && spiel->zustand().wellen.phase == WellenPhase::Ende;
}

std::string KoopServer::spielerSperrSchluessel(const ClientSlot& c) {
    if (c.hatKonto && !c.kontoId.empty()) return "k:" + c.kontoId;
    if (!c.name.empty()) return "n:" + kleinbuchstaben(c.name);
    return {};
}

void KoopServer::merkeWellenSperre(Raum& raum, const ClientSlot& c) {
    const std::string key = spielerSperrSchluessel(c);
    if (key.empty()) return;
    if (std::find(raum.gesperrtDieseWelle.begin(), raum.gesperrtDieseWelle.end(), key) == raum.gesperrtDieseWelle.end()) {
        raum.gesperrtDieseWelle.push_back(key);
    }
}

bool KoopServer::hatWellenSperre(const Raum& raum, const ClientSlot& c) {
    const std::string key = spielerSperrSchluessel(c);
    if (key.empty()) return false;
    return std::find(raum.gesperrtDieseWelle.begin(), raum.gesperrtDieseWelle.end(), key) != raum.gesperrtDieseWelle.end();
}

KoopServer::KoopServer(std::shared_ptr<const Werte> werte, bool allesFrei, std::shared_ptr<KontoSpeicher> konten)
    : werte_(std::move(werte)), allesFrei_(allesFrei), konten_(std::move(konten)) {
    if (!konten_) {
        // Klassischer Einzel-Raum-Modus ohne Konten (lokaler Koop-Server / bestehende Tests).
        auto r = std::make_unique<Raum>();
        r->code = "LOKAL";
        raeume_.push_back(std::move(r));
    }
}

KoopServer::~KoopServer() {
    stoppe();
}

bool KoopServer::starte(std::uint16_t port, std::string* fehler) {
    return netz_.starte(port, fehler);
}

void KoopServer::stoppe() {
    // Vor dem Beenden alle laufenden Online-Fortschritte sicher speichern.
    for (auto& raum : raeume_) {
        if (raum->imSpiel && raum->spiel) {
            for (int p = 0; p < raum->maxSpieler(); ++p) {
                if (raum->clients[static_cast<std::size_t>(p)].belegt) {
                    bucheRundenEndeFuerSpieler(*raum, p, false);
                }
            }
        }
    }
    netz_.stoppe();
    raeume_.clear();
    if (!konten_) {
        auto r = std::make_unique<Raum>();
        r->code = "LOKAL";
        raeume_.push_back(std::move(r));
    }
    aktualisiereRaumListe();
}

bool KoopServer::imSpiel() const {
    for (const auto& r : raeume_) {
        if (r->imSpiel) return true;
    }
    return false;
}

int KoopServer::spielerAnzahl() const {
    int summe = 0;
    for (const auto& r : raeume_) summe += r->spielerAnzahl();
    return summe;
}

const Spiel* KoopServer::spiel() const {
    for (const auto& r : raeume_) {
        if (r->spiel) return r->spiel.get();
    }
    return nullptr;
}

std::vector<OffenerRaumInfo> KoopServer::offeneRaeume() const {
    std::lock_guard<std::mutex> lock(raumListeSperre_);
    return offeneRaeumeCache_;
}

bool KoopServer::kontoAktiv(const std::string& kontoId) const {
    std::lock_guard<std::mutex> lock(raumListeSperre_);
    return std::find(aktiveKontenCache_.begin(), aktiveKontenCache_.end(), kontoId) != aktiveKontenCache_.end();
}

bool KoopServer::findeClient(int clientId, std::size_t* raumIdx, int* platz) const {
    for (std::size_t i = 0; i < raeume_.size(); ++i) {
        const int p = raeume_[i]->findePlatzFuerClient(clientId);
        if (p >= 0) {
            if (raumIdx) *raumIdx = i;
            if (platz) *platz = p;
            return true;
        }
    }
    return false;
}

KoopServer::Raum* KoopServer::findeRaumNachCode(const std::string& code) {
    const std::string ziel = grossbuchstaben(code);
    for (auto& r : raeume_) {
        if (!r->istSolo && r->code == ziel) return r.get();
    }
    return nullptr;
}

KoopServer::Raum* KoopServer::findeOffenenKoopRaum() {
    // Zuerst offene Räume in der Lobby bevorzugen, danach laufende (nicht beendete) Runden zum Nachjoinen.
    for (auto& r : raeume_) {
        if (!r->istSolo && !r->privat && !r->imSpiel && r->freierPlatz() >= 0) return r.get();
    }
    for (auto& r : raeume_) {
        if (!r->istSolo && !r->privat && r->imSpiel && !r->istRundeBeendet() && r->freierPlatz() >= 0) return r.get();
    }
    return nullptr;
}

std::string KoopServer::erzeugeRaumCode() const {
    static constexpr const char* ZEICHEN = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    constexpr std::size_t ANZ = 32;
    for (int versuch = 0; versuch < 64; ++versuch) {
        std::uint8_t roh[4]{};
        if (!zufallsBytes(roh, sizeof roh)) {
            const auto t = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) +
                           static_cast<std::uint64_t>(versuch * 997);
            for (int i = 0; i < 4; ++i) roh[i] = static_cast<std::uint8_t>((t >> (i * 8)) & 0xFFu);
        }
        std::string code(4, 'A');
        for (int i = 0; i < 4; ++i) code[static_cast<std::size_t>(i)] = ZEICHEN[roh[i] % ANZ];
        bool belegt = false;
        for (const auto& r : raeume_) {
            if (r->code == code) belegt = true;
        }
        if (!belegt) return code;
    }
    return "R" + std::to_string(raeume_.size() + 1);
}

KoopServer::Raum* KoopServer::erstelleRaum(bool istSolo, bool privat) {
    if (static_cast<int>(raeume_.size()) >= MAX_KOOP_RAEUME) return nullptr;
    auto r = std::make_unique<Raum>();
    r->istSolo = istSolo;
    r->privat = istSolo ? true : privat;
    r->code = istSolo ? "SOLO" : erzeugeRaumCode();
    Raum* zeiger = r.get();
    raeume_.push_back(std::move(r));
    return zeiger;
}

void KoopServer::trenneDoppeltesKonto(const std::string& kontoId) {
    if (kontoId.empty()) return;
    for (auto& r : raeume_) {
        for (int p = 0; p < r->maxSpieler(); ++p) {
            ClientSlot& c = r->clients[static_cast<std::size_t>(p)];
            if (c.belegt && c.hatKonto && c.kontoId == kontoId) {
                const int alterClient = c.clientId;
                if (r->imSpiel && r->spiel) {
                    if (r->spiel->zustand().wellen.phase == WellenPhase::Kampf) {
                        const SpielerZustand& sp = r->spiel->spielerFuerPlatz(p);
                        if (sp.tot || sp.amBodenLiegt || sp.ausgeblutet) merkeWellenSperre(*r, c);
                    }
                    bucheRundenEndeFuerSpieler(*r, p, false);
                }
                c = ClientSlot{};
                if (r->spiel) r->spiel->entferneKoopSpieler(p);
                netz_.trenneClient(alterClient);
                if (r->spielerAnzahl() == 0 && r->imSpiel) zurueckZurLobby(*r);
                else sendeLobbyZustand(*r);
            }
        }
    }
    raeumeAufraeumen();
}

void KoopServer::aktualisiereRaumListe() {
    std::vector<OffenerRaumInfo> liste;
    std::vector<std::string> aktiveKonten;
    for (const auto& r : raeume_) {
        for (int p = 0; p < r->maxSpieler(); ++p) {
            const ClientSlot& cs = r->clients[static_cast<std::size_t>(p)];
            if (cs.belegt && cs.hatKonto && !cs.kontoId.empty()) aktiveKonten.push_back(cs.kontoId);
        }
        if (r->istSolo || r->privat) continue;
        if (r->istRundeBeendet()) continue; // Beendete Runden (Auswertung-Countdown) nicht mehr zum Nachjoinen anbieten
        const int anz = r->spielerAnzahl();
        if (anz <= 0) continue;
        OffenerRaumInfo info;
        info.code = r->code;
        info.spieler = anz;
        info.maxSpieler = r->maxSpieler();
        info.imSpiel = r->imSpiel;
        info.welle = (r->imSpiel && r->spiel) ? std::max(r->spiel->zustand().wellen.welle, 0) : 0;
        info.hardcore = r->hardcore;
        for (int p = 0; p < r->maxSpieler(); ++p) {
            if (r->clients[static_cast<std::size_t>(p)].belegt) {
                info.hostName = r->clients[static_cast<std::size_t>(p)].name;
                break;
            }
        }
        liste.push_back(std::move(info));
    }
    std::lock_guard<std::mutex> lock(raumListeSperre_);
    offeneRaeumeCache_ = std::move(liste);
    aktiveKontenCache_ = std::move(aktiveKonten);
}

void KoopServer::raeumeAufraeumen() {
    if (!konten_) return; // Klassischer Einzel-Raum bleibt immer bestehen.
    raeume_.erase(std::remove_if(raeume_.begin(), raeume_.end(),
                                 [](const std::unique_ptr<Raum>& r) { return r->spielerAnzahl() == 0; }),
                  raeume_.end());
    aktualisiereRaumListe();
}

// v15 (Spieler-Profil): Was ein Client als Aussehen wünscht, wird hier geprüft: Unbekannte Nummern werden zum
// Standard-Teil; mit Konto fällt außerdem alles weg, was der Spielstand des Servers noch nicht freigibt.
AussehenNetz KoopServer::pruefeAussehen(const ClientSlot& c, const AussehenNetz& wunsch) const {
    const bool streng = c.hatKonto && !allesFrei_;
    const Aussehen sauber = wirksamesAussehen(aussehenAusNetz(*werte_, wunsch), *werte_, streng ? &c.fortschritt : nullptr);
    const int level = c.hatKonto ? spielerLevel(werte_->fortschritt, c.fortschritt.spielerXp).level
                                 : std::min<int>(wunsch.level, hoechstesSpielerLevel(werte_->fortschritt));
    return aussehenZuNetz(*werte_, sauber, level);
}

void KoopServer::sendeLobbyZustand(const Raum& raum) {
    PaketLobbyZustand lz;
    lz.imSpiel = raum.imSpiel;
    lz.allesFrei = allesFrei_;
    lz.raumPrivat = raum.privat;
    lz.hardcore = raum.hardcore;
    lz.raumCode = raum.code;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        const ClientSlot& c = raum.clients[static_cast<std::size_t>(p)];
        LobbySpielerInfo& info = lz.spieler[static_cast<std::size_t>(p)];
        info.belegt = c.belegt;
        if (!c.belegt) continue;
        info.name = c.name;
        info.primaerWaffe = static_cast<std::uint8_t>(c.loadout.primaer);
        info.loadoutText = alsTextMitgenommen(c.loadout); // höchstens 512 Zeichen im Paket: nur mitgenommene Waffen
        info.bereit = c.bereit;
        info.pingMs = static_cast<std::uint16_t>(std::clamp(netz_.pingMs(c.clientId), 0, 9999));
        info.aussehen = c.aussehen;
        // Bei Konten kennt der Server das Level selbst (Levelaufstiege erscheinen so auch bei den Mitspielern).
        if (c.hatKonto) {
            info.aussehen.level =
                static_cast<std::uint8_t>(std::clamp(spielerLevel(werte_->fortschritt, c.fortschritt.spielerXp).level, 0, 255));
        }
    }
    const auto daten = packeLobbyZustand(lz);
    for (int p = 0; p < raum.maxSpieler(); ++p) {
        const ClientSlot& c = raum.clients[static_cast<std::size_t>(p)];
        if (c.belegt) netz_.sendeAn(c.clientId, daten, true);
    }
}

void KoopServer::sendeFortschrittSync(const ClientSlot& c, const std::vector<std::string>& meldungen, bool rundeBeendet) {
    if (!c.belegt || !c.hatKonto) return;
    PaketFortschrittSync p;
    p.fortschrittText = alsText(c.fortschritt);
    p.meldungen = meldungen;
    p.rundeBeendet = rundeBeendet;
    netz_.sendeAn(c.clientId, packeFortschrittSync(p), true);
}

void KoopServer::bucheRundenEndeFuerSpieler(Raum& raum, int platz, bool sendeSync) {
    if (!konten_ || allesFrei_ || !raum.spiel) return;
    ClientSlot& c = raum.clients[static_cast<std::size_t>(platz)];
    if (!c.belegt || !c.hatKonto || c.rundeGebucht) return;
    const SpielZustand zp = raum.spiel->zustandFuerSpieler(platz);
    const float eigeneSpielzeit = std::max(zp.wellen.zeit - c.beigetretenBeiZeit, 0.0f);
    bucheRundenEnde(c.fortschritt, *werte_, zp.wellen.welle, eigeneSpielzeit, zp.anzeige);
    c.rundeGebucht = true;
    c.fortschrittGeaendert = false;
    std::string speicherFehler;
    if (!konten_->speichereServerFortschritt(c.kontoId, c.fortschritt, &speicherFehler)) {
        std::printf("[Server] WARNUNG: Fortschritt fuer '%s' nicht gespeichert: %s\n", c.kontoId.c_str(), speicherFehler.c_str());
        std::fflush(stdout);
    }
    if (sendeSync) sendeFortschrittSync(c, {}, true);
}

void KoopServer::speichereRaumZwischenstand(Raum& raum, bool sendeSync) {
    if (!konten_ || allesFrei_) return;
    for (int p = 0; p < raum.maxSpieler(); ++p) {
        ClientSlot& c = raum.clients[static_cast<std::size_t>(p)];
        if (!c.belegt || !c.hatKonto || !c.fortschrittGeaendert) continue;
        std::string speicherFehler;
        if (konten_->speichereServerFortschritt(c.kontoId, c.fortschritt, &speicherFehler)) {
            c.fortschrittGeaendert = false;
        } else {
            std::printf("[Server] WARNUNG: Zwischenstand fuer '%s' nicht gespeichert: %s\n", c.kontoId.c_str(), speicherFehler.c_str());
            std::fflush(stdout);
        }
        if (sendeSync) sendeFortschrittSync(c, {}, false);
    }
}

void KoopServer::starteNeueRunde(Raum& raum) {
    if (raum.spielerAnzahl() <= 0) return;
    ++globaleRundenZaehler_;
    ++raum.rundenZaehler;
    const auto zeit = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::uint64_t saat = (zeit ^ (globaleRundenZaehler_ * 0x9E3779B97F4A7C15ull)) | 1ull;

    Loadout dummy;
    raum.spiel = std::make_unique<Spiel>(baueIndustriegelaende(), werte_, saat, dummy);
    raum.rundenSaat = saat;
    raum.gesperrtDieseWelle.clear();
    raum.spiel->aktiviereKoop(true);
    raum.spiel->setzeHardcore(raum.hardcore);
    raum.pausiert = false;
    raum.pauseSekunden = 0.0f;
    raum.vonHandBeendet = false;
    raum.takteNachEnde = 0;
    raum.letzteGespeicherteWelle = 0;
    for (int p = 0; p < raum.maxSpieler(); ++p) {
        ClientSlot& c = raum.clients[static_cast<std::size_t>(p)];
        if (!c.belegt) continue;
        c.bereit = false;
        c.hatEingabe = false;
        c.eingabe = Eingabe{};
        c.letzteEmpfangeneSeq = 0;
        c.letzteVerarbeiteteSeq = 0;
        c.lagTakt = 0;
        c.eingabeQueue.clear();
        c.leereTakte = 0;
        c.beigetretenBeiZeit = 0.0f;
        c.rundeGebucht = false;
        c.fortschrittGeaendert = false;
        if (c.hatKonto && !allesFrei_) {
            c.loadout = wirksamesLoadout(c.loadout, *werte_, &c.fortschritt);
        }
        raum.spiel->fuegeKoopSpielerHinzu(p, c.name, c.loadout, false);
    }
    if (!konten_) {
        if (testOptionen_.killserienBereit) raum.spiel->testMacheKoopFeldUndKillserienBereit();
        if (testOptionen_.testGegner) raum.spiel->testSetzeKoopTestGegner();
    }
    raum.imSpiel = true;
    raum.endeWartezeit = 0.0f;

    for (int p = 0; p < raum.maxSpieler(); ++p) {
        const ClientSlot& c = raum.clients[static_cast<std::size_t>(p)];
        if (!c.belegt) continue;
        PaketRundeStart rs;
        rs.saat = saat;
        rs.allesFrei = allesFrei_;
        rs.eigenerPlatz = static_cast<std::int8_t>(p);
        rs.istSolo = raum.istSolo;
        rs.hardcore = raum.hardcore;
        netz_.sendeAn(c.clientId, packeRundeStart(rs), true);
    }
    sendeLobbyZustand(raum);
    aktualisiereRaumListe();
    std::printf("[Server] Raum %s (%s): Runde #%llu gestartet (%d Spieler, Saat %llu)\n",
                raum.code.c_str(), raum.istSolo ? "Solo" : "Koop",
                static_cast<unsigned long long>(globaleRundenZaehler_), raum.spielerAnzahl(),
                static_cast<unsigned long long>(saat));
    std::fflush(stdout);
}

void KoopServer::zurueckZurLobby(Raum& raum) {
    if (raum.imSpiel && raum.spiel) {
        for (int p = 0; p < raum.maxSpieler(); ++p) {
            if (raum.clients[static_cast<std::size_t>(p)].belegt) {
                bucheRundenEndeFuerSpieler(raum, p, true);
            }
        }
    }
    raum.imSpiel = false;
    raum.pausiert = false;
    raum.pauseSekunden = 0.0f;
    raum.vonHandBeendet = false;
    raum.takteNachEnde = 0;
    raum.rundenSaat = 1;
    raum.gesperrtDieseWelle.clear();
    raum.spiel.reset();
    raum.endeWartezeit = 0.0f;
    for (ClientSlot& c : raum.clients) c.bereit = false;
    sendeLobbyZustand(raum);
    aktualisiereRaumListe();
    std::printf("[Server] Raum %s: Zurueck in der Lobby (%d Spieler)\n", raum.code.c_str(), raum.spielerAnzahl());
    std::fflush(stdout);
}

bool KoopServer::ladeUpdateQuelle(const std::string& ordner, std::string* fehler) {
    return update_.lade(ordner, fehler);
}

void KoopServer::behandleNachricht(const NetzServer::Nachricht& msg) {
    if (msg.art == NetzServer::Nachricht::Art::Verbunden) {
        std::printf("[Server] Verbindung #%d eingegangen\n", msg.clientId);
        std::fflush(stdout);
        return;
    }
    if (msg.art == NetzServer::Nachricht::Art::Getrennt) {
        std::size_t raumIdx = 0;
        int platz = -1;
        if (findeClient(msg.clientId, &raumIdx, &platz)) {
            Raum& raum = *raeume_[raumIdx];
            ClientSlot& c = raum.clients[static_cast<std::size_t>(platz)];
            std::printf("[Server] Spieler '%s' (Raum %s, Platz %d) hat getrennt\n", c.name.c_str(), raum.code.c_str(), platz);
            std::fflush(stdout);
            if (raum.imSpiel && raum.spiel) {
                if (raum.spiel->zustand().wellen.phase == WellenPhase::Kampf) {
                    const SpielerZustand& sp = raum.spiel->spielerFuerPlatz(platz);
                    if (sp.tot || sp.amBodenLiegt || sp.ausgeblutet) merkeWellenSperre(raum, c);
                }
                bucheRundenEndeFuerSpieler(raum, platz, false);
            }
            c = ClientSlot{};
            if (raum.spiel) raum.spiel->entferneKoopSpieler(platz);
            if (raum.spielerAnzahl() == 0 && raum.imSpiel) {
                zurueckZurLobby(raum);
            } else {
                sendeLobbyZustand(raum);
            }
            raeumeAufraeumen();
        }
        return;
    }
    if (msg.art != NetzServer::Nachricht::Art::Paket) return;

    // Selbst-Updater (M5d, Schritt 17): unabhängig von Spielversion & Konto.
    if (beantworteUpdateAnfrage(netz_, msg, &update_)) return;

    if (msg.paketArt == PaketArt::Hallo) {
        PaketHallo h;
        if (!entpackeHallo(msg.daten.data(), msg.daten.size(), h)) return;
        PaketWillkommen w;
        if (h.version != NETZ_PROTOKOLL_VERSION) {
            w.angenommen = false;
            w.grund = "Falsche Spielversion (Server erwartet Protokoll v" + std::to_string(NETZ_PROTOKOLL_VERSION) +
                      "). Bitte schließe Milly und starte Milly.exe neu, um das Update automatisch zu laden.";
            netz_.sendeAn(msg.clientId, packeWillkommen(w), true);
            netz_.trenneClient(msg.clientId);
            return;
        }

        SpielTicketDaten ticketDaten;
        KontoProfil profil;
        bool hatKonto = false;
        if (konten_) {
            if (!konten_->loeseSpielTicketEin(h.ticket, &ticketDaten)) {
                w.angenommen = false;
                w.grund = "Anmeldung abgelaufen oder ungültig. Bitte erneut anmelden.";
                netz_.sendeAn(msg.clientId, packeWillkommen(w), true);
                netz_.trenneClient(msg.clientId);
                return;
            }
            if (!konten_->ladeProfil(ticketDaten.kontoId, &profil)) {
                w.angenommen = false;
                w.grund = "Spielstand konnte auf dem Server nicht geladen werden.";
                netz_.sendeAn(msg.clientId, packeWillkommen(w), true);
                netz_.trenneClient(msg.clientId);
                return;
            }
            hatKonto = true;
            // Dasselbe Konto darf nicht gleichzeitig in zwei Räumen spielen.
            trenneDoppeltesKonto(ticketDaten.kontoId);
        }

        // Ziel-Raum bestimmen.
        Raum* raum = nullptr;
        if (!konten_) {
            raum = raeume_.empty() ? erstelleRaum(false, false) : raeume_.front().get();
        } else if (ticketDaten.modus == SpielModusWunsch::Solo) {
            raum = erstelleRaum(true, true);
            if (raum) raum->hardcore = ticketDaten.hardcore;
        } else if (ticketDaten.modus == SpielModusWunsch::KoopErstellen) {
            raum = erstelleRaum(false, ticketDaten.privat);
            if (raum) raum->hardcore = ticketDaten.hardcore;
        } else {
            if (!ticketDaten.raumCode.empty()) {
                raum = findeRaumNachCode(ticketDaten.raumCode);
                if (!raum) {
                    w.angenommen = false;
                    w.grund = "Raum '" + grossbuchstaben(ticketDaten.raumCode) + "' wurde nicht gefunden.";
                    netz_.sendeAn(msg.clientId, packeWillkommen(w), true);
                    netz_.trenneClient(msg.clientId);
                    return;
                }
            } else {
                raum = findeOffenenKoopRaum();
                if (!raum) raum = erstelleRaum(false, false);
            }
        }

        if (!raum) {
            w.angenommen = false;
            w.grund = "Alle Spielräume auf dem Server sind gerade belegt. Bitte kurz warten.";
            netz_.sendeAn(msg.clientId, packeWillkommen(w), true);
            netz_.trenneClient(msg.clientId);
            return;
        }
        if (raum->istRundeBeendet()) {
            w.angenommen = false;
            w.grund = "Diese Runde ist gerade beendet. Bitte kurz warten, bis die Lobby wieder offen ist.";
            netz_.sendeAn(msg.clientId, packeWillkommen(w), true);
            netz_.trenneClient(msg.clientId);
            return;
        }
        const int platz = raum->freierPlatz();
        if (platz < 0) {
            w.angenommen = false;
            w.grund = "Dieser Raum ist bereits voll (maximal " + std::to_string(raum->maxSpieler()) + " Spieler).";
            netz_.sendeAn(msg.clientId, packeWillkommen(w), true);
            netz_.trenneClient(msg.clientId);
            return;
        }

        ClientSlot& c = raum->clients[static_cast<std::size_t>(platz)];
        c = ClientSlot{};
        c.belegt = true;
        c.clientId = msg.clientId;
        c.hatKonto = hatKonto;
        if (hatKonto) {
            c.kontoId = profil.kontoId;
            c.name = profil.anzeigeName;
            c.fortschritt = std::move(profil.fortschritt);
            Loadout wunsch = h.loadoutText.empty() ? profil.bauten.aktuell : loadoutAusText(h.loadoutText);
            bereinige(wunsch, *werte_);
            c.loadout = allesFrei_ ? wunsch : wirksamesLoadout(wunsch, *werte_, &c.fortschritt);
        } else {
            c.name = h.name.empty() ? ("Spieler " + std::to_string(platz + 1)) : h.name;
            c.loadout = loadoutAusText(h.loadoutText);
            bereinige(c.loadout, *werte_);
        }
        // v15 (Spieler-Profil): das gewünschte Aussehen prüfen. Mit Konto zählt der Spielstand des Servers
        // (Gesperrtes fällt weg), ohne Konto fallen nur unbekannte Teile weg.
        c.aussehen = pruefeAussehen(c, h.hatAussehen ? h.aussehen
                                                     : aussehenZuNetz(*werte_, hatKonto ? profil.bauten.aussehen : Aussehen{}, 0));

        w.angenommen = true;
        w.eigenerPlatz = static_cast<std::int8_t>(platz);
        w.allesFrei = allesFrei_;
        w.istSolo = raum->istSolo;
        w.mitKonto = hatKonto;
        w.raumPrivat = raum->privat;
        w.raumCode = raum->code;
        netz_.sendeAn(msg.clientId, packeWillkommen(w), true);
        if (hatKonto) sendeFortschrittSync(c, {}, false);

        std::printf("[Server] Spieler '%s' verbunden in Raum %s (%s, Platz %d)\n",
                    c.name.c_str(), raum->code.c_str(), raum->istSolo ? "Solo" : "Koop", platz);
        std::fflush(stdout);

        if (raum->istSolo) {
            // Online-Solo startet direkt ohne Lobby-Zwischenschritt!
            starteNeueRunde(*raum);
        } else if (raum->imSpiel && raum->spiel) {
            const WellenPhase ph = raum->spiel->zustand().wellen.phase;
            c.beigetretenBeiZeit = raum->spiel->zustand().wellen.zeit;
            // Echte Nachjoiner steigen sofort lebend ein (auch mitten im Kampf, mit Einstiegsschutz);
            // nur wer in derselben Welle bereits am Boden/ausgeblutet war und getrennt hat, wartet als Zuschauer.
            const bool zuschauer = (ph == WellenPhase::Kampf && hatWellenSperre(*raum, c));
            raum->spiel->fuegeKoopSpielerHinzu(platz, c.name, c.loadout, zuschauer);
            if (!konten_ && testOptionen_.killserienBereit) {
                raum->spiel->testMacheKoopFeldUndKillserienBereit(platz);
            }
            // Reihenfolge für den Nachjoiner: erst LobbyZustand (Loadouts/Skins aller Mitspieler + Info an alle),
            // dann RundeStart mit der echten Runden-Saat, dann sofortiger erster Snapshot (zuverlässig, kein Welle-0-Flackern).
            sendeLobbyZustand(*raum);
            PaketRundeStart rs;
            rs.saat = raum->rundenSaat;
            rs.allesFrei = allesFrei_;
            rs.eigenerPlatz = static_cast<std::int8_t>(platz);
            rs.istSolo = false;
            rs.hardcore = raum->hardcore;
            netz_.sendeAn(msg.clientId, packeRundeStart(rs), true);
            sendeSofortSnapshot(*raum, platz);
            aktualisiereRaumListe();
            std::printf("[Server] Spieler '%s' ist laufender Runde in Raum %s beigetreten (Platz %d, Welle %d, %s)\n",
                        c.name.c_str(), raum->code.c_str(), platz, raum->spiel->zustand().wellen.welle,
                        zuschauer ? "Zuschauer" : "sofort aktiv");
            std::fflush(stdout);
        } else {
            sendeLobbyZustand(*raum);
            aktualisiereRaumListe();
        }
        return;
    }

    // Status-Abfrage ohne Beitritt.
    if (msg.paketArt == PaketArt::StatusAnfrage) {
        if (!entpackeStatusAnfrage(msg.daten.data(), msg.daten.size())) return;
        PaketStatusAntwort a;
        a.spieler = static_cast<std::uint8_t>(std::min(spielerAnzahl(), 255));
        a.maxSpieler = static_cast<std::uint8_t>(konten_ ? MAX_KOOP_RAEUME * MAX_KOOP_SPIELER : MAX_KOOP_SPIELER);
        a.imSpiel = imSpiel();
        a.allesFrei = allesFrei_;
        a.kontoPflicht = konten_ != nullptr;
        a.aktiveRaeume = static_cast<std::uint8_t>(std::min(raeume_.size(), static_cast<std::size_t>(255)));
        int maxWelle = 0;
        for (const auto& r : raeume_) {
            if (r->imSpiel && r->spiel) maxWelle = std::max(maxWelle, r->spiel->zustand().wellen.welle);
        }
        a.welle = static_cast<std::uint16_t>(maxWelle);
        netz_.sendeAn(msg.clientId, packeStatusAntwort(a), true);
        netz_.flushe();
        return;
    }

    std::size_t raumIdx = 0;
    int platz = -1;
    if (!findeClient(msg.clientId, &raumIdx, &platz)) return;
    Raum& raum = *raeume_[raumIdx];
    ClientSlot& c = raum.clients[static_cast<std::size_t>(platz)];

    if (msg.paketArt == PaketArt::AussehenUpdate) {
        // v15: neues Aussehen (z. B. in der Lobby geändert): prüfen und an alle im Raum verteilen.
        AussehenNetz wunsch;
        if (!entpackeAussehenUpdate(msg.daten.data(), msg.daten.size(), wunsch)) return;
        c.aussehen = pruefeAussehen(c, wunsch);
        sendeLobbyZustand(raum);
        return;
    }
    if (msg.paketArt == PaketArt::LoadoutUpdate) {
        std::string text;
        if (!entpackeLoadoutUpdate(msg.daten.data(), msg.daten.size(), text)) return;
        Loadout neu = loadoutAusText(text);
        bereinige(neu, *werte_);
        if (c.hatKonto && !allesFrei_) {
            neu = wirksamesLoadout(neu, *werte_, &c.fortschritt);
        }
        c.loadout = neu;
        if (raum.imSpiel && raum.spiel) {
            const WellenPhase ph = raum.spiel->zustand().wellen.phase;
            if (ph == WellenPhase::Vorbereitung || ph == WellenPhase::Ende) {
                raum.spiel->setzeKoopLoadout(platz, c.loadout);
            }
        }
        sendeLobbyZustand(raum);
    } else if (msg.paketArt == PaketArt::LobbyAktion) {
        PaketLobbyAktion a;
        if (!entpackeLobbyAktion(msg.daten.data(), msg.daten.size(), a)) return;
        if (raum.imSpiel) {
            // Online-Solo: echtes Pausieren auf Esc (hält nur diesen einen Solo-Raum an).
            if (a.pauseSetzen && raum.istSolo) {
                raum.pausiert = a.pausiert;
                if (!raum.pausiert) raum.pauseSekunden = 0.0f;
                return;
            }
            // „Runde beenden“ im Online-Solo (oder in der Pause): beendet Runde, bucht & speichert sofort.
            if (a.rundeBeenden && raum.istSolo && raum.spiel) {
                raum.pausiert = false;
                if (raum.spiel->zustand().wellen.phase != WellenPhase::Ende) {
                    raum.spiel->beendeRundeJetzt(); // gilt im nächsten Takt (gleich in schrittRaum)
                    raum.vonHandBeendet = true;
                    raum.takteNachEnde = 0;
                }
                bucheRundenEndeFuerSpieler(raum, platz, true);
                sendeRundenDaten(raum);
                return;
            }
            // Online-Solo „Nochmal“ direkt aus der Auswertung starten.
            if (a.starten && raum.istSolo && raum.spiel && raum.spiel->zustand().wellen.phase == WellenPhase::Ende) {
                bucheRundenEndeFuerSpieler(raum, platz, false);
                starteNeueRunde(raum);
                return;
            }
            if (a.zurueckZurLobby && !raum.istSolo && raum.spiel && raum.spiel->zustand().wellen.phase == WellenPhase::Ende) {
                zurueckZurLobby(raum);
            }
            return;
        }
        if (a.hardcoreSetzen) {
            int host = -1;
            for (int p = 0; p < raum.maxSpieler(); ++p) {
                if (raum.clients[static_cast<std::size_t>(p)].belegt) {
                    host = p;
                    break;
                }
            }
            if (platz == host) {
                raum.hardcore = a.hardcore;
                sendeLobbyZustand(raum);
                aktualisiereRaumListe();
            }
            return;
        }
        c.bereit = a.bereit;
        bool alleBereit = raum.spielerAnzahl() > 0;
        for (int p = 0; p < raum.maxSpieler(); ++p) {
            const ClientSlot& cs = raum.clients[static_cast<std::size_t>(p)];
            if (cs.belegt && !cs.bereit) alleBereit = false;
        }
        if (a.starten || alleBereit) {
            starteNeueRunde(raum);
        } else {
            sendeLobbyZustand(raum);
        }
    } else if (msg.paketArt == PaketArt::ClientEingabe) {
        PaketClientEingabe ce;
        if (!entpackeClientEingabe(msg.daten.data(), msg.daten.size(), ce)) return;
        if (raum.pausiert) return; // Pausierter Online-Solo-Raum ignoriert Eingaben
        c.zuschauerPlatz = ce.zuschauerPlatz;
        std::vector<ClientEingabeEintrag> liste = ce.verlauf;
        liste.push_back({ce.seq, ce.zielTakt, ce.eingabe, ce.zielTaktFrac});
        std::sort(liste.begin(), liste.end(), [](const ClientEingabeEintrag& a, const ClientEingabeEintrag& b) {
            return static_cast<std::int32_t>(a.seq - b.seq) < 0;
        });
        // TASTE_FEUERN niemals auf fremde Blickwinkel / zielTakt zusammenführen; TASTE_PLATTE & TASTE_WAFFE_MESSER sichern.
        constexpr std::uint32_t AKTION_TASTEN = TASTE_SPRINGEN | TASTE_NACHLADEN | TASTE_FEUERMODUS |
                                                TASTE_UNTERLAUF | TASTE_MESSER | TASTE_GRANATE | TASTE_TAKTISCH |
                                                TASTE_PLATTE | TASTE_WAFFE_1 | TASTE_WAFFE_2 | TASTE_WAFFE_3 |
                                                TASTE_WAFFE_WECHSEL | TASTE_WAFFE_MESSER | TASTE_WELLEN_RISIKO |
                                                TASTE_FELD_AUSRUESTUNG | TASTE_PING | TASTE_STREAK_1 | TASTE_STREAK_2 |
                                                TASTE_STREAK_3 | TASTE_C4_ZUENDEN;
        // Das Spiel zählt seine Eingaben und beginnt bei jeder neuen Runde wieder bei 1. Nach „Nochmal“ im Online-Solo
        // kommen aber noch Eingaben mit den hohen Nummern der alten Runde an (das Spiel schickt weiter, bis es von
        // der neuen Runde erfährt). Deshalb: Eine Nummer, die weit hinter der letzten liegt, ist kein verspätetes
        // Paket (die liegen höchstens ein paar Nummern zurück), sondern der Neuanfang der Zählung, und sie gilt.
        // Vorher verwarf der Server dann alle Eingaben der neuen Runde als veraltet, und die Figur stand still, bis
        // die neue Zählung die alte eingeholt hatte (Ammar, 24.11.2026: „hänge im Spawn fest“).
        constexpr std::int32_t SEQ_NEUANFANG = 30; // eine halbe Sekunde
        for (const ClientEingabeEintrag& eintrag : liste) {
            if (eintrag.seq == 0) continue;
            const std::int32_t abstand = static_cast<std::int32_t>(eintrag.seq - c.letzteEmpfangeneSeq);
            const bool neuanfang = c.letzteEmpfangeneSeq != 0 && abstand < -SEQ_NEUANFANG;
            const bool istNeuer = c.letzteEmpfangeneSeq == 0 || abstand > 0 || neuanfang;
            if (!istNeuer) continue;
            if (neuanfang) c.eingabeQueue.clear(); // was noch aus der alten Zählung wartet, zählt nicht mehr
            c.letzteEmpfangeneSeq = eintrag.seq;
            c.eingabeQueue.push_back(eintrag);
            while (c.eingabeQueue.size() > 10) {
                const ClientEingabeEintrag alt = c.eingabeQueue.front();
                c.eingabeQueue.pop_front();
                c.eingabeQueue.front().eingabe.tasten |= (alt.eingabe.tasten & AKTION_TASTEN);
            }
        }
    }
}

void KoopServer::sendeSnapshotAnSpieler(Raum& raum, int platz, std::uint32_t sTakt, std::uint32_t fassMaske,
                                        const std::vector<PaketSnapshot::GegnerEintrag>& lebendeGegner, bool zuverlaessig) {
    if (!raum.spiel || platz < 0 || platz >= raum.maxSpieler()) return;
    const ClientSlot& c = raum.clients[static_cast<std::size_t>(platz)];
    if (!c.belegt) return;
    const SpielZustand& basis = raum.spiel->zustand();
    const Spiel::SpielerSnapshotDaten sd = raum.spiel->spielerSnapshotDaten(platz);
    const AnzeigeZustand& az = *sd.anzeige;
    PaketSnapshot snap;
    snap.serverTakt = sTakt;
    snap.bestaetigteSeq = c.letzteVerarbeiteteSeq;
    snap.wellen = basis.wellen;
    snap.wellen.schuesse = sd.schuesse;
    snap.wellen.treffer = sd.treffer;
    snap.spieler = *sd.spieler;
    snap.waffe = *sd.waffe;
    snap.ruhendeWaffe = *sd.ruhendeWaffe;
    snap.waffenPlaetze = *sd.waffenPlaetze;
    snap.waffenAnzahl = sd.waffenAnzahl;
    snap.aktiveWaffe = sd.aktiveWaffe;
    snap.kills = az.kills;
    snap.kopfschuesse = az.kopfschuesse;
    snap.xpGesamt = az.xpGesamt;
    snap.serie = az.serie;
    snap.besteSerie = az.besteSerie;
    snap.medaillen = az.medaillen;
    snap.laengsterTreffer = az.laengsterTreffer;
    snap.schaden = az.schadenSumme;
    snap.wiederbelebungen = sd.wiederbelebungen;
    snap.vorlagen = az.vorlagen;
    snap.retterKills = az.retterKills;
    snap.explosionsKills = az.explosionsKills;
    snap.spezialistenKills = az.spezialistenKills;
    snap.erlittenerSchaden = static_cast<int>(az.erlittenerSchaden + 0.5f);
    snap.waffenZaehler = az.waffen;
    snap.blendung = az.blendung;
    snap.pfeifen = az.pfeifen;
    raum.spiel->baueMitspielerListe(platz, snap.mitspieler);
    snap.gegner = lebendeGegner;
    snap.granaten = basis.granaten;
    snap.rauch = basis.rauch;
    snap.faesserStehenMaske = fassMaske;
    snap.beute = basis.beute;
    snap.helme = basis.helme;
    snap.feuerfelder = basis.feuerfelder;
    snap.weltObjekte = basis.weltObjekte;
    snap.pings = basis.pings;
    snap.moerserZiele = basis.moerserZiele;
    snap.sentries = basis.sentries;
    snap.vex = basis.vex;
    snap.hatFeldKs = !basis.feldKs.leer(); // v14: Daten selbst kommen im Paket FeldKsWelt
    if (sd.spieler->ausgeblutet) {
        if (c.zuschauerPlatz >= 0 && c.zuschauerPlatz < MAX_KOOP_SPIELER && c.zuschauerPlatz != platz) {
            snap.zuschauer = raum.spiel->zuschauerZustandFuerPlatz(c.zuschauerPlatz);
        }
        if (!snap.zuschauer.aktiv) {
            for (int q = 0; q < raum.maxSpieler(); ++q) {
                if (q == platz || !raum.clients[static_cast<std::size_t>(q)].belegt) continue;
                snap.zuschauer = raum.spiel->zuschauerZustandFuerPlatz(q);
                if (snap.zuschauer.aktiv) break;
            }
        }
    }
    const auto snapDaten = packeSnapshot(snap);
    letzteSnapBytes_ = std::max(letzteSnapBytes_, snapDaten.size());
    netz_.sendeAn(c.clientId, snapDaten, zuverlaessig);
}

void KoopServer::sendeSofortSnapshot(Raum& raum, int platz) {
    if (!raum.spiel) return;
    const SpielZustand& basis = raum.spiel->zustand();
    std::uint32_t fassMaske = 0;
    for (std::size_t i = 0; i < basis.faesser.size() && i < 32; ++i) {
        if (basis.faesser[i].steht) fassMaske |= (1u << i);
    }
    std::vector<PaketSnapshot::GegnerEintrag> lebendeGegner;
    lebendeGegner.reserve(32);
    for (std::size_t i = 0; i < basis.soldaten.size(); ++i) {
        if (!basis.soldaten[i].lebt) continue;
        lebendeGegner.push_back({static_cast<std::uint16_t>(i), basis.soldaten[i]});
    }
    // Zuverlässig auf Kanal 0 direkt hinter PaketRundeStart, damit der Nachjoiner sofort den exakten Weltstand erhält.
    sendeSnapshotAnSpieler(raum, platz, raum.spiel->koopTakt(), fassMaske, lebendeGegner, true);
}

void KoopServer::sendeRundenDaten(Raum& raum) {
    if (!raum.spiel) return;
    const std::uint32_t sTakt = raum.spiel->koopTakt();
    const bool sendeSnapshotJetzt = (taktZaehler_ % 2 == 0); // 30 Hz Snapshots

    const SpielZustand& basis = raum.spiel->zustand();
    const auto& alleEreignisse = raum.spiel->ereignisse();
    const auto& alleFortschritt = raum.spiel->fortschrittsEreignisse();

    std::vector<Leuchtspur> neueSpuren;
    for (const Leuchtspur& sp : basis.spuren) {
        if (sp.alter < static_cast<float>(TAKT_DAUER) * 0.5f) neueSpuren.push_back(sp);
    }

    std::uint32_t fassMaske = 0;
    for (std::size_t i = 0; i < basis.faesser.size() && i < 32; ++i) {
        if (basis.faesser[i].steht) fassMaske |= (1u << i);
    }

    // v14 (Grundgerüst 29.11.2026): welt-weiter Block der neuen Feld-Ausrüstungen & Killserien, einmal gepackt für alle,
    // im eigenen (unzuverlässigen) Paket neben dem Snapshot – nur wenn etwas da ist.
    std::vector<std::uint8_t> feldKsDaten;
    if (sendeSnapshotJetzt && !basis.feldKs.leer()) {
        PaketFeldKsWelt fk;
        fk.serverTakt = sTakt;
        fk.welt = basis.feldKs;
        feldKsDaten = packeFeldKsWelt(fk);
        letzteSnapBytes_ = std::max(letzteSnapBytes_, feldKsDaten.size());
    }

    std::vector<PaketSnapshot::GegnerEintrag> lebendeGegner;
    if (sendeSnapshotJetzt) {
        lebendeGegner.reserve(32);
        for (std::size_t i = 0; i < basis.soldaten.size(); ++i) {
            if (!basis.soldaten[i].lebt) continue;
            lebendeGegner.push_back({static_cast<std::uint16_t>(i), basis.soldaten[i]});
        }
    }

    for (int p = 0; p < raum.maxSpieler(); ++p) {
        ClientSlot& c = raum.clients[static_cast<std::size_t>(p)];
        if (!c.belegt) continue;

        // Autoritäre Fortschritts-Buchung direkt auf dem Server (100 % cheat-sicher!).
        std::vector<std::string> serverMeldungen;
        if (c.hatKonto && !allesFrei_ && !alleFortschritt.empty()) {
            for (const FortschrittsEreignis& f : alleFortschritt) {
                if (f.spieler < 0 || f.spieler == p) {
                    const auto meld = bucheEreignis(c.fortschritt, *werte_, f);
                    c.fortschrittGeaendert = true;
                    for (const FortschrittsMeldung& fm : meld) serverMeldungen.push_back(fm.text);
                }
            }
            if (!serverMeldungen.empty()) {
                // Sofort auf Platte sichern & Client benachrichtigen (Level-Up, Tarnmuster, Aufgabe).
                if (konten_) {
                    konten_->speichereServerFortschritt(c.kontoId, c.fortschritt);
                    c.fortschrittGeaendert = false;
                }
                sendeFortschrittSync(c, serverMeldungen, false);
            }
        }

        PaketEreignis ep;
        ep.serverTakt = sTakt;
        raum.spiel->entnehmeKoopPopups(p, ep.killFeed, ep.xp, ep.auszeichnungen, ep.schaden, ep.entdeckt,
                                       ep.trefferMarke, ep.trefferKill, ep.trefferKopf, ep.trefferPanzer, ep.schadenBlitz);
        for (const Ereignis& e : alleEreignisse) {
            if (istEreignisFuerSpieler(e, p)) ep.ereignisse.push_back(e);
        }
        ep.spuren = neueSpuren;
        // Im Konto-Modus bucht nur der Server — Client bekommt den fertigen Stand über FortschrittSync.
        if (!c.hatKonto) {
            for (const FortschrittsEreignis& f : alleFortschritt) {
                if (f.spieler < 0 || f.spieler == p) ep.fortschritt.push_back(f);
            }
        }
        const bool hatEreignis = !ep.ereignisse.empty() || !ep.spuren.empty() || !ep.killFeed.empty() || !ep.xp.empty() ||
                                 !ep.auszeichnungen.empty() || !ep.schaden.empty() || !ep.entdeckt.empty() ||
                                 !ep.fortschritt.empty() || ep.trefferMarke || ep.schadenBlitz > 0.0f;
        if (hatEreignis) {
            netz_.sendeAn(c.clientId, packeEreignis(ep), true);
        }

        if (sendeSnapshotJetzt) {
            if (!feldKsDaten.empty()) netz_.sendeAn(c.clientId, feldKsDaten, false);
            sendeSnapshotAnSpieler(raum, p, sTakt, fassMaske, lebendeGegner, false);
        }
    }
}

void KoopServer::schrittRaum(Raum& raum) {
    if (!raum.imSpiel) {
        if (taktZaehler_ % 30 == 0 && raum.spielerAnzahl() > 0) sendeLobbyZustand(raum);
        return;
    }
    if (!raum.spiel) return;

    if (raum.pausiert && raum.istSolo) {
        raum.pauseSekunden += static_cast<float>(TAKT_DAUER);
        if (raum.pauseSekunden >= SOLO_PAUSE_TIMEOUT_SEK) {
            std::printf("[Server] Solo-Raum nach 15 min Pause beendet (Fortschritt gesichert).\n");
            std::fflush(stdout);
            for (int p = 0; p < raum.maxSpieler(); ++p) {
                ClientSlot& c = raum.clients[static_cast<std::size_t>(p)];
                if (!c.belegt) continue;
                bucheRundenEndeFuerSpieler(raum, p, true);
                const int cid = c.clientId;
                c = ClientSlot{};
                netz_.trenneClient(cid);
            }
            raum.imSpiel = false;
            raum.spiel.reset();
        }
        return;
    }

    // Von Hand beendete Solo-Runde: Eine halbe Sekunde läuft die Welt noch (so lange braucht das Rundenende sicher
    // bis zum Spieler), dann steht sie still, bis „Nochmal“ kommt oder der Spieler geht.
    constexpr int TAKTE_BIS_STILLSTAND = 30;
    if (raum.istSolo && raum.vonHandBeendet && raum.spiel->zustand().wellen.phase == WellenPhase::Ende) {
        if (raum.takteNachEnde >= TAKTE_BIS_STILLSTAND) return;
        ++raum.takteNachEnde;
    }

    constexpr std::uint32_t HALTE_TASTEN = TASTE_VOR | TASTE_ZURUECK | TASTE_LINKS | TASTE_RECHTS | TASTE_DUCKEN |
                                           TASTE_SPRINTEN | TASTE_ZIELEN | TASTE_PLATTE;
    constexpr std::uint32_t AKTION_TASTEN = TASTE_SPRINGEN | TASTE_NACHLADEN | TASTE_FEUERMODUS |
                                            TASTE_UNTERLAUF | TASTE_MESSER | TASTE_GRANATE | TASTE_TAKTISCH |
                                            TASTE_PLATTE | TASTE_WAFFE_1 | TASTE_WAFFE_2 | TASTE_WAFFE_3 |
                                            TASTE_WAFFE_WECHSEL | TASTE_WAFFE_MESSER | TASTE_WELLEN_RISIKO |
                                            TASTE_FELD_AUSRUESTUNG | TASTE_PING | TASTE_STREAK_1 | TASTE_STREAK_2 |
                                            TASTE_STREAK_3 | TASTE_C4_ZUENDEN;
    std::array<Eingabe, MAX_KOOP_SPIELER> eingaben{};
    std::array<bool, MAX_KOOP_SPIELER> aktiv{};
    std::array<std::uint32_t, MAX_KOOP_SPIELER> lagTakt{};
    std::array<std::uint8_t, MAX_KOOP_SPIELER> lagFrac{};
    for (int p = 0; p < raum.maxSpieler(); ++p) {
        ClientSlot& c = raum.clients[static_cast<std::size_t>(p)];
        if (!c.belegt) continue;
        raum.spiel->setzeKoopPing(p, netz_.pingMs(c.clientId));
        if (!c.eingabeQueue.empty()) {
            ClientEingabeEintrag e = c.eingabeQueue.front();
            c.eingabeQueue.pop_front();
            // Aufholen nur, wenn weder der verdrängte noch der nächste Takt schießt (niemals TASTE_FEUERN auf fremde Winkel/Lag-Takte mischen).
            if (c.eingabeQueue.size() > 1 && (e.eingabe.tasten & TASTE_FEUERN) == 0 &&
                (c.eingabeQueue.front().eingabe.tasten & TASTE_FEUERN) == 0) {
                const std::uint32_t merk = e.eingabe.tasten & AKTION_TASTEN;
                e = c.eingabeQueue.front();
                c.eingabeQueue.pop_front();
                e.eingabe.tasten |= merk;
            }
            c.eingabe = e.eingabe;
            c.letzteVerarbeiteteSeq = e.seq;
            c.lagTakt = e.zielTakt;
            c.hatEingabe = true;
            c.leereTakte = 0;
            eingaben[static_cast<std::size_t>(p)] = c.eingabe;
            aktiv[static_cast<std::size_t>(p)] = true;
            lagTakt[static_cast<std::size_t>(p)] = c.lagTakt;
            lagFrac[static_cast<std::size_t>(p)] = e.zielTaktFrac;
        } else if (c.hatEingabe) {
            ++c.leereTakte;
            Eingabe weiter = c.eingabe;
            // Bei 1–2 Takten UDP-Jitter laufendes Dauerfeuer nicht abreißen lassen (hält nur bereits gedrücktes TASTE_FEUERN,
            // erzeugt niemals eine neue Flanke für Einzelfeuer). Nach 2 leeren Takten sicher freigeben.
            const std::uint32_t halteMaske =
                (c.leereTakte <= 2) ? (HALTE_TASTEN | TASTE_FEUERN) : (HALTE_TASTEN & ~TASTE_PLATTE);
            weiter.tasten &= halteMaske;
            eingaben[static_cast<std::size_t>(p)] = weiter;
            aktiv[static_cast<std::size_t>(p)] = true;
            lagTakt[static_cast<std::size_t>(p)] = c.lagTakt;
        }
    }
    raum.spiel->schrittKoop(eingaben, aktiv, lagTakt, lagFrac);
    sendeRundenDaten(raum);

    // Zwischenspeicherung nach jeder abgeschlossenen Welle (gegen Internet-Ausfall).
    const WellenZustand& wz = raum.spiel->zustand().wellen;
    if (wz.phase == WellenPhase::Kampf) {
        for (int p = 0; p < raum.maxSpieler(); ++p) {
            const ClientSlot& cs = raum.clients[static_cast<std::size_t>(p)];
            if (!cs.belegt) continue;
            if (raum.spiel->spielerFuerPlatz(p).ausgeblutet) {
                merkeWellenSperre(raum, cs);
            }
        }
    } else if (wz.phase == WellenPhase::Pause) {
        if (!raum.gesperrtDieseWelle.empty()) raum.gesperrtDieseWelle.clear();
    }
    if (wz.phase == WellenPhase::Pause && wz.welle > raum.letzteGespeicherteWelle) {
        raum.letzteGespeicherteWelle = wz.welle;
        speichereRaumZwischenstand(raum, true);
        aktualisiereRaumListe();
    } else if (wz.phase == WellenPhase::Kampf && wz.welle > raum.letzteGespeicherteWelle) {
        aktualisiereRaumListe();
    }

    // Rundenende: sofort buchen & speichern, danach im Koop nach 30 s zurück in die Lobby.
    if (wz.phase == WellenPhase::Ende) {
        for (int p = 0; p < raum.maxSpieler(); ++p) {
            if (raum.clients[static_cast<std::size_t>(p)].belegt) {
                bucheRundenEndeFuerSpieler(raum, p, true);
            }
        }
        if (!raum.istSolo) {
            if (raum.endeWartezeit == 0.0f) aktualisiereRaumListe();
            raum.endeWartezeit += static_cast<float>(TAKT_DAUER);
            if (raum.endeWartezeit >= 30.0f) zurueckZurLobby(raum);
        }
    }
}

void KoopServer::schritt() {
    const auto t0 = std::chrono::steady_clock::now();
    ++taktZaehler_;
    std::vector<NetzServer::Nachricht> nachrichten;
    netz_.aktualisiere(nachrichten);
    for (const auto& msg : nachrichten) behandleNachricht(msg);

    for (std::size_t i = 0; i < raeume_.size(); ++i) {
        schrittRaum(*raeume_[i]);
    }
    raeumeAufraeumen();
    netz_.flushe();

    const float taktMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    maxTaktMs_ = std::max(maxTaktMs_, taktMs);
    if (taktZaehler_ % 900 == 0 && spielerAnzahl() > 0) {
        std::printf("[Server] Status: %zu Raeume, %d Spieler, Snap max %zu B, maxTakt %.2f ms\n",
                    raeume_.size(), spielerAnzahl(), letzteSnapBytes_, maxTaktMs_);
        std::fflush(stdout);
        letzteSnapBytes_ = 0;
        maxTaktMs_ = 0.0f;
    }
}

void KoopServer::lausche(int warteMs) {
    if (warteMs <= 0) return;
    std::vector<NetzServer::Nachricht> nachrichten;
    netz_.aktualisiereMitWartezeit(nachrichten, warteMs);
    for (const auto& msg : nachrichten) behandleNachricht(msg);
    netz_.flushe();
}

} // namespace milly
