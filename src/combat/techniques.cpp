#include "combat/techniques.hpp"
#include "combat/technique_model.hpp"
#include "combat/stamina.hpp"
#include "combat/stance.hpp"
#include "core/hooks.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "input/combat_controller.hpp"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include <algorithm>
#include <string>

namespace remaster::combat::techniques {
namespace {
DEFINE_HOOK(&daAlink_c::checkCutLargeTurnState, GreatSpin);
DEFINE_HOOK(&daAlink_c::setCutType, CutType);
DEFINE_HOOK(&daAlink_c::procGuardSlipInit, GuardSlip);
DEFINE_HOOK(&daAlink_c::procGuardSlip, GuardSlipRun);
DEFINE_HOOK(&daAlink_c::procGuardBreakInit, GuardBreak);
DEFINE_HOOK(&daAlink_c::setSmallGuard, SmallGuard);
DEFINE_HOOK(&daAlink_c::checkCutAction, CutAction);
InputState g_input;
Attack g_start = Attack::Ordinary, g_attack = Attack::Ordinary;
uint64_t g_serial = 0;
int g_parryAge = 1000;
bool g_parried = false;
daAlink_c* g_owner = nullptr;
fpc_ProcID g_id = fpcM_ERROR_PROCESS_ID_e;
std::string g_stage;
int g_room = -1;
int64_t g_binding = -1;

bool enabled(daAlink_c* link) {
    return is_active() && tuning::get().combatTechniques && link &&
        link == daAlink_getAlinkActorClass() && !link->checkWolf() &&
        player::input_allowed() && !link->checkEventRun() && dComIfGs_getLife() > 0;
}
bool ready() { const auto st = stamina::state(); return !st.exhausted && st.current > 0; }
void sample_before(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!link) { reset(); return; }
    const auto id = fopAcM_GetID(link);
    const std::string stage(dComIfGp_getStartStageName());
    const auto room = dComIfGp_getStartStageRoomNo();
    if (g_owner != link || g_id != id || stage != g_stage || room != g_room) {
        reset(); g_owner = link; g_id = id; g_stage = stage; g_room = room;
    }
    const auto sample = input::combat_controller::sample();
    if (g_binding != tuning::get().heavyControllerButton) {
        g_input = {}; g_binding = tuning::get().heavyControllerButton;
    }
    const bool holdBufferedCounter = link->mProcID == daAlink_c::PROC_GUARD_SLIP &&
        g_input.pending == 1 && g_input.counter > 0;
    g_input.sample(sample.heavy, enabled(link) && sample.focused && sample.available, sample.device);
    if (holdBufferedCounter && enabled(link) && sample.focused && sample.available && g_input.pending == 0) {
        // Do not expire a Guard Counter pressed on block impact before slide recoil settles.
        g_input.pending = 1;
    }
    g_parryAge = std::min(1000, g_parryAge + 1);
    stance::tick();
    if (!enabled(link)) g_attack = Attack::Ordinary;
    if (link->mProcID != daAlink_c::PROC_CUT_FINISH) g_attack = Attack::Ordinary;
}
HookAction execute_pre(ModContext* c, void* a, void* r, void* u) {
    sample_before(c, a, r, u); return HOOK_CONTINUE;
}
void cut_type_post(ModContext*, void* args, void*, void*) {
    if (mods::arg<daAlink_c*>(args, 0) != g_owner) return;
    ++g_serial;
    g_attack = g_start;
    if (mods::arg<daAlink_c*>(args, 0)->getCutType() == daPy_py_c::CUT_TYPE_GUARD_ATTACK) {
        g_parryAge = 0; g_parried = false;
    }
}
HookAction cut_action_pre(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!enabled(link) || ready()) return HOOK_CONTINUE;
    // This decision function's callers use its result. Do not skip native proc
    // initializers whose callers may already have committed to an action.
    link->clearComboReserb();
    *static_cast<int*>(result) = 0;
    return HOOK_SKIP_ORIGINAL;
}
HookAction great_spin_pre(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!is_active() || !tuning::get().combatTechniques || !link) return HOOK_CONTINUE;
    // Preserve teaching/cinematic script behavior. Gameplay ignores launcher
    // Great Spin presets and owns both the learned gate and no-health rule.
    if (link->checkEventRun()) return HOOK_CONTINUE;
    *static_cast<BOOL*>(result) = dComIfGs_isEventBit(dSv_event_flag_c::F_0344) ||
        link->checkNoResetFlg3(daPy_py_c::FLG3_TRANING_CUT_LARGE_TURN);
    return HOOK_SKIP_ORIGINAL;
}
bool ordinary_shield(daAlink_c* link) {
    return enabled(link) && !link->checkRideOn() &&
        link->mEquipItem != dItemNo_IRONBALL_e && daPy_py_c::checkShieldGet();
}
void block_received(daAlink_c* link) {
    stamina::drain(static_cast<float>(tuning::get().costBlock), "blocked impact");
    if (!ready()) {
        g_input.consume(); link->procGuardBreakInit();
    } else g_input.blocked(36);
}
HookAction guard_break_pre(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (ordinary_shield(link) && link->mProcID == daAlink_c::PROC_GUARD_ATTACK &&
        !g_parried && g_parryAge < tuning::get().parryWindowTicks) {
        // Guard-breaking strikes (AtSpl 9/10/11: Darknut sword & shield attacks, Dynalfos tail)
        // dispatch procGuardBreakInit before procGuardSlipInit in daAlink_c::checkDamageAction.
        for (int i = 0; i < 3; ++i) {
            if (link->mTgCyls[i].ChkTgHit() && link->mTgCyls[i].ChkTgShieldHit() &&
                stance::parry(link->mTgCyls[i].GetTgHitAc(), link)) {
                g_parried = true;
                link->seStartOnlyReverb(Z2SE_HIT_SHIELD_ATTACK);
                if (result) *static_cast<int*>(result) = 1;
                return HOOK_SKIP_ORIGINAL;
            }
        }
    }
    return HOOK_CONTINUE;
}
HookAction guard_pre(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (ordinary_shield(link) && link->mProcID == daAlink_c::PROC_GUARD_ATTACK &&
        !g_parried && g_parryAge < tuning::get().parryWindowTicks) {
        auto* collider = mods::arg<dCcD_GObjInf*>(args, 2);
        if (collider && stance::parry(collider->GetTgHitAc(), link)) {
            g_parried = true;
            link->seStartOnlyReverb(Z2SE_HIT_SHIELD_ATTACK);
            *static_cast<int*>(result) = 1;
            return HOOK_SKIP_ORIGINAL; // Actual shield contact; preserve bash/follow-up animation.
        }
    }
    if (ordinary_shield(link) && link->mProcID != daAlink_c::PROC_GUARD_SLIP)
        link->field_0x2fd5 = 0; // Replace the native every-fourth-block break with stamina.
    return HOOK_CONTINUE;
}
void guard_post(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (ordinary_shield(link) && result && *static_cast<int*>(result) &&
        link->mProcID == daAlink_c::PROC_GUARD_SLIP) block_received(link);
}
void guard_slip_post(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!enabled(link) || link->mProcID != daAlink_c::PROC_GUARD_SLIP ||
        !g_input.pending || g_input.counter <= 0) return;
    if (link->mProcVar1.field_0x300a != 0 && link->mNormalSpeed > 6.0f) return;
    int actionResult = 0;
    if (try_action(link, actionResult) && actionResult && result) {
        *static_cast<int*>(result) = actionResult;
    }
}
void small_guard_post(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (ordinary_shield(link)) block_received(link);
}
void loaded(ModContext*, uint32_t, void*) { reset(); }
}

bool try_action(daAlink_c* link, int& result) {
    if (!enabled(link) || !g_input.pending) return false;
    if (!ready()) { g_input.consume(); result = 0; return true; }
    const bool swordReady = link->mEquipItem == 0x103 ||
        (link->mEquipItem == dItemNo_NONE_e && daPy_py_c::checkSwordGet());
    if (!swordReady || !link->mLinkAcch.ChkGroundHit() ||
        link->checkRideOn() || link->checkGrabAnime() || link->checkEquipAnime() ||
        link->checkUpperReadyThrowAnime() || link->checkModeFlg(0x70C52) ||
        daAlink_c::checkNotBattleStage()) return false;
    // Only neutral grounded actions (or guard recoil recovery). Never cancel
    // another swing, active dodge roll/flip or item action.
    switch (link->mProcID) {
    case daAlink_c::PROC_WAIT: case daAlink_c::PROC_MOVE:
    case daAlink_c::PROC_ATN_ACTOR_WAIT: case daAlink_c::PROC_ATN_ACTOR_MOVE:
    case daAlink_c::PROC_ATN_MOVE: case daAlink_c::PROC_STEP_MOVE:
    case daAlink_c::PROC_WAIT_TURN: case daAlink_c::PROC_MOVE_TURN:
    case daAlink_c::PROC_SIDESTEP_LAND: case daAlink_c::PROC_BACK_JUMP_LAND:
    case daAlink_c::PROC_GUARD_SLIP: break;
    default: return false;
    }
    if (link->mEquipItem != 0x103) {
        link->setSwordModel();
    }
    g_start = g_input.counter > 0 ? Attack::GuardCounter : Attack::Heavy;
    link->resetCombo(TRUE);
    // Existing full finisher animations, entered as dedicated actions. Native
    // collision, wall recoil, sounds and damage reactions continue to execute.
    // Private cut.inc enum: CUT_FINISH_PARAM_VERTICAL=1, RIGHT=5.
    result = link->procCutFinishInit(g_start == Attack::Heavy ? 1 : 5);
    if (result) {
        const float rate = g_start == Attack::Heavy ? 0.75f : 0.9f;
        link->mUnderFrameCtrl[0].setRate(link->mUnderFrameCtrl[0].getRate() * rate);
        link->mUpperFrameCtrl[0].setRate(link->mUpperFrameCtrl[0].getRate() * rate);
        link->field_0x3484 = std::max(link->field_0x3484, link->field_0x347c + 6.0f);
    }
    g_start = Attack::Ordinary;
    g_input.consume();
    return true;
}
int64_t finish_cost(int64_t ordinary) {
    if (g_start == Attack::Heavy) return tuning::get().costHeavy;
    if (g_start == Attack::GuardCounter) return tuning::get().costGuardCounter;
    return ordinary;
}
Attack current_attack(const daAlink_c* link) {
    return link && link == g_owner && link->mProcID == daAlink_c::PROC_CUT_FINISH ? g_attack : Attack::Ordinary;
}
uint64_t attack_serial() { return g_serial; }
void damage_received() {
    g_input.consume();
    g_parryAge = 1000; g_parried = false;
    g_attack = Attack::Ordinary;
}
void reset() {
    g_input = {}; g_start = g_attack = Attack::Ordinary;
    g_parryAge = 1000; g_parried = false;
    stance::reset();
    g_owner = nullptr; g_id = fpcM_ERROR_PROCESS_ID_e; g_stage.clear(); g_room = -1;
    g_binding = -1;
    ++g_serial; // Never recycle a previous contact identity on reset/load.
}
ModResult install() {
    auto r = input::combat_controller::install();
    if (r == MOD_OK) r = mods::hook::add_pre<hooks::LinkExecute>(execute_pre);
    if (r == MOD_OK) r = mods::hook::add_post<CutType>(cut_type_post);
    if (r == MOD_OK) r = mods::hook::add_pre<CutAction>(cut_action_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<GreatSpin>(great_spin_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<GuardSlip>(guard_pre);
    if (r == MOD_OK) r = mods::hook::add_post<GuardSlip>(guard_post);
    if (r == MOD_OK) r = mods::hook::add_post<GuardSlipRun>(guard_slip_post);
    if (r == MOD_OK) r = mods::hook::add_pre<GuardBreak>(guard_break_pre);
    if (r == MOD_OK) r = mods::hook::add_post<SmallGuard>(small_guard_post);
    if (r == MOD_OK) r = svc_save->observe_saves(mod_ctx, loaded, loaded, nullptr, nullptr, nullptr);
    return r;
}
}
