#include <doctest/doctest.h>
#include "storage/Profile.hpp"
#include <cstdio>
#include <filesystem>

using namespace practice;

TEST_CASE("Profile - grades and score ties")
{
    Chart chart;
    chart.next = chart.perfect = 100;
    CHECK(Result::from(chart).rank == Rank::SS);
    for (auto [perfect, expected] : {std::pair{91, Rank::S}, {85, Rank::A}, {71, Rank::B},
                                     {61, Rank::C}, {60, Rank::D}}) {
        chart.perfect = perfect;
        chart.good = 100 - perfect;
        CHECK(Result::from(chart).rank == expected);
    }
    chart.failed = true;
    CHECK_FALSE(Result::from(chart).beats({}));
    Result best{500, 9000, 5, Rank::A};
    CHECK_FALSE(best.beats(best));
    CHECK(Result{500, 9500, 4, Rank::A}.beats(best));
}

TEST_CASE("Profile - failed attempts count and only clears set chart records")
{
    Profile profile;
    Chart chart;
    chart.end = 500;
    chart.next = chart.perfect = chart.best = 2;
    CHECK_FALSE(profile.finish("a", chart, 300));
    CHECK(profile.totals.plays == 0);
    chart.time = 500;
    chart.bonus = 100;
    CHECK(profile.finish("a", chart, 500));
    chart.failed = true;
    chart.next = 4;
    chart.perfect = 3;
    CHECK_FALSE(profile.finish("a", chart, 400));
    CHECK(profile.record("a").best.score == 700);
    CHECK(profile.record("a").plays == 2);
    CHECK(profile.record("b").plays == 0);
    CHECK(profile.totals.clears == 1);
    CHECK(profile.totals.milliseconds == 900);
    CHECK(profile.totals.accuracy() == doctest::Approx(250.0 / 3));
}

TEST_CASE("Profile - round trip and recovery after a truncated save")
{
    namespace fs = std::filesystem;
    struct SaveDirectory {
        fs::path path;
        ~SaveDirectory()
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
    };
    const fs::path directory = "build/profile-recovery-test";
    REQUIRE(fs::create_directory(directory));
    const SaveDirectory fixture{directory};
    const std::string base = (fixture.path / "profile").string();
    Profile profile;
    REQUIRE(profile.load(base));
    Chart chart;
    chart.next = chart.perfect = 1;
    chart.noFail = true;
    const char* path = "my song/quoted \"chart\".osu";
    REQUIRE(profile.finish(path, chart, 1234));
    REQUIRE(profile.save(base));
    auto files = fs::directory_iterator(fixture.path);
    REQUIRE(files != fs::directory_iterator{});
    fs::path first = files->path();
    profile.toggleFavourite("song.mp3");
    REQUIRE(profile.save(base));
    Profile restored;
    REQUIRE(restored.load(base));
    CHECK(restored.record(path).best.noFail);
    CHECK(restored.record(path).best.accuracy == 10000);
    CHECK(restored.favourite("song.mp3"));
    auto truncate = [](const fs::path& path) {
        auto file = std::fopen(path.c_str(), "wb");
        REQUIRE(file);
        REQUIRE(std::fclose(file) == 0);
    };
    bool damaged = false;
    for (const auto& file : fs::directory_iterator(fixture.path)) {
        if (file.path() != first) {
            truncate(file.path());
            damaged = true;
        }
    }
    REQUIRE(damaged);
    REQUIRE(restored.load(base));
    CHECK_FALSE(restored.favourite("song.mp3"));
    CHECK(restored.record(path).best.noFail);
    CHECK(restored.record(path).best.score == 300);
    CHECK(restored.totals.milliseconds == 1234);
    truncate(first);
    CHECK_FALSE(restored.load(base));
}
