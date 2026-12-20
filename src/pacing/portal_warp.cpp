#include "pacing/portal_warp.hpp"

#include <algorithm>

#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_midna.h"
#include "d/d_com_inf_game.h"
#include "d/d_meter2_info.h"
#include "m_Do/m_Do_ext.h"
#include "services.hpp"

namespace remaster::pacing::portal_warp {
namespace {

DEFINE_HOOK(&daAlink_c::checkAcceptWarp, CheckAcceptWarp);
DEFINE_HOOK(&daAlink_c::checkWarpStart, CheckWarpStart);
DEFINE_HOOK(&daMidna_c::execute, MidnaExecute);

bool can_human_portal_warp(daAlink_c* link) {
    if (!is_active() || !tuning::get().humanPortalWarp || !link || link->checkWolf()) {
        return false;
    }
    // Never bypass story gates before free transformation (Master Sword / M_077).
    if (!dComIfGs_isEventBit(dSv_event_flag_c::M_077)) {
        return false;
    }
    auto* midna = static_cast<daMidna_c*>(daPy_py_c::getMidnaActor());
    if (!midna || !midna->checkMetamorphoseEnableBase()) {
        return false;
    }
    cM3dGPla plane;
    if (!link->mLinkAcch.ChkGroundHit() ||
        link->checkModeFlg(daAlink_c::MODE_PLAYER_FLY) ||
        link->checkNoResetFlg0(daAlink_c::FLG0_WATER_IN_MOVE) ||
        link->getSlidePolygon(&plane) ||
        link->checkForestOldCentury() ||
        link->checkCargoCarry() ||
        link->checkRideOn() ||
        link->checkMagneBootsOn() ||
        link->mEquipItem == dItemNo_IRONBALL_e) {
        return false;
    }
    if ((!link->checkField() && !link->checkCastleTown()) || link->checkStageName("R_SP161")) {
        return false;
    }
    return (link->checkEventRun() || midna->checkMetamorphoseEnable()) &&
           (link->checkModeFlg(4) || dComIfGp_checkPlayerStatus0(0, 0x10) != 0);
}

void after_check_accept_warp(ModContext*, void* args, void* retval, void*) {
    if (!retval || *static_cast<bool*>(retval)) {
        return;
    }
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (can_human_portal_warp(link)) {
        *static_cast<bool*>(retval) = true;
    }
}

HookAction before_check_warp_start(ModContext*, void* args, void*, void*) {
    if (!is_active() || !tuning::get().humanPortalWarp) {
        return HOOK_CONTINUE;
    }
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!link || link->checkWolf() || dMeter2Info_getWarpStatus() != WARP_STATUS_DECIDED_e) {
        return HOOK_CONTINUE;
    }
    auto* midna = static_cast<daMidna_c*>(daPy_py_c::getMidnaActor());
    if (!(midna && midna->checkPortalObjRide())) {
        // Clear any stale transport-object ID so human portal warping always runs POTAL_WARPIN.
        dComIfGp_TargetWarpPt_set(0xFF);
    }
    return HOOK_CONTINUE;
}

void after_midna_execute(ModContext*, void* args, void*, void*) {
    if (!is_active() || !tuning::get().fastMidnaExit) {
        return;
    }
    auto* midna = mods::arg<daMidna_c*>(args, 0);
    if (!midna || !midna->mpMorf || midna->mDemoMode != 0 ||
        !midna->eventInfo.checkCommandTalk()) {
        return;
    }
    if (midna->checkSetAnime(0, daMidna_c::ANM_S_RETURN)) {
        midna->mpMorf->setPlaySpeed(std::max(midna->mpMorf->getPlaySpeed(), 3.5f));
    } else if (midna->checkSetAnime(0, daMidna_c::ANM_S_APPEAR) ||
               midna->checkSetAnime(0, daMidna_c::ANM_S_APPEARBL)) {
        midna->mpMorf->setPlaySpeed(std::max(midna->mpMorf->getPlaySpeed(), 2.5f));
    }
}

}  // namespace

ModResult install() {
    ModResult r = mods::hook::add_post<CheckAcceptWarp>(after_check_accept_warp);
    if (r == MOD_OK) r = mods::hook::add_pre<CheckWarpStart>(before_check_warp_start);
    if (r == MOD_OK) r = mods::hook::add_post<MidnaExecute>(after_midna_execute);
    return r;
}

}  // namespace remaster::pacing::portal_warp
