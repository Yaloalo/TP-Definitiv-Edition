#pragma once

#include <cstdint>

#include "combat/role_models.hpp"
#include "mods/api.h"

class dCcD_GObjInf;
class fopAc_ac_c;

namespace remaster::combat::item_roles {

ModResult install();
void tick();
void reset();
void notify_deleted(const fopAc_ac_c* actor);

// Classifies a non-sword dungeon/combat item collider (Ball & Chain, Boomerang,
// Clawshot, Bow, Bombs) when Combat Item Roles are enabled.
roles::CombatItem classify_collider(dCcD_GObjInf* collider);

// Evaluates per-target anti-stunlock cooldown and returns an accepted item role spec.
roles::ItemPressureTracker::Evaluation evaluate_hit(const fopAc_ac_c* target,
                                                    dCcD_GObjInf* collider);

}  // namespace remaster::combat::item_roles
