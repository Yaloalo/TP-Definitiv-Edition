#include "combat/stamina.hpp"
#include "combat/armor_roles.hpp"
#include "combat/wolf_combat.hpp"
#include "core/hooks.hpp"
#include "combat/manual_shield.hpp"
#include "combat/techniques.hpp"

#include <algorithm>
#include <cmath>

#include "core/player.hpp"
#include "core/tuning.hpp"
#include "progression/medallions.hpp"
#include "progression/rewards.hpp"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_actor_mng.h"
#include "movement/sprint.hpp"
#include "services.hpp"

namespace remaster::combat::stamina {
namespace {

constexpr float kTickSeconds = 1.0f / 30.0f;

// --- Gating hooks ---
DEFINE_HOOK(&daAlink_c::decideCommonDoStatus, LinkDecideCommonDoStatus);
using LinkSetStickData = hooks::StickData;
DEFINE_HOOK(&daAlink_c::procCutTurnMove, LinkChargedCutDecision);
DEFINE_HOOK(&daAlink_c::procCutJumpLand, LinkJumpLanding);
DEFINE_HOOK(&daAlink_c::procCutLargeJumpLand, LinkJumpStrikeLanding);
DEFINE_HOOK(&daAlink_c::setCutDash, LinkSetCutDash);

// --- Charging hooks (observe successful proc inits) ---
DEFINE_HOOK(&daAlink_c::procFrontRollInit, LinkFrontRollInit);
DEFINE_HOOK(&daAlink_c::procSideRollInit, LinkSideRollInit);
DEFINE_HOOK(&daAlink_c::procTurnMoveInit, LinkTurnMoveInit);
DEFINE_HOOK(&daAlink_c::procSideStepInit, LinkSideStepInit);
DEFINE_HOOK(&daAlink_c::procBackJumpInit, LinkBackJumpInit);
DEFINE_HOOK(&daAlink_c::procCutNormalInit, LinkCutNormalInit);
DEFINE_HOOK(&daAlink_c::procCutFinishInit, LinkCutFinishInit);
DEFINE_HOOK(&daAlink_c::procCutTurnInit, LinkCutTurnInit);
DEFINE_HOOK(&daAlink_c::procCutJumpInit, LinkCutJumpInit);
DEFINE_HOOK(&daAlink_c::procCutLargeJumpInit, LinkJumpStrikeInit);
DEFINE_HOOK(&daAlink_c::procCutHeadInit, LinkCutHeadInit);
DEFINE_HOOK(&daAlink_c::procCutFinishJumpUpInit, LinkCutFinishJumpUpInit);
DEFINE_HOOK(&daAlink_c::procCutDownInit, LinkCutDownInit);
DEFINE_HOOK(&daAlink_c::procGuardAttackInit, LinkGuardAttackInit);
DEFINE_HOOK(&daAlink_c::procWolfWaitAttackInit, WolfWaitAttackInit);
DEFINE_HOOK(&daAlink_c::procWolfJumpAttackInit, WolfJumpAttackInit);
DEFINE_HOOK(&daAlink_c::procWolfRollAttackInit, WolfRollAttackInit);
DEFINE_HOOK(&daAlink_c::procWolfSideStepInit, WolfSideStepInit);
DEFINE_HOOK(&daAlink_c::procWolfBackJumpInit, WolfBackJumpInit);

struct Model {
    float current = 0.0f;
    bool exhausted = false;
    int ticksSinceSpend = 0;
    fpc_ProcID linkId = fpcM_ERROR_PROCESS_ID_e;
    bool initialized = false;
};
Model g_model;

bool enabled() {
    return is_active() && tuning::get().staminaEnabled;
}

bool in_demo_or_event(daAlink_c* link) {
    return link != nullptr && (link->checkEventRun() || link->checkPlayerDemoMode());
}

float maximum() {
    return static_cast<float>(std::max<int64_t>(1, tuning::get().staminaMax + progression::stamina_bonus()));
}

void refill() {
    g_model.current = maximum();
    g_model.exhausted = false;
    g_model.ticksSinceSpend = 0;
}

// Souls rule: any positive stamina allows starting an action.
bool can_act() {
    return !enabled() || (!g_model.exhausted && g_model.current > 0.0f);
}

void spend(int64_t cost, const char* what) {
    if (!enabled() || cost <= 0 || !player::gameplay_running()) {
        return;
    }
    if (in_demo_or_event(daAlink_getAlinkActorClass())) {
        return;
    }
    g_model.current = std::max(0.0f, g_model.current - static_cast<float>(cost));
    g_model.ticksSinceSpend = 0;
    if (g_model.current <= 0.0f) {
        g_model.exhausted = true;
    }
    if (tuning::get().debugLog) {
        mods::log::info("stamina -{} ({}) -> {:.0f}{}", cost, what, g_model.current,
            g_model.exhausted ? " EXHAUSTED" : "");
    }
}

bool succeeded(void* retval) {
    return retval != nullptr && *static_cast<int*>(retval) != 0;
}

// --- Gating ---

bool is_stamina_do_status(u8 status) {
    switch (status) {
    case BUTTON_STATUS_UNK_121:        // roll
    case BUTTON_STATUS_DASH:           // wolf dash
    case BUTTON_STATUS_JUMP:           // sidestep / backflip while targeting
    case BUTTON_STATUS_UNK_134:        // jump attack
    case BUTTON_STATUS_HELM_SPLITTER:
    case BUTTON_STATUS_FINISH:         // ending blow
        return true;
    default:
        return false;
    }
}

// Single decideCommonDoStatus hook for the whole mod (one DEFINE_HOOK per target).
void on_decide_do_status_post(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (link == nullptr || !is_active() || !player::gameplay_running() || in_demo_or_event(link)) {
        return;
    }
    movement::sprint::after_decide_do_status(link);
    if (!can_act() && is_stamina_do_status(dComIfGp_getDoStatus())) {
        link->setDoStatus(BUTTON_STATUS_NONE);
    }
}

void on_set_stick_data_post(ModContext*, void* args, void*, void*) {
    if (can_act() || !player::gameplay_running()) {
        return;
    }
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (link != nullptr && !in_demo_or_event(link)) {
        link->mItemTrigger &= static_cast<u8>(~daAlink_c::BTN_B);
    }
}

HookAction on_cut_dash_pre(ModContext*, void* args, void* retval, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (can_act() || !player::gameplay_running() || in_demo_or_event(link)) {
        return HOOK_CONTINUE;
    }
    if (retval != nullptr) {
        *static_cast<int*>(retval) = 0;
    }
    return HOOK_SKIP_ORIGINAL;
}

HookAction on_guard_attack_pre(ModContext*, void* args, void* retval, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (link != nullptr && (link->checkEventRun() || link->checkPlayerDemoMode())) {
        return HOOK_CONTINUE;
    }
    if (can_act() && manual_shield::allow_guard_attack(link)) {
        return HOOK_CONTINUE;
    }
    if (retval != nullptr) {
        *static_cast<int*>(retval) = 0;
    }
    return HOOK_SKIP_ORIGINAL;
}

bool exhausted_human(daAlink_c* link) {
    return !can_act() && link && link == daAlink_getAlinkActorClass() &&
        !link->checkWolf() && !link->checkEventRun() && player::input_allowed();
}

HookAction charged_cut_pre(ModContext*, void* args, void* result, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (!exhausted_human(link)) return HOOK_CONTINUE;
    // This is the charge procedure, before it chooses spin/Jump Strike on
    // release. Exit via a real native transition, not a skipped initializer
    // that would leave the old procedure retrying indefinitely. Preserve falls.
    if (!link->checkGroundSpecialMode()) {
        link->resetCombo(TRUE);
        link->procWaitInit();
    }
    *static_cast<int*>(result) = 1;
    return HOOK_SKIP_ORIGINAL;
}

HookAction jump_landing_pre(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    // Both native landing procedures use 2 for "no queued spin". Keep the
    // paid jump's landing attack, recovery and next-action logic intact.
    if (exhausted_human(link)) link->field_0x3198 = 2;
    return HOOK_CONTINUE;
}

// --- Charging ---

template <int64_t tuning::Values::*Cost>
void charge_post(ModContext*, void*, void* retval, void* what) {
    if (succeeded(retval)) {
        spend(tuning::get().*Cost, static_cast<const char*>(what));
    }
}

// Rolls also start automatically when landing from a fall (checkLandAction); only charge rolls the
// player asked for with A this tick.
void on_roll_post(ModContext*, void* args, void* retval, void* what) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (succeeded(retval) && link != nullptr && link->doTrigger()) {
        spend(armor_roles::adjust_dodge_cost(link, tuning::get().costRoll),
              static_cast<const char*>(what));
    }
}

template <class Hook>
ModResult add_charge(HookPostFn fn, const char* what) {
    HookOptions options = HOOK_OPTIONS_INIT;
    options.userdata = const_cast<char*>(what);
    return mods::hook::add_post<Hook>(fn, &options);
}

void on_targeted_dodge_post(ModContext*, void* args, void* result, void* what) {
    if (succeeded(result)) {
        auto* link = mods::arg<daAlink_c*>(args, 0);
        spend(armor_roles::adjust_dodge_cost(link, tuning::get().costSidestep),
              static_cast<const char*>(what));
    }
}

void finish_charge_post(ModContext*, void* args, void* result, void*) {
    if (!succeeded(result)) return;
    auto* link = mods::arg<daAlink_c*>(args, 0);
    const bool mortal = link && (link->getCutType() == daPy_py_c::CUT_TYPE_MORTAL_DRAW_A ||
                                 link->getCutType() == daPy_py_c::CUT_TYPE_MORTAL_DRAW_B);
    spend(techniques::finish_cost(mortal ? tuning::get().costTechnique : tuning::get().costSwing), "sword technique");
}
void spin_charge_post(ModContext*, void* args, void* result, void*) {
    if (!succeeded(result)) return;
    auto* link = mods::arg<daAlink_c*>(args, 0);
    const bool great = link && (link->getCutType() == daPy_py_c::CUT_TYPE_LARGE_TURN_LEFT ||
                                link->getCutType() == daPy_py_c::CUT_TYPE_LARGE_TURN_RIGHT);
    spend(great && tuning::get().combatTechniques ? tuning::get().costGreatSpin : tuning::get().costSpin, "spin attack");
}

template <int64_t tuning::Values::*Cost, bool NotifyLunge>
void wolf_attack_charge_post(ModContext*, void*, void* retval, void* what) {
    if (!succeeded(retval)) return;
    if constexpr (NotifyLunge) {
        wolf_combat::notify_wolf_lunge_started();
    }
    const int64_t base = tuning::get().*Cost;
    if (base <= 0) return;
    const int64_t scaled = std::max<int64_t>(
        1, static_cast<int64_t>(std::lround(
               static_cast<float>(base) *
               progression::medallions::wolf_stamina_cost_scale())));
    spend(scaled, static_cast<const char*>(what));
}

}  // namespace

void reset() {
    g_model = {};
}

ModResult install() {
    using V = tuning::Values;
    ModResult r = mods::hook::add_post<LinkDecideCommonDoStatus>(on_decide_do_status_post);
    if (r == MOD_OK) r = mods::hook::add_post<LinkSetStickData>(on_set_stick_data_post);
    if (r == MOD_OK) r = mods::hook::add_pre<LinkSetCutDash>(on_cut_dash_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<LinkGuardAttackInit>(on_guard_attack_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<LinkChargedCutDecision>(charged_cut_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<LinkJumpLanding>(jump_landing_pre);
    if (r == MOD_OK) r = mods::hook::add_pre<LinkJumpStrikeLanding>(jump_landing_pre);

    if (r == MOD_OK) r = add_charge<LinkFrontRollInit>(on_roll_post, "roll");
    if (r == MOD_OK) r = add_charge<LinkSideRollInit>(on_roll_post, "side roll");
    if (r == MOD_OK) r = add_charge<LinkTurnMoveInit>(on_targeted_dodge_post, "turn roll");
    if (r == MOD_OK) r = add_charge<LinkSideStepInit>(on_targeted_dodge_post, "sidestep");
    if (r == MOD_OK) r = add_charge<LinkBackJumpInit>(on_targeted_dodge_post, "back jump");
    if (r == MOD_OK) r = add_charge<LinkCutNormalInit>(charge_post<&V::costSwing>, "swing");
    if (r == MOD_OK) r = add_charge<LinkSetCutDash>(charge_post<&V::costSwing>, "dash cut");
    if (r == MOD_OK) r = add_charge<LinkCutFinishInit>(finish_charge_post, "combo finisher");
    if (r == MOD_OK) r = add_charge<LinkCutTurnInit>(spin_charge_post, "spin attack");
    if (r == MOD_OK) r = add_charge<LinkJumpStrikeInit>(charge_post<&V::costTechnique>, "Jump Strike");
    if (r == MOD_OK) r = add_charge<LinkCutJumpInit>(charge_post<&V::costTechnique>, "jump attack");
    if (r == MOD_OK) r = add_charge<LinkCutHeadInit>(charge_post<&V::costTechnique>, "helm splitter");
    if (r == MOD_OK) r = add_charge<LinkCutFinishJumpUpInit>(charge_post<&V::costTechnique>, "back slice");
    if (r == MOD_OK) r = add_charge<LinkCutDownInit>(charge_post<&V::costTechnique>, "ending blow");
    if (r == MOD_OK) r = add_charge<LinkGuardAttackInit>(charge_post<&V::costShieldAttack>, "shield attack");
    if (r == MOD_OK) r = add_charge<WolfWaitAttackInit>(wolf_attack_charge_post<&V::costSwing, false>, "wolf bite");
    if (r == MOD_OK) r = add_charge<WolfJumpAttackInit>(wolf_attack_charge_post<&V::costTechnique, true>, "wolf jump attack");
    if (r == MOD_OK) r = add_charge<WolfRollAttackInit>(wolf_attack_charge_post<&V::costSpin, false>, "wolf spin");
    if (r == MOD_OK) r = add_charge<WolfSideStepInit>(on_targeted_dodge_post, "wolf sidestep");
    if (r == MOD_OK) r = add_charge<WolfBackJumpInit>(on_targeted_dodge_post, "wolf backflip");
    return r;
}

void tick(daAlink_c* link) {
    if (!tuning::get().staminaEnabled) {
        refill();
        return;
    }
    // New Link actor: new save, scene change or respawn after death.
    const fpc_ProcID id = fopAcM_GetID(link);
    if (!g_model.initialized || id != g_model.linkId) {
        g_model.initialized = true;
        g_model.linkId = id;
        refill();
        return;
    }
    g_model.current = std::min(g_model.current, maximum());
    if (!player::gameplay_running()) {
        return;  // frozen in menus, cutscenes, dialogue
    }

    const tuning::Values& values = tuning::get();
    ++g_model.ticksSinceSpend;
    const float sinceSpendMs = static_cast<float>(g_model.ticksSinceSpend) * kTickSeconds * 1000.0f;
    if (sinceSpendMs >= static_cast<float>(values.staminaRegenDelayMs)) {
        const float regenRate = static_cast<float>(values.staminaRegenPerSecond) *
                                armor_roles::stamina_regen_scale(link);
        g_model.current = std::min(maximum(), g_model.current + regenRate * kTickSeconds);
    }
    if (g_model.exhausted &&
        g_model.current >= maximum() * static_cast<float>(values.exhaustionRecoverPercent) / 100.0f) {
        g_model.exhausted = false;
        if (values.debugLog) {
            mods::log::info("stamina recovered from exhaustion");
        }
    }
}

void drain(float amount, const char* what) {
    if (!enabled() || amount <= 0.0f || !player::gameplay_running()) {
        return;
    }
    if (in_demo_or_event(daAlink_getAlinkActorClass())) {
        return;
    }
    const bool wasExhausted = g_model.exhausted;
    g_model.current = std::max(0.0f, g_model.current - amount);
    g_model.ticksSinceSpend = 0;
    if (g_model.current <= 0.0f) {
        g_model.exhausted = true;
        if (!wasExhausted && tuning::get().debugLog) {
            mods::log::info("stamina exhausted by {}", what);
        }
    }
}

State state() {
    if (!enabled()) {
        return {maximum(), maximum(), false};
    }
    return {g_model.current, maximum(), g_model.exhausted};
}

}  // namespace remaster::combat::stamina
