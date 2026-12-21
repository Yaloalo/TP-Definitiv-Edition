#pragma once

#include "mods/api.h"

namespace remaster {
void open_settings_for_playtest();
void close_settings_for_playtest();
}

// Strictly opt-in live engine verification bot (inert unless TP_REMASTER_AUTO_PLAYTEST=1).
namespace remaster::debug::auto_playtest {

ModResult install();
void tick_frame();
void reset();

}  // namespace remaster::debug::auto_playtest
