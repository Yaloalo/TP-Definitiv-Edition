#include "combat/field_elites.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fmt/format.h>
#include <string>

#include "SSystem/SComponent/c_math.h"
#include "combat/field_elite_model.hpp"
#include "core/difficulty.hpp"
#include "core/hooks.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "hud/prompt.hpp"
#include "progression/growth.hpp"
#include "progression/rewards.hpp"
#include "services.hpp"

namespace remaster::combat::field_elites {
namespace {

std::array<fpc_ProcID, 3> g_patrolIds{
    fpcM_ERROR_PROCESS_ID_e, fpcM_ERROR_PROCESS_ID_e, fpcM_ERROR_PROCESS_ID_e};
int g_patrolRoom = -1;
bool g_patrolActive = false;
bool g_patrolHadResolvedActor = false;
int g_cooldownTicks = 45;
int g_fieldSettleTicks = 0;
std::string g_bannerText;
int g_bannerTicks = 0;

bool enabled() {
    return is_active() && tuning::get().hyruleFieldNightElites;
}

void despawn_patrol() {
    for (fpc_ProcID& id : g_patrolIds) {
        if (id != fpcM_ERROR_PROCESS_ID_e) {
            if (auto* actor = fopAcM_SearchByID(id)) {
                fopAcM_delete(actor);
            }
            id = fpcM_ERROR_PROCESS_ID_e;
        }
    }
    g_patrolActive = false;
    g_patrolHadResolvedActor = false;
    g_patrolRoom = -1;
}

bool find_safe_ground_pos(const daAlink_c* link, int room, bool requireHorseEntry,
                          float dist, s16 angleOffset, cXyz& outPos) {
    const s16 yaw = static_cast<s16>(link->shape_angle.y + angleOffset);
    cXyz probe(
        link->current.pos.x + dist * cM_ssin(yaw),
        link->current.pos.y + 320.0f,
        link->current.pos.z + dist * cM_scos(yaw));
    if (!fopAcM_gc_c::gndCheck(&probe)) {
        return false;
    }
    const float groundY = fopAcM_gc_c::getGroundY();
    if (!std::isfinite(groundY) || std::fabs(groundY - link->current.pos.y) > 420.0f) {
        return false;
    }
    if (fopAcM_gc_c::getRoomId() != room) {
        return false;
    }
    if (requireHorseEntry && fopAcM_gc_c::getHorseNoEntry() != 0) {
        return false;
    }
    cXyz waterProbe(probe.x, groundY + 100.0f, probe.z);
    if (fopAcM_wt_c::waterCheck(&waterProbe) &&
        fopAcM_wt_c::getWaterY() > groundY - 20.0f) {
        return false;
    }
    outPos.set(probe.x, groundY, probe.z);
    return true;
}

bool spawn_patrol(daAlink_c* link, int room, field_elite_model::PatrolKind kind) {
    using field_elite_model::PatrolKind;
    const bool mounted = kind == PatrolKind::MountedBulblinRaiders;
    const float baseDist = mounted ? 1650.0f : 1150.0f;

    cXyz posA{}, posB{}, posC{};
    if (!find_safe_ground_pos(link, room, mounted, baseDist, 0x0A00, posA) &&
        !find_safe_ground_pos(link, room, mounted, baseDist, -0x0A00, posA)) {
        return false;
    }
    const bool hasB = find_safe_ground_pos(link, room, mounted, baseDist + 220.0f, -0x1200, posB) ||
                      find_safe_ground_pos(link, room, mounted, baseDist + 220.0f, 0x1600, posB);
    const bool hasC = find_safe_ground_pos(link, room, mounted, baseDist + 340.0f, 0x0000, posC);

    const s16 faceLinkA = cM_atan2s(link->current.pos.x - posA.x, link->current.pos.z - posA.z);
    const s16 faceLinkB = hasB ? cM_atan2s(link->current.pos.x - posB.x, link->current.pos.z - posB.z)
                               : faceLinkA;
    const s16 faceLinkC = hasC ? cM_atan2s(link->current.pos.x - posC.x, link->current.pos.z - posC.z)
                               : faceLinkA;

    g_patrolIds.fill(fpcM_ERROR_PROCESS_ID_e);
    switch (kind) {
    case PatrolKind::MountedBulblinRaiders: {
        const csXyz angA(0, faceLinkA, static_cast<s16>(0xFF00));
        g_patrolIds[0] = fopAcM_create(fpcNm_E_RD_e, 0xFF000023u, &posA, room, &angA, nullptr, -1);
        if (hasB) {
            const csXyz angB(0, faceLinkB, static_cast<s16>(0xFF00));
            g_patrolIds[1] = fopAcM_create(fpcNm_E_RD_e, 0xFF000100u, &posB, room, &angB, nullptr, -1);
        }
        break;
    }
    case PatrolKind::EliteBokoblinVanguard: {
        // angle.x = 0x0100 selects "E_OC2" (220 HP Red Elite Bokoblin), mDefeatedSwitch = 0xFF!
        const csXyz angA(0x0100, faceLinkA, 0);
        g_patrolIds[0] = fopAcM_create(fpcNm_E_OC_e, 0x00FF0100u, &posA, room, &angA, nullptr, -1);
        if (hasB) {
            const csXyz angB(0x0100, faceLinkB, 0);
            g_patrolIds[1] = fopAcM_create(fpcNm_E_OC_e, 0x00FF0100u, &posB, room, &angB, nullptr, -1);
        }
        if (hasC) {
            const csXyz angC(0, faceLinkC, static_cast<s16>(0xFF00));
            g_patrolIds[2] = fopAcM_create(fpcNm_E_RD_e, 0xFF000100u, &posC, room, &angC, nullptr, -1);
        }
        break;
    }
    case PatrolKind::StalfosNightGuard: {
        // angle.z = 0x00FF sets mSwBit = 0xFF (no stage switch side effects)!
        const csXyz angA(0, faceLinkA, 0x00FF);
        g_patrolIds[0] = fopAcM_create(fpcNm_E_SF_e, 0x0000FF00u, &posA, room, &angA, nullptr, -1);
        if (hasB) {
            const csXyz angB(0, faceLinkB, 0x00FF);
            g_patrolIds[1] = fopAcM_create(fpcNm_E_SF_e, 0x0100FF00u, &posB, room, &angB, nullptr, -1);
        }
        break;
    }
    case PatrolKind::DarknutCaptain: {
        // mType = 1 (bits 8..15), mSwitchNo = 0xFF (bits 0..7): Zako Darknut skips ACT_ROOMDEMO & MiddleBoss bit!
        const csXyz angA(0, faceLinkA, 0);
        g_patrolIds[0] = fopAcM_create(fpcNm_B_TN_e, 0x000101FFu, &posA, room, &angA, nullptr, -1);
        if (hasB) {
            const csXyz angB(0x0100, faceLinkB, 0);
            g_patrolIds[1] = fopAcM_create(fpcNm_E_OC_e, 0x00FF0100u, &posB, room, &angB, nullptr, -1);
        }
        break;
    }
    default:
        return false;
    }

    if (g_patrolIds[0] == fpcM_ERROR_PROCESS_ID_e) {
        despawn_patrol();
        return false;
    }
    g_patrolActive = true;
    g_patrolHadResolvedActor = false;
    g_patrolRoom = room;
    return true;
}

void hud_post(ModContext*, void*, void*, void*) {
    if (!enabled() || g_bannerTicks <= 0 || g_bannerText.empty() || !player::input_allowed()) {
        return;
    }
    hud::draw_prompt(g_bannerText);
}

}  // namespace

int active_patrol_count() {
    int count = 0;
    for (fpc_ProcID id : g_patrolIds) {
        if (id != fpcM_ERROR_PROCESS_ID_e &&
            (fpcM_IsCreating(id) || fopAcM_SearchByID(id) != nullptr)) {
            ++count;
        }
    }
    return count;
}

void reset() {
    g_patrolIds.fill(fpcM_ERROR_PROCESS_ID_e);
    g_patrolRoom = -1;
    g_patrolActive = false;
    g_patrolHadResolvedActor = false;
    g_cooldownTicks = 45;
    g_fieldSettleTicks = 0;
    g_bannerText.clear();
    g_bannerTicks = 0;
}

void tick(daAlink_c* link) {
    if (!enabled() || !link) {
        if (g_patrolActive) despawn_patrol();
        g_bannerTicks = 0;
        return;
    }
    if (g_bannerTicks > 0 && player::gameplay_running()) {
        --g_bannerTicks;
    }

    const char* stage = dComIfGp_getStartStageName();
    const bool inField = stage != nullptr && std::strcmp(stage, "F_SP121") == 0;
    if (!inField) {
        g_patrolIds.fill(fpcM_ERROR_PROCESS_ID_e);
        g_patrolActive = false;
        g_patrolHadResolvedActor = false;
        g_patrolRoom = -1;
        g_fieldSettleTicks = 0;
        return;
    }

    if (!player::gameplay_running()) {
        return;
    }
    if (g_cooldownTicks > 0) {
        --g_cooldownTicks;
    }

    const bool isNight = dKy_daynight_check() != FALSE;
    const int room = dComIfGp_roomControl_getStayNo();

    if (g_patrolActive) {
        // Despawn cleanly if dawn breaks out of immediate combat, or if Link left the room / rode > 6500u away.
        int alive = 0;
        bool tooFar = true;
        for (fpc_ProcID& id : g_patrolIds) {
            if (id == fpcM_ERROR_PROCESS_ID_e) continue;
            if (fpcM_IsCreating(id)) {
                ++alive;
                tooFar = false;
                continue;
            }
            auto* actor = fopAcM_SearchByID(id);
            if (!actor) {
                id = fpcM_ERROR_PROCESS_ID_e;
                continue;
            }
            g_patrolHadResolvedActor = true;
            ++alive;
            const float dist = actor->current.pos.abs(link->current.pos);
            if (dist < 6200.0f) {
                tooFar = false;
            }
        }

        if (alive == 0) {
            const int clearedRoom = g_patrolRoom;
            const bool validKill = g_patrolHadResolvedActor;
            despawn_patrol();
            g_cooldownTicks = field_elite_model::kPostEncounterCooldownTicks;
            if (validKill && progression::ensure_session()) {
                progression::growth::ensure();
                const auto bounty = field_elite_model::award_patrol_bounty(
                    progression::model(),
                    clearedRoom,
                    static_cast<int>(tuning::get().flaskStartingCharges),
                    static_cast<int>(tuning::get().flaskMaximumCharges));
                progression::growth::apply_health();
                progression::persist();
                if (bounty.firstClearInSector) {
                    g_bannerText = fmt::format(
                        "Night Elite Patrol defeated: +{} Rare Rupees, +{} Growth Fragments",
                        bounty.rareRupeesGranted, bounty.growthFragmentsGranted);
                    g_bannerTicks = 150;
                } else if (bounty.emergencyFlaskRestored) {
                    g_bannerText = "Night Elite Patrol defeated: +1 Sacred Flask charge restored";
                    g_bannerTicks = 120;
                }
            }
            return;
        }

        if (room != g_patrolRoom || tooFar || (!isNight && tooFar)) {
            despawn_patrol();
            g_cooldownTicks = 450;
        }
        return;
    }

    if (++g_fieldSettleTicks < 45) {
        return;
    }

    field_elite_model::GateInput gate{};
    gate.isHyruleField = true;
    gate.isNight = isNight;
    gate.gameplayRunning = true;
    gate.layer = g_dComIfG_gameInfo.play.getLayerNo(0);
    gate.room = room;
    gate.dungeonsCleared = static_cast<int>(difficulty::dungeons_cleared());
    gate.escortActive = (dComIfGs_isEventBit(0x0808) && !dComIfGs_isEventBit(0x0810)) ||
                        dComIfGs_isTmpBit(0x0601) ||
                        fopAcM_SearchByName(fpcNm_NPC_COACH_e) != nullptr;
    gate.midnaDesperateHour = dComIfGs_isEventBit(0x0C01) && !dComIfGs_isEventBit(0x1E08);
    gate.twilightRoom = room >= 0 && dKy_darkworld_stage_check("F_SP121", room) != FALSE;
    gate.specialHorseBattle = link->checkSpecialHorseRide() != 0;
    gate.isMounted = link->checkHorseRide() != 0 || link->checkBoarRide() != 0;
    gate.cooldownTicks = g_cooldownTicks;
    gate.activeCount = 0;

    const auto kind = field_elite_model::select_patrol_kind(gate);
    if (kind != field_elite_model::PatrolKind::None) {
        if (!spawn_patrol(link, room, kind)) {
            g_cooldownTicks = 90;  // Retry after 3s if Link was near water/cliff seam
        }
    }
}

ModResult install() {
    return mods::hook::add_post<hooks::Shared1>(hud_post);
}

}  // namespace remaster::combat::field_elites
