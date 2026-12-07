// Unit tests of the accuracy graph's data side (cs2-server-plugin/ui/accuracy_data.cpp): speed averaging, shots (from
// the shot count, or attack presses without it), hits, damage and the slowdown it causes,
// seeks and teleports, history length, and the speed lookup the panel uses to judge each shot.

#include <gtest/gtest.h>

#include "ui/accuracy_data.h"

namespace {

constexpr uint64_t ATTACK = 0x1;
constexpr float TICKS_PER_SECOND = 64.f;

// The player's shot and hit counts.
AccuracyPlayerState Counts(int shotsFired, int totalHits = ACCURACY_COUNT_UNKNOWN) {
    AccuracyPlayerState state;
    state.shotsFired = shotsFired;
    state.totalHits = totalHits;

    return state;
}

// The player's health and slowdown.
AccuracyPlayerState Combat(int health, float velocityModifier) {
    AccuracyPlayerState state;
    state.health = health;
    state.velocityModifier = velocityModifier;

    return state;
}

// Ticks of the shots, oldest first.
std::vector<int> ShotTicks() {
    std::vector<int> ticks;
    for (const AccuracyShot& shot : GetAccuracyPanelSnapshot().shots) {
        ticks.push_back(shot.tick);
    }

    return ticks;
}

// Ticks of the shots that hit, oldest first.
std::vector<int> HitTicks() {
    std::vector<int> ticks;
    for (const AccuracyShot& shot : GetAccuracyPanelSnapshot().shots) {
        if (shot.isHit) {
            ticks.push_back(shot.tick);
        }
    }

    return ticks;
}

// Ticks of the samples taken while the player was slowed down by damage, oldest first.
std::vector<int> TaggedTicks() {
    std::vector<int> ticks;
    for (const AccuracySample& sample : GetAccuracyPanelSnapshot().samples) {
        if (sample.isTagged) {
            ticks.push_back(sample.tick);
        }
    }

    return ticks;
}

// The data side keeps global state: every test starts from a reset panel with the default settings.
class AccuracyDataTest : public ::testing::Test {
   protected:
    void SetUp() override {
        SetAccuracySmoothingTicks(10.f);
        SetAccuracyLimit(73.f);
        AccuracyPanelReset();
    }

    void TearDown() override { SetAccuracyPanelVisible(false); }

    // Moves along x by `unitsPerTick` every tick, from `firstTick` to `lastTick` included, without shooting.
    static void Walk(int firstTick, int lastTick, float unitsPerTick, float startX = 0.f) {
        for (int tick = firstTick; tick <= lastTick; tick++) {
            AccuracyPanelAddPosition(tick, startX + (tick - firstTick) * unitsPerTick, 0.f, 0);
        }
    }
};

TEST_F(AccuracyDataTest, StartsEmpty) {
    AccuracySnapshot snapshot = GetAccuracyPanelSnapshot();

    EXPECT_TRUE(snapshot.samples.empty());
    EXPECT_TRUE(snapshot.shots.empty());
    EXPECT_FLOAT_EQ(snapshot.limit, 73.f);
}

TEST_F(AccuracyDataTest, ConstantSpeedIsMeasuredInUnitsPerSecond) {
    // 1 unit per tick at 64 ticks per second.
    Walk(100, 120, 1.f);

    AccuracySnapshot snapshot = GetAccuracyPanelSnapshot();
    // The first sample needs a full window of 10 ticks (tick 110), then one per tick up to 120.
    ASSERT_EQ(snapshot.samples.size(), 11u);
    for (const AccuracySample& sample : snapshot.samples) {
        EXPECT_NEAR(sample.speed, TICKS_PER_SECOND, 0.01f);
    }
    // Each sample is stamped with the newest tick of its averaging window, so the graph doesn't trail the playback.
    EXPECT_EQ(snapshot.samples.front().tick, 110);
    EXPECT_EQ(snapshot.samples.back().tick, 120);
}

TEST_F(AccuracyDataTest, NoSampleBeforeTheWindowIsFull) {
    Walk(100, 109, 1.f);
    EXPECT_TRUE(GetAccuracyPanelSnapshot().samples.empty());

    AccuracyPanelAddPosition(110, 10.f, 0.f, 0);
    EXPECT_EQ(GetAccuracyPanelSnapshot().samples.size(), 1u);
}

TEST_F(AccuracyDataTest, OnlyTheFirstCallOfATickCounts) {
    Walk(100, 110, 1.f);
    // A second frame of the same demo tick, even far away, adds nothing and isn't taken for a teleport.
    AccuracyPanelAddPosition(110, 999.f, 999.f, 0);

    AccuracySnapshot snapshot = GetAccuracyPanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_NEAR(snapshot.samples[0].speed, TICKS_PER_SECOND, 0.01f);
}

TEST_F(AccuracyDataTest, SmoothingSetsTheAveragingWindow) {
    SetAccuracySmoothingTicks(4.f);
    // 2 units per tick: 8 units over a 4 tick window, 128 units per second.
    Walk(0, 4, 2.f);

    AccuracySnapshot snapshot = GetAccuracyPanelSnapshot();
    ASSERT_EQ(snapshot.samples.size(), 1u);
    EXPECT_EQ(snapshot.samples[0].tick, 4);
    EXPECT_NEAR(snapshot.samples[0].speed, 128.f, 0.01f);
}

TEST_F(AccuracyDataTest, SmoothingIsClampedBetween2And32) {
    SetAccuracySmoothingTicks(1.f);
    Walk(0, 1, 1.f);
    EXPECT_TRUE(GetAccuracyPanelSnapshot().samples.empty()) << "a window below 2 ticks is raised to 2";
    AccuracyPanelAddPosition(2, 2.f, 0.f, 0);
    EXPECT_EQ(GetAccuracyPanelSnapshot().samples.size(), 1u);

    AccuracyPanelReset();
    SetAccuracySmoothingTicks(100.f);
    Walk(0, 31, 1.f);
    EXPECT_TRUE(GetAccuracyPanelSnapshot().samples.empty()) << "a window above 32 ticks is lowered to 32";
    AccuracyPanelAddPosition(32, 32.f, 0.f, 0);
    EXPECT_EQ(GetAccuracyPanelSnapshot().samples.size(), 1u);
}

TEST_F(AccuracyDataTest, AShotHasItsSpeedAsSoonAsItIsFired) {
    Walk(100, 110, 1.f);
    AccuracyPanelAddPosition(111, 11.f, 0.f, ATTACK);

    AccuracySnapshot snapshot = GetAccuracyPanelSnapshot();
    ASSERT_EQ(snapshot.shots.size(), 1u);
    float speed = 0.f;
    // In the same frame: the panel draws the shot right away rather than half a smoothing window later.
    ASSERT_TRUE(FindAccuracySpeedAtTick(snapshot.samples, snapshot.shots[0].tick, &speed));
    EXPECT_NEAR(speed, TICKS_PER_SECOND, 0.01f);
}

TEST_F(AccuracyDataTest, AShotIsAPressOfTheAttackButton) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, ATTACK);  // pressed: shot
    AccuracyPanelAddPosition(11, 1.f, 0.f, ATTACK);  // still held: no new shot
    AccuracyPanelAddPosition(12, 2.f, 0.f, 0);  // released
    AccuracyPanelAddPosition(13, 3.f, 0.f, ATTACK);  // pressed again: shot
    AccuracyPanelAddPosition(14, 4.f, 0.f, 0x2);  // another button: no shot

    EXPECT_EQ(ShotTicks(), (std::vector<int>{10, 13}));
}

TEST_F(AccuracyDataTest, EveryBulletOfASprayIsAShot) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, 0, Counts(0));  // baseline
    AccuracyPanelAddPosition(11, 1.f, 0.f, ATTACK, Counts(1));  // first bullet
    AccuracyPanelAddPosition(12, 2.f, 0.f, ATTACK, Counts(2));
    AccuracyPanelAddPosition(12, 2.f, 0.f, ATTACK, Counts(2));  // second frame of the same tick: nothing new
    AccuracyPanelAddPosition(13, 3.f, 0.f, ATTACK, Counts(2));  // between two bullets
    AccuracyPanelAddPosition(14, 4.f, 0.f, ATTACK, Counts(3));

    EXPECT_EQ(ShotTicks(), (std::vector<int>{11, 12, 14}));
}

TEST_F(AccuracyDataTest, ReleasingTheButtonResetsTheCountWithoutAShot) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, 0, Counts(0));
    AccuracyPanelAddPosition(11, 1.f, 0.f, ATTACK, Counts(1));
    AccuracyPanelAddPosition(12, 2.f, 0.f, ATTACK, Counts(2));
    AccuracyPanelAddPosition(13, 3.f, 0.f, 0, Counts(0));  // released
    AccuracyPanelAddPosition(14, 4.f, 0.f, ATTACK, Counts(1));  // tapped again
    AccuracyPanelAddPosition(15, 5.f, 0.f, ATTACK, Counts(3));  // two bullets since the last read
    // Released and pressed again between two reads: the count drops from 3 to 1, the first bullet of a new burst.
    AccuracyPanelAddPosition(16, 6.f, 0.f, ATTACK, Counts(1));

    EXPECT_EQ(ShotTicks(), (std::vector<int>{11, 12, 14, 15, 15, 16}));
}

TEST_F(AccuracyDataTest, TheFirstCountOnlySetsTheBaseline) {
    // Spectating someone in the middle of a spray: the bullets fired before aren't drawn at this tick.
    AccuracyPanelAddPosition(10, 0.f, 0.f, ATTACK, Counts(5));
    EXPECT_TRUE(ShotTicks().empty());

    AccuracyPanelAddPosition(11, 1.f, 0.f, ATTACK, Counts(6));
    EXPECT_EQ(ShotTicks(), (std::vector<int>{11}));

    // A seek drops the baseline too.
    AccuracyPanelAddPosition(100, 2.f, 0.f, ATTACK, Counts(20));
    EXPECT_TRUE(ShotTicks().empty());
    AccuracyPanelAddPosition(101, 3.f, 0.f, ATTACK, Counts(21));
    EXPECT_EQ(ShotTicks(), (std::vector<int>{101}));

    // And so does a reset.
    AccuracyPanelReset();
    AccuracyPanelAddPosition(102, 4.f, 0.f, ATTACK, Counts(22));
    EXPECT_TRUE(ShotTicks().empty());
}

TEST_F(AccuracyDataTest, SeveralBulletsInOneUpdateAreSeveralShots) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, 0, Counts(0));
    // The playback skipped ticks between two frames, at a high demo speed.
    AccuracyPanelAddPosition(14, 4.f, 0.f, ATTACK, Counts(3));
    EXPECT_EQ(ShotTicks(), (std::vector<int>{14, 14, 14}));

    // A bad read is capped rather than drawn as a wall of shots.
    AccuracyPanelAddPosition(15, 5.f, 0.f, ATTACK, Counts(1000003));
    EXPECT_EQ(ShotTicks().size(), 3u + 32u);
}

TEST_F(AccuracyDataTest, WithoutACountShotsComeFromAttackPresses) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, ATTACK, Counts(0));
    AccuracyPanelAddPosition(11, 1.f, 0.f, ATTACK, Counts(1));  // a bullet of the count
    // The count can't be read anymore while the button is still held: not a new press, no shot.
    AccuracyPanelAddPosition(12, 2.f, 0.f, ATTACK, Counts(ACCURACY_COUNT_UNKNOWN));
    AccuracyPanelAddPosition(13, 3.f, 0.f, 0, Counts(ACCURACY_COUNT_UNKNOWN));
    AccuracyPanelAddPosition(14, 4.f, 0.f, ATTACK, Counts(ACCURACY_COUNT_UNKNOWN));  // a press
    AccuracyPanelAddPosition(15, 5.f, 0.f, ATTACK, Counts(ACCURACY_COUNT_UNKNOWN));  // held
    // The count is back: it sets a new baseline.
    AccuracyPanelAddPosition(16, 6.f, 0.f, ATTACK, Counts(4));
    AccuracyPanelAddPosition(17, 7.f, 0.f, ATTACK, Counts(5));

    EXPECT_EQ(ShotTicks(), (std::vector<int>{11, 14, 17}));
}

TEST_F(AccuracyDataTest, AHitMarksTheBulletItCameWith) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, 0, Counts(0, 7));  // baselines: 7 hits earlier in the demo
    AccuracyPanelAddPosition(11, 1.f, 0.f, ATTACK, Counts(1, 7));  // miss
    AccuracyPanelAddPosition(12, 2.f, 0.f, ATTACK, Counts(2, 8));  // hit in the same tick as the bullet
    AccuracyPanelAddPosition(13, 3.f, 0.f, ATTACK, Counts(3, 8));  // its hit comes a tick later
    AccuracyPanelAddPosition(14, 4.f, 0.f, ATTACK, Counts(3, 9));
    AccuracyPanelAddPosition(15, 5.f, 0.f, ATTACK, Counts(4, 9));  // miss

    EXPECT_EQ(ShotTicks(), (std::vector<int>{11, 12, 13, 15}));
    EXPECT_EQ(HitTicks(), (std::vector<int>{12, 13}));
}

TEST_F(AccuracyDataTest, AHitWithoutARecentBulletIsDropped) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, 0, Counts(0, 0));
    AccuracyPanelAddPosition(11, 1.f, 0.f, ATTACK, Counts(1, 0));
    // 9 ticks later: beyond the 8 tick delay a hit can come after its bullet.
    for (int tick = 12; tick <= 19; tick++) {
        AccuracyPanelAddPosition(tick, (float)tick - 10.f, 0.f, 0, Counts(0, 0));
    }
    AccuracyPanelAddPosition(20, 10.f, 0.f, 0, Counts(0, 1));
    EXPECT_TRUE(HitTicks().empty());

    // The pellets of a shotgun shell: one bullet, several hits, and the earlier miss stays a miss.
    AccuracyPanelAddPosition(21, 11.f, 0.f, ATTACK, Counts(1, 1));
    AccuracyPanelAddPosition(22, 12.f, 0.f, ATTACK, Counts(1, 4));
    EXPECT_EQ(ShotTicks(), (std::vector<int>{11, 21}));
    EXPECT_EQ(HitTicks(), (std::vector<int>{21}));
}

TEST_F(AccuracyDataTest, TheFirstHitCountOnlySetsTheBaseline) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, ATTACK, Counts(0, ACCURACY_COUNT_UNKNOWN));
    AccuracyPanelAddPosition(11, 1.f, 0.f, ATTACK, Counts(1, ACCURACY_COUNT_UNKNOWN));  // no hit count: not a hit
    AccuracyPanelAddPosition(12, 2.f, 0.f, ATTACK, Counts(2, 30));  // the first count isn't 30 hits of these bullets
    EXPECT_TRUE(HitTicks().empty());

    // A lower count (a new pawn) is a new baseline, not a hit.
    AccuracyPanelAddPosition(13, 3.f, 0.f, ATTACK, Counts(3, 0));
    EXPECT_TRUE(HitTicks().empty());
    AccuracyPanelAddPosition(14, 4.f, 0.f, ATTACK, Counts(4, 1));
    EXPECT_EQ(HitTicks(), (std::vector<int>{14}));
}

TEST_F(AccuracyDataTest, DamageIsADropOfHealth) {
    AccuracyPanelAddPosition(10, 0.f, 0.f, 0, Combat(100, 1.f));  // baseline
    AccuracyPanelAddPosition(11, 1.f, 0.f, 0, Combat(100, 1.f));
    AccuracyPanelAddPosition(12, 2.f, 0.f, 0, Combat(73, 0.5f));  // a bullet, a grenade, a fall...
    AccuracyPanelAddPosition(12, 2.f, 0.f, 0, Combat(73, 0.5f));  // second frame of the same tick: nothing new
    AccuracyPanelAddPosition(13, 3.f, 0.f, 0, Combat(73, 0.6f));
    AccuracyPanelAddPosition(14, 4.f, 0.f, 0, Combat(0, 0.6f));  // killed
    AccuracyPanelAddPosition(15, 5.f, 0.f, 0, Combat(100, 1.f));  // more health: not damage
    AccuracyPanelAddPosition(16, 6.f, 0.f, 0, Combat(90, 0.5f));

    EXPECT_EQ(GetAccuracyPanelSnapshot().damageTicks, (std::vector<int>{12, 14, 16}));
}

TEST_F(AccuracyDataTest, TheFirstHealthOnlySetsTheBaseline) {
    // Spectating someone already hurt isn't damage.
    AccuracyPanelAddPosition(10, 0.f, 0.f, 0, Combat(50, 1.f));
    // Nor a health that couldn't be read for a frame.
    AccuracyPanelAddPosition(11, 1.f, 0.f, 0, Combat(ACCURACY_COUNT_UNKNOWN, 1.f));
    AccuracyPanelAddPosition(12, 2.f, 0.f, 0, Combat(40, 1.f));
    EXPECT_TRUE(GetAccuracyPanelSnapshot().damageTicks.empty());

    AccuracyPanelAddPosition(13, 3.f, 0.f, 0, Combat(30, 1.f));
    EXPECT_EQ(GetAccuracyPanelSnapshot().damageTicks, (std::vector<int>{13}));

    // Nor the health after a seek, which also forgets the damage before it.
    AccuracyPanelAddPosition(100, 4.f, 0.f, 0, Combat(20, 1.f));
    EXPECT_TRUE(GetAccuracyPanelSnapshot().damageTicks.empty());
}

// Feeds one position per tick from `firstTick`, with these velocity modifiers, at full health.
void Slowdown(int firstTick, const std::vector<float>& modifiers) {
    for (size_t i = 0; i < modifiers.size(); i++) {
        int tick = firstTick + (int)i;
        AccuracyPanelAddPosition(tick, (float)tick, 0.f, 0, Combat(100, modifiers[i]));
    }
}

TEST_F(AccuracyDataTest, OnlyTheFirstTwentiethOfTheSlowdownIsTagged) {
    SetAccuracySmoothingTicks(2.f);
    // Hit at tick 3 down to 0.5, then back to 1 at 0.06 per tick: 9 ticks of slowdown, a twentieth of the way back
    // (0.525) is passed at tick 4.
    Slowdown(0, {1.f, 1.f, 1.f, 0.5f, 0.56f, 0.62f, 0.68f, 0.74f, 0.8f, 0.86f, 0.92f, 0.98f, 1.f, 1.f});

    EXPECT_EQ(TaggedTicks(), (std::vector<int>{3}));
}

TEST_F(AccuracyDataTest, TheTwentiethIsMeasuredFromTheLowestModifier) {
    SetAccuracySmoothingTicks(2.f);
    // Slower recovery from 0.2: a twentieth of the way back is 0.24.
    Slowdown(0, {1.f, 1.f, 1.f, 0.2f, 0.21f, 0.22f, 0.23f, 0.25f, 0.27f});

    EXPECT_EQ(TaggedTicks(), (std::vector<int>{3, 4, 5, 6}));
}

TEST_F(AccuracyDataTest, AHitDuringTheSlowdownStartsANewTaggedStretch) {
    SetAccuracySmoothingTicks(2.f);
    // Hit at tick 3, past its first twentieth at tick 4, hit again at tick 6 down to 0.7 (a twentieth back: 0.715).
    Slowdown(0, {1.f, 1.f, 1.f, 0.5f, 0.6f, 0.8f, 0.7f, 0.71f, 0.74f, 0.76f});

    EXPECT_EQ(TaggedTicks(), (std::vector<int>{3, 6, 7}));
}

TEST_F(AccuracyDataTest, WithoutASlowdownNothingIsTagged) {
    SetAccuracySmoothingTicks(2.f);
    for (int tick = 0; tick < 8; tick++) {
        AccuracyPanelAddPosition(tick, (float)tick, 0.f, 0, Combat(100 - tick, -1.f));
    }

    EXPECT_TRUE(TaggedTicks().empty());
    EXPECT_EQ(GetAccuracyPanelSnapshot().damageTicks.size(), 7u) << "the damage doesn't need the slowdown";
}

TEST_F(AccuracyDataTest, OldDamageIsForgotten) {
    AccuracyPanelAddPosition(0, 0.f, 0.f, 0, Combat(100, 1.f));
    AccuracyPanelAddPosition(1, 1.f, 0.f, 0, Combat(90, 0.5f));
    Walk(2, ACCURACY_HISTORY_TICKS + 1, 1.f, 2.f);
    EXPECT_EQ(GetAccuracyPanelSnapshot().damageTicks, (std::vector<int>{1}));

    AccuracyPanelAddPosition(ACCURACY_HISTORY_TICKS + 2, ACCURACY_HISTORY_TICKS + 2.f, 0.f, 0);
    EXPECT_TRUE(GetAccuracyPanelSnapshot().damageTicks.empty());
}

TEST_F(AccuracyDataTest, ASeekForwardStartsOver) {
    Walk(100, 120, 1.f);
    AccuracyPanelAddPosition(121, 21.f, 0.f, ATTACK);
    // 40 ticks later: more than the 32 tick gap a playback can make, the demo was seeked.
    AccuracyPanelAddPosition(161, 22.f, 0.f, 0);

    AccuracySnapshot snapshot = GetAccuracyPanelSnapshot();
    EXPECT_TRUE(snapshot.samples.empty());
    EXPECT_TRUE(snapshot.shots.empty());
}

TEST_F(AccuracyDataTest, ASeekBackwardStartsOver) {
    Walk(100, 120, 1.f);
    AccuracyPanelAddPosition(90, 0.f, 0.f, 0);

    EXPECT_TRUE(GetAccuracyPanelSnapshot().samples.empty());
}

TEST_F(AccuracyDataTest, ATeleportStartsOverButFastMovementDoesNot) {
    Walk(100, 120, 1.f);
    // 78 units in one tick is just under 5000 units per second: still a movement.
    AccuracyPanelAddPosition(121, 20.f + 78.f, 0.f, 0);
    EXPECT_EQ(GetAccuracyPanelSnapshot().samples.size(), 12u);

    // 1000 units in one tick: the player was teleported (respawn), the history doesn't lead there.
    AccuracyPanelAddPosition(122, 20.f + 78.f + 1000.f, 0.f, 0);
    EXPECT_TRUE(GetAccuracyPanelSnapshot().samples.empty());
}

TEST_F(AccuracyDataTest, KeepsThreeSecondsOfHistory) {
    Walk(0, 400, 1.f);

    AccuracySnapshot snapshot = GetAccuracyPanelSnapshot();
    ASSERT_FALSE(snapshot.samples.empty());
    EXPECT_EQ(snapshot.samples.back().tick, 400);
    EXPECT_EQ(snapshot.samples.front().tick, 400 - ACCURACY_HISTORY_TICKS);
    EXPECT_EQ(snapshot.samples.size(), (size_t)(ACCURACY_HISTORY_TICKS + 1));
}

TEST_F(AccuracyDataTest, OldShotsAreForgotten) {
    AccuracyPanelAddPosition(0, 0.f, 0.f, ATTACK);
    Walk(1, ACCURACY_HISTORY_TICKS, 1.f, 1.f);
    EXPECT_EQ(ShotTicks(), (std::vector<int>{0}));

    AccuracyPanelAddPosition(ACCURACY_HISTORY_TICKS + 1, ACCURACY_HISTORY_TICKS + 1.f, 0.f, 0);
    EXPECT_TRUE(ShotTicks().empty());
}

TEST_F(AccuracyDataTest, SettingsAreReported) {
    SetAccuracyLimit(77.f);
    EXPECT_FLOAT_EQ(GetAccuracyPanelSnapshot().limit, 77.f);

    Walk(100, 120, 1.f);
    SetAccuracyPanelVisible(true);
    EXPECT_TRUE(IsAccuracyPanelVisible());
    EXPECT_TRUE(GetAccuracyPanelSnapshot().samples.empty()) << "switching the panel on starts over";
}

TEST(FindAccuracySpeedAtTick, UsesTheNearestSampleWithinTheRecordedRange) {
    std::vector<AccuracySample> samples = {{10, 50.f}, {20, 100.f}, {30, 150.f}};
    float speed = -1.f;

    EXPECT_FALSE(FindAccuracySpeedAtTick(samples, 9, &speed)) << "before the first sample";
    EXPECT_FALSE(FindAccuracySpeedAtTick(samples, 31, &speed)) << "after the last sample";
    EXPECT_FALSE(FindAccuracySpeedAtTick({}, 10, &speed));
    EXPECT_FLOAT_EQ(speed, -1.f) << "untouched when not found";

    ASSERT_TRUE(FindAccuracySpeedAtTick(samples, 14, &speed));
    EXPECT_FLOAT_EQ(speed, 50.f);
    ASSERT_TRUE(FindAccuracySpeedAtTick(samples, 16, &speed));
    EXPECT_FLOAT_EQ(speed, 100.f);
    ASSERT_TRUE(FindAccuracySpeedAtTick(samples, 15, &speed));
    EXPECT_FLOAT_EQ(speed, 50.f) << "a tie goes to the earlier sample";
    ASSERT_TRUE(FindAccuracySpeedAtTick(samples, 30, &speed));
    EXPECT_FLOAT_EQ(speed, 150.f);
}

}  // namespace
