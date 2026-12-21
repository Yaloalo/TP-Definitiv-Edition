#include "items/spinner_rod.hpp"

#include <algorithm>
#include <vector>

#include "combat/stamina.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_spinner.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "services.hpp"

namespace remaster::items::spinner_rod {
namespace {

DEFINE_HOOK(&daAlink_c::getSpinnerRideMoveTime, SpinnerRideMoveTime);
DEFINE_HOOK(&daAlink_c::getSpinnerRideSpeedF, SpinnerRideSpeedF);
DEFINE_HOOK(&daAlink_c::getSpinnerRideRotAngleMax, SpinnerRideRotMax);
DEFINE_HOOK(&daAlink_c::getSpinnerRideRotAngleMin, SpinnerRideRotMin);
DEFINE_HOOK(&daSpinner_c::setAnm, SpinnerSetAnm);
DEFINE_HOOK(&daAlink_c::procCopyRodSwingInit, CopyRodSwingInit);
DEFINE_HOOK(&daAlink_c::initLockAt, InitLockAt);

constexpr s16 kOffRailMoveTicks = 240;
constexpr s16 kBoostRefreshTicks = 150;
constexpr f32 kOffRailCruiseSpeed = 38.0f;
constexpr f32 kBoostStaminaCost = 10.0f;

std::vector<bool> g_offRailSpouts;

bool spinner_overworld_active(daAlink_c* link) {
    return is_active() && tuning::get().overworldSpinner && link != nullptr &&
           !link->checkLv4BossRoom();
}

daSpinner_c* active_spinner_for(daAlink_c* link) {
    if (!link) return nullptr;
    fopAc_ac_c* ride = link->mRideAcKeep.getActor();
    if (!ride || fopAcM_GetName(ride) != fpcNm_SPINNER_e) return nullptr;
    return static_cast<daSpinner_c*>(ride);
}

void after_spinner_move_time(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!result || !spinner_overworld_active(link)) return;
    auto* ticks = static_cast<s16*>(result);
    *ticks = std::max<s16>(*ticks, kOffRailMoveTicks);
}

void after_spinner_speed(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!result || !spinner_overworld_active(link)) return;
    // Keep vanilla speed on Arbiter's Grounds / dungeon rails and inside Spinner gear slots.
    if (auto* spinner = active_spinner_for(link);
        spinner && (spinner->checkPathMoveNow() != nullptr ||
                    spinner->mSpinnerTag != daSpinner_c::TAG_NONE)) {
        return;
    }
    auto* speed = static_cast<f32*>(result);
    *speed = std::max<f32>(*speed, kOffRailCruiseSpeed);
}

void after_spinner_rot_angle(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!result || !spinner_overworld_active(link)) return;
    auto* angle = static_cast<s16*>(result);
    *angle = static_cast<s16>(std::clamp<int>((static_cast<int>(*angle) * 3) / 2, -0x4000, 0x4000));
}

HookAction before_spinner_set_anm(ModContext*, void* args, void*, void*) {
    auto* spinner = mods::arg<daSpinner_c*>(args, 0);
    auto* link = daAlink_getAlinkActorClass();
    const bool offRailSpout =
        spinner != nullptr && spinner_overworld_active(link) && !link->checkEventRun() &&
        spinner->checkPathMoveNow() == nullptr &&
        spinner->mSpinnerTag == daSpinner_c::TAG_NONE &&
        spinner->mBck.isStop() && spinner->mTrigJump != 0;
    g_offRailSpouts.push_back(offRailSpout);
    return HOOK_CONTINUE;
}

void after_spinner_set_anm(ModContext*, void* args, void*, void*) {
    if (g_offRailSpouts.empty()) return;
    const bool wasOffRailSpout = g_offRailSpouts.back();
    g_offRailSpouts.pop_back();
    if (!wasOffRailSpout) return;

    auto* spinner = mods::arg<daSpinner_c*>(args, 0);
    if (!spinner) return;
    const auto st = combat::stamina::state();
    if (st.exhausted || st.current <= 0.0f) return;

    combat::stamina::drain(kBoostStaminaCost, "spinner boost");
    spinner->mRideMoveTime = std::max<s16>(spinner->mRideMoveTime, kBoostRefreshTicks);
    spinner->speedF = std::max<f32>(spinner->speedF, kOffRailCruiseSpeed);
}

void after_copy_rod_swing_init(ModContext*, void* args, void* result, void*) {
    if (!is_active() || !tuning::get().dominionRodStagger || !result ||
        *static_cast<int*>(result) == 0) {
        return;
    }
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!link) return;
    // Enable melee hit registration on AT_TYPE_COPY_ROD swings (light staff chip + 32 posture stagger).
    link->mAtCps[0].SetAtAtp(link->checkCopyRodTopUse() ? 2 : 1);
}

void after_init_lock_at(ModContext*, void* args, void*, void*) {
    if (!is_active()) return;
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (link) {
        // Ensure Dominion Rod's 1500-unit aiming raycast never inherits melee swing AtAtp!
        link->mAtCps[0].SetAtAtp(0);
    }
}

}  // namespace

void reset() {
    g_offRailSpouts.clear();
}

ModResult install() {
    ModResult r = mods::hook::add_post<SpinnerRideMoveTime>(after_spinner_move_time);
    if (r == MOD_OK) r = mods::hook::add_post<SpinnerRideSpeedF>(after_spinner_speed);
    if (r == MOD_OK) r = mods::hook::add_post<SpinnerRideRotMax>(after_spinner_rot_angle);
    if (r == MOD_OK) r = mods::hook::add_post<SpinnerRideRotMin>(after_spinner_rot_angle);
    if (r == MOD_OK) r = mods::hook::add_pre<SpinnerSetAnm>(before_spinner_set_anm);
    if (r == MOD_OK) r = mods::hook::add_post<SpinnerSetAnm>(after_spinner_set_anm);
    if (r == MOD_OK) r = mods::hook::add_post<CopyRodSwingInit>(after_copy_rod_swing_init);
    if (r == MOD_OK) r = mods::hook::add_post<InitLockAt>(after_init_lock_at);
    return r;
}

}  // namespace remaster::items::spinner_rod
