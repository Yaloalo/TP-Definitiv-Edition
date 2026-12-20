#include "combat/armor_roles.hpp"

#include "core/tuning.hpp"
#include "d/actor/d_a_alink.h"
#include "d/d_com_inf_game.h"
#include "services.hpp"

namespace remaster::combat::armor_roles {

roles::TunicRole current_tunic_role() {
    switch (dComIfGs_getSelectEquipClothes()) {
    case dItemNo_WEAR_KOKIRI_e:
        return roles::TunicRole::HerosClothes;
    case dItemNo_WEAR_ZORA_e:
        return roles::TunicRole::ZoraArmor;
    case dItemNo_ARMOR_e:
        return roles::TunicRole::MagicArmor;
    default:
        return roles::TunicRole::Casual;
    }
}

roles::ArmorModifiers active_modifiers(const daAlink_c* link) {
    const roles::TunicRole role = current_tunic_role();
    auto* mutableLink = const_cast<daAlink_c*>(link);
    const bool activeHuman = is_active() && tuning::get().armorRoles && mutableLink != nullptr &&
                             !mutableLink->checkWolf() &&
                             !mutableLink->checkNoResetFlg2(daPy_py_c::FLG2_UNK_80000);
    return roles::modifiers_for_tunic(role, activeHuman);
}

float stamina_regen_scale(const daAlink_c* link) {
    return active_modifiers(link).staminaRegenScale;
}

int64_t adjust_dodge_cost(const daAlink_c* link, int64_t baseCost) {
    return roles::scaled_dodge_cost(baseCost, active_modifiers(link));
}

float swim_dash_cost_scale(const daAlink_c* link) {
    return active_modifiers(link).swimDashCostScale;
}

float damage_scale(const daAlink_c* link, bool zoraElementalHit) {
    if (zoraElementalHit) {
        // Preserve Zora Armor's native fire/ice weakness tradeoff.
        return 1.0f;
    }
    return active_modifiers(link).nonElementalDamageScale;
}

const char* equipped_summary() {
    return roles::summary_for_tunic(current_tunic_role());
}

}  // namespace remaster::combat::armor_roles
