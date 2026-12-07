#include "ui/accuracy_data.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <deque>
#include <mutex>

#include "maths.h"

namespace {

constexpr float TICKS_PER_SECOND = 64.f;
// Beyond this gap between two positions, the playback was seeked rather than played.
constexpr int MAX_GAP_TICKS = 32;
// Above sv_maxvelocity: a pawn covering more ground than this between two positions was teleported.
constexpr float MAX_PLAYER_SPEED = 5000.f;
constexpr int MAX_SMOOTHING_TICKS = 32;
constexpr uint64_t BUTTON_ATTACK = 0x1;
// No weapon fires more than one bullet per tick, and a frame never covers more than MAX_GAP_TICKS ticks without being
// taken for a seek: a larger increase of the shot count is a bad read, capped rather than drawn as a wall of shots.
constexpr int MAX_SHOTS_PER_UPDATE = MAX_GAP_TICKS;
// A hit is credited to a bullet fired at most this many ticks before the hit count went up, 125 ms at 64 ticks.
constexpr int MAX_HIT_DELAY_TICKS = 8;
// m_flVelocityModifier is a float that climbs back to exactly 1: below this, the player is still slowed down.
constexpr float SLOWED_VELOCITY_MODIFIER = 0.999f;

struct Position {
    int tick;
    float x;
    float y;
};

std::mutex dataMutex;
std::deque<Position> positions;
std::deque<AccuracySample> samples;
std::deque<AccuracyShot> shots;
std::deque<int> damageTicks;
uint64_t lastButtons = 0;
// Shot and hit counts of the previous call, ACCURACY_COUNT_UNKNOWN when there is no baseline to compare with.
int lastShotsFired = ACCURACY_COUNT_UNKNOWN;
int lastTotalHits = ACCURACY_COUNT_UNKNOWN;
int lastHealth = ACCURACY_COUNT_UNKNOWN;
// Velocity modifier of the previous tick, and its lowest value since the slowdown started. Negative when there is none.
float lastVelocityModifier = -1.f;
float slowdownLowest = -1.f;

std::atomic<bool> isVisible{false};
std::atomic<float> accuracyLimit{73.f};
std::atomic<float> smoothingTicks{10.f};

float Distance(const Position& a, const Position& b) {
    float dx = b.x - a.x;
    float dy = b.y - a.y;

    return sqrtf(dx * dx + dy * dy);
}

void ClearLocked() {
    positions.clear();
    samples.clear();
    shots.clear();
    damageTicks.clear();
    lastShotsFired = ACCURACY_COUNT_UNKNOWN;
    lastTotalHits = ACCURACY_COUNT_UNKNOWN;
    lastHealth = ACCURACY_COUNT_UNKNOWN;
    lastVelocityModifier = -1.f;
    slowdownLowest = -1.f;
}

// True during the first ACCURACY_TAGGED_RECOVERY_FRACTION of a slowdown. A drop of the modifier while it climbs back is a new
// hit, which starts a new slowdown.
bool IsTaggedLocked(float velocityModifier) {
    float previous = lastVelocityModifier;
    lastVelocityModifier = velocityModifier;
    if (velocityModifier < 0.f || velocityModifier >= SLOWED_VELOCITY_MODIFIER) {
        slowdownLowest = -1.f;
        return false;
    }

    if (slowdownLowest < 0.f || previous < 0.f || velocityModifier < previous) {
        slowdownLowest = velocityModifier;
    }

    return velocityModifier < slowdownLowest + ACCURACY_TAGGED_RECOVERY_FRACTION * (1.f - slowdownLowest);
}

// True when the health dropped since the previous call. A higher health (a respawn, a new round) is a new baseline.
bool HasTakenDamageLocked(int health) {
    int previous = lastHealth;
    lastHealth = health;

    return health >= 0 && previous >= 0 && health < previous;
}

// Shots fired since the previous call.
int CountNewShotsLocked(int shotsFired, bool isAttackPressed) {
    if (shotsFired < 0) {
        lastShotsFired = ACCURACY_COUNT_UNKNOWN;
        return isAttackPressed ? 1 : 0;
    }

    int previous = lastShotsFired;
    lastShotsFired = shotsFired;
    if (previous < 0) {
        return 0;
    }

    // A lower count means the button was released, which resets the count, and pressed again.
    int newShots = shotsFired >= previous ? shotsFired - previous : shotsFired;

    return newShots < MAX_SHOTS_PER_UPDATE ? newShots : MAX_SHOTS_PER_UPDATE;
}

// Hits since the previous call. The count only grows while the pawn lives: a lower one is a new baseline.
int CountNewHitsLocked(int totalHits) {
    int previous = lastTotalHits;
    lastTotalHits = totalHits;
    if (totalHits < 0 || previous < 0 || totalHits < previous) {
        return 0;
    }

    int newHits = totalHits - previous;

    return newHits < MAX_SHOTS_PER_UPDATE ? newHits : MAX_SHOTS_PER_UPDATE;
}

// Credits a hit to the latest bullet not hit yet, fired up to MAX_HIT_DELAY_TICKS before. The pellets of a shotgun
// shell are all hits of the same bullet, so a hit with no such bullet left is dropped.
void MarkHitLocked(int tick) {
    for (auto it = shots.rbegin(); it != shots.rend() && tick - it->tick <= MAX_HIT_DELAY_TICKS; ++it) {
        if (!it->isHit) {
            it->isHit = true;
            return;
        }
    }
}

}  // namespace

void SetAccuracyPanelVisible(bool visible) {
    isVisible = visible;
    AccuracyPanelReset();
}

bool IsAccuracyPanelVisible() { return isVisible; }

void SetAccuracyLimit(float limit) { accuracyLimit = limit; }

void SetAccuracySmoothingTicks(float ticks) { smoothingTicks = ticks; }

void AccuracyPanelReset() {
    std::lock_guard<std::mutex> lock(dataMutex);
    ClearLocked();
    lastButtons = 0;
}

void AccuracyPanelAddPosition(int tick, float x, float y, uint64_t buttons, const AccuracyPlayerState& state) {
    std::lock_guard<std::mutex> lock(dataMutex);

    bool isAttackPressed = (buttons & BUTTON_ATTACK) != 0 && (lastButtons & BUTTON_ATTACK) == 0;
    lastButtons = buttons;

    bool isNewTick = positions.empty() || tick != positions.back().tick;
    if (isNewTick) {
        Position position = {tick, x, y};
        if (!positions.empty()) {
            const Position& newest = positions.back();
            int elapsedTicks = tick - newest.tick;
            if (elapsedTicks < 0 || elapsedTicks > MAX_GAP_TICKS ||
                Distance(newest, position) > MAX_PLAYER_SPEED * elapsedTicks / TICKS_PER_SECOND) {
                // Seek or teleport: what was recorded doesn't lead to this position.
                ClearLocked();
            }
        }

        positions.push_back(position);
        // Once per tick, after the seek check: the modifier only changes from one tick to the next.
        bool isTagged = IsTaggedLocked(state.velocityModifier);
        while (positions.size() > (size_t)MAX_SMOOTHING_TICKS + 1) {
            positions.pop_front();
        }

        int window = (int)(ClampToRange(smoothingTicks, 2.f, (float)MAX_SMOOTHING_TICKS) + 0.5f);
        if (positions.size() > (size_t)window) {
            const Position& oldest = positions[positions.size() - 1 - window];
            float elapsedSeconds = (tick - oldest.tick) / TICKS_PER_SECOND;
            if (elapsedSeconds > 0.f) {
                // Stamped with the newest tick, so the graph and its shots keep up with the playback. The middle of the
                // window would describe the speed better but trail the playback by half a window.
                samples.push_back({tick, Distance(oldest, position) / elapsedSeconds, isTagged});
            }
        }

        while (!samples.empty() && tick - samples.front().tick > ACCURACY_HISTORY_TICKS) {
            samples.pop_front();
        }
        while (!shots.empty() && tick - shots.front().tick > ACCURACY_HISTORY_TICKS) {
            shots.pop_front();
        }
        while (!damageTicks.empty() && tick - damageTicks.front() > ACCURACY_HISTORY_TICKS) {
            damageTicks.pop_front();
        }
    }

    // After the seek check, which drops the baseline of the shot count along with the history.
    int newShots = CountNewShotsLocked(state.shotsFired, isAttackPressed);
    for (int i = 0; i < newShots; i++) {
        shots.push_back({tick, false});
    }

    // After the shots: a bullet and its hit usually come in the same tick.
    int newHits = CountNewHitsLocked(state.totalHits);
    for (int i = 0; i < newHits; i++) {
        MarkHitLocked(tick);
    }

    if (HasTakenDamageLocked(state.health)) {
        damageTicks.push_back(tick);
    }
}

AccuracySnapshot GetAccuracyPanelSnapshot() {
    AccuracySnapshot snapshot;
    {
        std::lock_guard<std::mutex> lock(dataMutex);
        snapshot.samples.assign(samples.begin(), samples.end());
        snapshot.shots.assign(shots.begin(), shots.end());
        snapshot.damageTicks.assign(damageTicks.begin(), damageTicks.end());
    }
    snapshot.limit = accuracyLimit;

    return snapshot;
}

bool FindAccuracySpeedAtTick(const std::vector<AccuracySample>& list, int tick, float* speed) {
    if (list.empty() || tick < list.front().tick || tick > list.back().tick) {
        return false;
    }

    size_t best = 0;
    int bestGap = INT32_MAX;
    for (size_t i = 0; i < list.size(); i++) {
        int gap = list[i].tick > tick ? list[i].tick - tick : tick - list[i].tick;
        if (gap < bestGap) {
            bestGap = gap;
            best = i;
        }
    }

    *speed = list[best].speed;

    return true;
}
