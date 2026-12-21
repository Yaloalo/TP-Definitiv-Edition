#include "combat/dodge.hpp"

#include <algorithm>

#include "combat/stance.hpp"
#include "combat/wolf_combat.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "services.hpp"

namespace remaster::combat::dodge {
namespace {

// setCollision registers Link's hurt cylinders with the collision manager each execute; the
// global collision pass reads their Tg bits later in the frame, so clearing them in a post-hook
// prevents hits from being recorded.
DEFINE_HOOK(&daAlink_c::setCollision, LinkSetCollision);

u16 g_lastProc = 0xFFFF;
int g_procTicks = 0;
float g_lastFrame = -1.0f;
int g_bonusInvincibilityTicks = 0;

bool is_dodge(u16 proc) {
    switch (proc) {
    case daAlink_c::PROC_FRONT_ROLL:
    case daAlink_c::PROC_SIDE_ROLL:
    case daAlink_c::PROC_TURN_MOVE:
    case daAlink_c::PROC_SIDESTEP:
    case daAlink_c::PROC_BACK_JUMP:
    case daAlink_c::PROC_WOLF_SIDESTEP:
    case daAlink_c::PROC_WOLF_BACKJUMP:
        return true;
    default:
        return false;
    }
}

bool in_window(const daAlink_c* link) {
    if (!is_active() || link == nullptr) {
        return false;
    }
    if (g_bonusInvincibilityTicks > 0) {
        return true;
    }
    if (!is_dodge(link->mProcID)) {
        return false;
    }
    // Detect either a fresh proc transition or a chained same-proc roll restarting frame 0.
    const float frame = link->mUnderFrameCtrl[0].getFrame();
    const bool restarted = link->mProcID != g_lastProc || (g_lastFrame >= 0.0f && frame + 0.01f < g_lastFrame);
    const int ticks = restarted ? 0 : g_procTicks;
    return ticks < tuning::get().dodgeInvincibilityTicks;
}

void disable_hurt_cylinders(daAlink_c* link) {
    for (dCcD_Cyl& cyl : link->mTgCyls) {
        cyl.OffTgSetBit();
        cyl.ResetTgHit();
    }
    if (link->checkWolf()) {
        // In Wolf form, mAtSph is Wolf Link's head hurtbox (OnTgSetBit / OffAtSetBit).
        link->mAtSph.OffTgSetBit();
        link->mAtSph.ResetTgHit();
    }
}

void on_set_collision_post(ModContext*, void* args, void*, void*) {
    auto* link = mods::arg<daAlink_c*>(args, 0);
    if (link != nullptr && in_window(link)) {
        disable_hurt_cylinders(link);
    }
}

}  // namespace

void reset() {
    g_lastProc = 0xFFFF;
    g_procTicks = 0;
    g_lastFrame = -1.0f;
    g_bonusInvincibilityTicks = 0;
}

void grant_invincibility(int ticks) {
    if (ticks > g_bonusInvincibilityTicks) {
        g_bonusInvincibilityTicks = std::min(ticks, 60);
    }
}

void before_damage_check(daAlink_c* link) {
    if (link == nullptr) return;
    if (wolf_combat::in_lunge_counter_window(link)) {
        fopAc_ac_c* attacker = nullptr;
        for (dCcD_Cyl& cyl : link->mTgCyls) {
            if (cyl.ChkTgHit()) {
                attacker = cyl.GetTgHitAc();
                if (attacker) break;
            }
        }
        if (!attacker && link->mAtSph.ChkTgHit()) {
            attacker = link->mAtSph.GetTgHitAc();
        }
        if (attacker && stance::parry(attacker, link)) {
            wolf_combat::on_lunge_counter_success();
            for (dCcD_Cyl& cyl : link->mTgCyls) cyl.ResetTgHit();
            link->mAtSph.ResetTgHit();
            return;
        }
    }
    if (in_window(link)) {
        for (dCcD_Cyl& cyl : link->mTgCyls) {
            cyl.ResetTgHit();
        }
        if (link->checkWolf()) {
            link->mAtSph.ResetTgHit();
        }
    }
}

ModResult install() {
    return mods::hook::add_post<LinkSetCollision>(on_set_collision_post);
}

void tick(daAlink_c* link) {
    if (link == nullptr) return;
    if (g_bonusInvincibilityTicks > 0 && player::gameplay_running()) {
        --g_bonusInvincibilityTicks;
    }
    const float frame = link->mUnderFrameCtrl[0].getFrame();
    if (link->mProcID != g_lastProc || (g_lastFrame >= 0.0f && frame + 0.01f < g_lastFrame)) {
        g_lastProc = link->mProcID;
        g_procTicks = 0;
    } else if (g_procTicks < 0x7FFF) {
        ++g_procTicks;
    }
    g_lastFrame = frame;
}

}  // namespace remaster::combat::dodge
