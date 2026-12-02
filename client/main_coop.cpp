// Main client loop: online account and co-op networking per frame –
// polling account responses, processing co-op packets, round start and end.
#include "client/main_internal.h"

#include "client/account_client.h"
#include "client/coop_client.h"
#include "client/diagnostics.h"
#include "client/effects.h"
#include "client/keys.h"
#include "client/options.h"
#include "client/settings.h"
#include "client/text.h"
#include "core/build.h"
#include "core/frame_rates.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cstdio>

namespace milly::main_internal {

// Poll online account responses from the background thread: login, builds, name, session, ticket.
void pollAccountResponses(AppState& a, double runtime) {
    AccountClient& accountClient = *a.accountClient;
    Progress& onlineP = a.online.netProgress;
    BuildStore& onlineB = a.online.netBuilds;
    onlineP = Progress{};
    onlineB = BuildStore{};
    std::string onlineName;
    if (accountClient.consumeProfileUpdated(&onlineP, &onlineB, &onlineName)) {
        a.switchToOnline(std::move(onlineP), std::move(onlineB), onlineName);
        a.menu->clearAccountPasswords();
        a.ui.message = Tw("Signed in as ") + onlineName;
        a.ui.messageColor = Color{150, 255, 150, 255};
        a.ui.messageUntil = runtime + 3.0;
    }
    if (a.online.autoLoginActive && !accountClient.isWorking() && !accountClient.isLoggedIn()) {
        a.online.autoLoginActive = false;
        // Saved token expired or server unreachable: show login window with reason.
        a.online.accountOpen = true;
        a.online.accountAtStartup = true;
    }
    onlineB = BuildStore{};
    if (a.online.active && accountClient.consumeBuildsCleaned(&onlineB) && !a.wb.open && !a.online.buildsDirty) {
        a.buildStore = std::move(onlineB);
        a.playerLoadout = effectiveLoadout(a.buildStore.current, *a.values, a.lock);
    }
    if (a.online.active && a.online.buildsDirty && (runtime - a.online.buildsDirtySince >= 0.45)) {
        accountClient.saveBuildsAsync(a.buildStore);
        a.online.buildsDirty = false;
    }
    std::string changedName;
    if (accountClient.consumeNameChanged(&changedName)) {
        a.settings.playerName = changedName;
        a.saveSettingsNow();
        a.ui.message = Tw("Username changed to ") + changedName;
        a.ui.messageColor = Color{150, 255, 150, 255};
        a.ui.messageUntil = runtime + 3.5;
    }
    onlineP = Progress{};
    std::string lostReason;
    if (accountClient.consumeSessionLost(&lostReason)) {
        a.switchToOffline();
        a.ui.message = Tw(lostReason);
        a.ui.messageColor = Color{255, 190, 110, 255};
        a.ui.messageUntil = runtime + 6.0;
    }
    const AccountClient::TicketResult ticketRes = accountClient.consumeTicketResult();
    if (ticketRes.ready) {
        if (ticketRes.success) {
            const Loadout lo = effectiveLoadout(a.playerLoadout, *a.values, a.lock);
            const std::uint16_t targetPort =
                ticketRes.udpPort > 0 ? ticketRes.udpPort : static_cast<std::uint16_t>(OFFICIAL_SERVER_PORT);
            a.coop->connect(OFFICIAL_SERVER_HOST, targetPort, accountClient.username(), lo, ticketRes.ticket);
        } else {
            a.online.soloStarting = false;
            a.ui.message = Tw(ticketRes.error);
            a.ui.messageColor = Color{255, 140, 130, 255};
            a.ui.messageUntil = runtime + 6.0;
        }
    }
}

// Co-op networking per frame: progress from server, round start, teammates, lobby, disconnect.
void updateCoopNetwork(AppState& a, double runtime) {
    CoopClient& coop = *a.coop;
    coop.updateNetwork(coop.isInGame() ? a.world.get() : nullptr, runtime);
    PacketProgressSync ps;
    while (coop.consumeProgressSync(ps)) {
        Progress& serverState = a.online.netProgress;
        serverState = Progress{};
        if (progressFromText(ps.progressText, &serverState, nullptr)) {
            a.progress = std::move(serverState);
            if (a.online.active && !coop.isInGame()) a.roundStart = a.progress;
        }
        for (const std::string& txt : ps.messages) {
            a.roundMessages.push_back(txt);
            const bool isTrophy = txt.find("Trophy") != std::string::npos || txt.find("Trophäe") != std::string::npos;
            const bool isLevel = txt.find("Level ") != std::string::npos;
            const bool isCamo = txt.find("Camo") != std::string::npos || txt.find("Tarnmuster") != std::string::npos;
            const bool isProfile = txt.rfind("Skin ", 0) == 0 || txt.rfind("Accessory ", 0) == 0 ||
                                   txt.rfind("Profile picture ", 0) == 0 || txt.rfind("Banner ", 0) == 0;
            const ProgressNotice::Kind kind =
                isProfile ? ProgressNotice::Kind::Profile
                : isTrophy ? ProgressNotice::Kind::Trophy
                           : (isLevel ? ProgressNotice::Kind::PlayerLevel
                                      : (isCamo ? ProgressNotice::Kind::Camo
                                                : ProgressNotice::Kind::Challenge));
            a.ui.toasts.push_back({Tw(txt), colorFor(kind), runtime});
            if (a.audioOn) {
                const SoundId s = isLevel ? SoundId::LevelUp : SoundId::Medal;
                a.audio->play(s, nullptr, isLevel ? 0.90f : 0.85f);
            }
        }
        if (ps.roundEnded) a.roundCommitted = true;
    }
    if (coop.consumeRoundStarted()) {
        a.online.soloStarting = false;
        a.online.soloPauseSent = false;
        const bool isPvp = coop.isPvp1v1();
        a.scene = isPvp ? Scene::Pvp1v1 : Scene::Waves;
        a.sceneName = nameOf(*a.scene);
        const Progress* coopLock = coop.allUnlocked() ? nullptr : a.lock;
        const Loadout baseLoadout = effectiveLoadout(a.playerLoadout, *a.values, coopLock);
        // For PvP, mirror the exact equipped-only loadout text sent to the server before sanitizing
        // banned weapons so fallback builds (e.g. RPG -> Crossbow) stay identical on client & server.
        const Loadout roundLoadout =
            isPvp ? Game::sanitizePvpLoadout(loadoutFromText(toTextEquipped(baseLoadout)), *a.values) : baseLoadout;
        watchdogPhase("coop_world_load");
        setWatchdogLoadingMode(true);
        a.world = std::make_unique<World>(*a.scene, coop.roundSeed(), a.values, roundLoadout);
        setWatchdogLoadingMode(false);
        if (a.world->game()) {
            a.world->game()->setDamageNumbers(a.settings.damageNumbers);
            if (!isPvp) {
                a.world->game()->setHardcore(coop.isHardcore());
            } else if (coop.ownSlot() >= 0 && coop.ownSlot() < 2) {
                // Pre-orient to this slot's Round 1 Killhouse spawn facing even before the first snapshot arrives.
                Vec3 sp{};
                float sy = 0.0f;
                a.world->game()->pvpSpawnForSlot(coop.ownSlot(), false, sp, sy);
                a.world->game()->teleportPlayer(sp, sy);
                a.world->refreshState();
            }
        }
        const bool hasFirstSnap = coop.applyFirstSnapshotImmediately(*a.world);
        float snapY = a.world->state().game.player.yaw;
        float snapP = a.world->state().game.player.pitch;
        (void)coop.consumePvpLookSnap(snapY, snapP);
        a.toggle.clear();
        a.wb.loadout = roundLoadout;
        a.prev = a.world->state();
        a.effects->reset(coop.roundSeed());
        a.audioTick.lastCountdownSec = 0;
        a.audioTick.lastCountdownWave = -1;
        a.audioTick.lastPvpCountdownSec = 0;
        a.audioTick.lastPvpCountdownRound = -1;
        a.audioTick.vexVoiceCooldown = VexVoiceTickCooldown{};
        a.audioTick.vexSubtitleLine = 0;
        a.audioTick.vexSubtitleStart = -100.0;
        a.audioTick.vexSubtitleDuration = 0.0f;
        a.audioTick.vexSubtitleLastTick = -1.0;
        if (a.progressOn && !coop.allUnlocked() && !coop.withAccount()) refreshChallenges(a.progress, *a.values, a.today());
        a.roundStart = a.progress;
        a.roundMessages.clear();
        a.roundCommitted = false;
        a.progressPhase = a.world->state().game.waves.phase;
        a.liveYaw = snapY;
        a.livePitch = snapP;
        a.ui.coopConnectOpen = false;
        a.ui.resultsOpen = false;
        a.wb.open = false;
        a.ui.settingsOpen = false;
        a.ui.progressOpen = false;
        a.ui.soundTestOpen = false;
        a.online.accountOpen = false;
        a.ui.inMainMenu = false;
        a.ui.pauseOpen = false;
        a.ui.sandboxMenuOpen = false;
        a.mouseLockFrames = 3;
        a.tickClock.reset();
        a.keysRemembered = 0;
        a.clickAnglesRemembered = false;
        const int startWave = a.world->state().game.waves.wave;
        a.ui.message = coop.isSolo()
                           ? Tw("Online Solo started (progress is saved on the server)")
                           : (isPvp
                                  ? std::string(T("pvp.match_started", "1v1 Duel started · Killhouse"))
                                  : ((hasFirstSnap && startWave >= 1)
                                         ? Tf("coop.joined_a_running_match_wave", "Joined a running match (Wave {0})",
                                              {std::to_string(startWave)})
                                         : std::string(coop.allUnlocked() ? Tw("Co-op match started (everything unlocked)")
                                                                          : Tw("Co-op match started"))));
        a.ui.messageColor = Color{130, 225, 255, 255};
        a.ui.messageUntil = runtime + 3.0;
        a.log.line("%s round started (slot %d, seed %llu)",
                   coop.isSolo() ? "Online-Solo" : (isPvp ? "1v1 PvP" : "Co-op"),
                   coop.ownSlot(), static_cast<unsigned long long>(coop.roundSeed()));
    }
    if (coop.isInGame() && !coop.isSolo()) {
        CoopClient::TeammateChange tc;
        while (coop.consumeTeammateChange(tc)) {
            a.ui.message = tc.joined
                               ? Tf("coop.joined_the_match", "{0} joined the match", {tc.name})
                               : Tf("coop.left_the_match", "{0} left the match", {tc.name});
            a.ui.messageColor = tc.joined ? Color{130, 235, 175, 255} : Color{255, 200, 120, 255};
            a.ui.messageUntil = runtime + 3.5;
        }
    }
    if (coop.consumeReturnedToLobby()) {
        if (!coop.allUnlocked() && !coop.withAccount()) a.finishRound("Co-op round end");
        if (a.online.active) a.accountClient->reloadProfile();
        a.ui.resultsOpen = false;
        a.wb.open = false;
        a.log.line("Returned to co-op lobby");
    }
    if (coop.consumeConnectionLost()) {
        const bool wasSolo = coop.isSolo() || a.online.soloStarting;
        a.ui.coopConnectIsPvp = coop.isPvp1v1();
        a.online.soloStarting = false;
        a.online.soloPauseSent = false;
        if (!coop.allUnlocked() && !coop.withAccount()) a.finishRound("Co-op disconnected");
        if (a.online.active) a.accountClient->reloadProfile();
        a.ui.coopConnectOpen = !wasSolo;
        a.ui.resultsOpen = false;
        a.wb.open = false;
        a.ui.pauseOpen = false;
        a.ui.sandboxMenuOpen = false;
        if (wasSolo && !coop.error().empty()) {
            a.ui.message = Tw(coop.error());
            a.ui.messageColor = Color{255, 140, 130, 255};
            a.ui.messageUntil = runtime + 6.0;
        }
        if (a.o.mainMenu && !a.ui.inMainMenu) a.sceneSwitch = 4; // back to main menu
        a.log.line("Server connection closed: %s", coop.error().c_str());
    }
}

} // namespace milly::main_internal
