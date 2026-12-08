#pragma once

// Voice picker: a small mic icon showing how many players are heard. Clicking it opens the list of players, CT then T,
// to mute or unmute each of them, or all at once, without opening the playback panel (csdm_ui). The icon can be dragged
// anywhere on the screen.
//
// Windows only for now (ImGui drawn by the plugin): it is never visible on Linux.
//
// Ported from ZakariaEli's fork (ui/voice_picker_panel.cpp of its accuracy-graph-from-'v3.21.1' branch).

void SetVoicePickerVisible(bool visible);
// True while the picker is switched on, on Windows.
bool IsVoicePickerVisible();

#ifdef _WIN32
#include "imgui.h"

// Draws the icon, and the list when it is open, while a demo plays. `scale` is the resolution based scale times the
// user's overlay scale, `opacity` the background opacity of the overlays. Runs on the render thread.
void DrawVoicePickerPanel(ImVec2 displaySize, float scale, float opacity);

// Mouse handlers, on the thread of the game window. They return true when the event was for the picker, which then
// keeps it from the game and the other panels.
bool VoicePickerHandleMouseDown(float x, float y);
bool VoicePickerHandleMouseMove(float x, float y, bool isLeftButtonHeld);
bool VoicePickerHandleMouseUp(float x, float y);
void VoicePickerCancelDrag();
bool VoicePickerIsMouseBusy();
#endif
