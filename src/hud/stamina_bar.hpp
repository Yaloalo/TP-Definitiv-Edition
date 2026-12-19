#pragma once

#include "mods/api.h"

class dMeter2Draw_c;

// Stamina bar under the hearts. Reuses the game's own magic/lantern meter panes from the Kantera
// screen (tinted green, orange when exhausted), so it inherits the native HUD look and scaling.
// Also coordinates vertical top-left HUD row stacking for Sacred Flask and Magic Armor Ward.
namespace remaster::hud::stamina_bar {

ModResult install();
void reset();
bool top_left_cursor(dMeter2Draw_c* meter, float& outLeftX, float& outCursorY, float& outScale);
void advance_top_left_cursor(float deltaY);

}  // namespace remaster::hud::stamina_bar
