#pragma once

// Accuracy graph: the speed of the spectated player over the last seconds, the weapon's accuracy limit, and a marker
// for each shot (X = fired above the limit, filled circle = fired at or below it).
//
// The data side (ui/accuracy_data.h) builds on every platform. The drawing side is Windows only for now (ImGui drawn by
// the plugin).

#include "ui/accuracy_data.h"

#ifdef _WIN32
#include "imgui.h"

// Draws the panel above the keys panel (below it when there is no room). `scale` is the resolution based scale times
// the user's overlay scale, `opacity` the background opacity of the overlays.
void DrawAccuracyPanel(ImVec2 anchorPosition, ImVec2 anchorSize, ImVec2 displaySize, float scale, float opacity);
#endif
