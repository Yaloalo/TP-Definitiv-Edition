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

// Classifies a player-owned non-sword dungeon/combat item collider (Ball & Chain,
// Boomerang, Clawshot, Bow, Bombs, Spinner, Dominion Rod) when Combat Item Roles are enabled.
roles::CombatItem classify_collider(dCcD_GObjInf* collider);

// Consumes per-target anti-stunlock cooldown for an already-classified item hit.
roles::ItemPressureTracker::Evaluation consume_item(const fopAc_ac_c* target,
                                                    roles::CombatItem item);

// Evaluates per-target anti-stunlock cooldown and returns an accepted item role spec.
roles::ItemPressureTracker::Evaluation evaluate_hit(const fopAc_ac_c* target,
                                                    dCcD_GObjInf* collider);

}  // namespace remaster::combat::item_roles
