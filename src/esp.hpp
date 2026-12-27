#pragma once
#include "../imgui/imgui.h"
#include "aim.hpp"
#include "game.hpp"
#include "settings.hpp"

namespace ac {
struct EspCounts { int alive = 0, filtered = 0, drawn = 0; };

// Draws ESP and radar over the rectangle that shows the game image: the whole fuser screen, or the
// preview in the menu.
EspCounts DrawEsp(ImDrawList* draw, ImVec2 origin, ImVec2 size, const Snapshot& snapshot,
                  const EspSettings& esp, const AimSettings& aim, const AimTarget& target);
void DrawCalibration(ImDrawList* draw, ImVec2 origin, ImVec2 size);
} // namespace ac
