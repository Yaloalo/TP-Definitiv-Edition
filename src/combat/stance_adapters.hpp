#pragma once

#include "mods/api.h"

class fopAc_ac_c;
class daAlink_c;

// Expanded hidden enemy stance & timed parry adapters for Lizalfos (E_DN),
// Dynalfos (E_MF), and Darknut (B_TN), complementing stance.cpp's Bokoblin (E_OC).
namespace remaster::combat::stance::adapters {

ModResult install();
void reset();
void tick();

bool owns(fopAc_ac_c* actor);
bool parry(fopAc_ac_c* attacker, daAlink_c* link);

}  // namespace remaster::combat::stance::adapters
