#pragma once

#include "mods/api.h"
#include "mods/svc/ui.h"

// In-game Playtest Sandbox tab (F1 -> Overhaul -> Playtest): 1-click combat/item
// loadout, subsystem state helpers, and curated playtest arena warps, strictly
// gated to active Definitive Overhaul save sessions.
namespace remaster::debug::sandbox {

ModResult build_controls(UiElementHandle pane);

}  // namespace remaster::debug::sandbox
