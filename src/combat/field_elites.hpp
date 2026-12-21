#pragma once

#include "mods/api.h"

class daAlink_c;

namespace remaster::combat::field_elites {

ModResult install();
void tick(daAlink_c* link);
void reset();

int active_patrol_count();

}  // namespace remaster::combat::field_elites
