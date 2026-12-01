// Ereignisse: Dinge, die in einem Takt passiert sind und die die Darstellung
// hörbar machen soll. Der Kern selbst spielt keinen Ton.
#pragma once

#include "core/math.h"

#include <cstdint>

namespace milly {

enum class EreignisArt : std::uint8_t {
    Testton,
    Schuss,         // der Spieler schießt
    LeerKlick,      // Abzug bei leerem Magazin
    NachladenStart,
    NachladenEnde,
    Einschlag,      // Kugel trifft die Map
    TrefferKoerper, // Kugel des Spielers trifft einen Gegner
    TrefferKopf,
    Kill,           // wert: 1 = Kopfschuss (M5a, Schritt 6)
    GegnerSchuss,
    Schritt,
    Sprung,
    Landung,
    RutschenStart,
    Klettern,
    SpielerSchaden,
    SpielerTod,
    Neustart,
    SchussGedaempft,   // Schuss mit Schalldämpfer
    SchrotSchuss,      // Unterlauf-Schrotflinte
    GranatAbschuss,    // Unterlauf-Granatwerfer
    Explosion,
    FeuermodusWechsel,
    UnterlaufWechsel,
    ZweibeinAuf,       // das Zweibein klappt aus
    // --- M3 ---
    SchrittMetall,     // Schritt des Spielers auf Metall (Laufsteg, Container)
    GegnerSchritt,
    GegnerSchrot,      // Stürmer schießt
    GegnerMg,          // Gepanzerter schießt
    MesserSchwung,
    MesserTreffer,
    GranateStift,      // Splint gezogen
    GranateWurf,
    GranateAbprall,
    BlendKnall,
    RauchStart,
    PlatteStart,       // Platte wird eingesetzt (Klettverschluss)
    PlatteFertig,
    PlatteBruch,       // eine Platte der Weste ist zerbrochen
    HelmTreffer,
    HelmAb,
    Aufheben,
    WelleStart,
    WelleEnde,
    Zwischenziel,
    RundeVorbei,
    Entdeckt,          // ein Gegner hat dich entdeckt
    SpielerGeblendet,  // die eigene Blendgranate (oder eine fremde) hat dich erwischt
    // --- M4 ---
    Pumpen,            // Schrotflinte wird nach dem Schuss gepumpt
    PatroneRein,       // eine Patrone wird in die Schrotflinte geschoben
    WaffeZiehen,       // die andere Waffe wird gezogen
    // --- M5 ---
    Austritt,          // eine Kugel tritt hinter einer durchschlagenen Wand wieder aus (Austrittsloch)
    Serie,             // Doppel-Kill, Dreifach-Kill ... (wert = Kills in Folge)
    Medaille,          // eine Medaille für einen besonderen Kill (wert = welche, Medaille als Zahl)
    GegnerTreffer,     // ein Gegner wurde getroffen (M5a): Trefferwolke bzw. Funken. richtung = Flugrichtung,
                       // staerke = Wucht 0..1, wert: 1 = auf Panzerung oder Helm, 2 = Kopf, 4 = Übungspuppe,
                       // 8 = dieser Treffer hat getötet (M5e: mehr Blut beim Kill; nur fürs Aussehen).
                       // Nicht bei Brand.
    Durchladen,        // Chambern (M5a): Spannhebel bzw. Schlitten zurück (wert 0) und vorschnellen lassen (wert 1)
    // --- Sniper-Einschub ---
    AtemAnhalten,      // Umschalt im Visier: der Atem wird angehalten
    AtemAus,           // wieder atmen (wert 1 = die Luft ist ausgegangen: schweres Ausatmen)
    // --- Koop-Einschub (M6) ---
    SpielerAmBoden,    // ein Spieler geht zu Boden (Ausblut-Timer startet)
    SpielerAufgehoben, // ein am Boden liegender Spieler wurde aufgehoben
    SpielerAusgeblutet,// ein Spieler ist ausgeblutet (Zuschauer bis zur nächsten Welle)
    GegnerGestorben,   // ein Gegner ist gestorben (für Client-seitige Ragdolls im Koop)
    // --- Neue Gegner (24.11.2026) ---
    GegnerLmg,           // Juggernaut schießt (LMG-Dauerfeuer)
    GegnerMp,            // Infiltrator schießt (gedämpfte MP)
    GegnerSniper,        // Sniper schießt
    GegnerGranatwerfer,  // Grenadier schießt eine Granate ab (das deutliche Abschuss-Signal)
    GegnerMesser,        // Infiltrator sticht zu (wert 1 = getroffen)
    GegnerSchrittSchwer, // schwerer Schritt des Juggernauts
    GegnerNah,           // Warnsignal: Ein Infiltrator ist ganz nah (nur für den Spieler, den er jagt)
    GegnerSchrei,        // Sprengläufer: Kampfschrei (wert 0 = „AAAAAAAA“, 1 = „FOR OUR LEADER“, 2 = Zünder-Piep)
    // --- Schildträger (Breacher) ---
    GegnerPistole,       // Schildträger schießt mit der Pistole
    SchildTreffer,       // Kugel prallt an der ballistischen Schildplatte ab (Metall-Abprallton + Funken)
    SchildFensterTreffer,// Kugel trifft das Glas-Sichtfenster im Schild (wert 1 = Glas zerspringt)
    // --- koop-wellen-dev ---
    WellenRisikoAktiv,   // Wellenrisiko wurde für die nächste Welle angenommen (wert = WellenRisiko als Zahl)
    Vorlage,             // Koop-Vorlage (Assist) für diesen Spieler
    Retter,              // Koop-Retter-Kill für diesen Spieler
    // --- Mega-Update (v9): Ausrüstung, Events, Killstreaks, Ping ---
    MolotovBruch,            // Molotov zerschellt & entzündet Feuerfeld
    C4Klebt,                 // C4 klebt an Fläche
    C4Zuenden,               // C4-Fernzünder ausgelöst
    ClaymorePlatz,           // Claymore platziert
    ClaymoreAusloesen,       // Claymore-Warnpiep vor Explosion
    StimNutzen,              // Stim-Spritze injiziert
    FeldKistePlatz,          // Munitions- oder Plattenkiste abgestellt (wert = FeldAusruestungArt)
    FeldKisteNutzen,         // Kiste mit [E] benutzt (wert = FeldAusruestungArt)
    RaketeAbschuss,          // RPG-7 Abschuss
    SpezialWelleAnkuendigung,// Spezial-Welle angekündigt/gestartet (wert = SpezialWelle)
    AuftragStart,            // Mini-Auftrag gestartet (wert = MiniAuftragArt)
    AuftragErledigt,         // Mini-Auftrag erfolgreich (wert = MiniAuftragArt)
    AuftragGescheitert,      // Mini-Auftrag abgelaufen (wert = MiniAuftragArt)
    BeuteSelten,             // Seltene/Epische/Legendäre Beute gefallen oder aufgehoben (wert = BeuteSeltenheit)
    KillstreakBereit,        // Killstreak freigeschaltet (wert = KillstreakArt + 1: 1 UAV, 2 Mörser, 3 Overdrive, 4..8 neu)
    UavAktiv,                // Aufklärungsdrohne gestartet
    MoerserAnflug,           // Mörsergranate pfeift im Anflug
    MoerserEinschlag,        // Mörsergranate schlägt ein
    OverdriveAktiv,          // Kampf-Overdrive gestartet
    Ping,                    // Spieler-Ping gesetzt (wert = PingArt)
    // --- Boss-Offensive Phase 1 (Pyromane, Phantom, Techniker) ---
    PyroFlamme,              // Pyromane: Flammenwerfer-Strahl (ort = Mündung, richtung = Strahl, staerke = Reichweite)
    PyroTankExplosion,       // Pyromane: Rückentank explodiert (ort = Tankmitte, staerke = Explosionsradius)
    GegnerDmr,               // Legacy/ungenutzt (Phantom wirft jetzt Shurikens)
    PhantomTeleport,         // Phantom: Teleport hinter Schützen (ort = Landepunkt, normale = Absprungpunkt, richtung = Blick)
    PhantomKatanaZiehen,     // Phantom: zieht das Katana ("Shing!")
    PhantomKatanaHieb,       // Phantom: Katana-Hieb (ort = Hieb-Punkt, richtung = Schwung, wert = 1 wenn getroffen)
    SentryAufbau,            // Techniker: Sentry Gun platziert & klappt auf (ort = Sentry-Position)
    SentryZiel,              // Techniker: Sentry Lock-On (wert = 1 Aggro-Priorität nach Drohnen-Abschuss, 0 = normal)
    SentrySchuss,            // Techniker: Sentry feuert (ort = Mündung, richtung = Schussrichtung)
    DrohneExplosion,         // Techniker: Schutz-Drohne abgeschossen & explodiert (ort = Drohnen-Position, wert = Zerstörer-Platz)
    EmpExplosion,            // Techniker: EMP-Granate detoniert (ort = Detonationsort, staerke = Radius)
    // --- Phase 2: BIG BOSS Kommandant VEX ---
    VexAnkuendigung,         // Endboss-Welle angekündigt / Raketen-Abstieg beginnt
    VexLandung,              // Aufschlag auf Arena-Boden (starkes Kamera-Rütteln für alle Spieler)
    VexPhaseWechsel,         // Übergang in Phase 2 oder Phase 3 (wert = neue Phase 2/3)
    VexLaserWarnung,         // Roter Ziel-Laser vor schwerem Durchschuss
    VexFackel,               // Rote Verstärkungs-Fackel geworfen
    VexRaketenFaecher,       // 3-Ziel-Laser & Schulter-Raketen-Fächer
    VexStromausfallHack,     // EMP-/Stromausfall-Hack (~15 s Dunkelheit)
    VexSchildUeberladung,    // Schild-Überladung aktiviert
    VexSchildBruch,          // Schutzschild durchbrochen
    VexModulZerstoert,       // Zerstörbares Modul abgesprengt (wert = TEIL_VEX_*)
    VexExoSprung,            // Phase 3 Exo-Sprung / Schockwellen-Vorstoß
    VexLeibwaechterRuf,      // Leibwächter-Boss angefordert (wert = GegnerTyp)
    VexBesiegt,              // Kommandant VEX besiegt (Jackpot & 2-Wellen-Buff)
    // --- Hardcore Friendly Fire (Koop) ---
    // wert-Bits: [0..3] anderer Spieler-Platz, Bit 16 = am Boden, Bit 32 = Empfänger ist Opfer (sonst Schütze), Bit 64 = Kopf
    FriendlyFireTreffer,
    PhantomShurikenWurf,     // Phantom wirft ein Shuriken in der 3er-Salve (ort = Hand, richtung = Flug, wert = Wurf 1..3)
    // --- Grundgerüst 29.11.2026: reserviert für die neuen Feld-Ausrüstungen & Killserien (spieler = auslösender Platz) ---
    // Gruppe „feld“
    SanitaeterAufgestellt,   // Sanitäter-Station abgestellt (ort = Station)
    SanitaeterHeilt,         // Station heilt einen Spieler (ort = Spieler, wert = geheilter Platz; sparsam melden)
    SanitaeterAus,           // Station läuft ab oder wird zerstört (wert 1 = zerstört)
    SpezialMagazinGeladen,   // Spezial-Magazin eingelegt (ort = Auge)
    SpezialMagazinSchuss,    // Schuss mit Spezialmunition (ort = Mündung, richtung = Schuss; zusätzlich zum Schuss)
    SpezialMagazinLeer,      // letzte Spezialpatrone verschossen
    AdrenalinAufstehen,      // Notfall-Adrenalin: Selbst-Aufstehen (ort = Spieler)
    AdrenalinBereit,         // Notfall-Adrenalin wieder voll geladen
    // Gruppe „luftschlag“
    StoerImpulsAnflug,       // Stör-Impuls: Überflug beginnt (ort = Auslöser)
    StoerImpulsTreffer,      // Stör-Impuls: kartenweiter EMP-Impuls (staerke = Stun-Dauer)
    NapalmZielen,            // Napalm-Zielgerät gezogen
    NapalmAnforderung,       // Napalm-Schlag bestätigt (ort = Mitte, richtung = Teppich-Richtung)
    NapalmEinschlag,         // Napalm schlägt ein (ort = Mitte, staerke = Länge)
    NapalmBrennt,            // Gegner brennt im Napalm (ort = Gegner; sparsam melden)
    // Gruppe „geschuetz“
    SpielerSentryAufbau,     // Spieler-Geschütz aufgestellt (ort = Geschütz)
    SpielerSentryZiel,       // Spieler-Geschütz erfasst ein Ziel (wert = Gegner-Index)
    SpielerSentrySchuss,     // Spieler-Geschütz feuert (ort = Mündung, richtung = Schuss)
    SpielerSentryKaputt,     // Spieler-Geschütz zerstört oder abgelaufen (wert 1 = zerstört, 2 = leer)
    JaegerDrohneStart,       // Jäger-Drohne startet (ort = Start)
    JaegerDrohneZiel,        // Jäger-Drohne hat ein Ziel (wert = Gegner-Index)
    JaegerDrohneExplosion,   // Jäger-Drohne explodiert (ort = Explosion, staerke = Radius)
    // Gruppe „juggernaut“
    AnzugAn,                 // Juggernaut-Anzug angelegt
    AnzugAus,                // Anzug abgelegt (Munition leer / Zeit um)
    AnzugTreffer,            // Bonus-Panzerung fängt einen Treffer ab (staerke = Anteil übrig)
    MinigunAnlauf,           // Minigun dreht hoch
    MinigunSchuss,           // Minigun-Schuss (ort = Mündung, richtung = Schuss)
    MinigunAuslauf,          // Minigun dreht aus
    MinigunLeer,             // Minigun leer
};

// Explosion (M5a, Schritt 5): staerke = Radius in Metern, wert = Quelle.
inline constexpr int EXPLOSION_GRANATE = 0, EXPLOSION_FASS = 1, EXPLOSION_GRANATWERFER = 2,
                     EXPLOSION_RAKETE = 3, EXPLOSION_C4 = 4, EXPLOSION_CLAYMORE = 5, EXPLOSION_MOERSER = 6,
                     EXPLOSION_PYRO_TANK = 7, EXPLOSION_DROHNE = 8,
                     // Grundgerüst 29.11.2026 (Gruppe „geschuetz“): Jäger-Drohne des Spielers
                     EXPLOSION_JAEGERDROHNE = 9;

struct Ereignis {
    EreignisArt art = EreignisArt::Testton;
    Vec3 ort;
    float staerke = 1.0f;      // z. B. Lautstärke
    // Das Ereignis liegt um diese Zeit (Sekunden) nach dem Beginn des Takts.
    // Damit klingt Dauerfeuer gleichmäßig, obwohl der Kern nur 60-mal pro Sekunde rechnet.
    float verzoegerung = 0.0f;
    // Welche Waffe (WaffenKlasse als Zahl) geschossen oder nachgeladen hat (M4).
    std::uint8_t waffe = 0;
    // Einschlag und Austritt (M5): Lage der getroffenen Fläche (zeigt aus ihr heraus; 0, wenn
    // es keine Fläche der Map ist, z. B. ein Fass) und Flugrichtung der Kugel. Daraus macht die
    // Darstellung Einschusslöcher, Staub und Funken. Für den Spielablauf zählt beides nicht.
    Vec3 normale{};
    Vec3 richtung{};
    // Serie: Kills in Folge; Medaille: welche (M5a).
    int wert = 0;
    // Koop-Einschub: Welcher Spieler-Platz (0..3) dieses Ereignis ausgelöst/bekommen hat (-1 = alle/Welt).
    std::int8_t spieler = 0;
};

} // namespace milly
