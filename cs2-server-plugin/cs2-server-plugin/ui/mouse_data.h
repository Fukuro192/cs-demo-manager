#pragma once

#include <cstdint>
#include <vector>

// Data side of the mouse graph (ui/mouse_panel.h): how much the view of the spectated player turned on each of the last
// ticks, and whether the player was firing, so the recoil control of a spray shows. Plain C++ with no game or ImGui
// dependency, so it builds on every platform and is covered by the unit tests in cs2-server-plugin/tests.
//
// Ported from ZakariaEli's fork (ui/mouse_panel.cpp of its accuracy-graph-from-'v3.21.1' branch).

// How much history is kept and drawn: 2 seconds of 64 ticks.
constexpr int MOUSE_HISTORY_TICKS = 2 * 64;

// The view turned by more than this many degrees per tick at the edge of the graph by default, see SetMousePanelRange.
constexpr float MOUSE_DEFAULT_RANGE_DEGREES = 4.f;

struct MouseSample {
    int tick;
    float deltaYaw;  // Degrees per tick, positive when the view turned right
    float deltaPitch;  // Degrees per tick, positive when the view turned down
    bool isFiring;  // The attack button was held at that tick
};

// What the panel draws, copied under the lock.
struct MouseSnapshot {
    std::vector<MouseSample> samples;  // Oldest first
    float range;  // Degrees per tick at the edge of the graph
};

void SetMousePanelVisible(bool visible);
bool IsMousePanelVisible();

// Degrees per tick at the edge of the graph, clamped to 1..15.
void SetMousePanelRange(float degreesPerTick);

// Called from the game thread with the view angles of the spectated player (m_angEyeAngles). Only the first call of
// each demo tick counts. Each sample is the average turn over the last 3 ticks, which smooths out the steps of the
// angles the demo stores. `buttons` is an InputBitMask_t value.
void MousePanelAddAngles(int tick, float pitch, float yaw, uint64_t buttons);

// Forgets everything, on a seek, a player change or when the panel is switched on.
void MousePanelReset();

MouseSnapshot GetMousePanelSnapshot();

// Difference between two angles in degrees, brought back to -180..180 so turning across 180/-180 is a small turn.
float NormalizeAngleDelta(float delta);
