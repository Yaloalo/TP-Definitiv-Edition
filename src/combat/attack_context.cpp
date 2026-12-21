#include "combat/attack_context.hpp"

#include "combat/wolf_combat.hpp"
#include "core/player.hpp"
#include "d/actor/d_a_alink.h"
#include "healing/wolf.hpp"
#include "progression/medallions.hpp"
#include "services.hpp"

namespace remaster::combat::attack_context {
namespace {

int g_healingVisibleTicks = 0;

bool visibly_healing(const daAlink_c* link) {
    if (!link || !is_active() || !player::gameplay_running()) {
        return false;
    }
    if (!const_cast<daAlink_c*>(link)->checkWolf()) {
        return link->mProcID == daAlink_c::PROC_BOTTLE_DRINK ||
               link->mProcID == daAlink_c::PROC_HORSE_BOTTLE_DRINK ||
               link->mProcID == daAlink_c::PROC_CANOE_BOTTLE_DRINK;
    }
    return link->mProcID == daAlink_c::PROC_WOLF_SIT && healing::wolf::busy();
}

}  // namespace

AttackKind current_attack(const daAlink_c* link) {
    return techniques::current_attack(link);
}

uint64_t attack_serial() {
    return techniques::attack_serial();
}

float melee_impact_for(daAlink_c* link) {
    if (!link) return 0.0f;
    const bool wolf = link->checkWolf();
    const float scale = progression::medallions::posture_scale(wolf);
    if (wolf) {
        switch (link->getCutType()) {
        case daPy_py_c::CUT_TYPE_WOLF_LOCK:
            return 38.0f * scale;
        case daPy_py_c::CUT_TYPE_WOLF_JUMP:
        case daPy_py_c::CUT_TYPE_WOLF_JUMP_S_FINISH:
            return (wolf_combat::in_lunge_counter_window(link) ? 46.0f : 28.0f) * scale;
        case daPy_py_c::CUT_TYPE_WOLF_TURN_LEFT:
        case daPy_py_c::CUT_TYPE_WOLF_TURN_RIGHT:
            return 26.0f * scale;
        case daPy_py_c::CUT_TYPE_WOLF_JUMP_S:
            return (wolf_combat::in_lunge_counter_window(link) ? 46.0f : 18.0f) * scale;
        default:
            return 14.0f * scale;
        }
    }
    switch (current_attack(link)) {
    case AttackKind::Heavy:
        return 35.0f * scale;
    case AttackKind::GuardCounter:
        return 40.0f * scale;
    default:
        break;
    }
    switch (link->getCutType()) {
    case daPy_py_c::CUT_TYPE_DOWN:
        return 0.0f;
    case daPy_py_c::CUT_TYPE_GUARD_ATTACK:
        return 10.0f * scale;
    case daPy_py_c::CUT_TYPE_HEAD_JUMP:
        return 40.0f * scale;
    case daPy_py_c::CUT_TYPE_TWIRL:
        return 28.0f * scale;
    case daPy_py_c::CUT_TYPE_MORTAL_DRAW_A:
    case daPy_py_c::CUT_TYPE_MORTAL_DRAW_B:
        return 35.0f * scale;
    case daPy_py_c::CUT_TYPE_LARGE_JUMP_INIT:
        return 15.0f * scale;
    case daPy_py_c::CUT_TYPE_LARGE_JUMP:
    case daPy_py_c::CUT_TYPE_LARGE_JUMP_FINISH:
        return 40.0f * scale;
    case daPy_py_c::CUT_TYPE_JUMP:
        return 25.0f * scale;
    case daPy_py_c::CUT_TYPE_LARGE_TURN_LEFT:
    case daPy_py_c::CUT_TYPE_LARGE_TURN_RIGHT:
        return 25.0f * scale;
    case daPy_py_c::CUT_TYPE_TURN_LEFT:
    case daPy_py_c::CUT_TYPE_TURN_RIGHT:
        return 18.0f * scale;
    default:
        return 10.0f * scale;
    }
}

void tick(const daAlink_c* link) {
    if (visibly_healing(link)) {
        if (g_healingVisibleTicks < 30000) {
            ++g_healingVisibleTicks;
        }
    } else {
        g_healingVisibleTicks = 0;
    }
}

void reset() {
    g_healingVisibleTicks = 0;
}

int observable_healing_ticks() {
    return g_healingVisibleTicks;
}

bool player_visibly_attacking(const daAlink_c* link) {
    if (!link) return false;
    auto* mutableLink = const_cast<daAlink_c*>(link);
    return mutableLink->getCutAtFlg() != 0 || mutableLink->checkCutCharge() != 0 ||
           link->mProcID == daAlink_c::PROC_CUT_FINISH ||
           link->mProcID == daAlink_c::PROC_CUT_JUMP ||
           link->mProcID == daAlink_c::PROC_WOLF_JUMP_ATTACK ||
           link->mProcID == daAlink_c::PROC_WOLF_WAIT_ATTACK ||
           link->mProcID == daAlink_c::PROC_WOLF_ROLL_ATTACK ||
           link->mProcID == daAlink_c::PROC_WOLF_LOCK_ATTACK;
}

}  // namespace remaster::combat::attack_context
