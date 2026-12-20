#include "combat/item_roles.hpp"

#include <vector>

#include "combat/stance.hpp"
#include "core/hooks.hpp"
#include "core/player.hpp"
#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_e_oc.h"
#include "d/d_cc_d.h"
#include "f_op/f_op_actor_mng.h"
#include "f_pc/f_pc_name.h"
#include "services.hpp"

namespace remaster::combat::item_roles {
namespace {

roles::ItemPressureTracker g_tracker;

struct BokoblinItemHit {
    daE_OC_c* actor = nullptr;
    roles::CombatItem item = roles::CombatItem::None;
    bool wasAttacking = false;
};

std::vector<BokoblinItemHit> g_ocHits;

bool enabled() {
    return is_active() && tuning::get().combatItemRoles && tuning::get().hiddenStance;
}

HookAction before_bokoblin_damage(ModContext*, void* args, void*, void*) {
    auto* actor = mods::arg<daE_OC_c*>(args, 0);
    g_ocHits.push_back({});
    if (!enabled() || !player::input_allowed() || !actor || !actor->mpMorf ||
        actor->health <= 1 || actor->field_0x6cc != 0 || actor->mActionMode < 0 ||
        actor->mActionMode > 8 || actor->mActionMode == 6 || actor->checkCutDownHitFlg()) {
        return HOOK_CONTINUE;
    }

    dCcD_GObjInf* collider = nullptr;
    for (int i = 0; i < 2; ++i) {
        if (actor->mSphs_cc[i].ChkTgHit()) {
            collider = static_cast<dCcD_GObjInf*>(actor->mSphs_cc[i].GetTgHitObj());
        }
    }
    const roles::CombatItem item = classify_collider(collider);
    if (item == roles::CombatItem::None) return HOOK_CONTINUE;

    g_ocHits.back() = {actor, item, actor->mActionMode == 4};
    return HOOK_CONTINUE;
}

void after_bokoblin_damage(ModContext*, void* args, void*, void*) {
    if (g_ocHits.empty()) return;
    const BokoblinItemHit pending = g_ocHits.back();
    g_ocHits.pop_back();

    auto* actor = mods::arg<daE_OC_c*>(args, 0);
    if (!enabled() || !actor || pending.actor != actor ||
        pending.item == roles::CombatItem::None || actor->health <= 1 ||
        actor->field_0x6cc <= 0 || (actor->mActionMode != 5 && actor->mActionMode != 6)) {
        return;
    }

    const auto eval = g_tracker.try_apply(
        static_cast<uint32_t>(fopAcM_GetID(actor)),
        reinterpret_cast<uintptr_t>(actor),
        pending.item);
    if (!eval.accepted) return;

    stance::apply_item_pressure(
        actor,
        eval.syntheticSerial,
        eval.spec.stanceImpact,
        eval.spec.grantsHeadLockOpening || (pending.wasAttacking && eval.spec.interruptsWindup));
}

void on_save_loaded(ModContext*, uint32_t, void*) {
    reset();
}

}  // namespace

roles::CombatItem classify_collider(dCcD_GObjInf* collider) {
    if (!enabled() || !collider) return roles::CombatItem::None;
    // Ignore sword/shield strikes; melee stance owns those directly.
    if (collider->ChkAtType(AT_TYPE_NORMAL_SWORD | AT_TYPE_MASTER_SWORD | AT_TYPE_SHIELD_ATTACK)) {
        return roles::CombatItem::None;
    }
    fopAc_ac_c* ac = collider->GetAc();
    if (!ac) return roles::CombatItem::None;
    auto* link = daAlink_getAlinkActorClass();
    const s16 actorName = fopAcM_GetName(ac);

    if (collider->ChkAtType(AT_TYPE_IRON_BALL) && ac == link) {
        return roles::CombatItem::BallAndChain;
    }
    if (collider->ChkAtType(AT_TYPE_BOMB) &&
        (actorName == fpcNm_NBOMB_e || actorName == fpcNm_ARROW_e)) {
        return roles::CombatItem::Bomb;
    }
    if (collider->ChkAtType(AT_TYPE_ARROW) && actorName == fpcNm_ARROW_e) {
        return roles::CombatItem::Bow;
    }
    if (collider->ChkAtType(AT_TYPE_HOOKSHOT) && ac == link) {
        return roles::CombatItem::Clawshot;
    }
    if (collider->ChkAtType(AT_TYPE_BOOMERANG) && actorName == fpcNm_BOOMERANG_e) {
        return roles::CombatItem::Boomerang;
    }
    if (collider->ChkAtType(AT_TYPE_SPINNER) &&
        (ac == link || actorName == fpcNm_SPINNER_e)) {
        return roles::CombatItem::Spinner;
    }
    if (collider->ChkAtType(AT_TYPE_COPY_ROD) && ac == link) {
        return roles::CombatItem::DominionRod;
    }
    return roles::CombatItem::None;
}

roles::ItemPressureTracker::Evaluation consume_item(const fopAc_ac_c* target,
                                                    roles::CombatItem item) {
    if (!enabled() || !target || item == roles::CombatItem::None) return {};
    return g_tracker.try_apply(
        static_cast<uint32_t>(fopAcM_GetID(const_cast<fopAc_ac_c*>(target))),
        reinterpret_cast<uintptr_t>(target),
        item);
}

roles::ItemPressureTracker::Evaluation evaluate_hit(const fopAc_ac_c* target,
                                                    dCcD_GObjInf* collider) {
    if (!enabled() || !target || !collider) return {};
    return consume_item(target, classify_collider(collider));
}

void tick() {
    if (!enabled()) {
        g_tracker.reset();
        return;
    }
    if (!player::input_allowed()) return;
    g_tracker.tick();
}

void reset() {
    g_tracker.reset();
    g_ocHits.clear();
}

void notify_deleted(const fopAc_ac_c* actor) {
    if (!actor) return;
    g_tracker.remove(static_cast<uint32_t>(fopAcM_GetID(const_cast<fopAc_ac_c*>(actor))));
}

ModResult install() {
    ModResult r = mods::hook::add_pre<hooks::BokoblinDamage>(before_bokoblin_damage);
    if (r == MOD_OK) r = mods::hook::add_post<hooks::BokoblinDamage>(after_bokoblin_damage);
    if (r == MOD_OK) {
        r = svc_save->observe_saves(mod_ctx, on_save_loaded, on_save_loaded, nullptr, nullptr, nullptr);
    }
    return r;
}

}  // namespace remaster::combat::item_roles
