#include "ui/mouse_data.h"

#include <atomic>
#include <cmath>
#include <deque>
#include <mutex>

namespace {

// A longer gap than this between two ticks (a seek, a skipped part of the demo) starts over.
constexpr int MAX_GAP_TICKS = 32;
constexpr int AVERAGED_TICKS = 3;
constexpr uint64_t BUTTON_ATTACK = 0x1;

std::mutex dataMutex;
std::deque<MouseSample> rawDeltas;  // The last AVERAGED_TICKS turns, not averaged
std::deque<MouseSample> samples;
bool hasLastAngles = false;
int lastTick = 0;
float lastPitch = 0.f;
float lastYaw = 0.f;
double positionYaw = 0.0;
double positionPitch = 0.0;

std::atomic<bool> isVisible{false};
std::atomic<float> rangeYaw{MOUSE_DEFAULT_HORIZONTAL_RANGE_DEGREES};
std::atomic<float> rangePitch{MOUSE_DEFAULT_RANGE_DEGREES};

// Starts a new trail. The position stays, so the point doesn't jump back to the centre on a seek.
void ClearTrailLocked() {
    rawDeltas.clear();
    samples.clear();
    hasLastAngles = false;
    lastTick = 0;
}

}  // namespace

float WrapToRange(double position, float range) {
    if (!(range > 0.f) || !std::isfinite(position)) {
        return 0.f;
    }

    double width = 2.0 * range;
    double wrapped = std::fmod(position + range, width);
    if (wrapped < 0.0) {
        wrapped += width;
    }

    return (float)(wrapped - range);
}

float NormalizeAngleDelta(float delta) {
    if (!std::isfinite(delta)) {
        return 0.f;
    }

    delta = std::fmod(delta, 360.f);
    if (delta > 180.f) {
        delta -= 360.f;
    } else if (delta < -180.f) {
        delta += 360.f;
    }

    return delta;
}

void SetMousePanelVisible(bool visible) {
    isVisible = visible;
    MousePanelReset();
}

bool IsMousePanelVisible() { return isVisible; }

static float ClampRange(float degrees, float maximum) {
    return degrees < MOUSE_MIN_RANGE_DEGREES ? MOUSE_MIN_RANGE_DEGREES : (degrees > maximum ? maximum : degrees);
}

void SetMousePanelRange(float degrees) {
    if (std::isfinite(degrees)) {
        rangePitch = ClampRange(degrees, MOUSE_MAX_RANGE_DEGREES);
    }
}

void SetMousePanelHorizontalRange(float degrees) {
    if (std::isfinite(degrees)) {
        rangeYaw = ClampRange(degrees, MOUSE_MAX_HORIZONTAL_RANGE_DEGREES);
    }
}

void MousePanelReset() {
    std::lock_guard<std::mutex> lock(dataMutex);
    ClearTrailLocked();
    positionYaw = 0.0;
    positionPitch = 0.0;
}

void MousePanelAddAngles(int tick, float pitch, float yaw, uint64_t buttons) {
    if (!std::isfinite(pitch) || !std::isfinite(yaw)) {
        return;
    }

    std::lock_guard<std::mutex> lock(dataMutex);
    if (hasLastAngles && tick == lastTick) {
        return;
    }

    if (hasLastAngles) {
        int elapsedTicks = tick - lastTick;
        if (elapsedTicks < 0 || elapsedTicks > MAX_GAP_TICKS) {
            ClearTrailLocked();
        } else {
            // Yaw grows to the left, so it is negated for a turn to the right to be positive.
            float turnYaw = -NormalizeAngleDelta(yaw - lastYaw);
            float turnPitch = NormalizeAngleDelta(pitch - lastPitch);
            positionYaw += turnYaw;
            positionPitch += turnPitch;

            float deltaYaw = turnYaw / (float)elapsedTicks;
            float deltaPitch = turnPitch / (float)elapsedTicks;
            bool isFiring = (buttons & BUTTON_ATTACK) != 0;

            rawDeltas.push_back({tick, deltaYaw, deltaPitch, positionYaw, positionPitch, isFiring});
            while ((int)rawDeltas.size() > AVERAGED_TICKS) {
                rawDeltas.pop_front();
            }

            float sumYaw = 0.f;
            float sumPitch = 0.f;
            for (const MouseSample& delta : rawDeltas) {
                sumYaw += delta.deltaYaw;
                sumPitch += delta.deltaPitch;
            }
            float count = (float)rawDeltas.size();
            samples.push_back({tick, sumYaw / count, sumPitch / count, positionYaw, positionPitch, isFiring});
            while (!samples.empty() && tick - samples.front().tick > MOUSE_HISTORY_TICKS) {
                samples.pop_front();
            }
        }
    }

    hasLastAngles = true;
    lastTick = tick;
    lastPitch = pitch;
    lastYaw = yaw;
}

MouseSnapshot GetMousePanelSnapshot() {
    MouseSnapshot snapshot;
    snapshot.rangeYaw = rangeYaw;
    snapshot.rangePitch = rangePitch;

    std::lock_guard<std::mutex> lock(dataMutex);
    snapshot.samples.assign(samples.begin(), samples.end());

    return snapshot;
}
