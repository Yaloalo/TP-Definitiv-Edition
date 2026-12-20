#pragma once

#include <cstdint>

#include "combat/role_models.hpp"

class daAlink_c;

namespace remaster::combat::armor_roles {

roles::TunicRole current_tunic_role();
roles::ArmorModifiers active_modifiers(const daAlink_c* link);

float stamina_regen_scale(const daAlink_c* link);
int64_t adjust_dodge_cost(const daAlink_c* link, int64_t baseCost);
float swim_dash_cost_scale(const daAlink_c* link);
float damage_scale(const daAlink_c* link, bool zoraElementalHit);

// Human-readable active tunic role summary for the Growth & Equipment pause overlay.
const char* equipped_summary();

}  // namespace remaster::combat::armor_roles
