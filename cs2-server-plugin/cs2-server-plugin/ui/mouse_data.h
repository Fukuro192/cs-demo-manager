#pragma once

#include <cstdint>
#include <vector>

// Data side of the mouse graph (ui/mouse_panel.h): where the view of the spectated player points over the last ticks,
// added up from how much it turned on each tick, and whether the player was firing, so the recoil control of a spray
// shows. Plain C++ with no game or ImGui
// dependency, so it builds on every platform and is covered by the unit tests in cs2-server-plugin/tests.
//
// Ported from ZakariaEli's fork (ui/mouse_panel.cpp of its accuracy-graph-from-'v3.21.1' branch).

// How much history is kept and drawn: 2 seconds of 64 ticks.
constexpr int MOUSE_HISTORY_TICKS = 2 * 64;

// Degrees of turn from the centre to the top or bottom edge of the graph by default, see SetMousePanelRange.
constexpr float MOUSE_DEFAULT_RANGE_DEGREES = 20.f;
constexpr float MOUSE_MIN_RANGE_DEGREES = 1.f;
constexpr float MOUSE_MAX_RANGE_DEGREES = 90.f;

// The same from the centre to the left or right edge, see SetMousePanelHorizontalRange: 45 makes the left edge to the
// right edge a quarter turn.
constexpr float MOUSE_DEFAULT_HORIZONTAL_RANGE_DEGREES = 45.f;
constexpr float MOUSE_MAX_HORIZONTAL_RANGE_DEGREES = 180.f;

struct MouseSample {
    int tick;
    float deltaYaw;  // Degrees per tick, positive when the view turned right
    float deltaPitch;  // Degrees per tick, positive when the view turned down
    // Degrees turned since the panel was reset, never wrapped: right and down are positive. The graph wraps it, see
    // WrapToRange. Double so a long demo of turning doesn't lose the small turns.
    double positionYaw;
    double positionPitch;
    bool isFiring;  // The attack button was held at that tick
};

// What the panel draws, copied under the lock.
struct MouseSnapshot {
    std::vector<MouseSample> samples;  // Oldest first
    float rangeYaw;  // Degrees of turn from the centre to the left or right edge of the graph
    float rangePitch;  // Degrees of turn from the centre to the top or bottom edge of the graph
};

void SetMousePanelVisible(bool visible);
bool IsMousePanelVisible();

// Degrees of turn from the centre to the top or bottom edge of the graph, clamped to
// MOUSE_MIN_RANGE_DEGREES..MOUSE_MAX_RANGE_DEGREES.
void SetMousePanelRange(float degrees);

// Degrees of turn from the centre to the left or right edge of the graph, clamped to
// MOUSE_MIN_RANGE_DEGREES..MOUSE_MAX_HORIZONTAL_RANGE_DEGREES.
void SetMousePanelHorizontalRange(float degrees);

// Called from the game thread with the view angles of the spectated player (m_angEyeAngles). Only the first call of
// each demo tick counts. The position of each sample adds up every turn. Its deltas are the average turn over the last 3
// ticks, which smooths out the steps of the angles the demo stores, for the speed readout. `buttons` is an
// InputBitMask_t value. A seek or a long gap starts a new trail from the same position.
void MousePanelAddAngles(int tick, float pitch, float yaw, uint64_t buttons);

// Forgets everything and puts the position back to the centre, on a player change or when the panel is switched on.
void MousePanelReset();

MouseSnapshot GetMousePanelSnapshot();

// Difference between two angles in degrees, brought back to -180..180 so turning across 180/-180 is a small turn.
float NormalizeAngleDelta(float delta);

// Brings a position in degrees back inside -range..range, coming back in on the other side past an edge: a position of
// range + 1 shows at -range + 1. Returns 0 for a range that isn't positive.
float WrapToRange(double position, float range);
