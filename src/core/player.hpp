#pragma once

#include "mods/api.h"

class daAlink_c;

// Shared per-tick hook on Link and gameplay-state helpers.
namespace remaster::player {

// Installs the daAlink_c::execute post-hook that drives all per-tick systems (stamina, dodge).
// Runs once per 30 Hz simulation tick while Link exists.
ModResult install();

// True while real playable gameplay is active (excludes Boot, File Select, Title Screen F_SP102,
// stage transitions, pause/menu windows, cutscenes/events, shops, and dialogue).
bool gameplay_running();
bool input_allowed();

// Unified L / R trigger hold checks supporting digital buttons, analog trigger lock thresholds,
// AND keyboard/mouse trigger axes (Aurora maps keyboard L/R to analog triggerLeft/Right = 255).
bool hold_l();
bool hold_r();

}  // namespace remaster::player
