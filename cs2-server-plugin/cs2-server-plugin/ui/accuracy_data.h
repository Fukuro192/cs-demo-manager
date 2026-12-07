#pragma once

#include <cstdint>
#include <vector>

// Data side of the accuracy graph (ui/accuracy_panel.h): the speed of the spectated player over the last seconds and
// the shots and which of them hit, the damage the player took and the slowdown it caused, from the state of the player
// fed on every frame. Plain C++ with no game or ImGui dependency, so it builds on every platform and is covered by the
// unit tests in cs2-server-plugin/tests.

// How much history is kept and drawn: 3 seconds of 64 ticks.
constexpr int ACCURACY_HISTORY_TICKS = 3 * 64;

// Only the start of a slowdown caused by damage is drawn as tagged: until the velocity modifier has climbed back this
// fraction of the way from its lowest value to 1. If the game raises it at a steady rate, that is also this fraction of
// the slowdown's duration.
constexpr float ACCURACY_TAGGED_RECOVERY_FRACTION = 1.f / 20.f;

struct AccuracySample {
    int tick;  // Newest tick of the averaging window
    float speed;  // Units per second
    bool isTagged;  // At that tick, the player was at the start of a slowdown caused by damage ("tagging")
};

struct AccuracyShot {
    int tick;
    bool isHit;  // The bullet hit someone, see `totalHits` of AccuracyPanelAddPosition
};

// What the panel draws, copied under the lock.
struct AccuracySnapshot {
    std::vector<AccuracySample> samples;  // Oldest first
    std::vector<AccuracyShot> shots;  // Oldest first
    std::vector<int> damageTicks;  // Ticks the player took damage at, oldest first
    float limit;  // Accuracy limit at the time of the copy
};

void SetAccuracyPanelVisible(bool visible);
bool IsAccuracyPanelVisible();

// Accuracy limit in units per second: 34% of the weapon's maximum speed (AK-47 215 -> 73, M4A1-S 225 -> 77).
void SetAccuracyLimit(float limit);

// Number of demo ticks the speed is averaged over, clamped to 2..32 when used.
void SetAccuracySmoothingTicks(float ticks);

// Value of a count of AccuracyPlayerState that can't be read.
constexpr int ACCURACY_COUNT_UNKNOWN = -1;

// What the pawn of the spectated player tells besides its position. Every value can be unknown, the graph then goes
// without what it gives. The first value read after a reset, a seek or a teleport only sets the baseline the next ones
// are compared with.
struct AccuracyPlayerState {
    // m_iShotsFired: the bullets fired since the attack button was pressed, back to 0 once it is released. Every
    // increase is one shot per bullet, so each bullet of a spray is a shot. When unknown, the shots come from the
    // buttons instead: a press of the attack button is one shot, however long it is held.
    int shotsFired = ACCURACY_COUNT_UNKNOWN;
    // m_totalHitsOnServer: the hits the server registered for the player. Every increase marks the latest bullet not
    // hit yet, fired at most 8 ticks before, as a hit.
    int totalHits = ACCURACY_COUNT_UNKNOWN;
    // m_iHealth: every drop is damage taken, from a bullet, a grenade, a fall...
    int health = ACCURACY_COUNT_UNKNOWN;
    // m_flVelocityModifier: the fraction of their speed the player can reach, below 1 while slowed down by damage and
    // back to 1 once the slowdown is over. The samples at the start of a slowdown are tagged, see
    // ACCURACY_TAGGED_RECOVERY_FRACTION. Negative when unknown, nothing is then tagged.
    float velocityModifier = -1.f;
};

// Called from the game thread for every frame of the spectated player. Only the first call of each demo tick adds a
// speed sample. `buttons` is an InputBitMask_t value.
void AccuracyPanelAddPosition(int tick, float x, float y, uint64_t buttons,
                              const AccuracyPlayerState& state = AccuracyPlayerState());

// Forgets everything, on a seek, a player change or when the panel is switched on.
void AccuracyPanelReset();

AccuracySnapshot GetAccuracyPanelSnapshot();

// Speed at a tick, from the sample nearest to it. False when the samples don't reach that tick or start after it.
bool FindAccuracySpeedAtTick(const std::vector<AccuracySample>& samples, int tick, float* speed);
