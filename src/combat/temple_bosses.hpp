#pragma once

#include "mods/api.h"

class b_bq_class;
class e_fm_class;

namespace remaster::combat::temple_bosses {

ModResult install();
void reset();

// Invoked from boss_hard_mode.cpp's existing Diababa & Fyrus post-execute hooks
// so we never declare duplicate hook records for daB_BQ_Execute or daE_FM_Execute.
void after_diababa_execute(b_bq_class& boss);
void after_fyrus_execute(e_fm_class& boss);

}  // namespace remaster::combat::temple_bosses
