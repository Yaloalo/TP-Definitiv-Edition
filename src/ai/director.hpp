#pragma once

#include "ai/model.hpp"
#include "mods/api.h"

class daAlink_c;
class fopAc_ac_c;

namespace remaster::ai::director {

ModResult install();
void tick(const daAlink_c* link);
void reset();

// Immediately releases any reservation held by a deleted or despawned enemy actor.
void notify_deleted(const fopAc_ac_c* actor);

// True when Shared Enemy AI is active and currently coordinates this enemy actor's profile.
bool manages(const fopAc_ac_c* actor);

// Returns the latest encounter decision for an enemy actor (or NativeFallback when inactive).
Decision decision_for(const fopAc_ac_c* actor);

}  // namespace remaster::ai::director
