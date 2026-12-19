#pragma once
#include "mods/api.h"
#include "mods/svc/ui.h"
namespace remaster::presentation::controller_ui {
enum class GcButton { A, B, X, Y, Z, L, R };
const char* button_label(GcButton button);
ModResult install();
ModResult build_controls(UiElementHandle pane);
ModResult shutdown();
}
