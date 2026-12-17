#include <doctest/doctest.h>
#include "audio/Playback.hpp"
#include <initializer_list>

using namespace practice;

TEST_CASE("Playback - preview timestamps and fade envelope")
{
    REQUIRE(Preview::startFrame(1000, 44100, 441000) == 44100);
    REQUIRE(Preview::startFrame(0, 44100, 441000) == 0);
    REQUIRE(Preview::startFrame(-1, 48000, 480000) == 192000);
    REQUIRE(Preview::startFrame(90000, 48000, 480000) == 192000);
    REQUIRE(Preview::startFrame(-1, 48000, -1) == 0);
    REQUIRE(Preview::gain(0, 48000, 48000) == 0);
    REQUIRE(Preview::gain(47999, 48000, 48000) == 0);
    REQUIRE(Preview::gain(24000, 48000, 48000) == .65f);
}

TEST_CASE("Playback - monotonic clock, underruns and end of stream")
{
    PlaybackClock clock;
    clock.rate = 44100;
    clock.update(0, false, false);
    REQUIRE(clock.underruns == 0);
    clock.update(2205, true, false);
    REQUIRE(clock.elapsed == 50);
    clock.update(0, true, false);
    REQUIRE(clock.elapsed == 50);
    clock.completed = 4096;
    clock.update(314, true, false);
    REQUIRE(clock.elapsed == 100);
    clock.completed = 8192;
    clock.update(0, false, false);
    clock.update(0, false, false);
    REQUIRE(clock.underruns == 1);
    clock.update(0, true, false);
    clock.completed = 44100ULL * 600;
    clock.update(0, false, true);
    REQUIRE((clock.elapsed == 600000 && clock.underruns == 1));
}

TEST_CASE("Playback - timing offsets respect track bounds")
{
    REQUIRE(adjustedTime(0, 150, 30000) == 0);
    REQUIRE(adjustedTime(2100, 100, 30000) == 2000);
    REQUIRE(adjustedTime(1900, -100, 30000) == 2000);
    REQUIRE(adjustedTime(29950, -100, 30000) == 29999);
    REQUIRE(adjustedTime(30000, 250, 30000) == 30000);
}

TEST_CASE("Playback - a seek changes song time without counting the skipped time as played")
{
    PlaybackClock clock;
    clock.rate = 44100;
    clock.origin = clock.completed = 220500;
    clock.update(0, true, false);
    CHECK(clock.elapsed == 5000);
    CHECK(clock.played() == 0);
    clock.update(2205, true, false);
    CHECK(clock.elapsed == 5050);
    CHECK(clock.played() == 50);
}

TEST_CASE("Playback - speed and pause preserve source timestamps and real playtime")
{
    for (double speed : {1.5, .75}) {
        PlaybackClock clock;
        clock.rate = 48000;
        clock.speed = speed;
        clock.origin = clock.completed = 240000;
        clock.update(0, true, false);
        CHECK(clock.elapsed == 5000);
        CHECK(clock.played() == 0);

        auto frames = unsigned(48000 * speed / 10);
        clock.update(frames, true, false);
        CHECK(clock.elapsed == 5000 + clock.songDuration(100));
        CHECK(clock.played() == 100);
        clock.paused = true;
        clock.update(0, false, false);
        CHECK(clock.underruns == 0);
        CHECK(clock.played() == 100);
        clock.paused = false;
        clock.completed += frames;
        clock.update(frames, true, false);
        CHECK(clock.elapsed == 5000 + clock.songDuration(200));
        CHECK(clock.played() == 200);
        clock.completed += frames;
        clock.update(0, false, true);
        CHECK(clock.played() == 200);
        CHECK(clock.underruns == 0);
    }
}
