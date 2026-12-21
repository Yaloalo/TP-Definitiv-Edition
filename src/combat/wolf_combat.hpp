#pragma once

class daAlink_c;
class dCcD_GObjInf;

namespace remaster::combat::wolf_combat {

void notify_wolf_lunge_started();
void tick(daAlink_c* link);
void reset();

bool in_lunge_counter_window(const daAlink_c* link);
bool is_wolf_latch_active(const daAlink_c* link);
bool valid_wolf_melee_collider(const daAlink_c* link, dCcD_GObjInf* collider);

// Rewards a successful Timed Wolf Lunge Counter (i-frames + Shadow Fang Ward charge).
void on_lunge_counter_success();

// Checks and executes Mid-Combo Form-Shift ("Twilight Flash") on R + Y during eligible
// grounded post-attack / post-dodge recovery frames when all vanilla transform gates pass.
bool try_twilight_flash(daAlink_c* link, bool chordAlreadyConfirmed = false);

}  // namespace remaster::combat::wolf_combat
