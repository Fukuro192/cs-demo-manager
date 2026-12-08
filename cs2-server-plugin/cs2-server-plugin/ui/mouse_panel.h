#pragma once

// Mouse graph: the turn of the spectated player's view on each of the last ticks, drawn as a trail in a circle (right
// and down from the center), orange while the player fires, so the recoil control of a spray shows.
//
// The data side (ui/mouse_data.h) builds on every platform. The drawing side is Windows only for now (ImGui drawn by the
// plugin).

#include "ui/mouse_data.h"

#ifdef _WIN32
#include "imgui.h"

// Draws the panel left of the keys panel (right of it when there is no room), bottom aligned with it. `scale` is the
// resolution based scale times the user's overlay scale, `opacity` the background opacity of the overlays.
void DrawMousePanel(ImVec2 anchorPosition, ImVec2 anchorSize, ImVec2 displaySize, float scale, float opacity);
#endif
