#pragma once

#include "mods/api.h"

class daAlink_c;
class fopAc_ac_c;

namespace remaster::combat::stance::boss_duels {

ModResult install();
void tick();
void reset();
bool owns(fopAc_ac_c* actor);
bool parry(fopAc_ac_c* attacker, daAlink_c* link);

}  // namespace remaster::combat::stance::boss_duels
