#pragma once

#include <cstdint>

#include "combat/techniques.hpp"

class daAlink_c;

// Shared player combat identity & observable player state consumed by enemy stance
// adapters, item/armor roles, and the Encounter AI Director without coupling them
// to technique-input internals or reading raw controller inputs.
namespace remaster::combat::attack_context {

using AttackKind = techniques::Attack;

AttackKind current_attack(const daAlink_c* link);
uint64_t attack_serial();

// Shared melee stance pressure dealt by Link's current sword/shield cut.
float melee_impact_for(daAlink_c* link);

// Updates strictly observable player world-state counters (e.g. visible healing frames).
void tick(const daAlink_c* link);
void reset();

// Number of consecutive active gameplay ticks Link has visibly been in a healing animation
// (human bottle/flask drink or active Wolf recovery channel). Never inspects button presses
// or hidden flask charge counts.
int observable_healing_ticks();

// True when Link is visibly mid-swing, mid-spin, or charging a sword technique.
bool player_visibly_attacking(const daAlink_c* link);

}  // namespace remaster::combat::attack_context
