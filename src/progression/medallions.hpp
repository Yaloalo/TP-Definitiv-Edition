#pragma once

#include <cstdint>
#include <string>

#include "mods/api.h"
#include "mods/svc/ui.h"
#include "progression/medallion_model.hpp"

namespace remaster::progression::medallions {

using Medallion = medallion_model::Medallion;

uint8_t active_mask();
bool has_active(Medallion id);

float posture_scale(bool isWolf);
float dodge_sprint_cost_scale();
float stamina_regen_scale();
float wolf_stamina_cost_scale();
uint32_t flask_potency(int baseHearts);
int64_t ward_recovery_ms(int64_t baseMs);

std::string active_summary();
ModResult build_controls(UiElementHandle pane);

}  // namespace remaster::progression::medallions
