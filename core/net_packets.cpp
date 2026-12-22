// Binary packet serialization (Protocol v27, bit-identical on Windows & Linux, snapshots < 1,350 B MTU).
#include "core/net.h"

#include "core/net_bytes.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace milly {

namespace {

using net_bytes::packAngle16;
using net_bytes::packNorm4;
using net_bytes::packNorm8;
using net_bytes::packPhase8;
using net_bytes::packTenths16;
using net_bytes::packTenths8;
using net_bytes::unpackAngle16;
using net_bytes::unpackNorm4;
using net_bytes::unpackNorm8;
using net_bytes::unpackPhase8;
using net_bytes::unpackTenths16;
using net_bytes::unpackTenths8;

// Writer/Reader from core/net_bytes.h, here with PacketKind as first byte (Skeleton 29.11.2026).
struct Writer : net_bytes::Writer {
    explicit Writer(PacketKind type) : net_bytes::Writer(static_cast<std::uint8_t>(type)) {}
};

struct Reader : net_bytes::Reader {
    Reader(const std::uint8_t* data, std::size_t size, PacketKind expected)
        : net_bytes::Reader(data, size, static_cast<std::uint8_t>(expected)) {}
};

void writeWeaponShort(Writer& w, const WeaponState& ws) {
    w.u8(static_cast<std::uint8_t>(ws.weaponClass));
    w.i16(static_cast<std::int16_t>(ws.ammo));
    w.i16(static_cast<std::int16_t>(ws.magazine));
    w.i16(static_cast<std::int16_t>(ws.reserve));
    w.i16(static_cast<std::int16_t>(ws.reserveMax));
    // v24: bit 0 = reloading, bit 1 = akimbo, bits 2..3 = akimboReloadMask (0 extra bytes when !ws.akimbo).
    const std::uint8_t flags = static_cast<std::uint8_t>(
        (ws.reloading ? 1u : 0u) | (ws.akimbo ? 2u : 0u) |
        (ws.akimbo ? static_cast<std::uint8_t>((ws.akimboReloadMask & 0x03u) << 2) : 0u));
    w.u8(flags);
    w.f(ws.reloadRatio);
    w.u8(static_cast<std::uint8_t>(ws.fireMode));
    w.u8(static_cast<std::uint8_t>(ws.underbarrelKind));
    w.b(ws.underbarrelActive);
    w.i16(static_cast<std::int16_t>(ws.underbarrelAmmo));
    w.i16(static_cast<std::int16_t>(ws.underbarrelMag));
    w.i16(static_cast<std::int16_t>(ws.underbarrelReserve));
    w.i16(static_cast<std::int16_t>(ws.underbarrelReserveMax));
    if (ws.akimbo) {
        w.i16(static_cast<std::int16_t>(ws.ammoLeft));
        w.u8(packNorm8(ws.muzzleFlashLeft));
        w.uvar(static_cast<std::uint32_t>(std::max(ws.shotNumberLeft, 0)));
    }
}

bool readWeaponShort(Reader& r, WeaponState& ws) {
    std::uint8_t wc = 0, flags = 0, fm = 0, ut = 0;
    std::int16_t ammo = 0, mag = 0, res = 0, resMax = 0, uAmmo = 0, uMag = 0, uRes = 0, uResMax = 0;
    if (!r.u8(wc) || !r.i16(ammo) || !r.i16(mag) || !r.i16(res) || !r.i16(resMax) || !r.u8(flags) ||
        !r.f(ws.reloadRatio) || !r.u8(fm) || !r.u8(ut) || !r.b(ws.underbarrelActive) || !r.i16(uAmmo) || !r.i16(uMag) ||
        !r.i16(uRes) || !r.i16(uResMax)) {
        return false;
    }
    ws.weaponClass = wc;
    ws.ammo = ammo;
    ws.magazine = mag;
    ws.reserve = res;
    ws.reserveMax = resMax;
    ws.reloading = (flags & 1u) != 0u;
    ws.akimbo = (flags & 2u) != 0u;
    ws.akimboReloadMask = ws.akimbo ? static_cast<std::uint8_t>((flags >> 2) & 0x03u) : 0u;
    ws.fireMode = fm;
    ws.underbarrelKind = ut;
    ws.underbarrelAmmo = uAmmo;
    ws.underbarrelMag = uMag;
    ws.underbarrelReserve = uRes;
    ws.underbarrelReserveMax = uResMax;
    if (ws.akimbo) {
        std::int16_t ammoL = 0;
        std::uint8_t flashL = 0;
        std::uint32_t shotL = 0;
        if (!r.i16(ammoL) || !r.u8(flashL) || !r.uvar(shotL)) return false;
        ws.ammoLeft = ammoL;
        ws.muzzleFlashLeft = unpackNorm8(flashL);
        ws.shotNumberLeft = static_cast<int>(std::min<std::uint32_t>(shotL, 2000000000u));
    } else {
        ws.ammoLeft = 0;
        ws.muzzleFlashLeft = 0.0f;
        ws.shotNumberLeft = 0;
    }
    return true;
}

void writePlayerCompact(Writer& w, const PlayerState& p) {
    w.vec3(p.pos);
    w.vec3(p.vel);
    w.vec3(p.moving);
    w.f(p.eyeHeight);
    w.f(p.yaw);
    w.f(p.pitch);
    w.i16(packAngle16(p.recoilYaw));
    w.i16(packAngle16(p.recoilPitch));
    w.u8(packNorm8(p.crouchRatio));
    w.u8(packNorm8(p.sprintRatio));
    w.u8(packNorm8(p.adsRatio));
    const std::uint8_t flags = (p.onGround ? 1 : 0) | (p.sliding ? 2 : 0) | (p.mantling ? 4 : 0) | (p.dead ? 8 : 0) |
                               (p.downed ? 16 : 0) | (p.bledOut ? 32 : 0) | (p.canRevive ? 64 : 0) |
                               (p.knifeEquipped ? 128 : 0);
    w.u8(flags);
    w.u16(packTenths16(p.health));
    w.u16(packTenths16(p.healthMax));
    w.u16(packTenths16(p.armor));
    w.u16(packTenths16(p.armorMax));
    w.i16(static_cast<std::int16_t>(p.sparePlates));
    w.u8(packNorm8(p.plateRatio));
    w.i16(static_cast<std::int16_t>(p.fragGrenades));
    w.i16(static_cast<std::int16_t>(p.tacticalGrenades));
    w.u8(static_cast<std::uint8_t>(p.tacticalKind));
    w.u8(static_cast<std::uint8_t>(p.grenadeInHand));
    w.f(p.grenadeCook);
    w.u8(packNorm8(p.throwRatio));
    const std::uint8_t knife8 = packNorm8(p.knifeRatio);
    w.u8(knife8);
    if (knife8 > 0) w.u8(static_cast<std::uint8_t>(p.knifeStabKind & 0x03u));
    w.u8(packNorm8(p.swapRatio));
    w.u16(packTenths16(p.bleedoutRemaining));
    w.u8(packNorm8(p.reviveProgress));
    w.u8(packNorm8(p.revivingRatio));
    w.i8(static_cast<std::int8_t>(p.revivingTarget));
    w.u8(packTenths8(p.reviveShieldRemaining));
    const bool stimAnim = p.stimRatio > 0.01f;
    const std::uint8_t flags2 =
        (p.lethalKind & 0x0Fu) | (p.hasC4Active ? 16u : 0u) | // bits 0..3: lethalKind (0..15); fieldKind is in flags3
        (p.canInteract ? 32u : 0u) | (p.hasRentalWeapon ? 64u : 0u) | (stimAnim ? 128u : 0u);
    w.u8(flags2);
    w.u8(static_cast<std::uint8_t>((p.interactKind & 0x07u) | ((p.buffMask & 0x07u) << 3) |
                                   (p.mortarAiming ? 64u : 0u) | (p.mortarRoofBlocked ? 128u : 0u)));
    w.u8(packNorm8(p.fieldCharge));
    w.u8(packTenths8(p.stimRemaining));
    w.uvar(static_cast<std::uint32_t>(std::max(p.killstreak, 0))); // v14: varint (was u8, capped at 255)
    const bool hasStunned = p.stunRemaining > 0.01f;
    const bool hasEmp = p.empRemaining > 0.01f;
    const bool hasVexBuff = p.vexBuffWaves > 0 && p.vexBuffKind != VexBuffKind::None;
    const std::uint8_t ksMask =
        static_cast<std::uint8_t>((p.streakReadyMask & 0x07u) | (hasStunned ? 8u : 0u) | (hasEmp ? 16u : 0u) |
                                  (p.sentryLockActive ? 32u : 0u) | (hasVexBuff ? 64u : 0u));
    w.u8(ksMask);
    w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(p.buffDamageRemaining, 0.0f, 127.5f) * 2.0f), 0l, 255l)));
    w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(p.buffSpeedRemaining, 0.0f, 127.5f) * 2.0f), 0l, 255l)));
    w.u8(packTenths8(p.overdriveRemaining));
    if (stimAnim) w.u8(packNorm8(p.stimRatio));
    if (p.hasRentalWeapon) {
        w.u8(p.rentalWeaponSlot);
        w.u32(p.rentalWeaponSeed);
    }
    if (hasStunned) {
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(p.stunRemaining, 0.0f, 5.1f) * 50.0f), 0l, 255l)));
    }
    if (hasEmp) {
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(p.empRemaining, 0.0f, 12.75f) * 20.0f), 0l, 255l)));
    }
    if (hasVexBuff) {
        w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.vexBuffKind) & 0x0Fu) |
                                       ((std::min<int>(p.vexBuffWaves, 15) & 0x0Fu) << 4)));
    }
    // v14 (Skeleton 29.11.2026): fieldKind (3 bits) + one block per feature group, only if active.
    // v27: bit 7 (128u) flags conditional FortressPlayerState (0 extra bytes in PvP / Range / default).
    const bool hasField = hasFieldExtraPlayer(p.fieldExtra);
    const bool hasAir = hasKsAirstrikePlayer(p.ksAirstrike);
    const bool hasTur = hasKsTurretPlayer(p.ksTurret);
    const bool hasJugg = hasKsJuggernautPlayer(p.ksJuggernaut);
    const bool hasFortress = hasFortressPlayer(p.fortress);
    w.u8(static_cast<std::uint8_t>((p.fieldKind & 0x07u) | (hasField ? 8u : 0u) | (hasAir ? 16u : 0u) |
                                   (hasTur ? 32u : 0u) | (hasJugg ? 64u : 0u) | (hasFortress ? 128u : 0u)));
    if (hasField) writeFieldExtraPlayer(w, p.fieldExtra);
    if (hasAir) writeKsAirstrikePlayer(w, p.ksAirstrike);
    if (hasTur) writeKsTurretPlayer(w, p.ksTurret);
    if (hasJugg) writeKsJuggernautPlayer(w, p.ksJuggernaut);
    if (hasFortress) {
        w.uvar(static_cast<std::uint32_t>(std::max(p.fortress.cash, 0)));
        const std::uint8_t ocBits = static_cast<std::uint8_t>(
            (p.fortress.overclock[0] & 0x03u) | ((p.fortress.overclock[1] & 0x03u) << 2) |
            ((p.fortress.overclock[2] & 0x03u) << 4) | (p.fortress.loadoutDropPending ? 64u : 0u) |
            (p.fortress.breakReady ? 128u : 0u));
        w.u8(ocBits);
        w.u8(p.fortress.k9PackLevel);
    }
}

bool readPlayerCompact(Reader& r, PlayerState& p) {
    std::int16_t recY16 = 0, recP16 = 0;
    std::uint8_t crouch8 = 0, sprint8 = 0, aim8 = 0, flags = 0, pl8 = 0, tType = 0, gHand = 0;
    std::uint8_t throw8 = 0, knife8 = 0, knifeStab = 0, switch8 = 0, revProg8 = 0, revFrac8 = 0, prot10 = 0;
    std::uint16_t hp10 = 0, hpMax10 = 0, ar10 = 0, arMax10 = 0, bleed10 = 0;
    std::int16_t spare = 0, frag = 0, tact = 0;
    std::int8_t revTarget = -1;
    std::uint8_t flags2 = 0, interBuff = 0, field8 = 0, stim10 = 0, ksMask = 0, bDmg = 0, bSpd = 0, od10 = 0;
    std::uint32_t ks = 0;
    if (!r.vec3(p.pos) || !r.vec3(p.vel) || !r.vec3(p.moving) || !r.f(p.eyeHeight) || !r.f(p.yaw) || !r.f(p.pitch) ||
        !r.i16(recY16) || !r.i16(recP16) || !r.u8(crouch8) || !r.u8(sprint8) || !r.u8(aim8) || !r.u8(flags) ||
        !r.u16(hp10) || !r.u16(hpMax10) || !r.u16(ar10) || !r.u16(arMax10) || !r.i16(spare) || !r.u8(pl8) ||
        !r.i16(frag) || !r.i16(tact) || !r.u8(tType) || !r.u8(gHand) || !r.f(p.grenadeCook) || !r.u8(throw8) ||
        !r.u8(knife8)) {
        return false;
    }
    if (knife8 > 0 && !r.u8(knifeStab)) return false;
    if (!r.u8(switch8) || !r.u16(bleed10) || !r.u8(revProg8) || !r.u8(revFrac8) || !r.i8(revTarget) || !r.u8(prot10) ||
        !r.u8(flags2) || !r.u8(interBuff) || !r.u8(field8) || !r.u8(stim10) || !r.uvar(ks) || !r.u8(ksMask) ||
        !r.u8(bDmg) || !r.u8(bSpd) || !r.u8(od10)) {
        return false;
    }
    p.stimRatio = 0.0f;
    if ((flags2 & 128u) != 0) {
        std::uint8_t sa8 = 0;
        if (!r.u8(sa8)) return false;
        p.stimRatio = unpackNorm8(sa8);
    }
    p.hasRentalWeapon = (flags2 & 64u) != 0;
    p.rentalWeaponSlot = 255;
    p.rentalWeaponSeed = 0;
    if (p.hasRentalWeapon) {
        if (!r.u8(p.rentalWeaponSlot) || !r.u32(p.rentalWeaponSeed)) return false;
    }
    p.stunRemaining = 0.0f;
    p.empRemaining = 0.0f;
    p.vexBuffKind = VexBuffKind::None;
    p.vexBuffWaves = 0;
    if ((ksMask & 8u) != 0u) {
        std::uint8_t b50 = 0;
        if (!r.u8(b50)) return false;
        p.stunRemaining = static_cast<float>(b50) * 0.02f;
    }
    if ((ksMask & 16u) != 0u) {
        std::uint8_t e20 = 0;
        if (!r.u8(e20)) return false;
        p.empRemaining = static_cast<float>(e20) * 0.05f;
    }
    if ((ksMask & 64u) != 0u) {
        std::uint8_t vb = 0;
        if (!r.u8(vb)) return false;
        p.vexBuffKind = static_cast<VexBuffKind>(vb & 0x0Fu);
        p.vexBuffWaves = static_cast<std::uint8_t>((vb >> 4) & 0x0Fu);
    }
    // v14 (Skeleton 29.11.2026): fieldKind + feature group blocks.
    std::uint8_t flags3 = 0;
    if (!r.u8(flags3)) return false;
    p.fieldKind = flags3 & 0x07u;
    p.fieldExtra = FieldExtraPlayer{};
    p.ksAirstrike = KsAirstrikePlayer{};
    p.ksTurret = KsTurretPlayer{};
    p.ksJuggernaut = KsJuggernautPlayer{};
    p.fortress = FortressPlayerState{};
    if ((flags3 & 8u) != 0u && !readFieldExtraPlayer(r, p.fieldExtra)) return false;
    if ((flags3 & 16u) != 0u && !readKsAirstrikePlayer(r, p.ksAirstrike)) return false;
    if ((flags3 & 32u) != 0u && !readKsTurretPlayer(r, p.ksTurret)) return false;
    if ((flags3 & 64u) != 0u && !readKsJuggernautPlayer(r, p.ksJuggernaut)) return false;
    if ((flags3 & 128u) != 0u) {
        std::uint32_t cash = 0;
        std::uint8_t ocBits = 0, k9Lv = 0;
        if (!r.uvar(cash) || !r.u8(ocBits) || !r.u8(k9Lv)) return false;
        p.fortress.cash = static_cast<int>(std::min<std::uint32_t>(cash, 2000000000u));
        p.fortress.overclock[0] = static_cast<std::uint8_t>(ocBits & 0x03u);
        p.fortress.overclock[1] = static_cast<std::uint8_t>((ocBits >> 2) & 0x03u);
        p.fortress.overclock[2] = static_cast<std::uint8_t>((ocBits >> 4) & 0x03u);
        p.fortress.loadoutDropPending = (ocBits & 64u) != 0u;
        p.fortress.breakReady = (ocBits & 128u) != 0u;
        p.fortress.k9PackLevel = static_cast<std::uint8_t>(std::min<int>(k9Lv, FORTRESS_K9_PACK_MAX));
    }
    p.recoilYaw = unpackAngle16(recY16);
    p.recoilPitch = unpackAngle16(recP16);
    p.crouchRatio = unpackNorm8(crouch8);
    p.sprintRatio = unpackNorm8(sprint8);
    p.adsRatio = unpackNorm8(aim8);
    p.health = unpackTenths16(hp10);
    p.healthMax = unpackTenths16(hpMax10);
    p.armor = unpackTenths16(ar10);
    p.armorMax = unpackTenths16(arMax10);
    p.plateRatio = unpackNorm8(pl8);
    p.throwRatio = unpackNorm8(throw8);
    p.knifeRatio = unpackNorm8(knife8);
    p.knifeStabKind = knife8 > 0 ? static_cast<std::uint8_t>(knifeStab & 0x03u) : 0u;
    p.swapRatio = unpackNorm8(switch8);
    p.bleedoutRemaining = unpackTenths16(bleed10);
    p.reviveProgress = unpackNorm8(revProg8);
    p.revivingRatio = unpackNorm8(revFrac8);
    p.reviveShieldRemaining = unpackTenths8(prot10);
    p.onGround = (flags & 1) != 0;
    p.sliding = (flags & 2) != 0;
    p.mantling = (flags & 4) != 0;
    p.dead = (flags & 8) != 0;
    p.downed = (flags & 16) != 0;
    p.bledOut = (flags & 32) != 0;
    p.canRevive = (flags & 64) != 0;
    p.knifeEquipped = (flags & 128) != 0;
    p.sparePlates = spare;
    p.fragGrenades = frag;
    p.tacticalGrenades = tact;
    p.tacticalKind = tType;
    p.grenadeInHand = gHand;
    p.revivingTarget = revTarget;
    p.lethalKind = flags2 & 0x0Fu;
    p.hasC4Active = (flags2 & 16u) != 0;
    p.canInteract = (flags2 & 32u) != 0;
    p.interactKind = interBuff & 0x07u;
    p.buffMask = (interBuff >> 3) & 0x07u;
    p.mortarAiming = (interBuff & 64u) != 0u;
    p.mortarRoofBlocked = (interBuff & 128u) != 0u;
    p.fieldCharge = unpackNorm8(field8);
    p.stimRemaining = unpackTenths8(stim10);
    p.killstreak = static_cast<int>(std::min<std::uint32_t>(ks, 1000000u));
    p.streakReadyMask = ksMask & 0x07u;
    p.sentryLockActive = (ksMask & 32u) != 0u;
    p.buffDamageRemaining = static_cast<float>(bDmg) * 0.5f;
    p.buffSpeedRemaining = static_cast<float>(bSpd) * 0.5f;
    p.overdriveRemaining = unpackTenths8(od10);
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Serialization
// ---------------------------------------------------------------------------

namespace {

// v15: the 7 bytes of appearance (level, skin, head, face, back, avatar, banner).
void writeAppearance(Writer& w, const NetAppearance& a) {
    w.u8(a.level);
    w.u8(a.skin);
    w.u8(a.head);
    w.u8(a.face);
    w.u8(a.back);
    w.u8(a.picture);
    w.u8(a.banner);
}

bool readAppearance(Reader& r, NetAppearance& a) {
    return r.u8(a.level) && r.u8(a.skin) && r.u8(a.head) && r.u8(a.face) && r.u8(a.back) && r.u8(a.picture) &&
           r.u8(a.banner);
}

} // namespace

std::vector<std::uint8_t> packHello(const PacketHello& p) {
    Writer w(PacketKind::Hello);
    w.u32(p.version);
    w.text(p.name, 32);
    w.text(p.loadoutText, 1024);
    w.text(p.ticket, 128);
    if (p.hasAppearance || p.wantPvp1v1 || p.wantFortress) {
        writeAppearance(w, p.appearance); // v15 (+7 B)
        if (p.wantPvp1v1 || p.wantFortress) {
            w.b(p.hasAppearance); // v17
            w.b(p.wantPvp1v1);
            if (p.wantFortress) w.b(p.wantFortress); // v27
        }
    }
    return w.buf;
}

bool unpackHello(const std::uint8_t* data, std::size_t size, PacketHello& p) {
    Reader r(data, size, PacketKind::Hello);
    p.ticket.clear();
    p.hasAppearance = false;
    p.appearance = NetAppearance{};
    p.wantPvp1v1 = false;
    p.wantFortress = false;
    if (!r.u32(p.version) || !r.text(p.name, 32) || !r.text(p.loadoutText, 1024)) return false;
    if (r.pos < r.end && !r.text(p.ticket, 128)) return false;
    if (r.pos < r.end) {
        if (!readAppearance(r, p.appearance)) return false;
        p.hasAppearance = true;
    }
    if (r.pos < r.end) {
        if (!r.b(p.hasAppearance) || !r.b(p.wantPvp1v1)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.wantFortress)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packAppearanceUpdate(const NetAppearance& appearance) {
    Writer w(PacketKind::AppearanceUpdate);
    writeAppearance(w, appearance);
    return w.buf;
}

bool unpackAppearanceUpdate(const std::uint8_t* data, std::size_t size, NetAppearance& appearance) {
    Reader r(data, size, PacketKind::AppearanceUpdate);
    return readAppearance(r, appearance);
}

std::vector<std::uint8_t> packLoadoutUpdate(const std::string& loadoutText) {
    Writer w(PacketKind::LoadoutUpdate);
    w.text(loadoutText, 1024);
    return w.buf;
}

bool unpackLoadoutUpdate(const std::uint8_t* data, std::size_t size, std::string& loadoutText) {
    Reader r(data, size, PacketKind::LoadoutUpdate);
    return r.text(loadoutText, 1024);
}

std::vector<std::uint8_t> packLobbyAction(const PacketLobbyAction& p) {
    Writer w(PacketKind::LobbyAction);
    w.b(p.ready);
    w.b(p.start);
    w.b(p.backToLobby);
    w.b(p.setPaused);
    w.b(p.paused);
    w.b(p.endRound);
    w.b(p.setHardcore);
    w.b(p.hardcore);
    w.b(p.setMirrorRandom);
    w.b(p.mirrorRandom);
    w.b(p.rematchVote);
    w.b(p.setFortress);
    w.b(p.fortress);
    return w.buf;
}

bool unpackLobbyAction(const std::uint8_t* data, std::size_t size, PacketLobbyAction& p) {
    Reader r(data, size, PacketKind::LobbyAction);
    p.setPaused = false;
    p.paused = false;
    p.endRound = false;
    p.setHardcore = false;
    p.hardcore = false;
    p.setMirrorRandom = false;
    p.mirrorRandom = false;
    p.rematchVote = false;
    p.setFortress = false;
    p.fortress = false;
    if (!r.b(p.ready) || !r.b(p.start) || !r.b(p.backToLobby)) return false;
    if (r.pos < r.end) {
        if (!r.b(p.setPaused) || !r.b(p.paused) || !r.b(p.endRound)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.setHardcore) || !r.b(p.hardcore)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.setMirrorRandom) || !r.b(p.mirrorRandom) || !r.b(p.rematchVote)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.setFortress) || !r.b(p.fortress)) return false;
    }
    return true;
}

namespace {

std::int16_t packNapalmCoord16(float meters) {
    const float clamped = std::isfinite(meters) ? std::clamp(meters, -2000.0f, 2000.0f) : 0.0f;
    return static_cast<std::int16_t>(std::clamp(std::lround(clamped * 16.0f), -32000l, 32000l));
}

float unpackNapalmCoord16(std::int16_t v) {
    return static_cast<float>(v) * (1.0f / 16.0f);
}

} // namespace

std::vector<std::uint8_t> packClientInput(const PacketClientInput& p) {
    Writer w(PacketKind::ClientInput);
    const std::uint8_t nHist = static_cast<std::uint8_t>(std::min<std::size_t>(p.history.size(), 3));
    std::uint8_t header = nHist & 0x03u;
    if (p.input.hasNapalmOrder) header |= 0x04u;
    std::uint8_t fortressMask = p.input.hasFortressCmd ? 0x01u : 0x00u;
    for (std::size_t i = 0; i < nHist; ++i) {
        if (p.history[i].input.hasNapalmOrder) header |= static_cast<std::uint8_t>(0x08u << i);
        if (p.history[i].input.hasFortressCmd) fortressMask |= static_cast<std::uint8_t>(0x02u << i);
    }
    if (fortressMask != 0u) header |= 0x40u; // v27: conditional Fortress command block
    w.u8(header);
    w.u32(p.seq);
    w.u32(p.targetTick);
    w.u8(p.targetTickFrac);
    w.u32(p.input.buttons);
    w.f(p.input.yaw);
    w.f(p.input.pitch);
    if (p.input.hasNapalmOrder) {
        w.i16(packNapalmCoord16(p.input.napalmX));
        w.i16(packNapalmCoord16(p.input.napalmZ));
        w.i16(packAngle16(p.input.napalmDir));
    }
    for (std::size_t i = 0; i < nHist; ++i) {
        const ClientInputEntry& e = p.history[i];
        w.u32(e.seq);
        w.u32(e.targetTick);
        w.u8(e.targetTickFrac);
        w.u32(e.input.buttons);
        w.f(e.input.yaw);
        w.f(e.input.pitch);
        if (e.input.hasNapalmOrder) {
            w.i16(packNapalmCoord16(e.input.napalmX));
            w.i16(packNapalmCoord16(e.input.napalmZ));
            w.i16(packAngle16(e.input.napalmDir));
        }
    }
    if (fortressMask != 0u) {
        w.u8(fortressMask);
        if (p.input.hasFortressCmd) {
            w.u8(p.input.fortressCmd);
            w.u8(p.input.fortressArg0);
            w.u8(p.input.fortressArg1);
        }
        for (std::size_t i = 0; i < nHist; ++i) {
            if (p.history[i].input.hasFortressCmd) {
                w.u8(p.history[i].input.fortressCmd);
                w.u8(p.history[i].input.fortressArg0);
                w.u8(p.history[i].input.fortressArg1);
            }
        }
    }
    if (p.spectatorSlot >= 0) w.i8(p.spectatorSlot);
    return w.buf;
}

bool unpackClientInput(const std::uint8_t* data, std::size_t size, PacketClientInput& p) {
    Reader r(data, size, PacketKind::ClientInput);
    p.spectatorSlot = -1;
    p.input = Input{};
    std::uint8_t header = 0;
    if (!r.u8(header)) return false;
    const std::uint8_t nHist = header & 0x03u;
    if (nHist > 3 || (header & 0x80u) != 0u) return false;
    if (!r.u32(p.seq) || !r.u32(p.targetTick) || !r.u8(p.targetTickFrac) || !r.u32(p.input.buttons) ||
        !r.f(p.input.yaw) || !r.f(p.input.pitch) ||
        !std::isfinite(p.input.yaw) || !std::isfinite(p.input.pitch)) {
        return false;
    }
    if ((header & 0x04u) != 0u) {
        std::int16_t nx = 0, nz = 0, nd = 0;
        if (!r.i16(nx) || !r.i16(nz) || !r.i16(nd)) return false;
        p.input.hasNapalmOrder = true;
        p.input.napalmX = unpackNapalmCoord16(nx);
        p.input.napalmZ = unpackNapalmCoord16(nz);
        p.input.napalmDir = unpackAngle16(nd);
    }
    p.history.resize(nHist);
    for (std::size_t i = 0; i < nHist; ++i) {
        ClientInputEntry& e = p.history[i];
        e.input = Input{};
        if (!r.u32(e.seq) || !r.u32(e.targetTick) || !r.u8(e.targetTickFrac) || !r.u32(e.input.buttons) ||
            !r.f(e.input.yaw) || !r.f(e.input.pitch) ||
            !std::isfinite(e.input.yaw) || !std::isfinite(e.input.pitch)) {
            return false;
        }
        if ((header & static_cast<std::uint8_t>(0x08u << i)) != 0u) {
            std::int16_t nx = 0, nz = 0, nd = 0;
            if (!r.i16(nx) || !r.i16(nz) || !r.i16(nd)) return false;
            e.input.hasNapalmOrder = true;
            e.input.napalmX = unpackNapalmCoord16(nx);
            e.input.napalmZ = unpackNapalmCoord16(nz);
            e.input.napalmDir = unpackAngle16(nd);
        }
    }
    if ((header & 0x40u) != 0u) {
        std::uint8_t fortressMask = 0;
        if (!r.u8(fortressMask) || (fortressMask & 0xF0u) != 0u) return false;
        if ((fortressMask & 0x01u) != 0u) {
            p.input.hasFortressCmd = true;
            if (!r.u8(p.input.fortressCmd) || !r.u8(p.input.fortressArg0) || !r.u8(p.input.fortressArg1)) {
                return false;
            }
        }
        for (std::size_t i = 0; i < nHist; ++i) {
            if ((fortressMask & static_cast<std::uint8_t>(0x02u << i)) != 0u) {
                Input& hi = p.history[i].input;
                hi.hasFortressCmd = true;
                if (!r.u8(hi.fortressCmd) || !r.u8(hi.fortressArg0) || !r.u8(hi.fortressArg1)) {
                    return false;
                }
            }
        }
    }
    if (r.pos < r.end && !r.i8(p.spectatorSlot)) return false;
    return true;
}

std::vector<std::uint8_t> packWelcome(const PacketWelcome& p) {
    Writer w(PacketKind::Welcome);
    w.b(p.accepted);
    w.i8(p.ownSlot);
    w.b(p.openMode);
    w.text(p.reason, 256);
    w.b(p.isSolo);
    w.b(p.withAccount);
    w.b(p.roomPrivate);
    w.text(p.roomCode, 16);
    w.b(p.isPvp1v1);
    w.b(p.mirrorRandom);
    w.b(p.fortress);
    return w.buf;
}

bool unpackWelcome(const std::uint8_t* data, std::size_t size, PacketWelcome& p) {
    Reader r(data, size, PacketKind::Welcome);
    p.isSolo = false;
    p.withAccount = false;
    p.roomPrivate = false;
    p.roomCode.clear();
    p.isPvp1v1 = false;
    p.mirrorRandom = false;
    p.fortress = false;
    if (!r.b(p.accepted) || !r.i8(p.ownSlot) || !r.b(p.openMode) || !r.text(p.reason, 256)) return false;
    if (r.pos < r.end) {
        if (!r.b(p.isSolo) || !r.b(p.withAccount) || !r.b(p.roomPrivate) || !r.text(p.roomCode, 16)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.isPvp1v1) || !r.b(p.mirrorRandom)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.fortress)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packLobbyState(const PacketLobbyState& p) {
    Writer w(PacketKind::LobbyState);
    w.b(p.inGame);
    w.b(p.openMode);
    for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
        const LobbyPlayerInfo& s = p.players[static_cast<std::size_t>(i)];
        w.b(s.occupied);
        if (!s.occupied) continue;
        w.text(s.name, 32);
        w.u8(s.primaryWeapon);
        w.b(s.ready);
        w.u16(s.pingMs);
        w.text(s.loadoutText, 512);
        writeAppearance(w, s.appearance); // v15 (in place of previously reserved byte)
    }
    w.b(p.roomPrivate);
    w.text(p.roomCode, 16);
    w.b(p.hardcore);
    w.b(p.isPvp1v1);
    w.b(p.mirrorRandom);
    w.u8(p.rematchVotesMask);
    w.b(p.fortress);
    return w.buf;
}

bool unpackLobbyState(const std::uint8_t* data, std::size_t size, PacketLobbyState& p) {
    Reader r(data, size, PacketKind::LobbyState);
    p.roomPrivate = false;
    p.roomCode.clear();
    p.hardcore = false;
    p.isPvp1v1 = false;
    p.mirrorRandom = false;
    p.rematchVotesMask = 0;
    p.fortress = false;
    if (!r.b(p.inGame) || !r.b(p.openMode)) return false;
    for (int i = 0; i < MAX_COOP_PLAYERS; ++i) {
        LobbyPlayerInfo& s = p.players[static_cast<std::size_t>(i)];
        s = LobbyPlayerInfo{};
        if (!r.b(s.occupied)) return false;
        if (!s.occupied) continue;
        if (!r.text(s.name, 32) || !r.u8(s.primaryWeapon) || !r.b(s.ready) || !r.u16(s.pingMs) ||
            !r.text(s.loadoutText, 512) || !readAppearance(r, s.appearance)) {
            return false;
        }
    }
    if (r.pos < r.end) {
        if (!r.b(p.roomPrivate) || !r.text(p.roomCode, 16)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.hardcore)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.isPvp1v1) || !r.b(p.mirrorRandom) || !r.u8(p.rematchVotesMask)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.fortress)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packStatusRequest() {
    Writer w(PacketKind::StatusRequest);
    return w.buf;
}

bool unpackStatusRequest(const std::uint8_t* data, std::size_t size) {
    Reader r(data, size, PacketKind::StatusRequest);
    return r.ok;
}

std::vector<std::uint8_t> packStatusResponse(const PacketStatusResponse& p) {
    Writer w(PacketKind::StatusResponse);
    w.u32(p.version);
    w.u8(p.players);
    w.u8(p.maxPlayers);
    w.b(p.inGame);
    w.b(p.openMode);
    w.u16(p.wave);
    w.b(p.accountRequired);
    w.u8(p.activeRooms);
    return w.buf;
}

bool unpackStatusResponse(const std::uint8_t* data, std::size_t size, PacketStatusResponse& p) {
    Reader r(data, size, PacketKind::StatusResponse);
    p.accountRequired = false;
    p.activeRooms = 0;
    if (!r.u32(p.version) || !r.u8(p.players) || !r.u8(p.maxPlayers) || !r.b(p.inGame) || !r.b(p.openMode) || !r.u16(p.wave)) {
        return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.accountRequired) || !r.u8(p.activeRooms)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packRoundStart(const PacketRoundStart& p) {
    Writer w(PacketKind::RoundStart);
    w.u64(p.seed);
    w.b(p.openMode);
    w.i8(p.ownSlot);
    w.b(p.isSolo);
    w.b(p.hardcore);
    w.b(p.isPvp1v1);
    w.b(p.mirrorRandom);
    w.b(p.fortress);
    return w.buf;
}

bool unpackRoundStart(const std::uint8_t* data, std::size_t size, PacketRoundStart& p) {
    Reader r(data, size, PacketKind::RoundStart);
    p.isSolo = false;
    p.hardcore = false;
    p.isPvp1v1 = false;
    p.mirrorRandom = false;
    p.fortress = false;
    if (!r.u64(p.seed) || !r.b(p.openMode) || !r.i8(p.ownSlot)) return false;
    if (r.pos < r.end && !r.b(p.isSolo)) return false;
    if (r.pos < r.end && !r.b(p.hardcore)) return false;
    if (r.pos < r.end) {
        if (!r.b(p.isPvp1v1) || !r.b(p.mirrorRandom)) return false;
    }
    if (r.pos < r.end) {
        if (!r.b(p.fortress)) return false;
    }
    return true;
}

std::vector<std::uint8_t> packProgressSync(const PacketProgressSync& p) {
    Writer w(PacketKind::ProgressSync);
    w.b(p.roundEnded);
    w.text(p.progressText, 32768);
    const std::uint8_t n = static_cast<std::uint8_t>(std::min<std::size_t>(p.messages.size(), 32));
    w.u8(n);
    for (std::size_t i = 0; i < n; ++i) w.text(p.messages[i], 256);
    return w.buf;
}

bool unpackProgressSync(const std::uint8_t* data, std::size_t size, PacketProgressSync& p) {
    Reader r(data, size, PacketKind::ProgressSync);
    p.messages.clear();
    std::uint8_t n = 0;
    if (!r.b(p.roundEnded) || !r.text(p.progressText, 32768) || !r.u8(n) || n > 32) return false;
    p.messages.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        if (!r.text(p.messages[i], 256)) return false;
    }
    return true;
}

namespace {

struct SnapshotFlags {
    bool hasBossBlackout = false;
    bool hasVex = false;
    bool hasSentries = false;
    bool hasPvp = false;
};

void writeSnapshotWaves(Writer& w, const PacketSnapshot& p, const SnapshotFlags& f) {
    // WaveState (bits 3..7 of phase for boss blackout, VEX, FieldKsWorld, PvP, and Overdrive -> 0 extra bytes when inactive)
    w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.waves.phase) & 0x07u) |
                                   (f.hasBossBlackout ? 8u : 0u) | (f.hasVex ? 16u : 0u) |
                                   (p.hasFieldKs ? 32u : 0u) | (f.hasPvp ? 64u : 0u) |
                                   (p.hasOverdrive ? 128u : 0u)));
    w.i16(static_cast<std::int16_t>(p.waves.wave));
    w.f(p.waves.remaining);
    w.i16(static_cast<std::int16_t>(p.waves.total));
    w.i16(static_cast<std::int16_t>(p.waves.left));
    w.f(p.waves.time);
    w.f(p.waves.sinceWaveStart);
    w.f(p.waves.sinceCheckpoint);
    w.i32(p.waves.checkpointXp);
    w.i32(p.waves.shots);
    w.i32(p.waves.hits);
    w.u8(static_cast<std::uint8_t>(std::clamp(p.waves.gate + 1, 0, 4))); // v4: gate announcement
    w.f(p.waves.sinceGate);
    // For each gate, time since last enemy, in tenths of a second (255 = long ago).
    for (float since : p.waves.gateSince) w.u8(static_cast<std::uint8_t>(std::clamp(static_cast<int>(since * 10.0f), 0, 255)));
    // v12/v27: Wave risk (3 bytes: 10-bit vote mask + accepted + 4-bit required + bit 15 hasBaseWorld -> 0 extra bytes!)
    w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.waves.riskOffer) & 0x0Fu) |
                                   ((static_cast<std::uint8_t>(p.waves.riskActive) & 0x0Fu) << 4)));
    w.u16(static_cast<std::uint16_t>((p.waves.riskVotesMask & 0x03FFu) | (p.waves.riskAccepted ? 1024u : 0u) |
                                     ((static_cast<std::uint16_t>(p.waves.riskRequired) & 0x0Fu) << 11) |
                                     (p.hasBaseWorld ? 0x8000u : 0u)));
    // v9: Special wave, Hardcore, mini-objective, UAV (2 bytes base, rest conditional)
    w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.waves.specialPreview) & 0x0Fu) |
                                   ((static_cast<std::uint8_t>(p.waves.specialActive) & 0x0Fu) << 4)));
    const bool hasUav = p.waves.uavRemaining > 0.01f;
    const std::uint8_t wFlags =
        (p.waves.hardcore ? 1u : 0u) |
        static_cast<std::uint8_t>((static_cast<std::uint8_t>(p.waves.contractKind) & 0x07u) << 1) |
        (p.waves.contractActive ? 16u : 0u) | (p.waves.contractCompleted ? 32u : 0u) | (hasUav ? 64u : 0u) |
        (f.hasSentries ? 128u : 0u);
    w.u8(wFlags);
    if (hasUav) {
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(p.waves.uavRemaining, 0.0f, 51.0f) * 5.0f), 0l, 255l)));
        w.i8(p.waves.uavOwner);
    }
    if (p.waves.contractKind != MiniContractKind::None) {
        w.i16(static_cast<std::int16_t>(p.waves.contractTargetIndex));
        w.vec3(p.waves.contractPos);
        w.u16(packTenths16(p.waves.contractRemaining));
        w.u16(packTenths16(p.waves.contractDuration));
        w.u8(packNorm8(p.waves.contractProgress));
    }
}

bool readSnapshotWaves(Reader& r, PacketSnapshot& p, SnapshotFlags& f) {
    std::uint8_t ph = 0;
    std::int16_t wave = 0, total = 0, rem = 0;
    if (!r.u8(ph) || !r.i16(wave) || !r.f(p.waves.remaining) || !r.i16(total) || !r.i16(rem) || !r.f(p.waves.time) ||
        !r.f(p.waves.sinceWaveStart) || !r.f(p.waves.sinceCheckpoint) || !r.i32(p.waves.checkpointXp) ||
        !r.i32(p.waves.shots) || !r.i32(p.waves.hits)) {
        return false;
    }
    std::uint8_t gatePlus = 0;
    if (!r.u8(gatePlus) || !r.f(p.waves.sinceGate)) return false;
    p.waves.gate = static_cast<int>(gatePlus) - 1;
    for (float& since : p.waves.gateSince) {
        std::uint8_t tenths = 0;
        if (!r.u8(tenths)) return false;
        since = tenths == 255 ? 99.0f : static_cast<float>(tenths) / 10.0f;
    }
    std::uint8_t ris1 = 0;
    std::uint16_t ris2 = 0;
    if (!r.u8(ris1) || !r.u16(ris2)) return false;
    p.waves.riskOffer = static_cast<WaveRisk>(ris1 & 0x0Fu);
    p.waves.riskActive = static_cast<WaveRisk>((ris1 >> 4) & 0x0Fu);
    p.waves.riskVotesMask = static_cast<std::uint16_t>(ris2 & 0x03FFu);
    p.waves.riskAccepted = (ris2 & 1024u) != 0u;
    p.waves.riskRequired = static_cast<std::uint8_t>(std::max<int>((ris2 >> 11) & 0x0Fu, 1));
    p.hasBaseWorld = (ris2 & 0x8000u) != 0u; // v27
    std::uint8_t specByte = 0, wFlags = 0;
    if (!r.u8(specByte) || !r.u8(wFlags)) return false;
    p.waves.specialPreview = static_cast<SpecialWave>(specByte & 0x0Fu);
    p.waves.specialActive = static_cast<SpecialWave>((specByte >> 4) & 0x0Fu);
    p.waves.hardcore = (wFlags & 1u) != 0;
    p.waves.contractKind = static_cast<MiniContractKind>((wFlags >> 1) & 0x07u);
    p.waves.contractActive = (wFlags & 16u) != 0;
    p.waves.contractCompleted = (wFlags & 32u) != 0;
    p.waves.uavRemaining = 0.0f;
    p.waves.uavOwner = -1;
    if ((wFlags & 64u) != 0) {
        std::uint8_t uav5 = 0;
        if (!r.u8(uav5) || !r.i8(p.waves.uavOwner)) return false;
        p.waves.uavRemaining = static_cast<float>(uav5) * 0.2f;
    }
    p.waves.contractTargetIndex = -1;
    p.waves.contractPos = {};
    p.waves.contractRemaining = 0.0f;
    p.waves.contractDuration = 0.0f;
    p.waves.contractProgress = 0.0f;
    if (p.waves.contractKind != MiniContractKind::None) {
        std::int16_t aIdx = -1;
        std::uint16_t aRem = 0, aDur = 0;
        std::uint8_t aProg = 0;
        if (!r.i16(aIdx) || !r.vec3(p.waves.contractPos) || !r.u16(aRem) || !r.u16(aDur) || !r.u8(aProg)) return false;
        p.waves.contractTargetIndex = aIdx;
        p.waves.contractRemaining = unpackTenths16(aRem);
        p.waves.contractDuration = unpackTenths16(aDur);
        p.waves.contractProgress = unpackNorm8(aProg);
    }
    p.waves.phase = static_cast<WavePhase>(ph & 0x07u);
    f.hasBossBlackout = (ph & 8u) != 0u;
    f.hasVex = (ph & 16u) != 0u;
    f.hasSentries = (wFlags & 128u) != 0u;
    p.hasFieldKs = (ph & 32u) != 0u; // v14
    f.hasPvp = (ph & 64u) != 0u;     // v17
    p.hasOverdrive = (ph & 128u) != 0u; // v18
    p.waves.bossBlackoutRemaining = 0.0f;
    p.vex = VexState{};
    p.waves.wave = wave;
    p.waves.total = total;
    p.waves.left = rem;
    return true;
}

void writeSnapshotWeaponsAndStats(Writer& w, const PacketSnapshot& p) {
    // Weapons (Protocol v6: 2 or 3 weapon slots with Perk "Weapon Master").
    // Only the slots travel in the packet. Weapon in hand (p.weapon) and stowed (p.stowedWeapon) do not
    // travel separately: they are slot `activeWeapon` and the slot after it (Game::syncWeaponState keeps this
    // identical every tick; verified in tests/test_coop.cpp). This saves 50 bytes so 30 enemies and 3 teammates
    // fit in a single packet even with three weapon slots (Ammar, 24.11.2026: "Yes, remove it").
    const std::uint8_t nW = static_cast<std::uint8_t>(std::clamp(p.weaponCount, 2, STATE_WEAPON_SLOTS));
    w.u8(static_cast<std::uint8_t>(std::clamp(p.activeWeapon, 0, static_cast<int>(nW) - 1)));
    w.u8(nW);
    for (int i = 0; i < nW; ++i) writeWeaponShort(w, p.weaponSlots[static_cast<std::size_t>(i)]);

    // Statistics / Effects
    w.i32(p.kills);
    w.i32(p.headshots);
    w.i32(p.xpTotal);
    w.i16(static_cast<std::int16_t>(p.streak));
    w.i16(static_cast<std::int16_t>(p.bestStreak));
    // v16: encode medals compactly (only > 0), saves bandwidth with 33 medals under 1350 B MTU.
    std::uint8_t nMedals = 0;
    for (int m : p.medals) {
        if (m > 0) ++nMedals;
    }
    w.u8(nMedals);
    for (int i = 0; i < MEDAL_COUNT; ++i) {
        const int m = p.medals[static_cast<std::size_t>(i)];
        if (m <= 0) continue;
        w.u8(static_cast<std::uint8_t>(i));
        w.u16(static_cast<std::uint16_t>(std::clamp(m, 0, 65535)));
    }
    w.f(p.longestHit);
    w.f(p.damage);
    w.i16(static_cast<std::int16_t>(std::clamp(p.revives, 0, 32767)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.assists, 0, 65535)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.saviorKills, 0, 65535)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.explosionKills, 0, 65535)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.specialistKills, 0, 65535)));
    w.u16(static_cast<std::uint16_t>(std::clamp(p.damageTaken, 0, 65535)));
    // Protocol v7: compact weapon counters (only used weapons) so snapshot stays safely under
    // 1350 bytes (single UDP packet) even with many weapons.
    std::uint8_t nWeaponCounters = 0;
    for (const WeaponCounter& wc : p.weaponCounters) {
        if (wc.shots > 0 || wc.hits > 0) ++nWeaponCounters;
    }
    w.u8(nWeaponCounters);
    for (std::size_t i = 0; i < p.weaponCounters.size(); ++i) {
        const WeaponCounter& wc = p.weaponCounters[i];
        if (wc.shots <= 0 && wc.hits <= 0) continue;
        w.u8(static_cast<std::uint8_t>(i));
        w.u16(static_cast<std::uint16_t>(std::clamp(wc.shots, 0, 65535)));
        w.u16(static_cast<std::uint16_t>(std::clamp(wc.hits, 0, 65535)));
    }
    w.f(p.flashbang);
    w.f(p.earRinging);
}

bool readSnapshotWeaponsAndStats(Reader& r, PacketSnapshot& p) {
    std::uint8_t act = 0, nW = 2;
    if (!r.u8(act) || !r.u8(nW) || nW < 2 || nW > STATE_WEAPON_SLOTS || act >= nW) return false;
    for (int i = 0; i < nW; ++i) {
        if (!readWeaponShort(r, p.weaponSlots[static_cast<std::size_t>(i)])) return false;
    }
    p.activeWeapon = act;
    p.weaponCount = nW;
    // Weapon in hand and stowed weapon are not sent separately (see packSnapshot): derived from slots.
    p.weapon = p.weaponSlots[act];
    p.stowedWeapon = p.weaponSlots[static_cast<std::size_t>((act + 1) % nW)];

    std::int16_t strk = 0, bStrk = 0;
    if (!r.i32(p.kills) || !r.i32(p.headshots) || !r.i32(p.xpTotal) || !r.i16(strk) || !r.i16(bStrk)) return false;
    p.streak = strk;
    p.bestStreak = bStrk;
    p.medals.fill(0);
    std::uint8_t nMedals = 0;
    if (!r.u8(nMedals) || nMedals > MEDAL_COUNT) return false;
    for (std::uint8_t k = 0; k < nMedals; ++k) {
        std::uint8_t id = 0;
        std::uint16_t v = 0;
        if (!r.u8(id) || !r.u16(v) || id >= MEDAL_COUNT) return false;
        p.medals[id] = v;
    }
    std::int16_t ownRevives = 0;
    std::uint16_t ownAss = 0, ownSav = 0, ownExpl = 0, ownSpec = 0, ownDmgT = 0;
    if (!r.f(p.longestHit) || !r.f(p.damage) || !r.i16(ownRevives) || !r.u16(ownAss) || !r.u16(ownSav) ||
        !r.u16(ownExpl) || !r.u16(ownSpec) || !r.u16(ownDmgT)) {
        return false;
    }
    p.revives = ownRevives;
    p.assists = ownAss;
    p.saviorKills = ownSav;
    p.explosionKills = ownExpl;
    p.specialistKills = ownSpec;
    p.damageTaken = ownDmgT;
    p.weaponCounters.fill({});
    std::uint8_t nWeaponCounters = 0;
    if (!r.u8(nWeaponCounters) || nWeaponCounters > WEAPON_COUNT) return false;
    for (std::uint8_t i = 0; i < nWeaponCounters; ++i) {
        std::uint8_t idx = 0;
        std::uint16_t sh = 0, ht = 0;
        if (!r.u8(idx) || idx >= WEAPON_COUNT || !r.u16(sh) || !r.u16(ht)) return false;
        p.weaponCounters[idx].shots = sh;
        p.weaponCounters[idx].hits = ht;
    }
    return r.f(p.flashbang) && r.f(p.earRinging);
}

void writeSnapshotTeammates(Writer& w, const std::vector<TeammateState>& teammates) {
    // Teammates (v12 compact: pos16/vel16, norm4 pairs, conditional downed/stat fields & varints -> ~45 B/teammate for up to 10 players)
    const std::uint8_t nTm = static_cast<std::uint8_t>(std::min<std::size_t>(teammates.size(), MAX_COOP_PLAYERS));
    w.u8(nTm);
    for (std::size_t i = 0; i < nTm; ++i) {
        const TeammateState& m = teammates[i];
        // v23/v24: slot uses low 4 bits (0..9); bit 4 flags active reload (+1 B reloadRatio when reloading),
        // bit 5 flags Akimbo (0 extra bytes: low 4 bits of ads/flash byte carry muzzleFlashLeft since Akimbo has no ADS).
        const std::uint8_t slByte = static_cast<std::uint8_t>((static_cast<std::uint8_t>(m.slot) & 0x0Fu) |
                                                              (m.reloading ? 16u : 0u) |
                                                              (m.akimbo ? 32u : 0u));
        w.u8(slByte);
        w.text8(m.name, 32);
        w.pos16(m.pos);
        w.pos16(m.vel);
        w.i16(packAngle16(m.yaw));
        w.i16(packAngle16(m.pitch));
        w.u8(static_cast<std::uint8_t>(packNorm4(m.crouchRatio) | (packNorm4(m.sprintRatio) << 4)));
        const std::uint8_t lowNibble = m.akimbo ? packNorm4(m.muzzleFlashLeft) : packNorm4(m.adsRatio);
        w.u8(static_cast<std::uint8_t>(lowNibble | (packNorm4(m.muzzleFlash) << 4)));
        const std::uint8_t mf = (m.onGround ? 1 : 0) | (m.sliding ? 2 : 0) | (m.mantling ? 4 : 0) | (m.dead ? 8 : 0) |
                                (m.downed ? 16 : 0) | (m.bledOut ? 32 : 0) |
                                (m.laserOn ? 64 : 0) | (m.knifeEquipped ? 128 : 0);
        w.u8(mf);
        // v14 (Skeleton 29.11.2026): 2 bits per feature group for 3rd-person rendering.
        w.u8(static_cast<std::uint8_t>((m.fieldNewBits & 0x03u) | ((m.ksAirstrikeBits & 0x03u) << 2) |
                                       ((m.ksTurretBits & 0x03u) << 4) | ((m.ksJuggernautBits & 0x03u) << 6)));
        const bool hasDowned = m.downed || m.bleedoutRemaining > 0.01f || m.reviveProgress > 0.005f || m.reviveShieldRemaining > 0.01f;
        const bool hasStats =
            m.assists > 0 || m.saviorKills > 0 || m.explosionKills > 0 || m.specialistKills > 0 || m.damageTaken > 0;
        const std::uint8_t wCl = static_cast<std::uint8_t>((static_cast<std::uint8_t>(m.activeWeaponKind) & 0x1Fu) |
                                                           (m.hasRentalWeapon ? 32u : 0u) | (hasDowned ? 64u : 0u) |
                                                           (hasStats ? 128u : 0u));
        w.u8(wCl);
        if (m.reloading) {
            w.u8(packNorm8(m.reloadRatio));
        }
        if (hasDowned) {
            w.u16(packTenths16(m.bleedoutRemaining));
            w.u8(packNorm8(m.reviveProgress));
            w.u8(packTenths8(m.reviveShieldRemaining));
        }
        w.u16(packTenths16(m.health));
        w.u16(packTenths16(m.healthMax));
        w.u16(packTenths16(m.armor));
        w.u16(packTenths16(m.armorMax));
        w.uvar(static_cast<std::uint32_t>(std::max(m.shotNumber, 0)));
        w.u8(packPhase8(m.stepPhase));
        w.u8(static_cast<std::uint8_t>(std::clamp(m.sparePlates, 0, 255)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.kills, 0)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.headshots, 0)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.revives, 0)));
        w.uvar(static_cast<std::uint32_t>(std::clamp(m.pingMs, 0, 9999)));
        w.uvar(static_cast<std::uint32_t>(std::max(m.damage, 0)));
        if (hasStats) {
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.assists, 0, 65535)));
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.saviorKills, 0, 65535)));
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.explosionKills, 0, 65535)));
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.specialistKills, 0, 65535)));
            w.uvar(static_cast<std::uint32_t>(std::clamp(m.damageTaken, 0, 65535)));
        }
        if (m.hasRentalWeapon) w.u32(m.rentalWeaponSeed);
    }
}

bool readSnapshotTeammates(Reader& r, std::vector<TeammateState>& teammates) {
    std::uint8_t nTm = 0;
    if (!r.u8(nTm) || nTm > MAX_COOP_PLAYERS) return false;
    teammates.resize(nTm);
    for (std::size_t i = 0; i < nTm; ++i) {
        TeammateState& m = teammates[i];
        m = TeammateState{};
        std::uint8_t sl = 0, cs4 = 0, af4 = 0, mf = 0, fk = 0, wCl = 0, phase8 = 0, sparePl = 0;
        std::int16_t yaw16 = 0, pitch16 = 0;
        std::uint16_t hp10 = 0, hpMax10 = 0, ar10 = 0, arMax10 = 0;
        std::uint32_t shotNr = 0, ki = 0, hs = 0, rv = 0, ping = 0, dmg = 0;
        if (!r.u8(sl) || !r.text8(m.name, 32) || !r.pos16(m.pos) || !r.pos16(m.vel) || !r.i16(yaw16) ||
            !r.i16(pitch16) || !r.u8(cs4) || !r.u8(af4) || !r.u8(mf) || !r.u8(fk) || !r.u8(wCl)) {
            return false;
        }
        const bool isReloading = (sl & 16u) != 0u;
        const bool hasDowned = (wCl & 64u) != 0u;
        const bool hasStats = (wCl & 128u) != 0u;
        if (isReloading) {
            std::uint8_t rel8 = 0;
            if (!r.u8(rel8)) return false;
            m.reloading = true;
            m.reloadRatio = unpackNorm8(rel8);
        }
        if (hasDowned) {
            std::uint16_t bleed10 = 0;
            std::uint8_t rev8 = 0, prot8 = 0;
            if (!r.u16(bleed10) || !r.u8(rev8) || !r.u8(prot8)) return false;
            m.bleedoutRemaining = unpackTenths16(bleed10);
            m.reviveProgress = unpackNorm8(rev8);
            m.reviveShieldRemaining = unpackTenths8(prot8);
        }
        if (!r.u16(hp10) || !r.u16(hpMax10) || !r.u16(ar10) || !r.u16(arMax10) || !r.uvar(shotNr) || !r.u8(phase8) ||
            !r.u8(sparePl) || !r.uvar(ki) || !r.uvar(hs) || !r.uvar(rv) || !r.uvar(ping) || !r.uvar(dmg)) {
            return false;
        }
        if (hasStats) {
            std::uint32_t ass = 0, sav = 0, expl = 0, spec = 0, dmgT = 0;
            if (!r.uvar(ass) || !r.uvar(sav) || !r.uvar(expl) || !r.uvar(spec) || !r.uvar(dmgT)) return false;
            m.assists = static_cast<int>(ass);
            m.saviorKills = static_cast<int>(sav);
            m.explosionKills = static_cast<int>(expl);
            m.specialistKills = static_cast<int>(spec);
            m.damageTaken = static_cast<int>(dmgT);
        }
        m.yaw = unpackAngle16(yaw16);
        m.pitch = unpackAngle16(pitch16);
        m.crouchRatio = unpackNorm4(cs4);
        m.sprintRatio = unpackNorm4(static_cast<std::uint8_t>(cs4 >> 4));
        m.akimbo = (sl & 32u) != 0u;
        m.adsRatio = m.akimbo ? 0.0f : unpackNorm4(af4);
        m.muzzleFlashLeft = m.akimbo ? unpackNorm4(af4) : 0.0f;
        m.muzzleFlash = unpackNorm4(static_cast<std::uint8_t>(af4 >> 4));
        m.health = unpackTenths16(hp10);
        m.healthMax = unpackTenths16(hpMax10);
        m.armor = unpackTenths16(ar10);
        m.armorMax = unpackTenths16(arMax10);
        m.shotNumber = static_cast<int>(shotNr);
        m.stepPhase = unpackPhase8(phase8);
        m.sparePlates = sparePl;
        m.slot = sl & 0x0Fu;
        m.onGround = (mf & 1) != 0;
        m.sliding = (mf & 2) != 0;
        m.mantling = (mf & 4) != 0;
        m.dead = (mf & 8) != 0;
        m.downed = (mf & 16) != 0;
        m.bledOut = (mf & 32) != 0;
        m.laserOn = (mf & 64) != 0;
        m.knifeEquipped = (mf & 128) != 0;
        m.fieldNewBits = fk & 0x03u;
        m.ksAirstrikeBits = (fk >> 2) & 0x03u;
        m.ksTurretBits = (fk >> 4) & 0x03u;
        m.ksJuggernautBits = (fk >> 6) & 0x03u;
        m.activeWeaponKind = wCl & 0x1Fu;
        m.hasRentalWeapon = (wCl & 32u) != 0;
        m.rentalWeaponSeed = 0;
        if (m.hasRentalWeapon && !r.u32(m.rentalWeaponSeed)) return false;
        m.kills = static_cast<int>(ki);
        m.headshots = static_cast<int>(hs);
        m.revives = static_cast<int>(rv);
        m.pingMs = static_cast<int>(ping);
        m.damage = static_cast<int>(dmg);
        m.active = true;
    }
    return true;
}

void writeEnemyEntries(Writer& w, const std::vector<PacketSnapshot::EnemyEntry>& enemies, std::uint16_t nEn) {
    // v27: quantized pos16 (6 B, 1 cm precision +/-327 m) -> 17 B/regular enemy, 20 B/mini-boss (saves 6 B/enemy).
    for (std::size_t i = 0; i < nEn; ++i) {
        const auto& e = enemies[i];
        const SoldierState& g = e.state;
        const std::uint16_t idxType = static_cast<std::uint16_t>((e.index & 0x0FFFu) |
                                                                 ((static_cast<std::uint16_t>(g.type) & 0x0Fu) << 12));
        w.u16(idxType);
        const std::uint8_t hi2 =
            (g.type == EnemyType::Shieldbearer)
                ? static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.shieldOpen, 0.0f, 1.0f) * 3.0f), 0l, 3l))
                : static_cast<std::uint8_t>((g.cryoSlow > 0.01f ? 1u : 0u) | (g.empDisrupted > 0.01f ? 2u : 0u));
        const bool bit5Flag = (g.type == EnemyType::Shieldbearer) ? g.shieldWindow : g.mini;
        const std::uint8_t gFlags = (g.helmet ? 1u : 0u) | (g.armored ? 2u : 0u) | (g.dummy ? 4u : 0u) |
                                    (g.burning > 0.01f ? 8u : 0u) | (g.blinded > 0.01f ? 16u : 0u) |
                                    (bit5Flag ? 32u : 0u) | static_cast<std::uint8_t>(hi2 << 6);
        w.u8(gFlags);
        w.pos16(g.figure.pos);
        w.i16(packAngle16(g.figure.yaw));
        w.u8(packPhase8(g.figure.walkPhase));
        w.u8(packNorm8(g.figure.stride));
        const std::uint8_t stance = packNorm4(g.figure.aim) | static_cast<std::uint8_t>(packNorm4(g.figure.crouch) << 4);
        w.u8(stance);
        // v13: Mini-bosses (Juggernaut/Pyromaniac/Phantom/Technician) send HP & maxHealth as 1-HP u16 (up to 65535 HP,
        // +2 extra bytes only for mini-bosses; 0 extra bytes for regular enemies).
        const bool isMiniBoss = isBossEnemy(g.type) && !isFinalBoss(g.type);
        if (isMiniBoss) {
            const std::uint16_t hp1 = static_cast<std::uint16_t>(
                g.health > 0.0f ? std::clamp(std::lround(std::clamp(g.health, 0.0f, 65535.0f)), 1l, 65535l) : 0l);
            w.u16(hp1);
        } else {
            w.u16(packTenths16(g.health));
        }
        const std::uint8_t hf3 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.hitFlash, 0.0f, 1.0f) * 7.0f), 0l, 7l));
        const std::uint8_t tf3 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.throwRatio, 0.0f, 1.0f) * 7.0f), 0l, 7l));
        const std::uint8_t fl2 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.figure.flinch, 0.0f, 1.0f) * 3.0f), 0l, 3l));
        w.u8(static_cast<std::uint8_t>(hf3 | (tf3 << 3) | (fl2 << 6)));
        if (isMiniBoss) {
            const float effMax = std::max({g.maxHealth, g.health, 1.0f});
            const std::uint16_t maxHp1 = static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(effMax, 1.0f, 65535.0f)), 1l, 65535l));
            w.u16(maxHp1);
        }
        // Boss Offensive Phase 1 + Juggernaut helmet HP: 1 extra byte ONLY for Juggernaut/Pyro/Phantom/Technician.
        if (g.type == EnemyType::Juggernaut) {
            const std::uint8_t hh8 = static_cast<std::uint8_t>(
                std::clamp(std::lround(std::clamp(g.helmetHpFraction, 0.0f, 1.0f) * 255.0f), 0l, 255l));
            w.u8(hh8);
        } else if (g.type == EnemyType::Pyro) {
            w.u8(static_cast<std::uint8_t>((g.tankIntact ? 1u : 0u) | (g.flameActive ? 2u : 0u) | (g.staggered ? 4u : 0u)));
        } else if (g.type == EnemyType::Phantom) {
            const std::uint8_t kf4 = packNorm4(g.katanaFraction);
            const std::uint8_t te3 =
                static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.teleportEffect, 0.0f, 1.0f) * 7.0f), 0l, 7l));
            w.u8(static_cast<std::uint8_t>(kf4 | (te3 << 4) | (g.staggered ? 128u : 0u)));
        } else if (g.type == EnemyType::Technician) {
            const std::uint8_t dh5 =
                static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(g.droneHpFraction, 0.0f, 1.0f) * 31.0f), 0l, 31l));
            w.u8(static_cast<std::uint8_t>((g.droneActive ? 1u : 0u) | (g.shieldFieldActive ? 2u : 0u) |
                                           (g.staggered ? 4u : 0u) | (dh5 << 3)));
        }
    }
}

void writeSnapshotEnemies(Writer& w, const std::vector<PacketSnapshot::EnemyEntry>& enemies, bool hasEnemyBatch) {
    const std::uint16_t nEn = static_cast<std::uint16_t>(std::min<std::size_t>(enemies.size(), 96));
    // v27: bit 15 (0x8000u) of nEn flags an accompanying PacketEnemyBatch (0 extra bytes!).
    w.u16(static_cast<std::uint16_t>(nEn | (hasEnemyBatch ? 0x8000u : 0u)));
    writeEnemyEntries(w, enemies, nEn);
}

bool readEnemyEntries(Reader& r, std::vector<PacketSnapshot::EnemyEntry>& enemies, std::uint16_t nEn) {
    enemies.resize(nEn);
    for (std::size_t i = 0; i < nEn; ++i) {
        auto& e = enemies[i];
        SoldierState& g = e.state;
        g = SoldierState{};
        g.alive = true;
        std::uint16_t idxType = 0;
        std::uint8_t gFlags = 0, walk = 0, stride = 0, stance = 0, eff = 0;
        std::int16_t facing = 0;
        std::uint16_t hp10 = 0;
        if (!r.u16(idxType) || !r.u8(gFlags) || !r.pos16(g.figure.pos) || !r.i16(facing) || !r.u8(walk) ||
            !r.u8(stride) || !r.u8(stance) || !r.u16(hp10) || !r.u8(eff)) {
            return false;
        }
        e.index = static_cast<std::uint16_t>(idxType & 0x0FFFu);
        const std::uint8_t typeRaw = static_cast<std::uint8_t>((idxType >> 12) & 0x0Fu);
        g.type = static_cast<EnemyType>(typeRaw < ENEMY_TYPE_COUNT ? typeRaw : 0u);
        g.figure.bulk = enemyBulk(g.type); // bulk follows from type (not in packet)
        g.figure.quadruped = isQuadrupedEnemy(g.type);
        g.helmet = (gFlags & 1u) != 0;
        g.armored = (gFlags & 2u) != 0;
        g.dummy = (gFlags & 4u) != 0;
        g.burning = (gFlags & 8u) != 0 ? 1.0f : 0.0f;
        g.blinded = (gFlags & 16u) != 0 ? 1.0f : 0.0f;
        g.shieldWindow = (g.type == EnemyType::Shieldbearer) && ((gFlags & 32u) != 0);
        g.mini = (g.type != EnemyType::Shieldbearer) && ((gFlags & 32u) != 0);
        g.figure.scale = g.mini ? 0.62f : 1.0f;
        const std::uint8_t hi2 = static_cast<std::uint8_t>((gFlags >> 6) & 0x03u);
        if (g.type == EnemyType::Shieldbearer) {
            g.shieldOpen = static_cast<float>(hi2) / 3.0f;
        } else {
            g.cryoSlow = (hi2 & 1u) != 0u ? 1.0f : 0.0f;
            g.empDisrupted = (hi2 & 2u) != 0u ? 1.0f : 0.0f;
        }
        g.figure.yaw = unpackAngle16(facing);
        g.figure.walkPhase = unpackPhase8(walk);
        g.figure.stride = unpackNorm8(stride);
        g.figure.aim = unpackNorm4(stance);
        g.figure.crouch = unpackNorm4(static_cast<std::uint8_t>(stance >> 4));
        const bool isMiniBoss = isBossEnemy(g.type) && !isFinalBoss(g.type);
        g.health = isMiniBoss ? static_cast<float>(hp10) : unpackTenths16(hp10);
        g.hitFlash = static_cast<float>(eff & 0x07u) / 7.0f;
        g.throwRatio = static_cast<float>((eff >> 3) & 0x07u) / 7.0f;
        g.figure.flinch = static_cast<float>((eff >> 6) & 0x03u) / 3.0f;
        if (isMiniBoss) {
            std::uint16_t maxHp1 = 0;
            if (!r.u16(maxHp1)) return false;
            g.maxHealth = std::max({static_cast<float>(maxHp1), g.health, 1.0f});
        }
        if (g.type == EnemyType::Juggernaut || g.type == EnemyType::Pyro || g.type == EnemyType::Phantom ||
            g.type == EnemyType::Technician) {
            std::uint8_t bb = 0;
            if (!r.u8(bb)) return false;
            if (g.type == EnemyType::Juggernaut) {
                g.helmetHpFraction = g.helmet ? (static_cast<float>(bb) / 255.0f) : 0.0f;
            } else if (g.type == EnemyType::Pyro) {
                g.tankIntact = (bb & 1u) != 0u;
                g.flameActive = (bb & 2u) != 0u;
                g.staggered = (bb & 4u) != 0u;
            } else if (g.type == EnemyType::Phantom) {
                g.katanaFraction = unpackNorm4(bb);
                g.teleportEffect = static_cast<float>((bb >> 4) & 0x07u) / 7.0f;
                g.staggered = (bb & 128u) != 0u;
            } else if (g.type == EnemyType::Technician) {
                g.droneActive = (bb & 1u) != 0u;
                g.shieldFieldActive = (bb & 2u) != 0u;
                g.staggered = (bb & 4u) != 0u;
                g.droneHpFraction = static_cast<float>((bb >> 3) & 0x1Fu) / 31.0f;
            }
        }
    }
    return true;
}

bool readSnapshotEnemies(Reader& r, std::vector<PacketSnapshot::EnemyEntry>& enemies, bool& hasEnemyBatch) {
    std::uint16_t nEnRaw = 0;
    if (!r.u16(nEnRaw)) return false;
    hasEnemyBatch = (nEnRaw & 0x8000u) != 0u;
    const std::uint16_t nEn = static_cast<std::uint16_t>(nEnRaw & 0x7FFFu);
    if (nEn > 96) return false;
    return readEnemyEntries(r, enemies, nEn);
}

void writeSnapshotWorldObjects(Writer& w, const PacketSnapshot& p) {
    // Grenades
    const std::uint8_t nGr = static_cast<std::uint8_t>(std::min<std::size_t>(p.grenades.size(), 32));
    w.u8(nGr);
    for (std::size_t i = 0; i < nGr; ++i) {
        const Grenade& g = p.grenades[i];
        w.vec3(g.pos);
        w.vec3(g.vel);
        w.u8(static_cast<std::uint8_t>(g.kind));
        w.f(g.fuse);
        w.b(g.fromEnemy);
        w.b(g.resting);
        w.f(g.spin);
        if (g.kind == GRENADE_BOLT) {
            const std::uint8_t boltBits =
                static_cast<std::uint8_t>((g.boltEffect & 0x7Fu) | (g.helmetPenetration ? 0x80u : 0u));
            w.u8(boltBits);
        }
    }

    // Smoke clouds
    const std::uint8_t nSm = static_cast<std::uint8_t>(std::min<std::size_t>(p.smoke.size(), 16));
    w.u8(nSm);
    for (std::size_t i = 0; i < nSm; ++i) {
        w.vec3(p.smoke[i].pos);
        w.f(p.smoke[i].age);
        w.f(p.smoke[i].duration);
        w.f(p.smoke[i].radius);
    }

    // Barrels
    w.u32(p.barrelsStandingMask);

    // LootDrop (v9: incl. rarity + loan weapon)
    const std::uint8_t nLt = static_cast<std::uint8_t>(std::min<std::size_t>(p.loot.size(), 64));
    w.u8(nLt);
    for (std::size_t i = 0; i < nLt; ++i) {
        const LootDrop& l = p.loot[i];
        w.u8(static_cast<std::uint8_t>(l.kind));
        const std::uint8_t wEnc = static_cast<std::uint8_t>(std::clamp(l.weapon + 1, 0, 63));
        w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(l.rarity) & 0x03u) | (wEnc << 2)));
        w.vec3(l.pos);
        w.f(l.age);
        if (l.kind == LOOT_RENTAL_WEAPON) w.u32(l.seed);
    }

    // Helmets
    const std::uint8_t nHm = static_cast<std::uint8_t>(std::min<std::size_t>(p.helmets.size(), 16));
    w.u8(nHm);
    for (std::size_t i = 0; i < nHm; ++i) {
        w.vec3(p.helmets[i].pos);
        w.f(p.helmets[i].rot);
    }

    // v9: Molotov fire patches (max 8)
    const std::uint8_t nFp = static_cast<std::uint8_t>(std::min<std::size_t>(p.firePatches.size(), 8));
    w.u8(nFp);
    for (std::size_t i = 0; i < nFp; ++i) {
        const FireField& fp = p.firePatches[i];
        w.vec3(fp.pos);
        w.u8(packTenths8(fp.radius));
        w.u8(packTenths8(fp.age));
        w.u8(packTenths8(fp.duration));
    }

    // v12: Placeable world objects (C4, Claymore, field crates, supply crate; max 24, 16-bit usedMask)
    const std::uint8_t nWo = static_cast<std::uint8_t>(std::min<std::size_t>(p.worldObjects.size(), 24));
    w.u8(nWo);
    for (std::size_t i = 0; i < nWo; ++i) {
        const WorldObject& wo = p.worldObjects[i];
        w.u8(static_cast<std::uint8_t>(wo.kind));
        w.i8(wo.owner);
        w.vec3(wo.pos);
        w.i16(packAngle16(wo.yaw));
        w.u8(static_cast<std::uint8_t>(std::clamp(wo.charges, 0, 255)));
        w.u16(wo.usedMask);
        w.u8(packTenths8(wo.armRem));
        w.u8(wo.triggerRem >= 0.0f ? static_cast<std::uint8_t>(std::clamp(std::lround(wo.triggerRem * 100.0f) + 1l, 1l, 255l)) : 0u);
    }

    // v12: Pings (max MAX_COOP_PLAYERS = 10, 1 per player)
    const std::uint8_t nPi = static_cast<std::uint8_t>(std::min<std::size_t>(p.pings.size(), static_cast<std::size_t>(MAX_COOP_PLAYERS)));
    w.u8(nPi);
    for (std::size_t i = 0; i < nPi; ++i) {
        const WorldPing& pi = p.pings[i];
        w.u8(static_cast<std::uint8_t>(pi.kind));
        w.i8(pi.player);
        w.vec3(pi.pos);
        w.i16(static_cast<std::int16_t>(pi.targetIndex));
        w.u8(packTenths8(pi.age));
        w.u8(packTenths8(pi.duration));
    }

    // v13: Mortar impact points incl. owner (0..9 = player, -1 = Commander VEX; max 8)
    const std::uint8_t nMt = static_cast<std::uint8_t>(std::min<std::size_t>(p.mortarTargets.size(), 8));
    w.u8(nMt);
    for (std::size_t i = 0; i < nMt; ++i) {
        const MortarTarget& mt = p.mortarTargets[i];
        w.vec3(mt.pos);
        w.u8(packTenths8(mt.remaining));
        w.u8(packTenths8(mt.duration));
        w.u8(packTenths8(mt.radius));
        w.i8(mt.owner);
    }
}

bool readSnapshotWorldObjects(Reader& r, PacketSnapshot& p) {
    std::uint8_t nGr = 0;
    if (!r.u8(nGr) || nGr > 32) return false;
    p.grenades.resize(nGr);
    for (std::size_t i = 0; i < nGr; ++i) {
        Grenade& g = p.grenades[i];
        std::uint8_t type = 0;
        if (!r.vec3(g.pos) || !r.vec3(g.vel) || !r.u8(type) || !r.f(g.fuse) || !r.b(g.fromEnemy) || !r.b(g.resting) ||
            !r.f(g.spin)) {
            return false;
        }
        g.kind = type;
        if (g.kind == GRENADE_BOLT) {
            std::uint8_t boltBits = 0;
            if (!r.u8(boltBits)) return false;
            g.boltEffect = static_cast<std::uint8_t>(boltBits & 0x7Fu);
            g.helmetPenetration = (boltBits & 0x80u) != 0u;
        }
    }

    std::uint8_t nSm = 0;
    if (!r.u8(nSm) || nSm > 16) return false;
    p.smoke.resize(nSm);
    for (std::size_t i = 0; i < nSm; ++i) {
        if (!r.vec3(p.smoke[i].pos) || !r.f(p.smoke[i].age) || !r.f(p.smoke[i].duration) || !r.f(p.smoke[i].radius)) return false;
    }

    if (!r.u32(p.barrelsStandingMask)) return false;

    std::uint8_t nLt = 0;
    if (!r.u8(nLt) || nLt > 64) return false;
    p.loot.resize(nLt);
    for (std::size_t i = 0; i < nLt; ++i) {
        std::uint8_t type = 0, meta = 0;
        if (!r.u8(type) || !r.u8(meta) || !r.vec3(p.loot[i].pos) || !r.f(p.loot[i].age)) return false;
        p.loot[i].kind = type;
        p.loot[i].rarity = static_cast<LootRarity>(meta & 0x03u);
        p.loot[i].weapon = static_cast<int>((meta >> 2) & 0x3Fu) - 1;
        p.loot[i].seed = 0;
        if (type == LOOT_RENTAL_WEAPON && !r.u32(p.loot[i].seed)) return false;
    }

    std::uint8_t nHm = 0;
    if (!r.u8(nHm) || nHm > 16) return false;
    p.helmets.resize(nHm);
    for (std::size_t i = 0; i < nHm; ++i) {
        if (!r.vec3(p.helmets[i].pos) || !r.f(p.helmets[i].rot)) return false;
    }

    std::uint8_t nFp = 0;
    if (!r.u8(nFp) || nFp > 8) return false;
    p.firePatches.resize(nFp);
    for (std::size_t i = 0; i < nFp; ++i) {
        std::uint8_t rad10 = 0, age10 = 0, dur10 = 0;
        if (!r.vec3(p.firePatches[i].pos) || !r.u8(rad10) || !r.u8(age10) || !r.u8(dur10)) return false;
        p.firePatches[i].radius = unpackTenths8(rad10);
        p.firePatches[i].age = unpackTenths8(age10);
        p.firePatches[i].duration = unpackTenths8(dur10);
    }

    std::uint8_t nWo = 0;
    if (!r.u8(nWo) || nWo > 24) return false;
    p.worldObjects.resize(nWo);
    for (std::size_t i = 0; i < nWo; ++i) {
        WorldObject& wo = p.worldObjects[i];
        std::uint8_t type = 0, chg = 0, arm10 = 0, trig = 0;
        std::int16_t yaw16 = 0;
        if (!r.u8(type) || !r.i8(wo.owner) || !r.vec3(wo.pos) || !r.i16(yaw16) || !r.u8(chg) ||
            !r.u16(wo.usedMask) || !r.u8(arm10) || !r.u8(trig)) {
            return false;
        }
        wo.kind = static_cast<WorldObjectKind>(type);
        wo.yaw = unpackAngle16(yaw16);
        wo.charges = chg;
        wo.armRem = unpackTenths8(arm10);
        wo.triggerRem = trig > 0 ? static_cast<float>(trig - 1) * 0.01f : -1.0f;
    }

    std::uint8_t nPi = 0;
    if (!r.u8(nPi) || nPi > MAX_COOP_PLAYERS) return false;
    p.pings.resize(nPi);
    for (std::size_t i = 0; i < nPi; ++i) {
        WorldPing& pi = p.pings[i];
        std::uint8_t type = 0, age10 = 0, dur10 = 0;
        std::int16_t idx = -1;
        if (!r.u8(type) || !r.i8(pi.player) || !r.vec3(pi.pos) || !r.i16(idx) || !r.u8(age10) || !r.u8(dur10)) return false;
        pi.kind = static_cast<PingKind>(type);
        pi.targetIndex = idx;
        pi.age = unpackTenths8(age10);
        pi.duration = unpackTenths8(dur10);
    }

    std::uint8_t nMt = 0;
    if (!r.u8(nMt) || nMt > 8) return false;
    p.mortarTargets.resize(nMt);
    for (std::size_t i = 0; i < nMt; ++i) {
        MortarTarget& mt = p.mortarTargets[i];
        std::uint8_t rem10 = 0, dur10 = 0, rad10 = 0;
        if (!r.vec3(mt.pos) || !r.u8(rem10) || !r.u8(dur10) || !r.u8(rad10) || !r.i8(mt.owner)) return false;
        mt.remaining = unpackTenths8(rem10);
        mt.duration = unpackTenths8(dur10);
        mt.radius = unpackTenths8(rad10);
    }
    return true;
}

void writeSnapshotBosses(Writer& w, const PacketSnapshot& p, const SnapshotFlags& f) {
    // Boss Offensive Phase 1: active Sentry Guns (only if !empty -> 0 extra bytes without Technician!).
    if (f.hasSentries) {
        const std::uint8_t nS = static_cast<std::uint8_t>(std::min<std::size_t>(p.sentries.size(), 9));
        w.u8(nS);
        for (std::size_t i = 0; i < nS; ++i) {
            const SentryState& s = p.sentries[i];
            w.u16(s.id);
            w.i8(static_cast<std::int8_t>(std::clamp(s.ownerEngineer, -1, 127)));
            w.vec3(s.pos);
            w.i16(packAngle16(s.yaw));
            w.i16(packAngle16(s.pitch));
            w.u16(packTenths16(s.health));
            w.u16(packTenths16(s.healthMax));
            const std::uint8_t zEnc = static_cast<std::uint8_t>(std::clamp(s.targetPlayer + 1, 0, 15));
            const std::uint8_t pEnc = static_cast<std::uint8_t>(std::clamp(s.prioPlayerId + 1, 0, 15));
            w.u8(static_cast<std::uint8_t>((s.laserOn ? 1u : 0u) | (s.prioActive ? 2u : 0u)));
            w.u8(static_cast<std::uint8_t>((zEnc & 0x0Fu) | ((pEnc & 0x0Fu) << 4)));
            w.u8(static_cast<std::uint8_t>(packNorm4(s.hitFlash) | (packNorm4(s.muzzleFlash) << 4)));
            w.u8(packNorm8(s.deployFraction));
            if (s.laserOn) {
                const Vec3 dl = s.laserEnd - s.pos;
                w.i16(static_cast<std::int16_t>(std::clamp(std::lround(dl.x * 100.0f), -32767l, 32767l)));
                w.i16(static_cast<std::int16_t>(std::clamp(std::lround(dl.y * 100.0f), -32767l, 32767l)));
                w.i16(static_cast<std::int16_t>(std::clamp(std::lround(dl.z * 100.0f), -32767l, 32767l)));
            }
        }
    }

    // Phase 2 BIG BOSS: boss blackout hack & compact VexState (0 bytes when inactive).
    if (f.hasBossBlackout) {
        w.u8(packTenths8(p.waves.bossBlackoutRemaining));
    }
    if (f.hasVex) {
        const VexState& vx = p.vex;
        const bool napalmOn = vx.napalmActive || vx.napalmRem > 0.01f;
        w.i16(vx.soldierIndex);
        const std::uint8_t vFlags = static_cast<std::uint8_t>((vx.phase & 0x03u) | (vx.overheated ? 4u : 0u) |
                                                              (vx.shieldActive ? 8u : 0u) | (vx.landingActive ? 16u : 0u) |
                                                              (vx.jumpActive ? 32u : 0u) | (vx.warnLaserActive ? 64u : 0u) |
                                                              (vx.rocketLaserActive ? 128u : 0u));
        const std::uint8_t vFlags2 = static_cast<std::uint8_t>((vx.moduleMask & 0x0Fu) | (vx.flareActive ? 16u : 0u) |
                                                               (napalmOn ? 32u : 0u));
        w.u8(vFlags);
        w.u8(vFlags2);
        w.f(vx.health);
        w.f(vx.healthMax);
        // v13: VEX shield & shieldMax as 1-HP u16 (up to 65535 HP -> no 6500 cap in 10-player co-op!).
        const std::uint16_t sh1 = static_cast<std::uint16_t>(
            vx.shield > 0.0f ? std::clamp(std::lround(std::clamp(vx.shield, 0.0f, 65535.0f)), 1l, 65535l) : 0l);
        const std::uint16_t shMax1 = static_cast<std::uint16_t>(
            std::clamp(std::lround(std::clamp(vx.shieldMax, 0.0f, 65535.0f)), 0l, 65535l));
        w.u16(sh1);
        w.u16(shMax1);
        if (vx.warnLaserActive) {
            w.pos16(vx.warnLaserFrom);
            w.pos16(vx.warnLaserTo);
        }
        if (vx.rocketLaserActive) {
            for (int i = 0; i < 3; ++i) w.pos16(vx.rocketTargets[static_cast<std::size_t>(i)]);
        }
        if (vx.flareActive) {
            w.pos16(vx.flarePos);
        }
        if (napalmOn) {
            w.pos16(vx.napalmStart);
            w.pos16(vx.napalmEnd);
            w.u8(packTenths8(vx.napalmRem));
        }
    }
}

bool readSnapshotBosses(Reader& r, PacketSnapshot& p, const SnapshotFlags& f) {
    p.sentries.clear();
    if (f.hasSentries) {
        std::uint8_t nS = 0;
        if (!r.u8(nS) || nS > 9) return false;
        p.sentries.resize(nS);
        for (std::size_t i = 0; i < nS; ++i) {
            SentryState& s = p.sentries[i];
            std::int8_t own = -1;
            std::int16_t yaw16 = 0, pitch16 = 0;
            std::uint16_t hp10 = 0, hpMax10 = 0;
            std::uint8_t sf = 0, zp = 0, anim = 0, dep8 = 0;
            if (!r.u16(s.id) || !r.i8(own) || !r.vec3(s.pos) || !r.i16(yaw16) || !r.i16(pitch16) ||
                !r.u16(hp10) || !r.u16(hpMax10) || !r.u8(sf) || !r.u8(zp) || !r.u8(anim) || !r.u8(dep8)) {
                return false;
            }
            s.ownerEngineer = own;
            s.yaw = unpackAngle16(yaw16);
            s.pitch = unpackAngle16(pitch16);
            s.health = unpackTenths16(hp10);
            s.healthMax = unpackTenths16(hpMax10);
            s.laserOn = (sf & 1u) != 0u;
            s.prioActive = (sf & 2u) != 0u;
            s.targetPlayer = static_cast<int>(zp & 0x0Fu) - 1;
            s.prioPlayerId = static_cast<int>((zp >> 4) & 0x0Fu) - 1;
            s.hitFlash = unpackNorm4(anim);
            s.muzzleFlash = unpackNorm4(static_cast<std::uint8_t>(anim >> 4));
            s.deployFraction = unpackNorm8(dep8);
            if (s.laserOn) {
                std::int16_t dx = 0, dy = 0, dz = 0;
                if (!r.i16(dx) || !r.i16(dy) || !r.i16(dz)) return false;
                s.laserEnd = s.pos + Vec3{static_cast<float>(dx) * 0.01f, static_cast<float>(dy) * 0.01f,
                                          static_cast<float>(dz) * 0.01f};
            }
        }
    }

    if (f.hasBossBlackout) {
        std::uint8_t bb10 = 0;
        if (!r.u8(bb10)) return false;
        p.waves.bossBlackoutRemaining = unpackTenths8(bb10);
    }
    if (f.hasVex) {
        VexState& vx = p.vex;
        vx.active = true;
        std::uint8_t vFlags = 0, vFlags2 = 0;
        std::uint16_t sh1 = 0, shMax1 = 0;
        if (!r.i16(vx.soldierIndex) || !r.u8(vFlags) || !r.u8(vFlags2) || !r.f(vx.health) ||
            !r.f(vx.healthMax) || !r.u16(sh1) || !r.u16(shMax1)) {
            return false;
        }
        vx.phase = static_cast<std::uint8_t>(vFlags & 0x03u);
        vx.overheated = (vFlags & 4u) != 0u;
        vx.shieldActive = (vFlags & 8u) != 0u;
        vx.landingActive = (vFlags & 16u) != 0u;
        vx.jumpActive = (vFlags & 32u) != 0u;
        vx.warnLaserActive = (vFlags & 64u) != 0u;
        vx.rocketLaserActive = (vFlags & 128u) != 0u;
        vx.moduleMask = static_cast<std::uint8_t>(vFlags2 & 0x0Fu);
        vx.flareActive = (vFlags2 & 16u) != 0u;
        vx.napalmActive = (vFlags2 & 32u) != 0u;
        vx.shield = static_cast<float>(sh1);
        vx.shieldMax = static_cast<float>(shMax1);
        if (vx.warnLaserActive) {
            if (!r.pos16(vx.warnLaserFrom) || !r.pos16(vx.warnLaserTo)) return false;
        }
        if (vx.rocketLaserActive) {
            for (int i = 0; i < 3; ++i) {
                if (!r.pos16(vx.rocketTargets[static_cast<std::size_t>(i)])) return false;
            }
        }
        if (vx.flareActive && !r.pos16(vx.flarePos)) return false;
        if (vx.napalmActive) {
            std::uint8_t nap10 = 0;
            if (!r.pos16(vx.napalmStart) || !r.pos16(vx.napalmEnd) || !r.u8(nap10)) return false;
            vx.napalmRem = unpackTenths8(nap10);
        }
    }
    return true;
}

void writeSnapshotSpectator(Writer& w, const SpectatorState& sp) {
    // Optional 1st-person spectator block (only for bled-out players; 0 extra bytes for living players).
    if (!sp.active || sp.slot < 0 || sp.slot >= MAX_COOP_PLAYERS) return;
    const PlayerState& ps = sp.player;
    w.u8(static_cast<std::uint8_t>(sp.slot));
    writePlayerCompact(w, ps);
    w.u8(packNorm8(ps.mantleRatio));
    w.u8(packNorm8(ps.inspect / INSPECT_DURATION));
    w.u8(packNorm8(ps.breath));
    w.u8(static_cast<std::uint8_t>((ps.holdingBreath ? 1u : 0u) | (ps.breathExhausted > 0.01f ? 2u : 0u) |
                                   (ps.mortarTargetValid ? 4u : 0u)));
    if (ps.mortarAiming) w.vec3(ps.mortarTargetPos);

    const std::uint8_t sNw = static_cast<std::uint8_t>(std::clamp(sp.weaponCount, 2, STATE_WEAPON_SLOTS));
    w.u8(static_cast<std::uint8_t>(std::clamp(sp.activeWeapon, 0, static_cast<int>(sNw) - 1)));
    w.u8(sNw);
    for (int i = 0; i < sNw; ++i) writeWeaponShort(w, sp.weaponSlots[static_cast<std::size_t>(i)]);

    const WeaponState& sw = sp.weapon;
    w.u8(packTenths8(sw.spreadDeg));
    w.u8(packNorm8(sw.muzzleFlash));
    w.u8(packNorm8(sw.muzzleFlashStrength / 1.5f));
    w.i32(sw.shotNumber);
    w.u8(packNorm8(sw.pumpRatio));
    w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(sw.reloadTime, 0.0f, 655.0f) * 100.0f), 0l, 65535l)));
    w.u8(packNorm8(sw.chamberRatio));
    w.u8(packNorm8(sw.bipodRatio));
    w.u8(static_cast<std::uint8_t>((sw.bipodDeployed ? 1u : 0u) | (sw.laserOn ? 2u : 0u)));

    const ViewState& sv = sp.view;
    w.u8(packPhase8(sv.bobPhase));
    w.u8(packNorm8(sv.bobStrength));
    w.i16(packAngle16(sv.swayYaw));
    w.i16(packAngle16(sv.swayPitch));
    w.u8(packNorm8(sv.weaponKick / 3.0f));
    w.u8(packNorm8(sv.cameraKick / 3.0f));
    w.i8(static_cast<std::int8_t>(std::clamp(std::lround(std::clamp(sv.cameraRoll, -3.0f, 3.0f) / 3.0f * 127.0f), -127l, 127l)));
    w.u8(packNorm8(sv.landing));
}

bool readSnapshotSpectator(Reader& r, SpectatorState& sp) {
    sp = SpectatorState{};
    if (r.pos >= r.end) return true;
    std::uint8_t sSlot = 0;
    if (!r.u8(sSlot) || sSlot >= MAX_COOP_PLAYERS) return false;
    sp.active = true;
    sp.slot = static_cast<int>(sSlot);
    if (!readPlayerCompact(r, sp.player)) return false;

    std::uint8_t climb8 = 0, insp8 = 0, breath8 = 0, povFlags = 0;
    if (!r.u8(climb8) || !r.u8(insp8) || !r.u8(breath8) || !r.u8(povFlags)) return false;
    sp.player.mantleRatio = unpackNorm8(climb8);
    sp.player.inspect = unpackNorm8(insp8) * INSPECT_DURATION;
    sp.player.breath = unpackNorm8(breath8);
    sp.player.holdingBreath = (povFlags & 1u) != 0u;
    sp.player.breathExhausted = (povFlags & 2u) != 0u ? 1.0f : 0.0f;
    sp.player.mortarTargetValid = (povFlags & 4u) != 0u;
    if (sp.player.mortarAiming && !r.vec3(sp.player.mortarTargetPos)) return false;

    std::uint8_t sAct = 0, sNw = 2;
    if (!r.u8(sAct) || !r.u8(sNw) || sNw < 2 || sNw > STATE_WEAPON_SLOTS || sAct >= sNw) return false;
    for (int i = 0; i < sNw; ++i) {
        if (!readWeaponShort(r, sp.weaponSlots[static_cast<std::size_t>(i)])) return false;
    }
    sp.activeWeapon = sAct;
    sp.weaponCount = sNw;
    sp.weapon = sp.weaponSlots[sAct];
    sp.stowedWeapon = sp.weaponSlots[static_cast<std::size_t>((sAct + 1) % sNw)];

    std::uint8_t spr10 = 0, flash8 = 0, str8 = 0, pump8 = 0, chamb8 = 0, bip8 = 0, wsFlags = 0;
    std::uint16_t rlTime100 = 0;
    if (!r.u8(spr10) || !r.u8(flash8) || !r.u8(str8) || !r.i32(sp.weapon.shotNumber) || !r.u8(pump8) ||
        !r.u16(rlTime100) || !r.u8(chamb8) || !r.u8(bip8) || !r.u8(wsFlags)) {
        return false;
    }
    sp.weapon.spreadDeg = unpackTenths8(spr10);
    sp.weapon.muzzleFlash = unpackNorm8(flash8);
    sp.weapon.muzzleFlashStrength = unpackNorm8(str8) * 1.5f;
    sp.weapon.pumpRatio = unpackNorm8(pump8);
    sp.weapon.reloadTime = static_cast<float>(rlTime100) * 0.01f;
    sp.weapon.chamberRatio = unpackNorm8(chamb8);
    sp.weapon.bipodRatio = unpackNorm8(bip8);
    sp.weapon.bipodDeployed = (wsFlags & 1u) != 0u;
    sp.weapon.laserOn = (wsFlags & 2u) != 0u;
    sp.weaponSlots[sAct] = sp.weapon;

    std::uint8_t bobP8 = 0, bobS8 = 0, wKick8 = 0, kKick8 = 0, land8 = 0;
    std::int16_t swY16 = 0, swP16 = 0;
    std::int8_t kRoll8 = 0;
    if (!r.u8(bobP8) || !r.u8(bobS8) || !r.i16(swY16) || !r.i16(swP16) || !r.u8(wKick8) || !r.u8(kKick8) ||
        !r.i8(kRoll8) || !r.u8(land8)) {
        return false;
    }
    sp.view.bobPhase = unpackPhase8(bobP8);
    sp.view.bobStrength = unpackNorm8(bobS8);
    sp.view.swayYaw = unpackAngle16(swY16);
    sp.view.swayPitch = unpackAngle16(swP16);
    sp.view.weaponKick = unpackNorm8(wKick8) * 3.0f;
    sp.view.cameraKick = unpackNorm8(kKick8) * 3.0f;
    sp.view.cameraRoll = (static_cast<float>(kRoll8) / 127.0f) * 3.0f;
    sp.view.landing = unpackNorm8(land8);
    return true;
}

void writeSnapshotPvp(Writer& w, const PvpState& pvp) {
    const bool hasBlip = pvp.enemyShotBlipTimer > 0.01f;
    const std::uint8_t flags =
        static_cast<std::uint8_t>((static_cast<std::uint8_t>(pvp.phase) & 0x07u) |
                                  (pvp.mirrorRandom ? 8u : 0u) | (pvp.captureContested ? 16u : 0u) |
                                  (pvp.sidesSwapped ? 32u : 0u) | (pvp.killerHeadshot ? 64u : 0u) |
                                  (hasBlip ? 128u : 0u));
    w.u8(flags);
    w.u8(pvp.round);
    w.u8(pvp.roundsToWin);
    w.u8(pvp.score[0]);
    w.u8(pvp.score[1]);
    w.u8(pvp.deaths[0]);
    w.u8(pvp.deaths[1]);
    w.u16(packTenths16(pvp.timer));
    w.u8(packNorm8(pvp.captureProgress));
    w.i8(pvp.captureHolder);
    w.i8(pvp.roundWinner);
    w.i8(pvp.matchWinner);
    w.u8(static_cast<std::uint8_t>(pvp.roundReason));
    w.i8(pvp.killerSlot);
    w.i8(pvp.killerWeapon);
    w.u8(static_cast<std::uint8_t>(pvp.killerSource));
    w.u16(packTenths16(pvp.killerRemainingHp));
    if (hasBlip) {
        w.u8(packTenths8(pvp.enemyShotBlipTimer));
        w.i16(packAngle16(pvp.enemyShotBlipYaw));
    }
}

bool readSnapshotPvp(Reader& r, PvpState& pvp, bool hasPvp) {
    pvp = PvpState{};
    if (!hasPvp) return true;
    pvp.active = true;
    std::uint8_t flags = 0, cap8 = 0, reason = 0, ksrc = 0;
    std::uint16_t timer10 = 0, khp10 = 0;
    if (!r.u8(flags) || !r.u8(pvp.round) || !r.u8(pvp.roundsToWin) || !r.u8(pvp.score[0]) || !r.u8(pvp.score[1]) ||
        !r.u8(pvp.deaths[0]) || !r.u8(pvp.deaths[1]) || !r.u16(timer10) || !r.u8(cap8) ||
        !r.i8(pvp.captureHolder) || !r.i8(pvp.roundWinner) || !r.i8(pvp.matchWinner) || !r.u8(reason) ||
        !r.i8(pvp.killerSlot) || !r.i8(pvp.killerWeapon) || !r.u8(ksrc) || !r.u16(khp10)) {
        return false;
    }
    pvp.phase = static_cast<PvpPhase>(flags & 0x07u);
    pvp.mirrorRandom = (flags & 8u) != 0u;
    pvp.captureContested = (flags & 16u) != 0u;
    pvp.sidesSwapped = (flags & 32u) != 0u;
    pvp.killerHeadshot = (flags & 64u) != 0u;
    pvp.timer = unpackTenths16(timer10);
    pvp.captureProgress = unpackNorm8(cap8);
    pvp.roundReason = static_cast<PvpRoundReason>(reason);
    pvp.killerSource = static_cast<KillSource>(ksrc);
    pvp.killerRemainingHp = unpackTenths16(khp10);
    if ((flags & 128u) != 0u) {
        std::uint8_t bt8 = 0;
        std::int16_t by16 = 0;
        if (!r.u8(bt8) || !r.i16(by16)) return false;
        pvp.enemyShotBlipTimer = unpackTenths8(bt8);
        pvp.enemyShotBlipYaw = unpackAngle16(by16);
    }
    return true;
}

} // namespace

std::vector<std::uint8_t> packSnapshot(const PacketSnapshot& p) {
    Writer w(PacketKind::Snapshot);
    w.u32(p.serverTick);
    w.u32(p.ackedSeq);

    const SnapshotFlags f{p.waves.bossBlackoutRemaining > 0.01f, p.vex.active, !p.sentries.empty(), p.pvp.active};
    writeSnapshotWaves(w, p, f);
    // Own player (v9 compact: 0..1 fractions as u8, HP/armor/bleedout as u16*10 -> saves 37 B for MTU < 1350 B)
    writePlayerCompact(w, p.player);
    writeSnapshotWeaponsAndStats(w, p);
    writeSnapshotTeammates(w, p.teammates);
    writeSnapshotEnemies(w, p.enemies, p.hasEnemyBatch);
    writeSnapshotWorldObjects(w, p);
    writeSnapshotBosses(w, p, f);
    if (f.hasPvp) writeSnapshotPvp(w, p.pvp);
    writeSnapshotSpectator(w, p.spectator);
    return w.buf;
}

bool unpackSnapshot(const std::uint8_t* data, std::size_t size, PacketSnapshot& p) {
    Reader r(data, size, PacketKind::Snapshot);
    if (!r.u32(p.serverTick) || !r.u32(p.ackedSeq)) return false;

    SnapshotFlags f;
    if (!readSnapshotWaves(r, p, f)) return false;
    if (!readPlayerCompact(r, p.player)) return false;
    if (!readSnapshotWeaponsAndStats(r, p)) return false;
    if (!readSnapshotTeammates(r, p.teammates)) return false;
    if (!readSnapshotEnemies(r, p.enemies, p.hasEnemyBatch)) return false;
    if (!readSnapshotWorldObjects(r, p)) return false;
    if (!readSnapshotBosses(r, p, f)) return false;
    if (!readSnapshotPvp(r, p.pvp, f.hasPvp)) return false;
    return readSnapshotSpectator(r, p.spectator);
}

std::vector<std::uint8_t> packFieldKsWorld(const PacketFieldKsWorld& p) {
    Writer w(PacketKind::FieldKsWorld);
    w.u32(p.serverTick);
    const bool field = hasFieldExtraWorld(p.world.field);
    const bool air = hasKsAirstrikeWorld(p.world.airstrike);
    const bool tur = hasKsTurretWorld(p.world.turret);
    const bool jugg = hasKsJuggernautWorld(p.world.juggernaut);
    const bool k9 = hasKsK9World(p.world.k9);
    w.u8(static_cast<std::uint8_t>((field ? 1u : 0u) | (air ? 2u : 0u) | (tur ? 4u : 0u) | (jugg ? 8u : 0u) |
                                   (k9 ? 16u : 0u)));
    if (field) writeFieldExtraWorld(w, p.world.field);
    if (air) writeKsAirstrikeWorld(w, p.world.airstrike);
    if (tur) writeKsTurretWorld(w, p.world.turret);
    if (jugg) writeKsJuggernautWorld(w, p.world.juggernaut);
    if (k9) writeKsK9World(w, p.world.k9);
    return w.buf;
}

bool unpackFieldKsWorld(const std::uint8_t* data, std::size_t size, PacketFieldKsWorld& p) {
    Reader r(data, size, PacketKind::FieldKsWorld);
    p = PacketFieldKsWorld{};
    std::uint8_t mask = 0;
    if (!r.u32(p.serverTick) || !r.u8(mask)) return false;
    if ((mask & 1u) != 0u && !readFieldExtraWorld(r, p.world.field)) return false;
    if ((mask & 2u) != 0u && !readKsAirstrikeWorld(r, p.world.airstrike)) return false;
    if ((mask & 4u) != 0u && !readKsTurretWorld(r, p.world.turret)) return false;
    if ((mask & 8u) != 0u && !readKsJuggernautWorld(r, p.world.juggernaut)) return false;
    if ((mask & 16u) != 0u && !readKsK9World(r, p.world.k9)) return false;
    return r.ok;
}

std::vector<std::uint8_t> packOverdriveWorld(const PacketOverdriveWorld& p) {
    Writer w(PacketKind::OverdriveWorld);
    w.u32(p.serverTick);
    const OverdriveWorldState& ow = p.world;
    const OverdrivePlayerState& op = p.player;
    const bool hasEvac = ow.evacActive || ow.evacSucceeded;
    const bool hasMutEvent = ow.mutators[0] != ChaosMutator::None || ow.mutators[1] != ChaosMutator::None ||
                             ow.midWaveEvent != MidWaveEvent::None;
    const bool hasPlayer = hasOverdrivePlayer(op);
    const std::uint8_t mask = static_cast<std::uint8_t>(
        (ow.active ? 1u : 0u) | (ow.evacVoteActive ? 2u : 0u) | (hasEvac ? 4u : 0u) |
        (hasMutEvent ? 8u : 0u) | (ow.crateActive ? 16u : 0u) | (ow.duelActive ? 32u : 0u) |
        (!ow.teammateVisuals.empty() ? 64u : 0u) | (hasPlayer ? 128u : 0u));
    w.u8(mask);

    if (ow.evacVoteActive) {
        w.u16(packTenths16(ow.evacVoteRemaining));
        w.u16(ow.voteEvacMask);
        w.u16(ow.voteOverdriveMask);
    }
    if (hasEvac) {
        w.u8(static_cast<std::uint8_t>((ow.evacActive ? 1u : 0u) | (ow.evacHolding ? 2u : 0u) |
                                       (ow.evacSucceeded ? 4u : 0u)));
        w.u16(packTenths16(ow.evacRemaining));
        w.pos16(ow.evacZonePos);
        w.u8(packTenths8(ow.evacZoneRadius));
    }
    if (hasMutEvent) {
        w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(ow.mutators[0]) & 0x0Fu) |
                                       ((static_cast<std::uint8_t>(ow.mutators[1]) & 0x0Fu) << 4)));
        w.u8(static_cast<std::uint8_t>(ow.midWaveEvent));
        w.u16(packTenths16(ow.midWaveRemaining));
    }
    if (ow.crateActive) {
        w.u8(static_cast<std::uint8_t>((ow.crateOpening ? 1u : 0u) |
                                       ((static_cast<std::uint8_t>(ow.crateOutcome) & 0x0Fu) << 1)));
        w.i8(ow.crateOpener);
        w.u8(packTenths8(ow.crateRouletteRemaining));
        w.pos16(ow.cratePos);
    }
    if (ow.duelActive) {
        w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(ow.duelKind) & 0x0Fu) |
                                       ((static_cast<std::uint8_t>(ow.duelReward) & 0x0Fu) << 4)));
        w.u16(packTenths16(ow.duelRemaining));
        w.u16(ow.duelSoloTarget);
        for (int i = 0; i < 3; ++i) {
            const DuelLeaderEntry& e = ow.duelTop3[static_cast<std::size_t>(i)];
            w.i8(e.slot);
            w.u16(e.score);
        }
    }
    if (!ow.teammateVisuals.empty()) {
        const std::uint8_t nTv =
            static_cast<std::uint8_t>(std::min<std::size_t>(ow.teammateVisuals.size(), MAX_COOP_PLAYERS));
        w.u8(nTv);
        for (std::uint8_t i = 0; i < nTv; ++i) {
            const OverdriveTeammateVisual& v = ow.teammateVisuals[i];
            w.u8(static_cast<std::uint8_t>((v.slot & 0x0Fu) |
                                           ((static_cast<std::uint8_t>(v.tempWeapon) & 0x0Fu) << 4)));
            w.u8(static_cast<std::uint8_t>((v.crownStacks & 0x1Fu) | (v.godMode ? 32u : 0u) |
                                           (v.aggroMagnet ? 64u : 0u) | (v.hudDisrupted ? 128u : 0u)));
            w.u8(v.roundDuelWins);
            w.u8(v.roundMysteryCrates);
            w.u8(v.roundMaxCrownStacks);
        }
    }
    if (hasPlayer) {
        // Pack 11 upgrade tiers (2 bits each -> 22 bits in 3 bytes); bit 22 flags active WeaponRoulette seed.
        std::uint32_t tierBits = 0u;
        for (int i = 0; i < RUN_UPGRADE_COUNT; ++i) {
            const std::uint32_t t = static_cast<std::uint32_t>(std::min<int>(op.upgradeTiers[static_cast<std::size_t>(i)], RUN_UPGRADE_MAX_TIER));
            tierBits |= (t << (i * 2));
        }
        const bool hasRoulette = op.rouletteSeed != 0u;
        if (hasRoulette) tierBits |= (1u << 22);
        w.u8(static_cast<std::uint8_t>(tierBits & 0xFFu));
        w.u8(static_cast<std::uint8_t>((tierBits >> 8) & 0xFFu));
        w.u8(static_cast<std::uint8_t>((tierBits >> 16) & 0xFFu));

        const bool hasPrompt = op.promptKind != OverdrivePromptKind::None;
        const bool hasTempWep = op.tempWeapon != OverdriveTempWeapon::None;
        const bool hasGod = op.godModeRemaining > 0.01f;
        const bool hasHudDis = op.hudDisruptRemaining > 0.01f;
        const bool hasAggro = op.aggroMagnetRemaining > 0.01f;
        w.u8(static_cast<std::uint8_t>((op.freeSelfRevive ? 1u : 0u) | (op.tacticalNukeArmed ? 2u : 0u) |
                                       (op.killTaxActive ? 4u : 0u) | (hasPrompt ? 8u : 0u) |
                                       (hasTempWep ? 16u : 0u) | (hasGod ? 32u : 0u) |
                                       (hasHudDis ? 64u : 0u) | (hasAggro ? 128u : 0u)));
        w.u8(op.crownStacks);
        if (hasPrompt) {
            w.u8(static_cast<std::uint8_t>(op.promptKind));
            w.u8(op.promptOptions[0]);
            w.u8(op.promptOptions[1]);
            w.u8(op.promptOptions[2]);
            w.u16(packTenths16(op.promptRemaining));
        }
        if (hasTempWep) {
            w.u8(static_cast<std::uint8_t>(op.tempWeapon));
            w.u16(packTenths16(op.tempWeaponRemaining));
        }
        if (hasGod) w.u16(packTenths16(op.godModeRemaining));
        if (hasHudDis) w.u16(packTenths16(op.hudDisruptRemaining));
        if (hasAggro) w.u16(packTenths16(op.aggroMagnetRemaining));
        w.u8(op.roundDuelWins);
        w.u8(op.roundMysteryCrates);
        w.u8(op.roundMaxCrownStacks);
        if (hasRoulette) {
            w.u8(op.rouletteSlot);
            w.u32(op.rouletteSeed);
        }
    }
    return w.buf;
}

bool unpackOverdriveWorld(const std::uint8_t* data, std::size_t size, PacketOverdriveWorld& p) {
    Reader r(data, size, PacketKind::OverdriveWorld);
    p = PacketOverdriveWorld{};
    std::uint8_t mask = 0;
    if (!r.u32(p.serverTick) || !r.u8(mask)) return false;

    OverdriveWorldState& ow = p.world;
    ow.active = (mask & 1u) != 0u;
    ow.evacVoteActive = (mask & 2u) != 0u;

    if (ow.evacVoteActive) {
        std::uint16_t rem10 = 0;
        if (!r.u16(rem10) || !r.u16(ow.voteEvacMask) || !r.u16(ow.voteOverdriveMask)) return false;
        ow.evacVoteRemaining = unpackTenths16(rem10);
    }
    if ((mask & 4u) != 0u) {
        std::uint8_t ef = 0, rad10 = 0;
        std::uint16_t rem10 = 0;
        if (!r.u8(ef) || !r.u16(rem10) || !r.pos16(ow.evacZonePos) || !r.u8(rad10)) return false;
        ow.evacActive = (ef & 1u) != 0u;
        ow.evacHolding = (ef & 2u) != 0u;
        ow.evacSucceeded = (ef & 4u) != 0u;
        ow.evacRemaining = unpackTenths16(rem10);
        ow.evacZoneRadius = unpackTenths8(rad10);
    }
    if ((mask & 8u) != 0u) {
        std::uint8_t mutByte = 0, evByte = 0;
        std::uint16_t rem10 = 0;
        if (!r.u8(mutByte) || !r.u8(evByte) || !r.u16(rem10)) return false;
        const std::uint8_t m0 = mutByte & 0x0Fu;
        const std::uint8_t m1 = (mutByte >> 4) & 0x0Fu;
        if (m0 > CHAOS_MUTATOR_COUNT || m1 > CHAOS_MUTATOR_COUNT || evByte > MID_WAVE_EVENT_COUNT) return false;
        ow.mutators[0] = static_cast<ChaosMutator>(m0);
        ow.mutators[1] = static_cast<ChaosMutator>(m1);
        ow.midWaveEvent = static_cast<MidWaveEvent>(evByte);
        ow.midWaveRemaining = unpackTenths16(rem10);
    }
    if ((mask & 16u) != 0u) {
        ow.crateActive = true;
        std::uint8_t cf = 0, rou10 = 0;
        if (!r.u8(cf) || !r.i8(ow.crateOpener) || !r.u8(rou10) || !r.pos16(ow.cratePos)) return false;
        ow.crateOpening = (cf & 1u) != 0u;
        const std::uint8_t oc = (cf >> 1) & 0x0Fu;
        if (oc > MYSTERY_OUTCOME_COUNT) return false;
        ow.crateOutcome = static_cast<MysteryOutcome>(oc);
        ow.crateRouletteRemaining = unpackTenths8(rou10);
    }
    if ((mask & 32u) != 0u) {
        ow.duelActive = true;
        std::uint8_t dr = 0;
        std::uint16_t rem10 = 0;
        if (!r.u8(dr) || !r.u16(rem10) || !r.u16(ow.duelSoloTarget)) return false;
        const std::uint8_t dk = dr & 0x0Fu;
        const std::uint8_t rew = (dr >> 4) & 0x0Fu;
        if (dk > DUEL_KIND_COUNT || rew > DUEL_REWARD_COUNT) return false;
        ow.duelKind = static_cast<DuelKind>(dk);
        ow.duelReward = static_cast<DuelReward>(rew);
        ow.duelRemaining = unpackTenths16(rem10);
        for (int i = 0; i < 3; ++i) {
            DuelLeaderEntry& e = ow.duelTop3[static_cast<std::size_t>(i)];
            if (!r.i8(e.slot) || !r.u16(e.score)) return false;
        }
    }
    if ((mask & 64u) != 0u) {
        std::uint8_t nTv = 0;
        if (!r.u8(nTv) || nTv > MAX_COOP_PLAYERS) return false;
        ow.teammateVisuals.resize(nTv);
        for (std::uint8_t i = 0; i < nTv; ++i) {
            std::uint8_t b0 = 0, b1 = 0;
            if (!r.u8(b0) || !r.u8(b1)) return false;
            OverdriveTeammateVisual& v = ow.teammateVisuals[i];
            v.slot = b0 & 0x0Fu;
            const std::uint8_t tw = (b0 >> 4) & 0x0Fu;
            if (v.slot >= MAX_COOP_PLAYERS || tw > static_cast<std::uint8_t>(OverdriveTempWeapon::VexCannon)) {
                return false;
            }
            v.tempWeapon = static_cast<OverdriveTempWeapon>(tw);
            v.crownStacks = b1 & 0x1Fu;
            v.godMode = (b1 & 32u) != 0u;
            v.aggroMagnet = (b1 & 64u) != 0u;
            v.hudDisrupted = (b1 & 128u) != 0u;
            if (!r.u8(v.roundDuelWins) || !r.u8(v.roundMysteryCrates) || !r.u8(v.roundMaxCrownStacks)) return false;
        }
    }
    if ((mask & 128u) != 0u) {
        OverdrivePlayerState& op = p.player;
        std::uint8_t t0 = 0, t1 = 0, t2 = 0, pf = 0;
        if (!r.u8(t0) || !r.u8(t1) || !r.u8(t2) || !r.u8(pf) || !r.u8(op.crownStacks)) return false;
        const std::uint32_t tierBits = static_cast<std::uint32_t>(t0) | (static_cast<std::uint32_t>(t1) << 8) |
                                       (static_cast<std::uint32_t>(t2) << 16);
        for (int i = 0; i < RUN_UPGRADE_COUNT; ++i) {
            op.upgradeTiers[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>((tierBits >> (i * 2)) & 0x03u);
        }
        op.freeSelfRevive = (pf & 1u) != 0u;
        op.tacticalNukeArmed = (pf & 2u) != 0u;
        op.killTaxActive = (pf & 4u) != 0u;
        if ((pf & 8u) != 0u) {
            std::uint8_t pk = 0;
            std::uint16_t rem10 = 0;
            if (!r.u8(pk) || !r.u8(op.promptOptions[0]) || !r.u8(op.promptOptions[1]) ||
                !r.u8(op.promptOptions[2]) || !r.u16(rem10)) {
                return false;
            }
            if (pk > static_cast<std::uint8_t>(OverdrivePromptKind::DictatorMutator)) return false;
            op.promptKind = static_cast<OverdrivePromptKind>(pk);
            op.promptRemaining = unpackTenths16(rem10);
        }
        if ((pf & 16u) != 0u) {
            std::uint8_t tw = 0;
            std::uint16_t rem10 = 0;
            if (!r.u8(tw) || !r.u16(rem10) || tw > static_cast<std::uint8_t>(OverdriveTempWeapon::VexCannon)) {
                return false;
            }
            op.tempWeapon = static_cast<OverdriveTempWeapon>(tw);
            op.tempWeaponRemaining = unpackTenths16(rem10);
        }
        if ((pf & 32u) != 0u) {
            std::uint16_t rem10 = 0;
            if (!r.u16(rem10)) return false;
            op.godModeRemaining = unpackTenths16(rem10);
        }
        if ((pf & 64u) != 0u) {
            std::uint16_t rem10 = 0;
            if (!r.u16(rem10)) return false;
            op.hudDisruptRemaining = unpackTenths16(rem10);
        }
        if ((pf & 128u) != 0u) {
            std::uint16_t rem10 = 0;
            if (!r.u16(rem10)) return false;
            op.aggroMagnetRemaining = unpackTenths16(rem10);
        }
        if (!r.u8(op.roundDuelWins) || !r.u8(op.roundMysteryCrates) || !r.u8(op.roundMaxCrownStacks)) return false;
        if ((tierBits & (1u << 22)) != 0u) {
            if (!r.u8(op.rouletteSlot) || !r.u32(op.rouletteSeed)) return false;
        }
    }
    return r.ok;
}

namespace {

std::int8_t packAngle8(float radians, float halfRange) {
    if (!std::isfinite(radians) || halfRange <= 0.0f) return 0;
    float a = std::remainder(radians, 2.0f * PI);
    a = std::clamp(a, -halfRange, halfRange);
    return static_cast<std::int8_t>(std::clamp(std::lround((a / halfRange) * 127.0f), -127l, 127l));
}

float unpackAngle8(std::int8_t v, float halfRange) {
    return (static_cast<float>(v) / 127.0f) * halfRange;
}

} // namespace

std::vector<std::uint8_t> packBaseWorld(const PacketBaseWorld& p) {
    Writer w(PacketKind::BaseWorld);
    w.u32(p.serverTick);
    const FortressWorldState& fw = p.world;
    w.u8(fw.sectorUnlockedMask);
    w.u8(static_cast<std::uint8_t>((fw.sectorLostMask & 0x0Fu) | ((fw.sectorUnlockTokens & 0x0Fu) << 4)));
    w.u16(static_cast<std::uint16_t>(
        std::clamp(std::lround(std::clamp(fw.mainBaseHp, 0.0f, 65535.0f)), 0l, 65535l)));
    w.u16(static_cast<std::uint16_t>(
        std::clamp(std::lround(std::clamp(fw.mainBaseHpMax, 0.0f, 65535.0f)), 0l, 65535l)));
    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        const std::uint16_t hp1 = static_cast<std::uint16_t>(
            std::clamp(std::lround(std::clamp(fw.baseHp[static_cast<std::size_t>(i)], 0.0f, 65535.0f)), 0l, 65535l));
        w.u16(hp1);
    }
    const std::uint8_t baseMeta = static_cast<std::uint8_t>(
        (fw.baseDamagedWaveMask & 0x0Fu) | (fw.baseDestroyed ? 16u : 0u) |
        (fw.mainBaseDamagedWave ? 32u : 0u) | (fw.mainBaseHitFlash ? 64u : 0u));
    w.u8(baseMeta);
    w.u8(static_cast<std::uint8_t>((fw.baseHitFlashMask & 0x0Fu) | ((fw.activeRouteMask & 0x0Fu) << 4)));
    const std::uint8_t forecastMeta = static_cast<std::uint8_t>(
        (fw.nextWaveRouteMask & 0x0Fu) | (fw.nextWaveVex ? 16u : 0u) | (fw.victoryReached ? 32u : 0u) |
        (fw.victoryChoiceActive ? 64u : 0u) | (fw.endlessMode ? 128u : 0u));
    w.u8(forecastMeta);
    w.u16(fw.nextWaveEnemyCount);
    w.u8(fw.nextWaveBomberCount);
    w.u8(fw.nextWaveBossCount);
    if (fw.victoryChoiceActive) {
        w.u16(fw.victoryVoteClaimMask);
        w.u16(fw.victoryVoteEndlessMask);
    }
    w.u16(fw.breakReadyMask);
    const std::uint8_t worldFlags = static_cast<std::uint8_t>(
        (fw.fortificationOnline ? 1u : 0u) | (fw.overchargeActive ? 2u : 0u) | (fw.overchargeNextWave ? 4u : 0u));
    w.u8(worldFlags);

    std::uint8_t nPads = 0;
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        const FortressPadState& pad = fw.pads[static_cast<std::size_t>(i)];
        if (pad.active() || pad.rebuildCooldown > 0.01f) ++nPads;
    }
    w.u8(nPads);
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        const FortressPadState& pad = fw.pads[static_cast<std::size_t>(i)];
        const bool rebuilding = !pad.active() && pad.rebuildCooldown > 0.01f;
        if (!pad.active() && !rebuilding) continue;
        // 11 bytes per active/rebuilding pad -> <= 271 B worst case for all 23 Tier-6 pads!
        // Byte 0: padId (bits 0..4) | tierWire (bits 5..7: 0=empty, 1..6=tier 1..6, 7=rebuilding).
        const std::uint8_t tierWire =
            rebuilding ? 7u : static_cast<std::uint8_t>(std::min<int>(pad.tier, FORTRESS_MAX_TIER));
        w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(i) & 0x1Fu) | ((tierWire & 0x07u) << 5)));
        w.u8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(pad.kind) & 0x0Fu) |
                                       ((static_cast<std::uint8_t>(pad.branch) & 0x03u) << 4) |
                                       ((static_cast<std::uint8_t>(pad.priority) & 0x03u) << 6)));
        const std::uint8_t owner4 = (pad.owner < 0 || pad.owner > 14) ? 15u : static_cast<std::uint8_t>(pad.owner);
        w.u8(static_cast<std::uint8_t>(owner4 | ((pad.fxBits & 0x0Fu) << 4)));
        if (rebuilding) {
            const std::uint16_t cd100 = static_cast<std::uint16_t>(
                std::clamp(std::lround(std::clamp(pad.rebuildCooldown, 0.0f, 600.0f) * 100.0f), 0l, 60000l));
            w.u16(cd100);
            w.u16(0u);
        } else {
            const std::uint16_t hp1 = static_cast<std::uint16_t>(
                std::clamp(std::lround(std::clamp(pad.hp, 0.0f, 65535.0f)), 0l, 65535l));
            const std::uint16_t hpMax1 = static_cast<std::uint16_t>(
                std::clamp(std::lround(std::clamp(pad.hpMax, 0.0f, 65535.0f)), 0l, 65535l));
            w.u16(hp1);
            w.u16(hpMax1);
        }
        w.i8(packAngle8(pad.yaw, PI));
        w.i8(packAngle8(pad.pitch, 0.5f * PI));
        w.u16(pad.kills);
    }
    return w.buf;
}

bool unpackBaseWorld(const std::uint8_t* data, std::size_t size, PacketBaseWorld& p) {
    Reader r(data, size, PacketKind::BaseWorld);
    p = PacketBaseWorld{};
    for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
        p.world.pads[static_cast<std::size_t>(i)].padId = static_cast<std::uint8_t>(i);
    }
    std::uint8_t worldFlags = 0, nPads = 0, baseMeta = 0, flashRoute = 0, secLostTokens = 0, forecastMeta = 0;
    std::uint16_t mainHp1 = 0, mainHpMax1 = 0;
    if (!r.u32(p.serverTick) || !r.u8(p.world.sectorUnlockedMask) || !r.u8(secLostTokens) ||
        !r.u16(mainHp1) || !r.u16(mainHpMax1)) {
        return false;
    }
    p.world.sectorLostMask = static_cast<std::uint8_t>(secLostTokens & 0x0Fu);
    p.world.sectorUnlockTokens = static_cast<std::uint8_t>((secLostTokens >> 4) & 0x0Fu);
    p.world.mainBaseHp = static_cast<float>(mainHp1);
    p.world.mainBaseHpMax = static_cast<float>(mainHpMax1);
    for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
        std::uint16_t hp1 = 0;
        if (!r.u16(hp1)) return false;
        const std::size_t idx = static_cast<std::size_t>(i);
        p.world.baseHp[idx] = static_cast<float>(hp1);
        const bool unlocked = (p.world.sectorUnlockedMask & static_cast<std::uint8_t>(1u << i)) != 0u;
        p.world.baseHpMax[idx] = unlocked ? std::max(4000.0f, static_cast<float>(hp1)) : 0.0f;
    }
    if (!r.u8(baseMeta) || !r.u8(flashRoute) || !r.u8(forecastMeta) ||
        !r.u16(p.world.nextWaveEnemyCount) || !r.u8(p.world.nextWaveBomberCount) || !r.u8(p.world.nextWaveBossCount)) {
        return false;
    }
    p.world.nextWaveRouteMask = static_cast<std::uint8_t>(forecastMeta & 0x0Fu);
    p.world.nextWaveVex = (forecastMeta & 16u) != 0u;
    p.world.victoryReached = (forecastMeta & 32u) != 0u;
    p.world.victoryChoiceActive = (forecastMeta & 64u) != 0u;
    p.world.endlessMode = (forecastMeta & 128u) != 0u;
    if (p.world.victoryChoiceActive) {
        if (!r.u16(p.world.victoryVoteClaimMask) || !r.u16(p.world.victoryVoteEndlessMask)) return false;
    }
    if (!r.u16(p.world.breakReadyMask) || !r.u8(worldFlags) || !r.u8(nPads) || nPads > FORTRESS_PAD_COUNT) {
        return false;
    }
    p.world.baseDamagedWaveMask = static_cast<std::uint8_t>(baseMeta & 0x0Fu);
    p.world.baseDestroyed = (baseMeta & 16u) != 0u;
    p.world.destroyedBaseSector = p.world.baseDestroyed ? static_cast<std::int8_t>(FORTRESS_MAIN_BASE_ID)
                                                        : static_cast<std::int8_t>(-1);
    p.world.mainBaseDamagedWave = (baseMeta & 32u) != 0u;
    p.world.mainBaseHitFlash = (baseMeta & 64u) != 0u;
    p.world.baseHitFlashMask = static_cast<std::uint8_t>(flashRoute & 0x0Fu);
    p.world.activeRouteMask = static_cast<std::uint8_t>((flashRoute >> 4) & 0x0Fu);
    p.world.fortificationOnline = (worldFlags & 1u) != 0u;
    p.world.overchargeActive = (worldFlags & 2u) != 0u;
    p.world.overchargeNextWave = (worldFlags & 4u) != 0u;

    for (std::uint8_t k = 0; k < nPads; ++k) {
        std::uint8_t b0 = 0, b1 = 0, b2 = 0;
        std::uint16_t hpField = 0, hpMaxField = 0, kills = 0;
        std::int8_t yaw8 = 0, pitch8 = 0;
        if (!r.u8(b0) || !r.u8(b1) || !r.u8(b2) || !r.u16(hpField) || !r.u16(hpMaxField) || !r.i8(yaw8) ||
            !r.i8(pitch8) || !r.u16(kills)) {
            return false;
        }
        const std::uint8_t padId = b0 & 0x1Fu;
        if (padId >= FORTRESS_PAD_COUNT) return false;
        const std::uint8_t tierWire = (b0 >> 5) & 0x07u;
        const bool rebuilding = (tierWire == 7u);
        const std::uint8_t tier = rebuilding ? 0u : tierWire;
        if (!rebuilding && tier > FORTRESS_MAX_TIER) return false;
        const std::uint8_t kindRaw = b1 & 0x0Fu;
        const std::uint8_t branchRaw = (b1 >> 4) & 0x03u;
        const std::uint8_t prioRaw = (b1 >> 6) & 0x03u;
        if (kindRaw > STRUCTURE_KIND_COUNT || branchRaw > static_cast<std::uint8_t>(Tier3Branch::PathB)) {
            return false;
        }
        FortressPadState& pad = p.world.pads[static_cast<std::size_t>(padId)];
        pad.padId = padId;
        pad.kind = static_cast<StructureKind>(kindRaw);
        pad.tier = tier;
        pad.branch = static_cast<Tier3Branch>(branchRaw);
        pad.priority = static_cast<TargetPriority>(prioRaw);
        const std::uint8_t owner4 = b2 & 0x0Fu;
        pad.owner = (owner4 == 15u) ? static_cast<std::int8_t>(-1) : static_cast<std::int8_t>(owner4);
        pad.fxBits = static_cast<std::uint8_t>((b2 >> 4) & 0x0Fu);
        if (rebuilding) {
            pad.rebuildCooldown = static_cast<float>(hpField) * 0.01f;
            pad.hp = 0.0f;
            pad.hpMax = 0.0f;
        } else {
            pad.rebuildCooldown = 0.0f;
            pad.hp = static_cast<float>(hpField);
            pad.hpMax = static_cast<float>(hpMaxField);
        }
        pad.yaw = unpackAngle8(yaw8, PI);
        pad.pitch = unpackAngle8(pitch8, 0.5f * PI);
        pad.kills = kills;
    }
    return r.ok;
}

std::vector<std::uint8_t> packEnemyBatch(const PacketEnemyBatch& p) {
    Writer w(PacketKind::EnemyBatch);
    w.u32(p.serverTick);
    const std::uint16_t nEn = static_cast<std::uint16_t>(std::min<std::size_t>(p.enemies.size(), 96));
    w.u16(nEn);
    writeEnemyEntries(w, p.enemies, nEn);
    return w.buf;
}

bool unpackEnemyBatch(const std::uint8_t* data, std::size_t size, PacketEnemyBatch& p) {
    Reader r(data, size, PacketKind::EnemyBatch);
    p = PacketEnemyBatch{};
    std::uint16_t nEn = 0;
    if (!r.u32(p.serverTick) || !r.u16(nEn) || nEn > 96) return false;
    return readEnemyEntries(r, p.enemies, nEn);
}

std::vector<std::uint8_t> packEvent(const PacketEvents& p) {
    Writer w(PacketKind::EventPacket);
    w.u32(p.serverTick);
    w.b(p.hitMarker);
    w.b(p.hitKill);
    w.b(p.hitHead);
    w.b(p.hitArmor);
    w.f(p.damageFlash);

    const std::uint16_t nEv = static_cast<std::uint16_t>(std::min<std::size_t>(p.events.size(), 128));
    w.u16(nEv);
    for (std::size_t i = 0; i < nEv; ++i) {
        const Event& e = p.events[i];
        w.u8(static_cast<std::uint8_t>(e.kind));
        w.vec3(e.pos);
        w.f(e.strength);
        w.f(e.delay);
        w.u8(e.weapon);
        w.vec3(e.normal);
        w.vec3(e.direction);
        w.i32(e.value);
        w.i8(e.player);
    }

    const std::uint8_t nTr = static_cast<std::uint8_t>(std::min<std::size_t>(p.tracers.size(), 48));
    w.u8(nTr);
    for (std::size_t i = 0; i < nTr; ++i) {
        w.vec3(p.tracers[i].from);
        w.vec3(p.tracers[i].to);
        w.b(p.tracers[i].fromPlayer);
    }

    const std::uint8_t nKf = static_cast<std::uint8_t>(std::min<std::size_t>(p.killFeed.size(), 16));
    w.u8(nKf);
    for (std::size_t i = 0; i < nKf; ++i) {
        const KillFeedEntry& k = p.killFeed[i];
        w.u8(static_cast<std::uint8_t>(k.source));
        w.i8(static_cast<std::int8_t>(k.weapon));
        w.u8(static_cast<std::uint8_t>(k.enemy));
        w.b(k.headshot);
        w.b(k.wallbang);
        w.text(k.playerName, 32);
        w.text(k.assistName, 32);
        w.text(k.victimName, 32);
    }

    const std::uint8_t nXp = static_cast<std::uint8_t>(std::min<std::size_t>(p.xp.size(), 16));
    w.u8(nXp);
    for (std::size_t i = 0; i < nXp; ++i) {
        w.u8(static_cast<std::uint8_t>(p.xp[i].kind));
        w.i32(p.xp[i].points);
    }

    const std::uint8_t nAw = static_cast<std::uint8_t>(std::min<std::size_t>(p.awards.size(), 16));
    w.u8(nAw);
    for (std::size_t i = 0; i < nAw; ++i) {
        const AwardPopup& a = p.awards[i];
        w.b(a.streak);
        w.i16(static_cast<std::int16_t>(a.kills));
        w.u8(static_cast<std::uint8_t>(a.medal));
        w.i32(a.xp);
    }

    const std::uint8_t nDm = static_cast<std::uint8_t>(std::min<std::size_t>(p.damage.size(), 8));
    w.u8(nDm);
    for (std::size_t i = 0; i < nDm; ++i) w.f(p.damage[i].yaw);

    const std::uint8_t nDt = static_cast<std::uint8_t>(std::min<std::size_t>(p.detected.size(), 8));
    w.u8(nDt);
    for (std::size_t i = 0; i < nDt; ++i) w.f(p.detected[i].yaw);

    const std::uint8_t nPe = static_cast<std::uint8_t>(std::min<std::size_t>(p.progress.size(), 32));
    w.u8(nPe);
    for (std::size_t i = 0; i < nPe; ++i) {
        const ProgressEvent& f = p.progress[i];
        w.u8(static_cast<std::uint8_t>(f.kind));
        w.u8(static_cast<std::uint8_t>(f.enemy));
        w.u8(static_cast<std::uint8_t>(f.source));
        w.i8(static_cast<std::int8_t>(f.weapon));
        w.u8(static_cast<std::uint8_t>((f.headshot ? 1u : 0u) | (f.hardcore ? 2u : 0u) | (f.pvp ? 4u : 0u)));
        w.i32(f.xp);
        w.i16(static_cast<std::int16_t>(f.wave));
        w.i16(static_cast<std::int16_t>(f.streak));
        w.u8(static_cast<std::uint8_t>(f.medal));
    }
    return w.buf;
}

bool unpackEvent(const std::uint8_t* data, std::size_t size, PacketEvents& p) {
    Reader r(data, size, PacketKind::EventPacket);
    if (!r.u32(p.serverTick) || !r.b(p.hitMarker) || !r.b(p.hitKill) || !r.b(p.hitHead) ||
        !r.b(p.hitArmor) || !r.f(p.damageFlash)) {
        return false;
    }

    std::uint16_t nEv = 0;
    if (!r.u16(nEv) || nEv > 128) return false;
    p.events.resize(nEv);
    for (std::size_t i = 0; i < nEv; ++i) {
        Event& e = p.events[i];
        std::uint8_t type = 0;
        if (!r.u8(type) || !r.vec3(e.pos) || !r.f(e.strength) || !r.f(e.delay) || !r.u8(e.weapon) ||
            !r.vec3(e.normal) || !r.vec3(e.direction) || !r.i32(e.value) || !r.i8(e.player)) {
            return false;
        }
        e.kind = static_cast<EventKind>(type);
    }

    std::uint8_t nTr = 0;
    if (!r.u8(nTr) || nTr > 48) return false;
    p.tracers.resize(nTr);
    for (std::size_t i = 0; i < nTr; ++i) {
        p.tracers[i].age = 0.0f;
        if (!r.vec3(p.tracers[i].from) || !r.vec3(p.tracers[i].to) || !r.b(p.tracers[i].fromPlayer)) return false;
    }

    std::uint8_t nKf = 0;
    if (!r.u8(nKf) || nKf > 16) return false;
    p.killFeed.resize(nKf);
    for (std::size_t i = 0; i < nKf; ++i) {
        KillFeedEntry& k = p.killFeed[i];
        std::uint8_t q = 0, en = 0;
        std::int8_t wep = -1;
        if (!r.u8(q) || !r.i8(wep) || !r.u8(en) || !r.b(k.headshot) || !r.b(k.wallbang) || !r.text(k.playerName, 32) ||
            !r.text(k.assistName, 32) || !r.text(k.victimName, 32)) {
            return false;
        }
        k.source = static_cast<KillSource>(q);
        k.weapon = wep;
        k.enemy = static_cast<EnemyType>(en);
        k.age = 0.0f;
    }

    std::uint8_t nXp = 0;
    if (!r.u8(nXp) || nXp > 16) return false;
    p.xp.resize(nXp);
    for (std::size_t i = 0; i < nXp; ++i) {
        std::uint8_t type = 0;
        if (!r.u8(type) || !r.i32(p.xp[i].points)) return false;
        p.xp[i].kind = static_cast<XpKind>(type);
        p.xp[i].age = 0.0f;
    }

    std::uint8_t nAw = 0;
    if (!r.u8(nAw) || nAw > 16) return false;
    p.awards.resize(nAw);
    for (std::size_t i = 0; i < nAw; ++i) {
        AwardPopup& a = p.awards[i];
        std::int16_t kills = 0;
        std::uint8_t med = 0;
        if (!r.b(a.streak) || !r.i16(kills) || !r.u8(med) || !r.i32(a.xp)) return false;
        a.kills = kills;
        a.medal = static_cast<Medal>(med);
        a.age = 0.0f;
    }

    std::uint8_t nDm = 0;
    if (!r.u8(nDm) || nDm > 8) return false;
    p.damage.resize(nDm);
    for (std::size_t i = 0; i < nDm; ++i) {
        if (!r.f(p.damage[i].yaw)) return false;
        p.damage[i].age = 0.0f;
    }

    std::uint8_t nDt = 0;
    if (!r.u8(nDt) || nDt > 8) return false;
    p.detected.resize(nDt);
    for (std::size_t i = 0; i < nDt; ++i) {
        if (!r.f(p.detected[i].yaw)) return false;
        p.detected[i].age = 0.0f;
    }

    std::uint8_t nPe = 0;
    if (!r.u8(nPe) || nPe > 32) return false;
    p.progress.resize(nPe);
    for (std::size_t i = 0; i < nPe; ++i) {
        ProgressEvent& f = p.progress[i];
        std::uint8_t type = 0, en = 0, q = 0, med = 0, kf = 0;
        std::int8_t wep = -1;
        std::int16_t wave = 0, strk = 0;
        if (!r.u8(type) || !r.u8(en) || !r.u8(q) || !r.i8(wep) || !r.u8(kf) || !r.i32(f.xp) || !r.i16(wave) ||
            !r.i16(strk) || !r.u8(med)) {
            return false;
        }
        f.headshot = (kf & 1u) != 0;
        f.hardcore = (kf & 2u) != 0;
        f.pvp = (kf & 4u) != 0;
        f.kind = static_cast<ProgressEvent::Kind>(type);
        f.enemy = static_cast<EnemyType>(en);
        f.source = static_cast<KillSource>(q);
        f.weapon = wep;
        f.wave = wave;
        f.streak = strk;
        f.medal = static_cast<Medal>(med);
    }
    return true;
}

} // namespace milly
