#include "kern/netz.h"

#include "kern/netz_bytes.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

namespace milly {

namespace {

using netzbytes::entpackeNorm4;
using netzbytes::entpackeNorm8;
using netzbytes::entpackePhase8;
using netzbytes::entpackeWinkel16;
using netzbytes::packeNorm4;
using netzbytes::packeNorm8;
using netzbytes::packePhase8;
using netzbytes::packeWinkel16;

// Schreiber/Leser aus kern/netz_bytes.h, hier mit der PaketArt als erstem Byte (Grundgerüst 29.11.2026).
struct Schreiber : netzbytes::Schreiber {
    explicit Schreiber(PaketArt art) : netzbytes::Schreiber(static_cast<std::uint8_t>(art)) {}
};

struct Leser : netzbytes::Leser {
    Leser(const std::uint8_t* daten, std::size_t groesse, PaketArt erwartet)
        : netzbytes::Leser(daten, groesse, static_cast<std::uint8_t>(erwartet)) {}
};

void schreibeWaffeKurz(Schreiber& w, const WaffenZustand& wz) {
    w.u8(static_cast<std::uint8_t>(wz.klasse));
    w.i16(static_cast<std::int16_t>(wz.munition));
    w.i16(static_cast<std::int16_t>(wz.magazin));
    w.i16(static_cast<std::int16_t>(wz.reserve));
    w.i16(static_cast<std::int16_t>(wz.reserveMax));
    w.b(wz.laedtNach);
    w.f(wz.nachladeAnteil);
    w.u8(static_cast<std::uint8_t>(wz.feuermodus));
    w.u8(static_cast<std::uint8_t>(wz.unterlaufArt));
    w.b(wz.unterlaufAktiv);
    w.i16(static_cast<std::int16_t>(wz.unterlaufMunition));
    w.i16(static_cast<std::int16_t>(wz.unterlaufMagazin));
    w.i16(static_cast<std::int16_t>(wz.unterlaufReserve));
    w.i16(static_cast<std::int16_t>(wz.unterlaufReserveMax));
}

bool leseWaffeKurz(Leser& r, WaffenZustand& wz) {
    std::uint8_t kl = 0, fm = 0, ua = 0;
    std::int16_t mun = 0, mag = 0, res = 0, resMax = 0, uMun = 0, uMag = 0, uRes = 0, uResMax = 0;
    if (!r.u8(kl) || !r.i16(mun) || !r.i16(mag) || !r.i16(res) || !r.i16(resMax) || !r.b(wz.laedtNach) ||
        !r.f(wz.nachladeAnteil) || !r.u8(fm) || !r.u8(ua) || !r.b(wz.unterlaufAktiv) || !r.i16(uMun) || !r.i16(uMag) ||
        !r.i16(uRes) || !r.i16(uResMax)) {
        return false;
    }
    wz.klasse = kl;
    wz.munition = mun;
    wz.magazin = mag;
    wz.reserve = res;
    wz.reserveMax = resMax;
    wz.feuermodus = fm;
    wz.unterlaufArt = ua;
    wz.unterlaufMunition = uMun;
    wz.unterlaufMagazin = uMag;
    wz.unterlaufReserve = uRes;
    wz.unterlaufReserveMax = uResMax;
    return true;
}

void schreibeSpielerKompakt(Schreiber& w, const SpielerZustand& s) {
    w.vec3(s.ort);
    w.vec3(s.tempo);
    w.vec3(s.bewegt);
    w.f(s.augenhoehe);
    w.f(s.gier);
    w.f(s.neigung);
    w.i16(packeWinkel16(s.rueckstossGier));
    w.i16(packeWinkel16(s.rueckstossNeigung));
    w.u8(packeNorm8(s.duckAnteil));
    w.u8(packeNorm8(s.sprintAnteil));
    w.u8(packeNorm8(s.zielAnteil));
    const std::uint8_t flags = (s.amBoden ? 1 : 0) | (s.rutscht ? 2 : 0) | (s.klettert ? 4 : 0) | (s.tot ? 8 : 0) |
                               (s.amBodenLiegt ? 16 : 0) | (s.ausgeblutet ? 32 : 0) | (s.kannAufheben ? 64 : 0) |
                               (s.messerAusgeruestet ? 128 : 0);
    w.u8(flags);
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.gesundheit, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.gesundheitMax, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.panzerung, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.panzerungMax, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
    w.i16(static_cast<std::int16_t>(s.ersatzPlatten));
    w.u8(packeNorm8(s.plattenAnteil));
    w.i16(static_cast<std::int16_t>(s.splitterGranaten));
    w.i16(static_cast<std::int16_t>(s.taktischeGranaten));
    w.u8(static_cast<std::uint8_t>(s.taktischArt));
    w.u8(static_cast<std::uint8_t>(s.granateInHand));
    w.f(s.granateKochen);
    w.u8(packeNorm8(s.wurfAnteil));
    const std::uint8_t mess8 = packeNorm8(s.messerAnteil);
    w.u8(mess8);
    if (mess8 > 0) w.u8(static_cast<std::uint8_t>(s.messerStichArt & 0x03u));
    w.u8(packeNorm8(s.wechselAnteil));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.ausblutRest, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
    w.u8(packeNorm8(s.aufhebeFortschritt));
    w.u8(packeNorm8(s.hebeAufAnteil));
    w.i8(static_cast<std::int8_t>(s.hebeAufZiel));
    w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(s.aufhebSchutzRest, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
    const bool stimAnim = s.stimAnteil > 0.01f;
    const std::uint8_t flags2 =
        (s.toedlichArt & 0x03u) | (s.hatC4Aktiv ? 16u : 0u) | // v14: Feldart steht in flags3 (3 Bit)
        (s.kannInteragieren ? 32u : 0u) | (s.hatLeihwaffe ? 64u : 0u) | (stimAnim ? 128u : 0u);
    w.u8(flags2);
    w.u8(static_cast<std::uint8_t>((s.interaktionArt & 0x07u) | ((s.buffMaske & 0x07u) << 3) |
                                   (s.moerserZielt ? 64u : 0u) | (s.moerserDachBlockiert ? 128u : 0u)));
    w.u8(packeNorm8(s.feldLadung));
    w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(s.stimRest, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
    w.uvar(static_cast<std::uint32_t>(std::max(s.killstreak, 0))); // v14: Varint (vorher u8, bei 255 gekappt)
    const bool hatBetaebt = s.betaebtRest > 0.01f;
    const bool hatEmp = s.empRest > 0.01f;
    const bool hatVexBuff = s.vexBuffWellen > 0 && s.vexBuffArt != VexBuffArt::Keiner;
    const std::uint8_t ksMask =
        static_cast<std::uint8_t>((s.streakBereitMaske & 0x07u) | (hatBetaebt ? 8u : 0u) | (hatEmp ? 16u : 0u) |
                                  (s.sentryZielAktiv ? 32u : 0u) | (hatVexBuff ? 64u : 0u));
    w.u8(ksMask);
    w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(s.buffSchadenRest, 0.0f, 127.5f) * 2.0f), 0l, 255l)));
    w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(s.buffTempoRest, 0.0f, 127.5f) * 2.0f), 0l, 255l)));
    w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(s.overdriveRest, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
    if (stimAnim) w.u8(packeNorm8(s.stimAnteil));
    if (s.hatLeihwaffe) {
        w.u8(s.leihwaffePlatz);
        w.u32(s.leihwaffeSaat);
    }
    if (hatBetaebt) {
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(s.betaebtRest, 0.0f, 5.1f) * 50.0f), 0l, 255l)));
    }
    if (hatEmp) {
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(s.empRest, 0.0f, 12.75f) * 20.0f), 0l, 255l)));
    }
    if (hatVexBuff) {
        w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(s.vexBuffArt) & 0x0Fu) |
                                       ((std::min<int>(s.vexBuffWellen, 15) & 0x0Fu) << 4)));
    }
    // v14 (Grundgerüst 29.11.2026): Feldart (3 Bit) + je Feature-Gruppe ein Block, nur wenn vorhanden.
    const bool hatFeld = hatFeldNeuSpieler(s.feldNeu);
    const bool hatLuft = hatKsLuftschlagSpieler(s.ksLuftschlag);
    const bool hatGesch = hatKsGeschuetzSpieler(s.ksGeschuetz);
    const bool hatJugg = hatKsJuggernautSpieler(s.ksJuggernaut);
    w.u8(static_cast<std::uint8_t>((s.feldArt & 0x07u) | (hatFeld ? 8u : 0u) | (hatLuft ? 16u : 0u) |
                                   (hatGesch ? 32u : 0u) | (hatJugg ? 64u : 0u)));
    if (hatFeld) schreibeFeldNeuSpieler(w, s.feldNeu);
    if (hatLuft) schreibeKsLuftschlagSpieler(w, s.ksLuftschlag);
    if (hatGesch) schreibeKsGeschuetzSpieler(w, s.ksGeschuetz);
    if (hatJugg) schreibeKsJuggernautSpieler(w, s.ksJuggernaut);
}

bool leseSpielerKompakt(Leser& r, SpielerZustand& s) {
    std::int16_t rueckG16 = 0, rueckN16 = 0;
    std::uint8_t duck8 = 0, sprint8 = 0, ziel8 = 0, flags = 0, pl8 = 0, tArt = 0, gHand = 0;
    std::uint8_t wurf8 = 0, mess8 = 0, messStich = 0, wechs8 = 0, aufh8 = 0, hebe8 = 0, schutz10 = 0;
    std::uint16_t hp10 = 0, hpMax10 = 0, pz10 = 0, pzMax10 = 0, ausblut10 = 0;
    std::int16_t ersatz = 0, split = 0, takt = 0;
    std::int8_t ziel = -1;
    std::uint8_t flags2 = 0, interBuff = 0, feld8 = 0, stim10 = 0, ksMask = 0, bSch = 0, bTmp = 0, od10 = 0;
    std::uint32_t ks = 0;
    if (!r.vec3(s.ort) || !r.vec3(s.tempo) || !r.vec3(s.bewegt) || !r.f(s.augenhoehe) || !r.f(s.gier) || !r.f(s.neigung) ||
        !r.i16(rueckG16) || !r.i16(rueckN16) || !r.u8(duck8) || !r.u8(sprint8) || !r.u8(ziel8) || !r.u8(flags) ||
        !r.u16(hp10) || !r.u16(hpMax10) || !r.u16(pz10) || !r.u16(pzMax10) || !r.i16(ersatz) || !r.u8(pl8) ||
        !r.i16(split) || !r.i16(takt) || !r.u8(tArt) || !r.u8(gHand) || !r.f(s.granateKochen) || !r.u8(wurf8) ||
        !r.u8(mess8)) {
        return false;
    }
    if (mess8 > 0 && !r.u8(messStich)) return false;
    if (!r.u8(wechs8) || !r.u16(ausblut10) || !r.u8(aufh8) || !r.u8(hebe8) || !r.i8(ziel) || !r.u8(schutz10) ||
        !r.u8(flags2) || !r.u8(interBuff) || !r.u8(feld8) || !r.u8(stim10) || !r.uvar(ks) || !r.u8(ksMask) ||
        !r.u8(bSch) || !r.u8(bTmp) || !r.u8(od10)) {
        return false;
    }
    s.stimAnteil = 0.0f;
    if ((flags2 & 128u) != 0) {
        std::uint8_t sa8 = 0;
        if (!r.u8(sa8)) return false;
        s.stimAnteil = entpackeNorm8(sa8);
    }
    s.hatLeihwaffe = (flags2 & 64u) != 0;
    s.leihwaffePlatz = 255;
    s.leihwaffeSaat = 0;
    if (s.hatLeihwaffe) {
        if (!r.u8(s.leihwaffePlatz) || !r.u32(s.leihwaffeSaat)) return false;
    }
    s.betaebtRest = 0.0f;
    s.empRest = 0.0f;
    s.vexBuffArt = VexBuffArt::Keiner;
    s.vexBuffWellen = 0;
    if ((ksMask & 8u) != 0u) {
        std::uint8_t b50 = 0;
        if (!r.u8(b50)) return false;
        s.betaebtRest = static_cast<float>(b50) * 0.02f;
    }
    if ((ksMask & 16u) != 0u) {
        std::uint8_t e20 = 0;
        if (!r.u8(e20)) return false;
        s.empRest = static_cast<float>(e20) * 0.05f;
    }
    if ((ksMask & 64u) != 0u) {
        std::uint8_t vb = 0;
        if (!r.u8(vb)) return false;
        s.vexBuffArt = static_cast<VexBuffArt>(vb & 0x0Fu);
        s.vexBuffWellen = static_cast<std::uint8_t>((vb >> 4) & 0x0Fu);
    }
    // v14 (Grundgerüst 29.11.2026): Feldart + Blöcke der Feature-Gruppen.
    std::uint8_t flags3 = 0;
    if (!r.u8(flags3)) return false;
    s.feldArt = flags3 & 0x07u;
    s.feldNeu = FeldNeuSpieler{};
    s.ksLuftschlag = KsLuftschlagSpieler{};
    s.ksGeschuetz = KsGeschuetzSpieler{};
    s.ksJuggernaut = KsJuggernautSpieler{};
    if ((flags3 & 8u) != 0u && !leseFeldNeuSpieler(r, s.feldNeu)) return false;
    if ((flags3 & 16u) != 0u && !leseKsLuftschlagSpieler(r, s.ksLuftschlag)) return false;
    if ((flags3 & 32u) != 0u && !leseKsGeschuetzSpieler(r, s.ksGeschuetz)) return false;
    if ((flags3 & 64u) != 0u && !leseKsJuggernautSpieler(r, s.ksJuggernaut)) return false;
    s.rueckstossGier = entpackeWinkel16(rueckG16);
    s.rueckstossNeigung = entpackeWinkel16(rueckN16);
    s.duckAnteil = entpackeNorm8(duck8);
    s.sprintAnteil = entpackeNorm8(sprint8);
    s.zielAnteil = entpackeNorm8(ziel8);
    s.gesundheit = static_cast<float>(hp10) * 0.1f;
    s.gesundheitMax = static_cast<float>(hpMax10) * 0.1f;
    s.panzerung = static_cast<float>(pz10) * 0.1f;
    s.panzerungMax = static_cast<float>(pzMax10) * 0.1f;
    s.plattenAnteil = entpackeNorm8(pl8);
    s.wurfAnteil = entpackeNorm8(wurf8);
    s.messerAnteil = entpackeNorm8(mess8);
    s.messerStichArt = mess8 > 0 ? static_cast<std::uint8_t>(messStich & 0x03u) : 0u;
    s.wechselAnteil = entpackeNorm8(wechs8);
    s.ausblutRest = static_cast<float>(ausblut10) * 0.1f;
    s.aufhebeFortschritt = entpackeNorm8(aufh8);
    s.hebeAufAnteil = entpackeNorm8(hebe8);
    s.aufhebSchutzRest = static_cast<float>(schutz10) * 0.1f;
    s.amBoden = (flags & 1) != 0;
    s.rutscht = (flags & 2) != 0;
    s.klettert = (flags & 4) != 0;
    s.tot = (flags & 8) != 0;
    s.amBodenLiegt = (flags & 16) != 0;
    s.ausgeblutet = (flags & 32) != 0;
    s.kannAufheben = (flags & 64) != 0;
    s.messerAusgeruestet = (flags & 128) != 0;
    s.ersatzPlatten = ersatz;
    s.splitterGranaten = split;
    s.taktischeGranaten = takt;
    s.taktischArt = tArt;
    s.granateInHand = gHand;
    s.hebeAufZiel = ziel;
    s.toedlichArt = flags2 & 0x03u;
    s.hatC4Aktiv = (flags2 & 16u) != 0;
    s.kannInteragieren = (flags2 & 32u) != 0;
    s.interaktionArt = interBuff & 0x07u;
    s.buffMaske = (interBuff >> 3) & 0x07u;
    s.moerserZielt = (interBuff & 64u) != 0u;
    s.moerserDachBlockiert = (interBuff & 128u) != 0u;
    s.feldLadung = entpackeNorm8(feld8);
    s.stimRest = static_cast<float>(stim10) * 0.1f;
    s.killstreak = static_cast<int>(std::min<std::uint32_t>(ks, 1000000u));
    s.streakBereitMaske = ksMask & 0x07u;
    s.sentryZielAktiv = (ksMask & 32u) != 0u;
    s.buffSchadenRest = static_cast<float>(bSch) * 0.5f;
    s.buffTempoRest = static_cast<float>(bTmp) * 0.5f;
    s.overdriveRest = static_cast<float>(od10) * 0.1f;
    return true;
}

int enetNutzer = 0;

} // namespace

// ---------------------------------------------------------------------------
// Serialisierung
// ---------------------------------------------------------------------------

namespace {

// v15: die 7 Bytes des Aussehens (Level, Skin, Kopf, Gesicht, Rücken, Bild, Banner).
void schreibeAussehen(Schreiber& w, const AussehenNetz& a) {
    w.u8(a.level);
    w.u8(a.skin);
    w.u8(a.kopf);
    w.u8(a.gesicht);
    w.u8(a.ruecken);
    w.u8(a.bild);
    w.u8(a.banner);
}

bool liesAussehen(Leser& r, AussehenNetz& a) {
    return r.u8(a.level) && r.u8(a.skin) && r.u8(a.kopf) && r.u8(a.gesicht) && r.u8(a.ruecken) && r.u8(a.bild) &&
           r.u8(a.banner);
}

} // namespace

std::vector<std::uint8_t> packeHallo(const PaketHallo& p) {
    Schreiber w(PaketArt::Hallo);
    w.u32(p.version);
    w.text(p.name, 32);
    w.text(p.loadoutText, 1024);
    w.text(p.ticket, 128);
    if (p.hatAussehen) schreibeAussehen(w, p.aussehen); // v15, am Ende: ältere Clients schicken den Block nicht
    return w.buf;
}

bool entpackeHallo(const std::uint8_t* daten, std::size_t groesse, PaketHallo& p) {
    Leser r(daten, groesse, PaketArt::Hallo);
    p.ticket.clear();
    p.hatAussehen = false;
    p.aussehen = AussehenNetz{};
    if (!r.u32(p.version) || !r.text(p.name, 32) || !r.text(p.loadoutText, 1024)) return false;
    if (r.pos < r.ende && !r.text(p.ticket, 128)) return false;
    if (r.pos < r.ende) {
        if (!liesAussehen(r, p.aussehen)) return false;
        p.hatAussehen = true;
    }
    return true;
}

std::vector<std::uint8_t> packeAussehenUpdate(const AussehenNetz& aussehen) {
    Schreiber w(PaketArt::AussehenUpdate);
    schreibeAussehen(w, aussehen);
    return w.buf;
}

bool entpackeAussehenUpdate(const std::uint8_t* daten, std::size_t groesse, AussehenNetz& aussehen) {
    Leser r(daten, groesse, PaketArt::AussehenUpdate);
    return liesAussehen(r, aussehen);
}

std::vector<std::uint8_t> packeLoadoutUpdate(const std::string& loadoutText) {
    Schreiber w(PaketArt::LoadoutUpdate);
    w.text(loadoutText, 1024);
    return w.buf;
}

bool entpackeLoadoutUpdate(const std::uint8_t* daten, std::size_t groesse, std::string& loadoutText) {
    Leser r(daten, groesse, PaketArt::LoadoutUpdate);
    return r.text(loadoutText, 1024);
}

std::vector<std::uint8_t> packeLobbyAktion(const PaketLobbyAktion& p) {
    Schreiber w(PaketArt::LobbyAktion);
    w.b(p.bereit);
    w.b(p.starten);
    w.b(p.zurueckZurLobby);
    w.b(p.pauseSetzen);
    w.b(p.pausiert);
    w.b(p.rundeBeenden);
    w.b(p.hardcoreSetzen);
    w.b(p.hardcore);
    return w.buf;
}

bool entpackeLobbyAktion(const std::uint8_t* daten, std::size_t groesse, PaketLobbyAktion& p) {
    Leser r(daten, groesse, PaketArt::LobbyAktion);
    p.pauseSetzen = false;
    p.pausiert = false;
    p.rundeBeenden = false;
    p.hardcoreSetzen = false;
    p.hardcore = false;
    if (!r.b(p.bereit) || !r.b(p.starten) || !r.b(p.zurueckZurLobby)) return false;
    if (r.pos < r.ende) {
        if (!r.b(p.pauseSetzen) || !r.b(p.pausiert) || !r.b(p.rundeBeenden)) return false;
    }
    if (r.pos < r.ende) {
        if (!r.b(p.hardcoreSetzen) || !r.b(p.hardcore)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packeClientEingabe(const PaketClientEingabe& p) {
    Schreiber w(PaketArt::ClientEingabe);
    const std::uint8_t anzVerlauf = static_cast<std::uint8_t>(std::min<std::size_t>(p.verlauf.size(), 3));
    w.u8(anzVerlauf);
    w.u32(p.seq);
    w.u32(p.zielTakt);
    w.u8(p.zielTaktFrac);
    w.u32(p.eingabe.tasten);
    w.f(p.eingabe.gier);
    w.f(p.eingabe.neigung);
    for (std::size_t i = 0; i < anzVerlauf; ++i) {
        const ClientEingabeEintrag& e = p.verlauf[i];
        w.u32(e.seq);
        w.u32(e.zielTakt);
        w.u8(e.zielTaktFrac);
        w.u32(e.eingabe.tasten);
        w.f(e.eingabe.gier);
        w.f(e.eingabe.neigung);
    }
    if (p.zuschauerPlatz >= 0) w.i8(p.zuschauerPlatz);
    return w.buf;
}

bool entpackeClientEingabe(const std::uint8_t* daten, std::size_t groesse, PaketClientEingabe& p) {
    Leser r(daten, groesse, PaketArt::ClientEingabe);
    p.zuschauerPlatz = -1;
    std::uint8_t anzVerlauf = 0;
    if (!r.u8(anzVerlauf) || anzVerlauf > 3) return false;
    if (!r.u32(p.seq) || !r.u32(p.zielTakt) || !r.u8(p.zielTaktFrac) || !r.u32(p.eingabe.tasten) ||
        !r.f(p.eingabe.gier) || !r.f(p.eingabe.neigung)) {
        return false;
    }
    p.verlauf.resize(anzVerlauf);
    for (std::size_t i = 0; i < anzVerlauf; ++i) {
        ClientEingabeEintrag& e = p.verlauf[i];
        if (!r.u32(e.seq) || !r.u32(e.zielTakt) || !r.u8(e.zielTaktFrac) || !r.u32(e.eingabe.tasten) ||
            !r.f(e.eingabe.gier) || !r.f(e.eingabe.neigung)) {
            return false;
        }
    }
    if (r.pos < r.ende && !r.i8(p.zuschauerPlatz)) return false;
    return true;
}

std::vector<std::uint8_t> packeWillkommen(const PaketWillkommen& p) {
    Schreiber w(PaketArt::Willkommen);
    w.b(p.angenommen);
    w.i8(p.eigenerPlatz);
    w.b(p.allesFrei);
    w.text(p.grund, 256);
    w.b(p.istSolo);
    w.b(p.mitKonto);
    w.b(p.raumPrivat);
    w.text(p.raumCode, 16);
    return w.buf;
}

bool entpackeWillkommen(const std::uint8_t* daten, std::size_t groesse, PaketWillkommen& p) {
    Leser r(daten, groesse, PaketArt::Willkommen);
    p.istSolo = false;
    p.mitKonto = false;
    p.raumPrivat = false;
    p.raumCode.clear();
    if (!r.b(p.angenommen) || !r.i8(p.eigenerPlatz) || !r.b(p.allesFrei) || !r.text(p.grund, 256)) return false;
    if (r.pos < r.ende) {
        if (!r.b(p.istSolo) || !r.b(p.mitKonto) || !r.b(p.raumPrivat) || !r.text(p.raumCode, 16)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packeLobbyZustand(const PaketLobbyZustand& p) {
    Schreiber w(PaketArt::LobbyZustand);
    w.b(p.imSpiel);
    w.b(p.allesFrei);
    for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
        const LobbySpielerInfo& s = p.spieler[static_cast<std::size_t>(i)];
        w.b(s.belegt);
        if (!s.belegt) continue;
        w.text(s.name, 32);
        w.u8(s.primaerWaffe);
        w.b(s.bereit);
        w.u16(s.pingMs);
        w.text(s.loadoutText, 512);
        schreibeAussehen(w, s.aussehen); // v15 (an der Stelle des früher reservierten Bytes)
    }
    w.b(p.raumPrivat);
    w.text(p.raumCode, 16);
    w.b(p.hardcore);
    return w.buf;
}

bool entpackeLobbyZustand(const std::uint8_t* daten, std::size_t groesse, PaketLobbyZustand& p) {
    Leser r(daten, groesse, PaketArt::LobbyZustand);
    p.raumPrivat = false;
    p.raumCode.clear();
    p.hardcore = false;
    if (!r.b(p.imSpiel) || !r.b(p.allesFrei)) return false;
    for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
        LobbySpielerInfo& s = p.spieler[static_cast<std::size_t>(i)];
        s = LobbySpielerInfo{};
        if (!r.b(s.belegt)) return false;
        if (!s.belegt) continue;
        if (!r.text(s.name, 32) || !r.u8(s.primaerWaffe) || !r.b(s.bereit) || !r.u16(s.pingMs) ||
            !r.text(s.loadoutText, 512) || !liesAussehen(r, s.aussehen)) {
            return false;
        }
    }
    if (r.pos < r.ende) {
        if (!r.b(p.raumPrivat) || !r.text(p.raumCode, 16)) return false;
    }
    if (r.pos < r.ende) {
        if (!r.b(p.hardcore)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packeStatusAnfrage() {
    Schreiber w(PaketArt::StatusAnfrage);
    return w.buf;
}

bool entpackeStatusAnfrage(const std::uint8_t* daten, std::size_t groesse) {
    Leser r(daten, groesse, PaketArt::StatusAnfrage);
    return r.ok;
}

std::vector<std::uint8_t> packeStatusAntwort(const PaketStatusAntwort& p) {
    Schreiber w(PaketArt::StatusAntwort);
    w.u32(p.version);
    w.u8(p.spieler);
    w.u8(p.maxSpieler);
    w.b(p.imSpiel);
    w.b(p.allesFrei);
    w.u16(p.welle);
    w.b(p.kontoPflicht);
    w.u8(p.aktiveRaeume);
    return w.buf;
}

bool entpackeStatusAntwort(const std::uint8_t* daten, std::size_t groesse, PaketStatusAntwort& p) {
    Leser r(daten, groesse, PaketArt::StatusAntwort);
    p.kontoPflicht = false;
    p.aktiveRaeume = 0;
    if (!r.u32(p.version) || !r.u8(p.spieler) || !r.u8(p.maxSpieler) || !r.b(p.imSpiel) || !r.b(p.allesFrei) || !r.u16(p.welle)) {
        return false;
    }
    if (r.pos < r.ende) {
        if (!r.b(p.kontoPflicht) || !r.u8(p.aktiveRaeume)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packeRundeStart(const PaketRundeStart& p) {
    Schreiber w(PaketArt::RundeStart);
    w.u64(p.saat);
    w.b(p.allesFrei);
    w.i8(p.eigenerPlatz);
    w.b(p.istSolo);
    w.b(p.hardcore);
    return w.buf;
}

bool entpackeRundeStart(const std::uint8_t* daten, std::size_t groesse, PaketRundeStart& p) {
    Leser r(daten, groesse, PaketArt::RundeStart);
    p.istSolo = false;
    p.hardcore = false;
    if (!r.u64(p.saat) || !r.b(p.allesFrei) || !r.i8(p.eigenerPlatz)) return false;
    if (r.pos < r.ende && !r.b(p.istSolo)) return false;
    if (r.pos < r.ende && !r.b(p.hardcore)) return false;
    return true;
}

std::vector<std::uint8_t> packeFortschrittSync(const PaketFortschrittSync& p) {
    Schreiber w(PaketArt::FortschrittSync);
    w.b(p.rundeBeendet);
    w.text(p.fortschrittText, 32768);
    const std::uint8_t n = static_cast<std::uint8_t>(std::min<std::size_t>(p.meldungen.size(), 32));
    w.u8(n);
    for (std::size_t i = 0; i < n; ++i) w.text(p.meldungen[i], 256);
    return w.buf;
}

bool entpackeFortschrittSync(const std::uint8_t* daten, std::size_t groesse, PaketFortschrittSync& p) {
    Leser r(daten, groesse, PaketArt::FortschrittSync);
    p.meldungen.clear();
    std::uint8_t n = 0;
    if (!r.b(p.rundeBeendet) || !r.text(p.fortschrittText, 32768) || !r.u8(n) || n > 32) return false;
    p.meldungen.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (!r.text(p.meldungen[i], 256)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packeSnapshot(const PaketSnapshot& p) {
    Schreiber w(PaketArt::Snapshot);
    w.u32(p.serverTakt);
    w.u32(p.bestaetigteSeq);

    // WellenZustand (Bits 3..4 von phase für Boss-Stromausfall & aktiven Kommandant VEX -> 0 Extra-Bytes wenn inaktiv)
    const bool hatBossStromausfall = p.wellen.bossStromausfallRest > 0.01f;
    const bool hatVex = p.vex.aktiv;
    w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.wellen.phase) & 0x07u) |
                                   (hatBossStromausfall ? 8u : 0u) | (hatVex ? 16u : 0u) | (p.hatFeldKs ? 32u : 0u)));
    w.i16(static_cast<std::int16_t>(p.wellen.welle));
    w.f(p.wellen.rest);
    w.i16(static_cast<std::int16_t>(p.wellen.gesamt));
    w.i16(static_cast<std::int16_t>(p.wellen.uebrig));
    w.f(p.wellen.zeit);
    w.f(p.wellen.seitWellenStart);
    w.f(p.wellen.seitZwischenziel);
    w.i32(p.wellen.zwischenzielXp);
    w.i32(p.wellen.schuesse);
    w.i32(p.wellen.treffer);
    w.u8(static_cast<std::uint8_t>(std::clamp(p.wellen.tor + 1, 0, 4))); // v4: Tor-Ansage
    w.f(p.wellen.seitTor);
    // Je Tor die Zeit seit dem letzten Gegner, in Zehntelsekunden (255 = lange her).
    for (float seit : p.wellen.torSeit) w.u8(static_cast<std::uint8_t>(std::clamp(static_cast<int>(seit * 10.0f), 0, 255)));
    // v12: Wellenrisiko (3 Bytes: 10-Bit-Stimmenmaske + Angenommen + 4-Bit-Benötigt für bis zu 10 Spieler)
    w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.wellen.risikoAngebot) & 0x0Fu) |
                                   ((static_cast<std::uint8_t>(p.wellen.risikoAktiv) & 0x0Fu) << 4)));
    w.u16(static_cast<std::uint16_t>((p.wellen.risikoStimmenMaske & 0x03FFu) | (p.wellen.risikoAngenommen ? 1024u : 0u) |
                                     ((static_cast<std::uint16_t>(p.wellen.risikoBenoetigt) & 0x0Fu) << 11)));
    // v9: Spezial-Welle, Hardcore, Mini-Auftrag, UAV (2 Bytes Basis, Rest bedingt)
    w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.wellen.spezialVorschau) & 0x0Fu) |
                                   ((static_cast<std::uint8_t>(p.wellen.spezialAktiv) & 0x0Fu) << 4)));
    const bool hatUav = p.wellen.uavRest > 0.01f;
    const bool hatSentries = !p.sentries.empty();
    const std::uint8_t wFlags =
        (p.wellen.hardcore ? 1u : 0u) |
        static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.wellen.auftragArt) & 0x07u) << 1) |
        (p.wellen.auftragAktiv ? 16u : 0u) | (p.wellen.auftragErledigt ? 32u : 0u) | (hatUav ? 64u : 0u) |
        (hatSentries ? 128u : 0u);
    w.u8(wFlags);
    if (hatUav) {
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(p.wellen.uavRest, 0.0f, 51.0f) * 5.0f), 0l, 255l)));
        w.i8(p.wellen.uavBesitzer);
    }
    if (p.wellen.auftragArt != MiniAuftragArt::Keiner) {
        w.i16(static_cast<std::int16_t>(p.wellen.auftragZielIndex));
        w.vec3(p.wellen.auftragOrt);
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(p.wellen.auftragRest, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(p.wellen.auftragDauer, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u8(packeNorm8(p.wellen.auftragFortschritt));
    }

    // Eigener Spieler (v9 kompakt: 0..1 Anteile als u8, HP/Panzerung/Ausblut als u16*10 -> spart 37 B für MTU < 1350 B)
    schreibeSpielerKompakt(w, p.spieler);

    // Waffen (Protokoll v6: 2 oder 3 Waffenplätze mit Perk „Waffenmeister“).
    // Im Paket stehen nur die Plätze. Die Waffe in der Hand (p.waffe) und die weggesteckte (p.ruhendeWaffe) reisen
    // nicht eigens mit: Sie sind der Platz „aktiveWaffe“ und der Platz danach (Spiel::syncWaffenZustand hält das in
    // jedem Takt gleich; nachgewiesen in tests/test_koop.cpp). Das spart 50 Bytes, damit 30 Gegner und 3 Mitspieler
    // auch mit drei Waffenplätzen in ein einzelnes Paket passen (Ammar, 24.11.2026: „Ja, herausnehmen“).
    const std::uint8_t anzW = static_cast<std::uint8_t>(std::clamp(p.waffenAnzahl, 2, ZUSTAND_WAFFEN_PLAETZE));
    w.u8(static_cast<std::uint8_t>(std::clamp(p.aktiveWaffe, 0, static_cast<int>(anzW) - 1)));
    w.u8(anzW);
    for (int i = 0; i < anzW; ++i) schreibeWaffeKurz(w, p.waffenPlaetze[static_cast<std::size_t>(i)]);

    // Statistik / Effekte
    w.i32(p.kills);
    w.i32(p.kopfschuesse);
    w.i32(p.xpGesamt);
    w.i16(static_cast<std::int16_t>(p.serie));
    w.i16(static_cast<std::int16_t>(p.besteSerie));
    // v16: Medaillen sparsam codieren (nur > 0), spart bei 33 Medaillen Bandbreite unter der 1350-B-MTU.
    std::uint8_t anzMedaillen = 0;
    for (int m : p.medaillen) {
        if (m > 0) ++anzMedaillen;
    }
    w.u8(anzMedaillen);
    for (int i = 0; i < MEDAILLEN_ANZAHL; ++i) {
        const int m = p.medaillen[static_cast<std::size_t>(i)];
        if (m <= 0) continue;
        w.u8(static_cast<std::uint8_t>(i));
        w.u16(static_cast<std::uint16_t>(std::clamp(m, 0, 65535)));
    }
    w.f(p.laengsterTreffer);
    w.f(p.schaden);
    w.i16(static_cast<std::int16_t>(std::clamp(p.wiederbelebungen, 0, 32767)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.vorlagen, 0, 65535)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.retterKills, 0, 65535)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.explosionsKills, 0, 65535)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.spezialistenKills, 0, 65535)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.erlittenerSchaden, 0, 65535)));
    // Protokoll v7: Waffenzähler kompakt (nur genutzte Waffen), damit der Snapshot auch bei vielen Waffen
    // sicher unter 1350 Bytes (einzelnes UDP-Paket) bleibt.
    std::uint8_t anzWaffenZaehler = 0;
    for (const WaffenZaehler& wzr : p.waffenZaehler) {
        if (wzr.schuesse > 0 || wzr.treffer > 0) ++anzWaffenZaehler;
    }
    w.u8(anzWaffenZaehler);
    for (std::size_t i = 0; i < p.waffenZaehler.size(); ++i) {
        const WaffenZaehler& wzr = p.waffenZaehler[i];
        if (wzr.schuesse <= 0 && wzr.treffer <= 0) continue;
        w.u8(static_cast<std::uint8_t>(i));
        w.u16(static_cast<std::uint16_t>(std::clamp(wzr.schuesse, 0, 65535)));
        w.u16(static_cast<std::uint16_t>(std::clamp(wzr.treffer, 0, 65535)));
    }
    w.f(p.blendung);
    w.f(p.pfeifen);

    // Mitspieler (v12 kompakt: Ort16/Tempo16, Norm4-Paare, bedingte Downed-/Stat-Felder & Varints -> ~45 B/Mitspieler für bis zu 10 Spieler)
    const std::uint8_t anzMit = static_cast<std::uint8_t>(std::min<std::size_t>(p.mitspieler.size(), MAX_KOOP_SPIELER));
    w.u8(anzMit);
    for (std::size_t i = 0; i < anzMit; ++i) {
        const MitspielerZustand& m = p.mitspieler[i];
        w.u8(static_cast<std::uint8_t>(m.platz));
        w.text8(m.name, 32);
        w.ort16(m.ort);
        w.ort16(m.tempo);
        w.i16(packeWinkel16(m.gier));
        w.i16(packeWinkel16(m.neigung));
        w.u8(static_cast<std::uint8_t>(packeNorm4(m.duckAnteil) | (packeNorm4(m.sprintAnteil) << 4)));
        w.u8(static_cast<std::uint8_t>(packeNorm4(m.zielAnteil) | (packeNorm4(m.muendungsfeuer) << 4)));
        const std::uint8_t mf = (m.amBoden ? 1 : 0) | (m.rutscht ? 2 : 0) | (m.klettert ? 4 : 0) | (m.tot ? 8 : 0) |
                                (m.amBodenLiegt ? 16 : 0) | (m.ausgeblutet ? 32 : 0) |
                                (m.laserAn ? 64 : 0) | (m.messerAusgeruestet ? 128 : 0);
        w.u8(mf);
        // v14 (Grundgerüst 29.11.2026): je Feature-Gruppe 2 Bit für die 3.-Person-Darstellung.
        w.u8(static_cast<std::uint8_t>((m.feldNeuBits & 0x03u) | ((m.ksLuftschlagBits & 0x03u) << 2) |
                                       ((m.ksGeschuetzBits & 0x03u) << 4) | ((m.ksJuggernautBits & 0x03u) << 6)));
        const bool hatDowned = m.amBodenLiegt || m.ausblutRest > 0.01f || m.aufhebeFortschritt > 0.005f || m.aufhebSchutzRest > 0.01f;
        const bool hatStats =
            m.vorlagen > 0 || m.retterKills > 0 || m.explosionsKills > 0 || m.spezialistenKills > 0 || m.erlittenerSchaden > 0;
        const std::uint8_t wKl = static_cast<std::uint8_t>((static_cast<std::uint8_t>(m.aktiveWaffeKlasse) & 0x1Fu) |
                                                           (m.hatLeihwaffe ? 32u : 0u) | (hatDowned ? 64u : 0u) |
                                                           (hatStats ? 128u : 0u));
        w.u8(wKl);
        if (hatDowned) {
            w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(m.ausblutRest, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
            w.u8(packeNorm8(m.aufhebeFortschritt));
            w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(m.aufhebSchutzRest, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        }
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(m.gesundheit, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(m.gesundheitMax, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(m.panzerung, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(m.panzerungMax, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.schussNummer, 0)));
        w.u8(packePhase8(m.schrittPhase));
        w.u8(static_cast<std::uint8_t>(std::clamp(m.ersatzPlatten, 0, 255)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.kills, 0)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.kopfschuesse, 0)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.wiederbelebungen, 0)));
        w.uvar(static_cast<std::uint32_t>(std::clamp(m.pingMs, 0, 9999)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.schaden, 0)));
        if (hatStats) {
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.vorlagen, 0, 65535)));
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.retterKills, 0, 65535)));
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.explosionsKills, 0, 65535)));
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.spezialistenKills, 0, 65535)));
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.erlittenerSchaden, 0, 65535)));
        }
        if (m.hatLeihwaffe) w.u32(m.leihwaffeSaat);
    }

    // Lebende Gegner (kompakt: 23 Bytes pro Gegner statt 81, damit Snapshots stets unter MTU ~1350 B bleiben!)
    // v8: index (12 Bit, bis 4095) + GegnerTyp (4 Bit, bis 16 Typen) in u16; flags enthält zusätzlich schildFenster + schildOffen (2 Bit).
    const std::uint16_t anzGeg = static_cast<std::uint16_t>(std::min<std::size_t>(p.gegner.size(), 96));
    w.u16(anzGeg);
    for (std::size_t i = 0; i < anzGeg; ++i) {
        const auto& e = p.gegner[i];
        const SoldatZustand& g = e.zustand;
        const std::uint16_t idxTyp = static_cast<std::uint16_t>((e.index & 0x0FFFu) |
                                                                ((static_cast<std::uint16_t>(g.typ) & 0x0Fu) << 12));
        w.u16(idxTyp);
        const std::uint8_t offen2 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.schildOffen, 0.0f, 1.0f) * 3.0f), 0l, 3l));
        const std::uint8_t gFlags = (g.helm ? 1u : 0u) | (g.gepanzert ? 2u : 0u) | (g.puppe ? 4u : 0u) |
                                    (g.brennt > 0.01f ? 8u : 0u) | (g.geblendet > 0.01f ? 16u : 0u) |
                                    (g.schildFenster ? 32u : 0u) | static_cast<std::uint8_t>(offen2 << 6);
        w.u8(gFlags);
        w.vec3(g.figur.pos);
        w.i16(packeWinkel16(g.figur.richtung));
        w.u8(packePhase8(g.figur.laufPhase));
        w.u8(packeNorm8(g.figur.schrittWeite));
        const std::uint8_t haltung = packeNorm4(g.figur.anschlag) | static_cast<std::uint8_t>(packeNorm4(g.figur.ducken) << 4);
        w.u8(haltung);
        // v13: Mini-Bosse (Juggernaut/Pyromane/Phantom/Techniker) senden HP & maxGesundheit als 1-HP-u16 (bis 65535 HP,
        // +2 Extra-Bytes nur für Mini-Bosse; 0 Extra-Bytes für reguläre Gegner).
        const bool istMiniBoss = istBossGegner(g.typ) && !istEndboss(g.typ);
        if (istMiniBoss) {
            const std::uint16_t hp1 = static_cast<std::uint16_t>(
                g.gesundheit > 0.0f ? std::clamp(std::lround(std::clamp(g.gesundheit, 0.0f, 65535.0f)), 1l, 65535l) : 0l);
            w.u16(hp1);
        } else {
            const std::uint16_t hp10 = static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(g.gesundheit, 0.0f, 6500.0f) * 10.0f), 0l, 65000l));
            w.u16(hp10);
        }
        const std::uint8_t tb3 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.trefferBlitz, 0.0f, 1.0f) * 7.0f), 0l, 7l));
        const std::uint8_t wu3 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.wurfAnteil, 0.0f, 1.0f) * 7.0f), 0l, 7l));
        const std::uint8_t zu2 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.figur.zucken, 0.0f, 1.0f) * 3.0f), 0l, 3l));
        w.u8(static_cast<std::uint8_t>(tb3 | (wu3 << 3) | (zu2 << 6)));
        if (istMiniBoss) {
            const float effMax = std::max({g.maxGesundheit, g.gesundheit, 1.0f});
            const std::uint16_t maxHp1 = static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(effMax, 1.0f, 65535.0f)), 1l, 65535l));
            w.u16(maxHp1);
        }
        // Boss-Offensive Phase 1: 1 Extra-Byte NUR für Pyromane/Phantom/Techniker (0 Extra-Bytes für alle anderen Gegner!).
        if (g.typ == GegnerTyp::Pyromane) {
            w.u8(static_cast<std::uint8_t>((g.tankIntakt ? 1u : 0u) | (g.flammeAktiv ? 2u : 0u) | (g.taumelt ? 4u : 0u)));
        } else if (g.typ == GegnerTyp::Phantom) {
            const std::uint8_t ka4 = packeNorm4(g.katanaAnteil);
            const std::uint8_t te3 =
                static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.teleportEffekt, 0.0f, 1.0f) * 7.0f), 0l, 7l));
            w.u8(static_cast<std::uint8_t>(ka4 | (te3 << 4) | (g.taumelt ? 128u : 0u)));
        } else if (g.typ == GegnerTyp::Techniker) {
            const std::uint8_t dh5 =
                static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.drohneHpAnteil, 0.0f, 1.0f) * 31.0f), 0l, 31l));
            w.u8(static_cast<std::uint8_t>((g.drohneAktiv ? 1u : 0u) | (g.schildFeldAktiv ? 2u : 0u) |
                                           (g.taumelt ? 4u : 0u) | (dh5 << 3)));
        }
    }

    // Granaten
    const std::uint8_t anzGr = static_cast<std::uint8_t>(std::min<std::size_t>(p.granaten.size(), 32));
    w.u8(anzGr);
    for (std::size_t i = 0; i < anzGr; ++i) {
        const Granate& g = p.granaten[i];
        w.vec3(g.ort);
        w.vec3(g.tempo);
        w.u8(static_cast<std::uint8_t>(g.art));
        w.f(g.zuender);
        w.b(g.vomGegner);
        w.b(g.liegt);
        w.f(g.drehung);
    }

    // Rauchwolken
    const std::uint8_t anzR = static_cast<std::uint8_t>(std::min<std::size_t>(p.rauch.size(), 16));
    w.u8(anzR);
    for (std::size_t i = 0; i < anzR; ++i) {
        w.vec3(p.rauch[i].ort);
        w.f(p.rauch[i].alter);
        w.f(p.rauch[i].dauer);
        w.f(p.rauch[i].radius);
    }

    // Fässer
    w.u32(p.faesserStehenMaske);

    // Beute (v9: inkl. Seltenheit + Leih-Waffe)
    const std::uint8_t anzB = static_cast<std::uint8_t>(std::min<std::size_t>(p.beute.size(), 64));
    w.u8(anzB);
    for (std::size_t i = 0; i < anzB; ++i) {
        const Beute& b = p.beute[i];
        w.u8(static_cast<std::uint8_t>(b.art));
        const std::uint8_t wEnc = static_cast<std::uint8_t>(std::clamp(b.waffe + 1, 0, 63));
        w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(b.seltenheit) & 0x03u) | (wEnc << 2)));
        w.vec3(b.ort);
        w.f(b.alter);
        if (b.art == BEUTE_LEIHWAFFE) w.u32(b.saat);
    }

    // Helme
    const std::uint8_t anzH = static_cast<std::uint8_t>(std::min<std::size_t>(p.helme.size(), 16));
    w.u8(anzH);
    for (std::size_t i = 0; i < anzH; ++i) {
        w.vec3(p.helme[i].ort);
        w.f(p.helme[i].drehung);
    }

    // v9: Molotov-Feuerfelder (max 8)
    const std::uint8_t anzFf = static_cast<std::uint8_t>(std::min<std::size_t>(p.feuerfelder.size(), 8));
    w.u8(anzFf);
    for (std::size_t i = 0; i < anzFf; ++i) {
        const Feuerfeld& ff = p.feuerfelder[i];
        w.vec3(ff.ort);
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(ff.radius, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(ff.alter, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(ff.dauer, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
    }

    // v12: Platzierbare Welt-Objekte (C4, Claymore, Feld-Kisten, Nachschub-Kiste; max 24, 16-Bit-benutztMaske)
    const std::uint8_t anzWo = static_cast<std::uint8_t>(std::min<std::size_t>(p.weltObjekte.size(), 24));
    w.u8(anzWo);
    for (std::size_t i = 0; i < anzWo; ++i) {
        const WeltObjekt& wo = p.weltObjekte[i];
        w.u8(static_cast<std::uint8_t>(wo.art));
        w.i8(wo.besitzer);
        w.vec3(wo.ort);
        w.i16(packeWinkel16(wo.gier));
        w.u8(static_cast<std::uint8_t>(std::clamp(wo.ladungen, 0, 255)));
        w.u16(wo.benutztMaske);
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(wo.armRest, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        w.u8(wo.ausloeseRest >= 0.0f ? static_cast<std::uint8_t>(std::clamp(std::lround(wo.ausloeseRest * 100.0f) + 1l, 1l, 255l)) : 0u);
    }

    // v12: Pings (max MAX_KOOP_SPIELER = 10, 1 pro Spieler)
    const std::uint8_t anzPi = static_cast<std::uint8_t>(std::min<std::size_t>(p.pings.size(), static_cast<std::size_t>(MAX_KOOP_SPIELER)));
    w.u8(anzPi);
    for (std::size_t i = 0; i < anzPi; ++i) {
        const WeltPing& pi = p.pings[i];
        w.u8(static_cast<std::uint8_t>(pi.art));
        w.i8(pi.spieler);
        w.vec3(pi.ort);
        w.i16(static_cast<std::int16_t>(pi.zielIndex));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(pi.alter, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(pi.dauer, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
    }

    // v13: Mörser-Einschlagpunkte inkl. Besitzer (0..9 = Spieler, -1 = Kommandant VEX; max 8)
    const std::uint8_t anzMz = static_cast<std::uint8_t>(std::min<std::size_t>(p.moerserZiele.size(), 8));
    w.u8(anzMz);
    for (std::size_t i = 0; i < anzMz; ++i) {
        const MoerserZiel& mz = p.moerserZiele[i];
        w.vec3(mz.ort);
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(mz.rest, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(mz.dauer, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(mz.radius, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        w.i8(mz.besitzer);
    }

    // Boss-Offensive Phase 1: Aktive Sentry Guns (nur wenn !empty -> 0 Extra-Bytes ohne Techniker!).
    if (hatSentries) {
        const std::uint8_t anzS = static_cast<std::uint8_t>(std::min<std::size_t>(p.sentries.size(), 9));
        w.u8(anzS);
        for (std::size_t i = 0; i < anzS; ++i) {
            const SentryZustand& s = p.sentries[i];
            w.u16(s.id);
            w.i8(static_cast<std::int8_t>(std::clamp(s.besitzerTechniker, -1, 127)));
            w.vec3(s.ort);
            w.i16(packeWinkel16(s.gier));
            w.i16(packeWinkel16(s.neigung));
            w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.gesundheit, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
            w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.gesundheitMax, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
            const std::uint8_t zEnc = static_cast<std::uint8_t>(std::clamp(s.zielSpieler + 1, 0, 15));
            const std::uint8_t pEnc = static_cast<std::uint8_t>(std::clamp(s.prioSpielerId + 1, 0, 15));
            w.u8(static_cast<std::uint8_t>((s.laserAn ? 1u : 0u) | (s.prioAktiv ? 2u : 0u)));
            w.u8(static_cast<std::uint8_t>((zEnc & 0x0Fu) | ((pEnc & 0x0Fu) << 4)));
            w.u8(static_cast<std::uint8_t>(packeNorm4(s.trefferBlitz) | (packeNorm4(s.muendungsfeuer) << 4)));
            w.u8(packeNorm8(s.aufbauAnteil));
            if (s.laserAn) {
                const Vec3 dl = s.laserEnde - s.ort;
                w.i16(static_cast<std::int16_t>(std::clamp(std::lround(dl.x * 100.0f), -32767l, 32767l)));
                w.i16(static_cast<std::int16_t>(std::clamp(std::lround(dl.y * 100.0f), -32767l, 32767l)));
                w.i16(static_cast<std::int16_t>(std::clamp(std::lround(dl.z * 100.0f), -32767l, 32767l)));
            }
        }
    }

    // Phase 2 BIG BOSS: Boss-Stromausfall-Hack & kompakter VexZustand (0 Bytes wenn inaktiv).
    if (hatBossStromausfall) {
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(p.wellen.bossStromausfallRest, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
    }
    if (hatVex) {
        const VexZustand& vx = p.vex;
        const bool napalmAn = vx.napalmAktiv || vx.napalmRest > 0.01f;
        w.i16(vx.soldatIndex);
        const std::uint8_t vFlags = static_cast<std::uint8_t>((vx.phase & 0x03u) | (vx.ueberhitzt ? 4u : 0u) |
                                                              (vx.schildAktiv ? 8u : 0u) | (vx.landungAktiv ? 16u : 0u) |
                                                              (vx.sprungAktiv ? 32u : 0u) | (vx.warnLaserAktiv ? 64u : 0u) |
                                                              (vx.raketenLaserAktiv ? 128u : 0u));
        const std::uint8_t vFlags2 = static_cast<std::uint8_t>((vx.modulMaske & 0x0Fu) | (vx.fackelAktiv ? 16u : 0u) |
                                                               (napalmAn ? 32u : 0u));
        w.u8(vFlags);
        w.u8(vFlags2);
        w.f(vx.gesundheit);
        w.f(vx.gesundheitMax);
        // v13: VEX-Schild & schildMax als 1-HP-u16 (bis 65535 HP -> kein 6500-Cap im 10-Spieler-Koop!).
        const std::uint16_t sch1 = static_cast<std::uint16_t>(
            vx.schild > 0.0f ? std::clamp(std::lround(std::clamp(vx.schild, 0.0f, 65535.0f)), 1l, 65535l) : 0l);
        const std::uint16_t schMax1 = static_cast<std::uint16_t>(
            std::clamp(std::lround(std::clamp(vx.schildMax, 0.0f, 65535.0f)), 0l, 65535l));
        w.u16(sch1);
        w.u16(schMax1);
        if (vx.warnLaserAktiv) {
            w.ort16(vx.warnLaserVon);
            w.ort16(vx.warnLaserNach);
        }
        if (vx.raketenLaserAktiv) {
            for (int i = 0; i < 3; ++i) w.ort16(vx.raketenZiele[static_cast<std::size_t>(i)]);
        }
        if (vx.fackelAktiv) {
            w.ort16(vx.fackelOrt);
        }
        if (napalmAn) {
            w.ort16(vx.napalmStart);
            w.ort16(vx.napalmEnde);
            w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(vx.napalmRest, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        }
    }

    // Optionaler 1.-Person-Zuschauer-Block (nur für ausgeblutete Spieler; 0 Extra-Bytes für lebende Spieler).
    if (p.zuschauer.aktiv && p.zuschauer.platz >= 0 && p.zuschauer.platz < MAX_KOOP_SPIELER) {
        const ZuschauerZustand& zz = p.zuschauer;
        const SpielerZustand& zs = zz.spieler;
        w.u8(static_cast<std::uint8_t>(zz.platz));
        schreibeSpielerKompakt(w, zs);
        w.u8(packeNorm8(zs.kletterAnteil));
        w.u8(packeNorm8(zs.inspektion / INSPEKTION_DAUER));
        w.u8(packeNorm8(zs.atem));
        w.u8(static_cast<std::uint8_t>((zs.atemHaelt ? 1u : 0u) | (zs.atemNot > 0.01f ? 2u : 0u) |
                                       (zs.moerserZielGueltig ? 4u : 0u)));
        if (zs.moerserZielt) w.vec3(zs.moerserZielOrt);

        const std::uint8_t zAnzW = static_cast<std::uint8_t>(std::clamp(zz.waffenAnzahl, 2, ZUSTAND_WAFFEN_PLAETZE));
        w.u8(static_cast<std::uint8_t>(std::clamp(zz.aktiveWaffe, 0, static_cast<int>(zAnzW) - 1)));
        w.u8(zAnzW);
        for (int i = 0; i < zAnzW; ++i) schreibeWaffeKurz(w, zz.waffenPlaetze[static_cast<std::size_t>(i)]);

        const WaffenZustand& zw = zz.waffe;
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(zw.streuungGrad, 0.0f, 25.5f) * 10.0f), 0l, 255l)));
        w.u8(packeNorm8(zw.muendungsfeuer));
        w.u8(packeNorm8(zw.muendungsfeuerStaerke / 1.5f));
        w.i32(zw.schussNummer);
        w.u8(packeNorm8(zw.pumpAnteil));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(zw.nachladeZeit, 0.0f, 655.0f) * 100.0f), 0l, 65535l)));
        w.u8(packeNorm8(zw.chambernAnteil));
        w.u8(packeNorm8(zw.zweibeinAnteil));
        w.u8(static_cast<std::uint8_t>((zw.zweibeinAufgelegt ? 1u : 0u) | (zw.laserAn ? 2u : 0u)));

        const AnsichtZustand& za = zz.ansicht;
        w.u8(packePhase8(za.wippPhase));
        w.u8(packeNorm8(za.wippStaerke));
        w.i16(packeWinkel16(za.schwankGier));
        w.i16(packeWinkel16(za.schwankNeigung));
        w.u8(packeNorm8(za.waffenRuck / 3.0f));
        w.u8(packeNorm8(za.kameraRuck / 3.0f));
        w.i8(static_cast<std::int8_t>(std::clamp(std::lround(std::clamp(za.kameraRolle, -3.0f, 3.0f) / 3.0f * 127.0f), -127l, 127l)));
        w.u8(packeNorm8(za.landung));
    }
    return w.buf;
}

bool entpackeSnapshot(const std::uint8_t* daten, std::size_t groesse, PaketSnapshot& p) {
    Leser r(daten, groesse, PaketArt::Snapshot);
    if (!r.u32(p.serverTakt) || !r.u32(p.bestaetigteSeq)) return false;

    std::uint8_t ph = 0;
    std::int16_t welle = 0, gesamt = 0, uebrig = 0;
    if (!r.u8(ph) || !r.i16(welle) || !r.f(p.wellen.rest) || !r.i16(gesamt) || !r.i16(uebrig) || !r.f(p.wellen.zeit) ||
        !r.f(p.wellen.seitWellenStart) || !r.f(p.wellen.seitZwischenziel) || !r.i32(p.wellen.zwischenzielXp) ||
        !r.i32(p.wellen.schuesse) || !r.i32(p.wellen.treffer)) {
        return false;
    }
    std::uint8_t torPlus = 0;
    if (!r.u8(torPlus) || !r.f(p.wellen.seitTor)) return false;
    p.wellen.tor = static_cast<int>(torPlus) - 1;
    for (float& seit : p.wellen.torSeit) {
        std::uint8_t zehntel = 0;
        if (!r.u8(zehntel)) return false;
        seit = zehntel == 255 ? 99.0f : static_cast<float>(zehntel) / 10.0f;
    }
    std::uint8_t ris1 = 0;
    std::uint16_t ris2 = 0;
    if (!r.u8(ris1) || !r.u16(ris2)) return false;
    p.wellen.risikoAngebot = static_cast<WellenRisiko>(ris1 & 0x0Fu);
    p.wellen.risikoAktiv = static_cast<WellenRisiko>((ris1 >> 4) & 0x0Fu);
    p.wellen.risikoStimmenMaske = static_cast<std::uint16_t>(ris2 & 0x03FFu);
    p.wellen.risikoAngenommen = (ris2 & 1024u) != 0u;
    p.wellen.risikoBenoetigt = static_cast<std::uint8_t>(std::max<int>((ris2 >> 11) & 0x0Fu, 1));
    std::uint8_t spezByte = 0, wFlags = 0;
    if (!r.u8(spezByte) || !r.u8(wFlags)) return false;
    p.wellen.spezialVorschau = static_cast<SpezialWelle>(spezByte & 0x0Fu);
    p.wellen.spezialAktiv = static_cast<SpezialWelle>((spezByte >> 4) & 0x0Fu);
    p.wellen.hardcore = (wFlags & 1u) != 0;
    p.wellen.auftragArt = static_cast<MiniAuftragArt>((wFlags >> 1) & 0x07u);
    p.wellen.auftragAktiv = (wFlags & 16u) != 0;
    p.wellen.auftragErledigt = (wFlags & 32u) != 0;
    p.wellen.uavRest = 0.0f;
    p.wellen.uavBesitzer = -1;
    if ((wFlags & 64u) != 0) {
        std::uint8_t uav5 = 0;
        if (!r.u8(uav5) || !r.i8(p.wellen.uavBesitzer)) return false;
        p.wellen.uavRest = static_cast<float>(uav5) * 0.2f;
    }
    p.wellen.auftragZielIndex = -1;
    p.wellen.auftragOrt = {};
    p.wellen.auftragRest = 0.0f;
    p.wellen.auftragDauer = 0.0f;
    p.wellen.auftragFortschritt = 0.0f;
    if (p.wellen.auftragArt != MiniAuftragArt::Keiner) {
        std::int16_t aIdx = -1;
        std::uint16_t aRest = 0, aDauer = 0;
        std::uint8_t aFort = 0;
        if (!r.i16(aIdx) || !r.vec3(p.wellen.auftragOrt) || !r.u16(aRest) || !r.u16(aDauer) || !r.u8(aFort)) return false;
        p.wellen.auftragZielIndex = aIdx;
        p.wellen.auftragRest = static_cast<float>(aRest) * 0.1f;
        p.wellen.auftragDauer = static_cast<float>(aDauer) * 0.1f;
        p.wellen.auftragFortschritt = entpackeNorm8(aFort);
    }
    p.wellen.phase = static_cast<WellenPhase>(ph & 0x07u);
    const bool hatBossStromausfall = (ph & 8u) != 0u;
    const bool hatVex = (ph & 16u) != 0u;
    p.hatFeldKs = (ph & 32u) != 0u; // v14
    p.wellen.bossStromausfallRest = 0.0f;
    p.vex = VexZustand{};
    p.wellen.welle = welle;
    p.wellen.gesamt = gesamt;
    p.wellen.uebrig = uebrig;

    if (!leseSpielerKompakt(r, p.spieler)) return false;

    std::uint8_t akt = 0, anzW = 2;
    if (!r.u8(akt) || !r.u8(anzW) || anzW < 2 || anzW > ZUSTAND_WAFFEN_PLAETZE || akt >= anzW) return false;
    for (int i = 0; i < anzW; ++i) {
        if (!leseWaffeKurz(r, p.waffenPlaetze[static_cast<std::size_t>(i)])) return false;
    }
    p.aktiveWaffe = akt;
    p.waffenAnzahl = anzW;
    // Die Waffe in der Hand und die weggesteckte stehen nicht eigens im Paket (siehe packeSnapshot): aus den Plätzen.
    p.waffe = p.waffenPlaetze[akt];
    p.ruhendeWaffe = p.waffenPlaetze[static_cast<std::size_t>((akt + 1) % anzW)];

    std::int16_t ser = 0, bSer = 0;
    if (!r.i32(p.kills) || !r.i32(p.kopfschuesse) || !r.i32(p.xpGesamt) || !r.i16(ser) || !r.i16(bSer)) return false;
    p.serie = ser;
    p.besteSerie = bSer;
    p.medaillen.fill(0);
    std::uint8_t anzMedaillen = 0;
    if (!r.u8(anzMedaillen) || anzMedaillen > MEDAILLEN_ANZAHL) return false;
    for (std::uint8_t k = 0; k < anzMedaillen; ++k) {
        std::uint8_t id = 0;
        std::uint16_t v = 0;
        if (!r.u8(id) || !r.u16(v) || id >= MEDAILLEN_ANZAHL) return false;
        p.medaillen[id] = v;
    }
    std::int16_t eigeneRevives = 0;
    std::uint16_t ownVorl = 0, ownRett = 0, ownExpl = 0, ownSpez = 0, ownErl = 0;
    if (!r.f(p.laengsterTreffer) || !r.f(p.schaden) || !r.i16(eigeneRevives) || !r.u16(ownVorl) || !r.u16(ownRett) ||
        !r.u16(ownExpl) || !r.u16(ownSpez) || !r.u16(ownErl)) {
        return false;
    }
    p.wiederbelebungen = eigeneRevives;
    p.vorlagen = ownVorl;
    p.retterKills = ownRett;
    p.explosionsKills = ownExpl;
    p.spezialistenKills = ownSpez;
    p.erlittenerSchaden = ownErl;
    p.waffenZaehler.fill({});
    std::uint8_t anzWaffenZaehler = 0;
    if (!r.u8(anzWaffenZaehler) || anzWaffenZaehler > WAFFEN_ZAEHLER) return false;
    for (std::uint8_t i = 0; i < anzWaffenZaehler; ++i) {
        std::uint8_t idx = 0;
        std::uint16_t sch = 0, tr = 0;
        if (!r.u8(idx) || idx >= WAFFEN_ZAEHLER || !r.u16(sch) || !r.u16(tr)) return false;
        p.waffenZaehler[idx].schuesse = sch;
        p.waffenZaehler[idx].treffer = tr;
    }
    if (!r.f(p.blendung) || !r.f(p.pfeifen)) return false;

    std::uint8_t anzMit = 0;
    if (!r.u8(anzMit) || anzMit > MAX_KOOP_SPIELER) return false;
    p.mitspieler.resize(anzMit);
    for (std::size_t i = 0; i < anzMit; ++i) {
        MitspielerZustand& m = p.mitspieler[i];
        m = MitspielerZustand{};
        std::uint8_t pl = 0, ds4 = 0, zm4 = 0, mf = 0, fk = 0, wKl = 0, phase8 = 0, ersatzPl = 0;
        std::int16_t gier16 = 0, neig16 = 0;
        std::uint16_t hp10 = 0, hpMax10 = 0, pz10 = 0, pzMax10 = 0;
        std::uint32_t schussNr = 0, ki = 0, ko = 0, wi = 0, ping = 0, schad = 0;
        if (!r.u8(pl) || !r.text8(m.name, 32) || !r.ort16(m.ort) || !r.ort16(m.tempo) || !r.i16(gier16) ||
            !r.i16(neig16) || !r.u8(ds4) || !r.u8(zm4) || !r.u8(mf) || !r.u8(fk) || !r.u8(wKl)) {
            return false;
        }
        const bool hatDowned = (wKl & 64u) != 0u;
        const bool hatStats = (wKl & 128u) != 0u;
        if (hatDowned) {
            std::uint16_t ausblut10 = 0;
            std::uint8_t aufh8 = 0, schutz8 = 0;
            if (!r.u16(ausblut10) || !r.u8(aufh8) || !r.u8(schutz8)) return false;
            m.ausblutRest = static_cast<float>(ausblut10) * 0.1f;
            m.aufhebeFortschritt = entpackeNorm8(aufh8);
            m.aufhebSchutzRest = static_cast<float>(schutz8) * 0.1f;
        }
        if (!r.u16(hp10) || !r.u16(hpMax10) || !r.u16(pz10) || !r.u16(pzMax10) || !r.uvar(schussNr) || !r.u8(phase8) ||
            !r.u8(ersatzPl) || !r.uvar(ki) || !r.uvar(ko) || !r.uvar(wi) || !r.uvar(ping) || !r.uvar(schad)) {
            return false;
        }
        if (hatStats) {
            std::uint32_t vorl = 0, rett = 0, expl = 0, spez = 0, erl = 0;
            if (!r.uvar(vorl) || !r.uvar(rett) || !r.uvar(expl) || !r.uvar(spez) || !r.uvar(erl)) return false;
            m.vorlagen = static_cast<int>(vorl);
            m.retterKills = static_cast<int>(rett);
            m.explosionsKills = static_cast<int>(expl);
            m.spezialistenKills = static_cast<int>(spez);
            m.erlittenerSchaden = static_cast<int>(erl);
        }
        m.gier = entpackeWinkel16(gier16);
        m.neigung = entpackeWinkel16(neig16);
        m.duckAnteil = entpackeNorm4(ds4);
        m.sprintAnteil = entpackeNorm4(static_cast<std::uint8_t>(ds4 >> 4));
        m.zielAnteil = entpackeNorm4(zm4);
        m.muendungsfeuer = entpackeNorm4(static_cast<std::uint8_t>(zm4 >> 4));
        m.gesundheit = static_cast<float>(hp10) * 0.1f;
        m.gesundheitMax = static_cast<float>(hpMax10) * 0.1f;
        m.panzerung = static_cast<float>(pz10) * 0.1f;
        m.panzerungMax = static_cast<float>(pzMax10) * 0.1f;
        m.schussNummer = static_cast<int>(schussNr);
        m.schrittPhase = entpackePhase8(phase8);
        m.ersatzPlatten = ersatzPl;
        m.platz = pl;
        m.amBoden = (mf & 1) != 0;
        m.rutscht = (mf & 2) != 0;
        m.klettert = (mf & 4) != 0;
        m.tot = (mf & 8) != 0;
        m.amBodenLiegt = (mf & 16) != 0;
        m.ausgeblutet = (mf & 32) != 0;
        m.laserAn = (mf & 64) != 0;
        m.messerAusgeruestet = (mf & 128) != 0;
        m.feldNeuBits = fk & 0x03u;
        m.ksLuftschlagBits = (fk >> 2) & 0x03u;
        m.ksGeschuetzBits = (fk >> 4) & 0x03u;
        m.ksJuggernautBits = (fk >> 6) & 0x03u;
        m.aktiveWaffeKlasse = wKl & 0x1Fu;
        m.hatLeihwaffe = (wKl & 32u) != 0;
        m.leihwaffeSaat = 0;
        if (m.hatLeihwaffe && !r.u32(m.leihwaffeSaat)) return false;
        m.kills = static_cast<int>(ki);
        m.kopfschuesse = static_cast<int>(ko);
        m.wiederbelebungen = static_cast<int>(wi);
        m.pingMs = static_cast<int>(ping);
        m.schaden = static_cast<int>(schad);
        m.aktiv = true;
    }

    std::uint16_t anzGeg = 0;
    if (!r.u16(anzGeg) || anzGeg > 96) return false;
    p.gegner.resize(anzGeg);
    for (std::size_t i = 0; i < anzGeg; ++i) {
        auto& e = p.gegner[i];
        SoldatZustand& g = e.zustand;
        g = SoldatZustand{};
        g.lebt = true;
        std::uint16_t idxTyp = 0;
        std::uint8_t gFlags = 0, lauf = 0, schritt = 0, haltung = 0, eff = 0;
        std::int16_t richt = 0;
        std::uint16_t hp10 = 0;
        if (!r.u16(idxTyp) || !r.u8(gFlags) || !r.vec3(g.figur.pos) || !r.i16(richt) || !r.u8(lauf) ||
            !r.u8(schritt) || !r.u8(haltung) || !r.u16(hp10) || !r.u8(eff)) {
            return false;
        }
        e.index = static_cast<std::uint16_t>(idxTyp & 0x0FFFu);
        const std::uint8_t typRoh = static_cast<std::uint8_t>((idxTyp >> 12) & 0x0Fu);
        g.typ = static_cast<GegnerTyp>(typRoh < GEGNER_TYPEN ? typRoh : 0u);
        g.figur.fuelle = gegnerFuelle(g.typ); // die Statur folgt aus dem Typ (steht nicht im Paket)
        g.helm = (gFlags & 1u) != 0;
        g.gepanzert = (gFlags & 2u) != 0;
        g.puppe = (gFlags & 4u) != 0;
        g.brennt = (gFlags & 8u) != 0 ? 1.0f : 0.0f;
        g.geblendet = (gFlags & 16u) != 0 ? 1.0f : 0.0f;
        g.schildFenster = (gFlags & 32u) != 0;
        g.schildOffen = static_cast<float>((gFlags >> 6) & 0x03u) / 3.0f;
        g.figur.richtung = entpackeWinkel16(richt);
        g.figur.laufPhase = entpackePhase8(lauf);
        g.figur.schrittWeite = entpackeNorm8(schritt);
        g.figur.anschlag = entpackeNorm4(haltung);
        g.figur.ducken = entpackeNorm4(static_cast<std::uint8_t>(haltung >> 4));
        const bool istMiniBoss = istBossGegner(g.typ) && !istEndboss(g.typ);
        g.gesundheit = istMiniBoss ? static_cast<float>(hp10) : (static_cast<float>(hp10) * 0.1f);
        g.trefferBlitz = static_cast<float>(eff & 0x07u) / 7.0f;
        g.wurfAnteil = static_cast<float>((eff >> 3) & 0x07u) / 7.0f;
        g.figur.zucken = static_cast<float>((eff >> 6) & 0x03u) / 3.0f;
        if (istMiniBoss) {
            std::uint16_t maxHp1 = 0;
            if (!r.u16(maxHp1)) return false;
            g.maxGesundheit = std::max({static_cast<float>(maxHp1), g.gesundheit, 1.0f});
        }
        if (g.typ == GegnerTyp::Pyromane || g.typ == GegnerTyp::Phantom || g.typ == GegnerTyp::Techniker) {
            std::uint8_t bb = 0;
            if (!r.u8(bb)) return false;
            if (g.typ == GegnerTyp::Pyromane) {
                g.tankIntakt = (bb & 1u) != 0u;
                g.flammeAktiv = (bb & 2u) != 0u;
                g.taumelt = (bb & 4u) != 0u;
            } else if (g.typ == GegnerTyp::Phantom) {
                g.katanaAnteil = entpackeNorm4(bb);
                g.teleportEffekt = static_cast<float>((bb >> 4) & 0x07u) / 7.0f;
                g.taumelt = (bb & 128u) != 0u;
            } else if (g.typ == GegnerTyp::Techniker) {
                g.drohneAktiv = (bb & 1u) != 0u;
                g.schildFeldAktiv = (bb & 2u) != 0u;
                g.taumelt = (bb & 4u) != 0u;
                g.drohneHpAnteil = static_cast<float>((bb >> 3) & 0x1Fu) / 31.0f;
            }
        }
    }

    std::uint8_t anzGr = 0;
    if (!r.u8(anzGr) || anzGr > 32) return false;
    p.granaten.resize(anzGr);
    for (std::size_t i = 0; i < anzGr; ++i) {
        Granate& g = p.granaten[i];
        std::uint8_t art = 0;
        if (!r.vec3(g.ort) || !r.vec3(g.tempo) || !r.u8(art) || !r.f(g.zuender) || !r.b(g.vomGegner) || !r.b(g.liegt) ||
            !r.f(g.drehung)) {
            return false;
        }
        g.art = art;
    }

    std::uint8_t anzR = 0;
    if (!r.u8(anzR) || anzR > 16) return false;
    p.rauch.resize(anzR);
    for (std::size_t i = 0; i < anzR; ++i) {
        if (!r.vec3(p.rauch[i].ort) || !r.f(p.rauch[i].alter) || !r.f(p.rauch[i].dauer) || !r.f(p.rauch[i].radius)) return false;
    }

    if (!r.u32(p.faesserStehenMaske)) return false;

    std::uint8_t anzB = 0;
    if (!r.u8(anzB) || anzB > 64) return false;
    p.beute.resize(anzB);
    for (std::size_t i = 0; i < anzB; ++i) {
        std::uint8_t art = 0, meta = 0;
        if (!r.u8(art) || !r.u8(meta) || !r.vec3(p.beute[i].ort) || !r.f(p.beute[i].alter)) return false;
        p.beute[i].art = art;
        p.beute[i].seltenheit = static_cast<BeuteSeltenheit>(meta & 0x03u);
        p.beute[i].waffe = static_cast<int>((meta >> 2) & 0x3Fu) - 1;
        p.beute[i].saat = 0;
        if (art == BEUTE_LEIHWAFFE && !r.u32(p.beute[i].saat)) return false;
    }

    std::uint8_t anzH = 0;
    if (!r.u8(anzH) || anzH > 16) return false;
    p.helme.resize(anzH);
    for (std::size_t i = 0; i < anzH; ++i) {
        if (!r.vec3(p.helme[i].ort) || !r.f(p.helme[i].drehung)) return false;
    }

    std::uint8_t anzFf = 0;
    if (!r.u8(anzFf) || anzFf > 8) return false;
    p.feuerfelder.resize(anzFf);
    for (std::size_t i = 0; i < anzFf; ++i) {
        std::uint8_t rad10 = 0, alt10 = 0, dau10 = 0;
        if (!r.vec3(p.feuerfelder[i].ort) || !r.u8(rad10) || !r.u8(alt10) || !r.u8(dau10)) return false;
        p.feuerfelder[i].radius = static_cast<float>(rad10) * 0.1f;
        p.feuerfelder[i].alter = static_cast<float>(alt10) * 0.1f;
        p.feuerfelder[i].dauer = static_cast<float>(dau10) * 0.1f;
    }

    std::uint8_t anzWo = 0;
    if (!r.u8(anzWo) || anzWo > 24) return false;
    p.weltObjekte.resize(anzWo);
    for (std::size_t i = 0; i < anzWo; ++i) {
        WeltObjekt& wo = p.weltObjekte[i];
        std::uint8_t art = 0, lad = 0, arm10 = 0, ausl = 0;
        std::int16_t gier16 = 0;
        if (!r.u8(art) || !r.i8(wo.besitzer) || !r.vec3(wo.ort) || !r.i16(gier16) || !r.u8(lad) ||
            !r.u16(wo.benutztMaske) || !r.u8(arm10) || !r.u8(ausl)) {
            return false;
        }
        wo.art = static_cast<WeltObjektArt>(art);
        wo.gier = entpackeWinkel16(gier16);
        wo.ladungen = lad;
        wo.armRest = static_cast<float>(arm10) * 0.1f;
        wo.ausloeseRest = ausl > 0 ? static_cast<float>(ausl - 1) * 0.01f : -1.0f;
    }

    std::uint8_t anzPi = 0;
    if (!r.u8(anzPi) || anzPi > MAX_KOOP_SPIELER) return false;
    p.pings.resize(anzPi);
    for (std::size_t i = 0; i < anzPi; ++i) {
        WeltPing& pi = p.pings[i];
        std::uint8_t art = 0, alt10 = 0, dau10 = 0;
        std::int16_t idx = -1;
        if (!r.u8(art) || !r.i8(pi.spieler) || !r.vec3(pi.ort) || !r.i16(idx) || !r.u8(alt10) || !r.u8(dau10)) return false;
        pi.art = static_cast<PingArt>(art);
        pi.zielIndex = idx;
        pi.alter = static_cast<float>(alt10) * 0.1f;
        pi.dauer = static_cast<float>(dau10) * 0.1f;
    }

    std::uint8_t anzMz = 0;
    if (!r.u8(anzMz) || anzMz > 8) return false;
    p.moerserZiele.resize(anzMz);
    for (std::size_t i = 0; i < anzMz; ++i) {
        MoerserZiel& mz = p.moerserZiele[i];
        std::uint8_t rest10 = 0, dau10 = 0, rad10 = 0;
        if (!r.vec3(mz.ort) || !r.u8(rest10) || !r.u8(dau10) || !r.u8(rad10) || !r.i8(mz.besitzer)) return false;
        mz.rest = static_cast<float>(rest10) * 0.1f;
        mz.dauer = static_cast<float>(dau10) * 0.1f;
        mz.radius = static_cast<float>(rad10) * 0.1f;
    }

    p.sentries.clear();
    if ((wFlags & 128u) != 0u) {
        std::uint8_t anzS = 0;
        if (!r.u8(anzS) || anzS > 9) return false;
        p.sentries.resize(anzS);
        for (std::size_t i = 0; i < anzS; ++i) {
            SentryZustand& s = p.sentries[i];
            std::int8_t bes = -1;
            std::int16_t gier16 = 0, neig16 = 0;
            std::uint16_t hp10 = 0, hpMax10 = 0;
            std::uint8_t sf = 0, zp = 0, anim = 0, aufb8 = 0;
            if (!r.u16(s.id) || !r.i8(bes) || !r.vec3(s.ort) || !r.i16(gier16) || !r.i16(neig16) ||
                !r.u16(hp10) || !r.u16(hpMax10) || !r.u8(sf) || !r.u8(zp) || !r.u8(anim) || !r.u8(aufb8)) {
                return false;
            }
            s.besitzerTechniker = bes;
            s.gier = entpackeWinkel16(gier16);
            s.neigung = entpackeWinkel16(neig16);
            s.gesundheit = static_cast<float>(hp10) * 0.1f;
            s.gesundheitMax = static_cast<float>(hpMax10) * 0.1f;
            s.laserAn = (sf & 1u) != 0u;
            s.prioAktiv = (sf & 2u) != 0u;
            s.zielSpieler = static_cast<int>(zp & 0x0Fu) - 1;
            s.prioSpielerId = static_cast<int>((zp >> 4) & 0x0Fu) - 1;
            s.trefferBlitz = entpackeNorm4(anim);
            s.muendungsfeuer = entpackeNorm4(static_cast<std::uint8_t>(anim >> 4));
            s.aufbauAnteil = entpackeNorm8(aufb8);
            if (s.laserAn) {
                std::int16_t dx = 0, dy = 0, dz = 0;
                if (!r.i16(dx) || !r.i16(dy) || !r.i16(dz)) return false;
                s.laserEnde = s.ort + Vec3{static_cast<float>(dx) * 0.01f, static_cast<float>(dy) * 0.01f,
                                           static_cast<float>(dz) * 0.01f};
            }
        }
    }

    if (hatBossStromausfall) {
        std::uint8_t bs10 = 0;
        if (!r.u8(bs10)) return false;
        p.wellen.bossStromausfallRest = static_cast<float>(bs10) * 0.1f;
    }
    if (hatVex) {
        VexZustand& vx = p.vex;
        vx.aktiv = true;
        std::uint8_t vFlags = 0, vFlags2 = 0;
        std::uint16_t sch1 = 0, schMax1 = 0;
        if (!r.i16(vx.soldatIndex) || !r.u8(vFlags) || !r.u8(vFlags2) || !r.f(vx.gesundheit) ||
            !r.f(vx.gesundheitMax) || !r.u16(sch1) || !r.u16(schMax1)) {
            return false;
        }
        vx.phase = static_cast<std::uint8_t>(vFlags & 0x03u);
        vx.ueberhitzt = (vFlags & 4u) != 0u;
        vx.schildAktiv = (vFlags & 8u) != 0u;
        vx.landungAktiv = (vFlags & 16u) != 0u;
        vx.sprungAktiv = (vFlags & 32u) != 0u;
        vx.warnLaserAktiv = (vFlags & 64u) != 0u;
        vx.raketenLaserAktiv = (vFlags & 128u) != 0u;
        vx.modulMaske = static_cast<std::uint8_t>(vFlags2 & 0x0Fu);
        vx.fackelAktiv = (vFlags2 & 16u) != 0u;
        vx.napalmAktiv = (vFlags2 & 32u) != 0u;
        vx.schild = static_cast<float>(sch1);
        vx.schildMax = static_cast<float>(schMax1);
        if (vx.warnLaserAktiv) {
            if (!r.ort16(vx.warnLaserVon) || !r.ort16(vx.warnLaserNach)) return false;
        }
        if (vx.raketenLaserAktiv) {
            for (int i = 0; i < 3; ++i) {
                if (!r.ort16(vx.raketenZiele[static_cast<std::size_t>(i)])) return false;
            }
        }
        if (vx.fackelAktiv && !r.ort16(vx.fackelOrt)) return false;
        if (vx.napalmAktiv) {
            std::uint8_t nap10 = 0;
            if (!r.ort16(vx.napalmStart) || !r.ort16(vx.napalmEnde) || !r.u8(nap10)) return false;
            vx.napalmRest = static_cast<float>(nap10) * 0.1f;
        }
    }

    p.zuschauer = ZuschauerZustand{};
    if (r.pos < r.ende) {
        std::uint8_t zPlatz = 0;
        if (!r.u8(zPlatz) || zPlatz >= MAX_KOOP_SPIELER) return false;
        ZuschauerZustand& zz = p.zuschauer;
        zz.aktiv = true;
        zz.platz = static_cast<int>(zPlatz);
        if (!leseSpielerKompakt(r, zz.spieler)) return false;

        std::uint8_t klett8 = 0, insp8 = 0, atem8 = 0, povFlags = 0;
        if (!r.u8(klett8) || !r.u8(insp8) || !r.u8(atem8) || !r.u8(povFlags)) return false;
        zz.spieler.kletterAnteil = entpackeNorm8(klett8);
        zz.spieler.inspektion = entpackeNorm8(insp8) * INSPEKTION_DAUER;
        zz.spieler.atem = entpackeNorm8(atem8);
        zz.spieler.atemHaelt = (povFlags & 1u) != 0u;
        zz.spieler.atemNot = (povFlags & 2u) != 0u ? 1.0f : 0.0f;
        zz.spieler.moerserZielGueltig = (povFlags & 4u) != 0u;
        if (zz.spieler.moerserZielt && !r.vec3(zz.spieler.moerserZielOrt)) return false;

        std::uint8_t zAkt = 0, zAnzW = 2;
        if (!r.u8(zAkt) || !r.u8(zAnzW) || zAnzW < 2 || zAnzW > ZUSTAND_WAFFEN_PLAETZE || zAkt >= zAnzW) return false;
        for (int i = 0; i < zAnzW; ++i) {
            if (!leseWaffeKurz(r, zz.waffenPlaetze[static_cast<std::size_t>(i)])) return false;
        }
        zz.aktiveWaffe = zAkt;
        zz.waffenAnzahl = zAnzW;
        zz.waffe = zz.waffenPlaetze[zAkt];
        zz.ruhendeWaffe = zz.waffenPlaetze[static_cast<std::size_t>((zAkt + 1) % zAnzW)];

        std::uint8_t streu10 = 0, feuer8 = 0, staerke8 = 0, pump8 = 0, chamb8 = 0, zwei8 = 0, zwFlags = 0;
        std::uint16_t nlZeit100 = 0;
        if (!r.u8(streu10) || !r.u8(feuer8) || !r.u8(staerke8) || !r.i32(zz.waffe.schussNummer) || !r.u8(pump8) ||
            !r.u16(nlZeit100) || !r.u8(chamb8) || !r.u8(zwei8) || !r.u8(zwFlags)) {
            return false;
        }
        zz.waffe.streuungGrad = static_cast<float>(streu10) * 0.1f;
        zz.waffe.muendungsfeuer = entpackeNorm8(feuer8);
        zz.waffe.muendungsfeuerStaerke = entpackeNorm8(staerke8) * 1.5f;
        zz.waffe.pumpAnteil = entpackeNorm8(pump8);
        zz.waffe.nachladeZeit = static_cast<float>(nlZeit100) * 0.01f;
        zz.waffe.chambernAnteil = entpackeNorm8(chamb8);
        zz.waffe.zweibeinAnteil = entpackeNorm8(zwei8);
        zz.waffe.zweibeinAufgelegt = (zwFlags & 1u) != 0u;
        zz.waffe.laserAn = (zwFlags & 2u) != 0u;
        zz.waffenPlaetze[zAkt] = zz.waffe;

        std::uint8_t wippP8 = 0, wippS8 = 0, wRuck8 = 0, kRuck8 = 0, land8 = 0;
        std::int16_t schwG16 = 0, schwN16 = 0;
        std::int8_t kRolle8 = 0;
        if (!r.u8(wippP8) || !r.u8(wippS8) || !r.i16(schwG16) || !r.i16(schwN16) || !r.u8(wRuck8) || !r.u8(kRuck8) ||
            !r.i8(kRolle8) || !r.u8(land8)) {
            return false;
        }
        zz.ansicht.wippPhase = entpackePhase8(wippP8);
        zz.ansicht.wippStaerke = entpackeNorm8(wippS8);
        zz.ansicht.schwankGier = entpackeWinkel16(schwG16);
        zz.ansicht.schwankNeigung = entpackeWinkel16(schwN16);
        zz.ansicht.waffenRuck = entpackeNorm8(wRuck8) * 3.0f;
        zz.ansicht.kameraRuck = entpackeNorm8(kRuck8) * 3.0f;
        zz.ansicht.kameraRolle = (static_cast<float>(kRolle8) / 127.0f) * 3.0f;
        zz.ansicht.landung = entpackeNorm8(land8);
    }
    return true;
}

std::vector<std::uint8_t> packeFeldKsWelt(const PaketFeldKsWelt& p) {
    Schreiber w(PaketArt::FeldKsWelt);
    w.u32(p.serverTakt);
    const bool feld = hatFeldNeuWelt(p.welt.feld);
    const bool luft = hatKsLuftschlagWelt(p.welt.luftschlag);
    const bool gesch = hatKsGeschuetzWelt(p.welt.geschuetz);
    const bool jugg = hatKsJuggernautWelt(p.welt.juggernaut);
    w.u8(static_cast<std::uint8_t>((feld ? 1u : 0u) | (luft ? 2u : 0u) | (gesch ? 4u : 0u) | (jugg ? 8u : 0u)));
    if (feld) schreibeFeldNeuWelt(w, p.welt.feld);
    if (luft) schreibeKsLuftschlagWelt(w, p.welt.luftschlag);
    if (gesch) schreibeKsGeschuetzWelt(w, p.welt.geschuetz);
    if (jugg) schreibeKsJuggernautWelt(w, p.welt.juggernaut);
    return w.buf;
}

bool entpackeFeldKsWelt(const std::uint8_t* daten, std::size_t groesse, PaketFeldKsWelt& p) {
    Leser r(daten, groesse, PaketArt::FeldKsWelt);
    p = PaketFeldKsWelt{};
    std::uint8_t maske = 0;
    if (!r.u32(p.serverTakt) || !r.u8(maske)) return false;
    if ((maske & 1u) != 0u && !leseFeldNeuWelt(r, p.welt.feld)) return false;
    if ((maske & 2u) != 0u && !leseKsLuftschlagWelt(r, p.welt.luftschlag)) return false;
    if ((maske & 4u) != 0u && !leseKsGeschuetzWelt(r, p.welt.geschuetz)) return false;
    if ((maske & 8u) != 0u && !leseKsJuggernautWelt(r, p.welt.juggernaut)) return false;
    return r.ok;
}

std::vector<std::uint8_t> packeEreignis(const PaketEreignis& p) {
    Schreiber w(PaketArt::EreignisPaket);
    w.u32(p.serverTakt);
    w.b(p.trefferMarke);
    w.b(p.trefferKill);
    w.b(p.trefferKopf);
    w.b(p.trefferPanzer);
    w.f(p.schadenBlitz);

    const std::uint16_t anzEv = static_cast<std::uint16_t>(std::min<std::size_t>(p.ereignisse.size(), 128));
    w.u16(anzEv);
    for (std::size_t i = 0; i < anzEv; ++i) {
        const Ereignis& e = p.ereignisse[i];
        w.u8(static_cast<std::uint8_t>(e.art));
        w.vec3(e.ort);
        w.f(e.staerke);
        w.f(e.verzoegerung);
        w.u8(e.waffe);
        w.vec3(e.normale);
        w.vec3(e.richtung);
        w.i32(e.wert);
        w.i8(e.spieler);
    }

    const std::uint8_t anzSp = static_cast<std::uint8_t>(std::min<std::size_t>(p.spuren.size(), 48));
    w.u8(anzSp);
    for (std::size_t i = 0; i < anzSp; ++i) {
        w.vec3(p.spuren[i].von);
        w.vec3(p.spuren[i].nach);
        w.b(p.spuren[i].vomSpieler);
    }

    const std::uint8_t anzKf = static_cast<std::uint8_t>(std::min<std::size_t>(p.killFeed.size(), 16));
    w.u8(anzKf);
    for (std::size_t i = 0; i < anzKf; ++i) {
        const KillMeldung& k = p.killFeed[i];
        w.u8(static_cast<std::uint8_t>(k.quelle));
        w.i8(static_cast<std::int8_t>(k.waffe));
        w.u8(static_cast<std::uint8_t>(k.gegner));
        w.b(k.kopf);
        w.b(k.durchWand);
        w.text(k.spielerName, 32);
        w.text(k.vorlageName, 32);
    }

    const std::uint8_t anzXp = static_cast<std::uint8_t>(std::min<std::size_t>(p.xp.size(), 16));
    w.u8(anzXp);
    for (std::size_t i = 0; i < anzXp; ++i) {
        w.u8(static_cast<std::uint8_t>(p.xp[i].art));
        w.i32(p.xp[i].punkte);
    }

    const std::uint8_t anzAusz = static_cast<std::uint8_t>(std::min<std::size_t>(p.auszeichnungen.size(), 16));
    w.u8(anzAusz);
    for (std::size_t i = 0; i < anzAusz; ++i) {
        const Auszeichnung& a = p.auszeichnungen[i];
        w.b(a.serie);
        w.i16(static_cast<std::int16_t>(a.kills));
        w.u8(static_cast<std::uint8_t>(a.medaille));
        w.i32(a.xp);
    }

    const std::uint8_t anzSch = static_cast<std::uint8_t>(std::min<std::size_t>(p.schaden.size(), 8));
    w.u8(anzSch);
    for (std::size_t i = 0; i < anzSch; ++i) w.f(p.schaden[i].gier);

    const std::uint8_t anzEnt = static_cast<std::uint8_t>(std::min<std::size_t>(p.entdeckt.size(), 8));
    w.u8(anzEnt);
    for (std::size_t i = 0; i < anzEnt; ++i) w.f(p.entdeckt[i].gier);

    const std::uint8_t anzFe = static_cast<std::uint8_t>(std::min<std::size_t>(p.fortschritt.size(), 32));
    w.u8(anzFe);
    for (std::size_t i = 0; i < anzFe; ++i) {
        const FortschrittsEreignis& f = p.fortschritt[i];
        w.u8(static_cast<std::uint8_t>(f.art));
        w.u8(static_cast<std::uint8_t>(f.gegner));
        w.u8(static_cast<std::uint8_t>(f.quelle));
        w.i8(static_cast<std::int8_t>(f.waffe));
        w.u8(static_cast<std::uint8_t>((f.kopf ? 1u : 0u) | (f.hardcore ? 2u : 0u)));
        w.i32(f.xp);
        w.i16(static_cast<std::int16_t>(f.welle));
        w.i16(static_cast<std::int16_t>(f.serie));
        w.u8(static_cast<std::uint8_t>(f.medaille));
    }
    return w.buf;
}

bool entpackeEreignis(const std::uint8_t* daten, std::size_t groesse, PaketEreignis& p) {
    Leser r(daten, groesse, PaketArt::EreignisPaket);
    if (!r.u32(p.serverTakt) || !r.b(p.trefferMarke) || !r.b(p.trefferKill) || !r.b(p.trefferKopf) ||
        !r.b(p.trefferPanzer) || !r.f(p.schadenBlitz)) {
        return false;
    }

    std::uint16_t anzEv = 0;
    if (!r.u16(anzEv) || anzEv > 128) return false;
    p.ereignisse.resize(anzEv);
    for (std::size_t i = 0; i < anzEv; ++i) {
        Ereignis& e = p.ereignisse[i];
        std::uint8_t art = 0;
        if (!r.u8(art) || !r.vec3(e.ort) || !r.f(e.staerke) || !r.f(e.verzoegerung) || !r.u8(e.waffe) ||
            !r.vec3(e.normale) || !r.vec3(e.richtung) || !r.i32(e.wert) || !r.i8(e.spieler)) {
            return false;
        }
        e.art = static_cast<EreignisArt>(art);
    }

    std::uint8_t anzSp = 0;
    if (!r.u8(anzSp) || anzSp > 48) return false;
    p.spuren.resize(anzSp);
    for (std::size_t i = 0; i < anzSp; ++i) {
        p.spuren[i].alter = 0.0f;
        if (!r.vec3(p.spuren[i].von) || !r.vec3(p.spuren[i].nach) || !r.b(p.spuren[i].vomSpieler)) return false;
    }

    std::uint8_t anzKf = 0;
    if (!r.u8(anzKf) || anzKf > 16) return false;
    p.killFeed.resize(anzKf);
    for (std::size_t i = 0; i < anzKf; ++i) {
        KillMeldung& k = p.killFeed[i];
        std::uint8_t q = 0, geg = 0;
        std::int8_t waf = -1;
        if (!r.u8(q) || !r.i8(waf) || !r.u8(geg) || !r.b(k.kopf) || !r.b(k.durchWand) || !r.text(k.spielerName, 32) ||
            !r.text(k.vorlageName, 32)) {
            return false;
        }
        k.quelle = static_cast<KillQuelle>(q);
        k.waffe = waf;
        k.gegner = static_cast<GegnerTyp>(geg);
        k.alter = 0.0f;
    }

    std::uint8_t anzXp = 0;
    if (!r.u8(anzXp) || anzXp > 16) return false;
    p.xp.resize(anzXp);
    for (std::size_t i = 0; i < anzXp; ++i) {
        std::uint8_t art = 0;
        if (!r.u8(art) || !r.i32(p.xp[i].punkte)) return false;
        p.xp[i].art = static_cast<XpArt>(art);
        p.xp[i].alter = 0.0f;
    }

    std::uint8_t anzAusz = 0;
    if (!r.u8(anzAusz) || anzAusz > 16) return false;
    p.auszeichnungen.resize(anzAusz);
    for (std::size_t i = 0; i < anzAusz; ++i) {
        Auszeichnung& a = p.auszeichnungen[i];
        std::int16_t kills = 0;
        std::uint8_t med = 0;
        if (!r.b(a.serie) || !r.i16(kills) || !r.u8(med) || !r.i32(a.xp)) return false;
        a.kills = kills;
        a.medaille = static_cast<Medaille>(med);
        a.alter = 0.0f;
    }

    std::uint8_t anzSch = 0;
    if (!r.u8(anzSch) || anzSch > 8) return false;
    p.schaden.resize(anzSch);
    for (std::size_t i = 0; i < anzSch; ++i) {
        if (!r.f(p.schaden[i].gier)) return false;
        p.schaden[i].alter = 0.0f;
    }

    std::uint8_t anzEnt = 0;
    if (!r.u8(anzEnt) || anzEnt > 8) return false;
    p.entdeckt.resize(anzEnt);
    for (std::size_t i = 0; i < anzEnt; ++i) {
        if (!r.f(p.entdeckt[i].gier)) return false;
        p.entdeckt[i].alter = 0.0f;
    }

    std::uint8_t anzFe = 0;
    if (!r.u8(anzFe) || anzFe > 32) return false;
    p.fortschritt.resize(anzFe);
    for (std::size_t i = 0; i < anzFe; ++i) {
        FortschrittsEreignis& f = p.fortschritt[i];
        std::uint8_t art = 0, geg = 0, q = 0, med = 0, kf = 0;
        std::int8_t waf = -1;
        std::int16_t welle = 0, ser = 0;
        if (!r.u8(art) || !r.u8(geg) || !r.u8(q) || !r.i8(waf) || !r.u8(kf) || !r.i32(f.xp) || !r.i16(welle) ||
            !r.i16(ser) || !r.u8(med)) {
            return false;
        }
        f.kopf = (kf & 1u) != 0;
        f.hardcore = (kf & 2u) != 0;
        f.art = static_cast<FortschrittsEreignis::Art>(art);
        f.gegner = static_cast<GegnerTyp>(geg);
        f.quelle = static_cast<KillQuelle>(q);
        f.waffe = waf;
        f.welle = welle;
        f.serie = ser;
        f.medaille = static_cast<Medaille>(med);
    }
    return true;
}

// ---------------------------------------------------------------------------
// ENet-Lebenszyklus, Client & Server
// ---------------------------------------------------------------------------

// Seit M5d fragt ein eigener Thread den Server-Status ab: Der Zähler ist deshalb mit einer Sperre geschützt.
std::mutex& enetSperre() {
    static std::mutex sperre;
    return sperre;
}

bool netzInitialisiere() {
    const std::lock_guard<std::mutex> halter(enetSperre());
    if (enetNutzer > 0) {
        ++enetNutzer;
        return true;
    }
    if (enet_initialize() != 0) return false;
    enetNutzer = 1;
    return true;
}

void netzBeende() {
    const std::lock_guard<std::mutex> halter(enetSperre());
    if (enetNutzer <= 0) return;
    if (--enetNutzer == 0) enet_deinitialize();
}

// ---------------------------------------------------------------------------
// Status-Abfrage ohne Beitritt (M5d, Schritt 14.5)
// ---------------------------------------------------------------------------

struct ServerAbfrage::Gemeinsam {
    std::mutex sperre;
    ServerStatus status;
    std::atomic<bool> abbruch{false};
};

namespace {

// Läuft im eigenen Thread: verbinden, fragen, Antwort eintragen, trennen. Höchstens etwa 5 s
// (dazu kommt, falls nötig, das Nachschlagen der Adresse durch das Betriebssystem).
void frageServer(std::shared_ptr<ServerAbfrage::Gemeinsam> g, std::string adresse, std::uint16_t port) {
    using Uhr = std::chrono::steady_clock;
    ServerStatus s;
    s.lage = ServerStatus::Lage::Fragt;
    auto trageEin = [&]() {
        const std::lock_guard<std::mutex> halter(g->sperre);
        g->status = s;
    };
    auto scheitere = [&](const char* grund) {
        s.lage = ServerStatus::Lage::NichtErreichbar;
        s.fehler = grund;
        s.fertig = true;
        trageEin();
    };
    if (!netzInitialisiere()) {
        scheitere("Das Netzwerk konnte nicht gestartet werden.");
        return;
    }
    ENetHost* host = enet_host_create(nullptr, 1, NETZ_KANAL_ANZAHL, 0, 0);
    ENetAddress ziel{};
    ENetPeer* peer = nullptr;
    if (!host) {
        scheitere("Das Netzwerk konnte nicht gestartet werden.");
    } else if (enet_address_set_host(&ziel, adresse.c_str()) != 0) {
        scheitere("Die Adresse wurde nicht gefunden.");
    } else {
        ziel.port = port;
        peer = enet_host_connect(host, &ziel, NETZ_KANAL_ANZAHL, 0);
        if (!peer) scheitere("Die Verbindung konnte nicht gestartet werden.");
    }
    if (peer) {
        const Uhr::time_point start = Uhr::now();
        Uhr::time_point antwortBis = start;
        bool verbunden = false;
        while (!g->abbruch.load()) {
            ENetEvent ev{};
            const int n = enet_host_service(host, &ev, 25);
            const Uhr::time_point jetzt = Uhr::now();
            if (n > 0 && ev.type == ENET_EVENT_TYPE_CONNECT) {
                verbunden = true;
                s.lage = ServerStatus::Lage::Erreichbar;
                s.pingMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(jetzt - start).count());
                trageEin(); // Ping steht schon; die Angaben des Servers folgen
                const std::vector<std::uint8_t> frage = packeStatusAnfrage();
                if (ENetPacket* pkt = enet_packet_create(frage.data(), frage.size(), ENET_PACKET_FLAG_RELIABLE)) {
                    if (enet_peer_send(peer, NETZ_KANAL_ZUVERLAESSIG, pkt) != 0) enet_packet_destroy(pkt);
                }
                enet_host_flush(host);
                antwortBis = jetzt + std::chrono::milliseconds(1500);
            } else if (n > 0 && ev.type == ENET_EVENT_TYPE_RECEIVE) {
                PaketStatusAntwort a;
                const bool gelesen = ev.packet && entpackeStatusAntwort(ev.packet->data, ev.packet->dataLength, a);
                if (ev.packet) enet_packet_destroy(ev.packet);
                if (gelesen) {
                    s.angaben = true;
                    s.version = a.version;
                    s.spieler = a.spieler;
                    s.maxSpieler = a.maxSpieler;
                    s.imSpiel = a.imSpiel;
                    s.allesFrei = a.allesFrei;
                    s.welle = a.welle;
                    break;
                }
            } else if (n > 0 && ev.type == ENET_EVENT_TYPE_DISCONNECT) {
                peer = nullptr;
                if (!verbunden) {
                    s.lage = ServerStatus::Lage::NichtErreichbar;
                    s.fehler = "Der Server antwortet nicht.";
                }
                break;
            }
            if (!verbunden && jetzt - start > std::chrono::seconds(3)) {
                s.lage = ServerStatus::Lage::NichtErreichbar;
                s.fehler = "Der Server antwortet nicht.";
                break;
            }
            // Ein älterer Server kennt die Frage nicht und schweigt: Dann bleibt es bei „erreichbar“ mit Ping.
            if (verbunden && jetzt > antwortBis) break;
        }
        if (peer) enet_peer_disconnect_now(peer, 0);
        enet_host_flush(host);
        s.fertig = true;
        trageEin();
    }
    if (host) enet_host_destroy(host);
    netzBeende();
}

} // namespace

ServerAbfrage::ServerAbfrage() : gemeinsam_(std::make_shared<Gemeinsam>()) {}

ServerAbfrage::~ServerAbfrage() {
    // Der Thread hält seine eigene Kopie des Zeigers und beendet sich nach dem Abbruch selbst.
    gemeinsam_->abbruch.store(true);
}

void ServerAbfrage::starte(const std::string& adresse, std::uint16_t port) {
    gemeinsam_->abbruch.store(true); // eine laufende Abfrage fallen lassen
    gemeinsam_ = std::make_shared<Gemeinsam>();
    gemeinsam_->status.lage = ServerStatus::Lage::Fragt;
    adresse_ = adresse;
    port_ = port;
    std::thread(frageServer, gemeinsam_, adresse, port).detach();
}

ServerStatus ServerAbfrage::status() const {
    const std::lock_guard<std::mutex> halter(gemeinsam_->sperre);
    return gemeinsam_->status;
}

struct NetzClient::Innen {
    ENetHost* host = nullptr;
    ENetPeer* peer = nullptr;
};

NetzClient::NetzClient() : innen_(std::make_unique<Innen>()) {}

NetzClient::~NetzClient() {
    trenne();
}

bool NetzClient::verbinde(const std::string& adresse, std::uint16_t port, std::string* fehler) {
    trenne();
    if (!netzInitialisiere()) {
        if (fehler) *fehler = "ENet konnte nicht initialisiert werden.";
        return false;
    }
    innen_->host = enet_host_create(nullptr, 1, NETZ_KANAL_ANZAHL, 0, 0);
    if (!innen_->host) {
        netzBeende();
        if (fehler) *fehler = "Netzwerk-Client konnte nicht angelegt werden.";
        return false;
    }
    ENetAddress ziel{};
    if (enet_address_set_host(&ziel, adresse.c_str()) != 0) {
        enet_host_destroy(innen_->host);
        innen_->host = nullptr;
        netzBeende();
        if (fehler) *fehler = "Adresse nicht gefunden: " + adresse;
        return false;
    }
    ziel.port = port;
    innen_->peer = enet_host_connect(innen_->host, &ziel, NETZ_KANAL_ANZAHL, 0);
    if (!innen_->peer) {
        enet_host_destroy(innen_->host);
        innen_->host = nullptr;
        netzBeende();
        if (fehler) *fehler = "Verbindung konnte nicht gestartet werden.";
        return false;
    }
    // Schnelleres Erkennen abgebrochener Verbindungen (Timeout ca. 8 s).
    enet_peer_timeout(innen_->peer, 0, 4000, 8000);
    status_ = Status::Verbindet;
    return true;
}

void NetzClient::trenne() {
    if (innen_->peer) {
        enet_peer_disconnect_now(innen_->peer, 0);
        innen_->peer = nullptr;
    }
    if (innen_->host) {
        enet_host_flush(innen_->host);
        enet_host_destroy(innen_->host);
        innen_->host = nullptr;
        netzBeende();
    }
    status_ = Status::Getrennt;
}

int NetzClient::pingMs() const {
    if (!innen_->peer || status_ != Status::Verbunden) return 0;
    return static_cast<int>(innen_->peer->roundTripTime);
}

void NetzClient::aktualisiere(std::vector<Nachricht>& ausgabe) {
    aktualisiereMitWartezeit(ausgabe, 0);
}

void NetzClient::aktualisiereMitWartezeit(std::vector<Nachricht>& ausgabe, int warteMs) {
    ausgabe.clear();
    if (!innen_->host) return;
    ENetEvent ev{};
    int timeout = std::max(warteMs, 0);
    while (enet_host_service(innen_->host, &ev, static_cast<enet_uint32>(timeout)) > 0) {
        timeout = 0; // danach alle wartenden Ereignisse sofort abholen
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            status_ = Status::Verbunden;
            Nachricht n;
            n.art = Nachricht::Art::Verbunden;
            ausgabe.push_back(std::move(n));
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
            innen_->peer = nullptr;
            status_ = Status::Getrennt;
            Nachricht n;
            n.art = Nachricht::Art::Getrennt;
            ausgabe.push_back(std::move(n));
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            if (ev.packet && ev.packet->dataLength >= 1) {
                Nachricht n;
                n.art = Nachricht::Art::Paket;
                n.paketArt = static_cast<PaketArt>(ev.packet->data[0]);
                n.daten.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                ausgabe.push_back(std::move(n));
            }
            enet_packet_destroy(ev.packet);
        }
    }
}

bool NetzClient::sende(const std::vector<std::uint8_t>& daten, bool zuverlaessig) {
    if (!innen_->host || !innen_->peer || status_ != Status::Verbunden || daten.empty()) return false;
    ENetPacket* pkt = enet_packet_create(daten.data(), daten.size(),
                                         zuverlaessig ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (!pkt) return false;
    const int kanal = zuverlaessig ? NETZ_KANAL_ZUVERLAESSIG : NETZ_KANAL_SCHNELL;
    if (enet_peer_send(innen_->peer, static_cast<enet_uint8>(kanal), pkt) != 0) {
        enet_packet_destroy(pkt);
        return false;
    }
    enet_host_flush(innen_->host);
    return true;
}

struct NetzServer::Innen {
    ENetHost* host = nullptr;
    std::map<int, ENetPeer*> clients;
    int naechsteId = 1;
};

NetzServer::NetzServer() : innen_(std::make_unique<Innen>()) {}

NetzServer::~NetzServer() {
    stoppe();
}

bool NetzServer::starte(std::uint16_t port, std::string* fehler) {
    stoppe();
    if (!netzInitialisiere()) {
        if (fehler) *fehler = "ENet konnte nicht initialisiert werden.";
        return false;
    }
    ENetAddress adr{};
    adr.host = ENET_HOST_ANY;
    adr.port = port;
    innen_->host = enet_host_create(&adr, 160, NETZ_KANAL_ANZAHL, 0, 0);
    if (!innen_->host) {
        netzBeende();
        if (fehler) *fehler = "Server konnte Port " + std::to_string(port) + " nicht öffnen (schon belegt?).";
        return false;
    }
    if (port == 0) {
        ENetAddress echt{};
        if (enet_socket_get_address(innen_->host->socket, &echt) == 0 && echt.port > 0) {
            port_ = echt.port;
        } else {
            port_ = innen_->host->address.port;
        }
    } else {
        port_ = port;
    }
    return true;
}

void NetzServer::stoppe() {
    if (innen_->host) {
        for (auto& [id, peer] : innen_->clients) {
            (void)id;
            enet_peer_disconnect_now(peer, 0);
        }
        innen_->clients.clear();
        enet_host_flush(innen_->host);
        enet_host_destroy(innen_->host);
        innen_->host = nullptr;
        netzBeende();
    }
    port_ = 0;
}

bool NetzServer::laeuft() const {
    return innen_->host != nullptr;
}

void NetzServer::aktualisiere(std::vector<Nachricht>& ausgabe) {
    aktualisiereMitWartezeit(ausgabe, 0);
}

void NetzServer::aktualisiereMitWartezeit(std::vector<Nachricht>& ausgabe, int warteMs) {
    ausgabe.clear();
    if (!innen_->host) return;
    ENetEvent ev{};
    int timeout = std::max(warteMs, 0);
    while (enet_host_service(innen_->host, &ev, static_cast<enet_uint32>(timeout)) > 0) {
        timeout = 0; // danach alle wartenden Ereignisse sofort ohne Wartezeit abholen
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {
            const int id = innen_->naechsteId++;
            ev.peer->data = reinterpret_cast<void*>(static_cast<std::intptr_t>(id));
            enet_peer_timeout(ev.peer, 0, 4000, 10000);
            innen_->clients[id] = ev.peer;
            Nachricht n;
            n.art = Nachricht::Art::Verbunden;
            n.clientId = id;
            ausgabe.push_back(std::move(n));
        } else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {
            const int id = static_cast<int>(reinterpret_cast<std::intptr_t>(ev.peer->data));
            innen_->clients.erase(id);
            ev.peer->data = nullptr;
            Nachricht n;
            n.art = Nachricht::Art::Getrennt;
            n.clientId = id;
            ausgabe.push_back(std::move(n));
        } else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            const int id = static_cast<int>(reinterpret_cast<std::intptr_t>(ev.peer->data));
            if (ev.packet && ev.packet->dataLength >= 1) {
                Nachricht n;
                n.art = Nachricht::Art::Paket;
                n.clientId = id;
                n.paketArt = static_cast<PaketArt>(ev.packet->data[0]);
                n.daten.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                ausgabe.push_back(std::move(n));
            }
            enet_packet_destroy(ev.packet);
        }
    }
}

bool NetzServer::sendeAn(int clientId, const std::vector<std::uint8_t>& daten, bool zuverlaessig) {
    if (!innen_->host || daten.empty()) return false;
    const auto it = innen_->clients.find(clientId);
    if (it == innen_->clients.end()) return false;
    ENetPacket* pkt = enet_packet_create(daten.data(), daten.size(),
                                         zuverlaessig ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    if (!pkt) return false;
    const int kanal = zuverlaessig ? NETZ_KANAL_ZUVERLAESSIG : NETZ_KANAL_SCHNELL;
    if (enet_peer_send(it->second, static_cast<enet_uint8>(kanal), pkt) != 0) {
        enet_packet_destroy(pkt);
        return false;
    }
    return true;
}

void NetzServer::flushe() {
    if (innen_->host) enet_host_flush(innen_->host);
}

void NetzServer::trenneClient(int clientId) {
    const auto it = innen_->clients.find(clientId);
    if (it == innen_->clients.end()) return;
    enet_peer_disconnect_later(it->second, 0);
}

int NetzServer::pingMs(int clientId) const {
    const auto it = innen_->clients.find(clientId);
    if (it == innen_->clients.end()) return 0;
    return static_cast<int>(it->second->roundTripTime);
}

} // namespace milly
