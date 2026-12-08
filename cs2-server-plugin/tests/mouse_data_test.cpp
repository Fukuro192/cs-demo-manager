// Unit tests of the mouse graph's data side (cs2-server-plugin/ui/mouse_data.cpp): turn per tick and its direction,
// wrapping across 180/-180, the 3-tick average, the added-up position and its wrapping at the edges of the graph,
// firing, skipped ticks, seeks, history length and the ranges.

#include <gtest/gtest.h>

#include <cmath>

#include "ui/mouse_data.h"

namespace {

constexpr uint64_t ATTACK = 0x1;

class MouseDataTest : public ::testing::Test {
protected:
    void SetUp() override {
        SetMousePanelRange(MOUSE_DEFAULT_RANGE_DEGREES);
        SetMousePanelHorizontalRange(MOUSE_DEFAULT_HORIZONTAL_RANGE_DEGREES);
        MousePanelReset();
    }
};

TEST(NormalizeAngleDeltaTest, BringsDeltasBackToHalfATurn) {
    EXPECT_FLOAT_EQ(NormalizeAngleDelta(10.f), 10.f);
    EXPECT_FLOAT_EQ(NormalizeAngleDelta(-10.f), -10.f);
    EXPECT_FLOAT_EQ(NormalizeAngleDelta(350.f), -10.f);
    EXPECT_FLOAT_EQ(NormalizeAngleDelta(-350.f), 10.f);
    EXPECT_FLOAT_EQ(NormalizeAngleDelta(720.f + 5.f), 5.f);
}

TEST(NormalizeAngleDeltaTest, IgnoresValuesThatArentNumbers) {
    EXPECT_FLOAT_EQ(NormalizeAngleDelta(NAN), 0.f);
    EXPECT_FLOAT_EQ(NormalizeAngleDelta(INFINITY), 0.f);
}

TEST_F(MouseDataTest, FirstAnglesOnlySetTheBaseline) {
    MousePanelAddAngles(100, 0.f, 90.f, 0);

    EXPECT_TRUE(GetMousePanelSnapshot().samples.empty());
}

TEST_F(MouseDataTest, TurningRightAndDownIsPositive) {
    // Yaw grows to the left, pitch grows looking down.
    MousePanelAddAngles(100, 0.f, 90.f, 0);
    MousePanelAddAngles(101, 1.f, 88.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_EQ(snapshot.samples[0].tick, 101);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaYaw, 2.f);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaPitch, 1.f);
    EXPECT_FALSE(snapshot.samples[0].isFiring);
}

TEST_F(MouseDataTest, TurningAcrossTheBackIsASmallTurn) {
    MousePanelAddAngles(100, 0.f, 179.f, 0);
    MousePanelAddAngles(101, 0.f, -179.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaYaw, -2.f);
}

TEST_F(MouseDataTest, AveragesTheLastThreeTicks) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 0.f, -3.f, 0);  // 3 right
    MousePanelAddAngles(102, 0.f, -3.f, 0);  // 0
    MousePanelAddAngles(103, 0.f, -3.f, 0);  // 0
    MousePanelAddAngles(104, 0.f, -3.f, 0);  // 0, the 3 is out of the window

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 4u);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaYaw, 3.f);
    EXPECT_FLOAT_EQ(snapshot.samples[1].deltaYaw, 1.5f);
    EXPECT_FLOAT_EQ(snapshot.samples[2].deltaYaw, 1.f);
    EXPECT_FLOAT_EQ(snapshot.samples[3].deltaYaw, 0.f);
}

TEST_F(MouseDataTest, MarksTheTicksWhileFiring) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 0.f, 0.f, ATTACK);
    MousePanelAddAngles(102, 0.f, 0.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 2u);
    EXPECT_TRUE(snapshot.samples[0].isFiring);
    EXPECT_FALSE(snapshot.samples[1].isFiring);
}

TEST_F(MouseDataTest, OnlyTheFirstCallOfATickCounts) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 0.f, -1.f, 0);
    MousePanelAddAngles(101, 0.f, -50.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaYaw, 1.f);
}

TEST_F(MouseDataTest, SkippedTicksGiveATurnPerTick) {
    // At a fast playback speed, frames skip demo ticks.
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(104, 8.f, -4.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaYaw, 1.f);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaPitch, 2.f);
}

TEST_F(MouseDataTest, SeekingBackStartsOver) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 0.f, -1.f, 0);
    MousePanelAddAngles(50, 0.f, 90.f, 0);

    EXPECT_TRUE(GetMousePanelSnapshot().samples.empty());

    MousePanelAddAngles(51, 0.f, 89.f, 0);
    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaYaw, 1.f);
}

TEST_F(MouseDataTest, ALongGapStartsOver) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 0.f, -1.f, 0);
    MousePanelAddAngles(200, 0.f, 90.f, 0);

    EXPECT_TRUE(GetMousePanelSnapshot().samples.empty());
}

TEST_F(MouseDataTest, IgnoresAnglesThatArentNumbers) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, NAN, 0.f, 0);
    MousePanelAddAngles(102, 0.f, -2.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_EQ(snapshot.samples[0].tick, 102);
    EXPECT_FLOAT_EQ(snapshot.samples[0].deltaYaw, 1.f);
}

TEST_F(MouseDataTest, KeepsTheLastTwoSeconds) {
    for (int tick = 0; tick <= 3 * MOUSE_HISTORY_TICKS; tick++) {
        MousePanelAddAngles(tick, 0.f, 0.f, 0);
    }

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_FALSE(snapshot.samples.empty());
    EXPECT_EQ(snapshot.samples.back().tick, 3 * MOUSE_HISTORY_TICKS);
    EXPECT_LE(snapshot.samples.back().tick - snapshot.samples.front().tick, MOUSE_HISTORY_TICKS);
    EXPECT_EQ((int)snapshot.samples.size(), MOUSE_HISTORY_TICKS + 1);
}

TEST_F(MouseDataTest, ResetForgetsEverything) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 0.f, -1.f, 0);
    MousePanelReset();
    MousePanelAddAngles(102, 0.f, -2.f, 0);

    EXPECT_TRUE(GetMousePanelSnapshot().samples.empty());
}

TEST_F(MouseDataTest, PositionAddsUpTheTurnsAndStaysWhenTheMouseStops) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 1.f, -2.f, 0);
    MousePanelAddAngles(102, 2.f, -3.f, 0);
    MousePanelAddAngles(103, 2.f, -3.f, 0);
    MousePanelAddAngles(104, 2.f, -3.f, 0);
    MousePanelAddAngles(105, 2.f, -3.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 5u);
    EXPECT_DOUBLE_EQ(snapshot.samples[0].positionYaw, 2.0);
    EXPECT_DOUBLE_EQ(snapshot.samples[0].positionPitch, 1.0);
    EXPECT_DOUBLE_EQ(snapshot.samples.back().positionYaw, 3.0);
    EXPECT_DOUBLE_EQ(snapshot.samples.back().positionPitch, 2.0);
    EXPECT_FLOAT_EQ(snapshot.samples.back().deltaYaw, 0.f);
}

TEST_F(MouseDataTest, PositionCountsTheWholeTurnOfSkippedTicks) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(104, 8.f, -4.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_DOUBLE_EQ(snapshot.samples[0].positionYaw, 4.0);
    EXPECT_DOUBLE_EQ(snapshot.samples[0].positionPitch, 8.0);
}

TEST_F(MouseDataTest, ASeekKeepsThePosition) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 0.f, -3.f, 0);
    MousePanelAddAngles(50, 0.f, 90.f, 0);
    MousePanelAddAngles(51, 0.f, 89.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_DOUBLE_EQ(snapshot.samples[0].positionYaw, 4.0);
}

TEST_F(MouseDataTest, ResetPutsThePositionBackToTheCentre) {
    MousePanelAddAngles(100, 0.f, 0.f, 0);
    MousePanelAddAngles(101, 0.f, -3.f, 0);
    MousePanelReset();
    MousePanelAddAngles(102, 0.f, 0.f, 0);
    MousePanelAddAngles(103, 0.f, -1.f, 0);

    MouseSnapshot snapshot = GetMousePanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_DOUBLE_EQ(snapshot.samples[0].positionYaw, 1.0);
}

TEST(WrapToRangeTest, KeepsPositionsInsideTheGraph) {
    EXPECT_FLOAT_EQ(WrapToRange(0.0, 4.f), 0.f);
    EXPECT_FLOAT_EQ(WrapToRange(3.5, 4.f), 3.5f);
    EXPECT_FLOAT_EQ(WrapToRange(-3.5, 4.f), -3.5f);
}

TEST(WrapToRangeTest, ComesBackInOnTheOtherSide) {
    EXPECT_FLOAT_EQ(WrapToRange(5.0, 4.f), -3.f);  // Past the right edge, in from the left
    EXPECT_FLOAT_EQ(WrapToRange(-5.0, 4.f), 3.f);  // Past the left edge, in from the right
    EXPECT_FLOAT_EQ(WrapToRange(4.0, 4.f), -4.f);
    EXPECT_FLOAT_EQ(WrapToRange(8.0 * 10 + 1.0, 4.f), 1.f);  // Ten whole widths further
    EXPECT_FLOAT_EQ(WrapToRange(-8.0 * 10 - 1.0, 4.f), -1.f);
}

TEST(WrapToRangeTest, IgnoresBadValues) {
    EXPECT_FLOAT_EQ(WrapToRange(5.0, 0.f), 0.f);
    EXPECT_FLOAT_EQ(WrapToRange(5.0, -4.f), 0.f);
    EXPECT_FLOAT_EQ(WrapToRange(NAN, 4.f), 0.f);
}

TEST_F(MouseDataTest, ClampsTheVerticalRange) {
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangePitch, 20.f);

    SetMousePanelRange(0.1f);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangePitch, 1.f);

    SetMousePanelRange(500.f);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangePitch, 90.f);

    SetMousePanelRange(NAN);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangePitch, 90.f);

    SetMousePanelRange(4.5f);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangePitch, 4.5f);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangeYaw, 90.f);
}

TEST_F(MouseDataTest, ClampsTheHorizontalRange) {
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangeYaw, 90.f);

    SetMousePanelHorizontalRange(0.1f);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangeYaw, 1.f);

    SetMousePanelHorizontalRange(500.f);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangeYaw, 180.f);

    SetMousePanelHorizontalRange(NAN);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangeYaw, 180.f);

    SetMousePanelHorizontalRange(60.f);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangeYaw, 60.f);
    EXPECT_FLOAT_EQ(GetMousePanelSnapshot().rangePitch, 20.f);
}

}  // namespace
