#pragma once
#include "mods/api.h"
class fopAc_ac_c;
class daAlink_c;
class daE_OC_c;
namespace remaster::combat::stance {
ModResult install();
void reset();
void tick();
bool owns_bokoblin(fopAc_ac_c* actor);
bool owns_stance(fopAc_ac_c* actor);
// Returns true only when a supported stance adapter accepted an actual melee parry.
bool parry(fopAc_ac_c* attacker, daAlink_c* link);
// Applies bounded combat-item stance pressure to a Bokoblin without touching lethal/scripted hits.
void apply_item_pressure(daE_OC_c* actor, uint64_t serial, float impact, bool grantHeadLock);
}
