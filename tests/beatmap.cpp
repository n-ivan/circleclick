#include <doctest/doctest.h>
#include "beatmap/BeatmapParser.hpp"
#include "gameplay/Spinner.hpp"
#include <cstdio>

using namespace practice;

TEST_CASE("Beatmap - invalid inputs, path validation and sorting")
{
    const char* path = "build/input-test.osu";
    Beatmap map;
    auto writeMap = [&](const char* audio, int mode, const char* objects) {
        auto file = std::fopen(path, "wb");
        REQUIRE(file);
        std::fprintf(file, "\xef\xbb\xbfosu file format v14\r\n[General]\r\nAudioFilename: %s\r\n"
                           "Mode: %d\r\n[HitObjects]\r\n%s\r\n", audio, mode, objects);
        std::fclose(file);
    };
    const char* circle = "100,100,200,1,0";
    for (bool full : {false, true}) {
        for (const char* audio : {"../song.mp3", "sub\\..\\song.ogg", "sdmc:/song.mp3", "/song.mp3", "song.wav"}) {
            writeMap(audio, 0, circle);
            REQUIRE(!map.load(path, full));
        }
        writeMap("song.mp3", 3, circle);
        REQUIRE(!map.load(path, full));
        for (const char* objects : {"", "bad data", "20,20,-1,1,0", "20,20,86400001,1,0"}) {
            writeMap("song.mp3", 0, objects);
            REQUIRE(!map.load(path, full));
        }
        writeMap("audio\\song.OGG", 0, "100,100,300,1,0\r\n100,100,200,1,0");
        REQUIRE(map.load(path, full));
        REQUIRE((map.audio == "build/audio/song.OGG" && map.circles == 2));
        if (full)
            REQUIRE((map.notes.size() == 2 && map.notes.front().time == 200));
        else
            REQUIRE(map.notes.empty());
    }
    writeMap("song.mp3", 0, "100,100,500,2,0,L|120:120");
    REQUIRE(!map.load(path, true));
    std::remove(path);
}

TEST_CASE("Beatmap - spaces and tabs around headers, keys and values do not reject a chart")
{
    const char* path = "build/whitespace-test.osu";
    auto file = std::fopen(path, "wb");
    REQUIRE(file);
    std::fputs("osu file format v14 \r\n[General] \r\nAudioFilename: my song.mp3 \t\r\nMode : 0 \r\n"
               "[Metadata]\t\r\nTitle:\t Two  Words \r\nArtist : Someone\t\r\nCreator:Mapper \r\n"
               "Version: Hard: Part 2 \r\n[Difficulty] \r\nCircleSize: 3 \r\n"
               "[HitObjects] \r\n100,100,200,1,0 \r\n", file);
    std::fclose(file);
    for (bool full : {false, true}) {
        Beatmap map;
        REQUIRE(map.load(path, full));
        CHECK(map.audio == "build/my song.mp3");
        CHECK(map.title == "Two  Words");
        CHECK(map.artist == "Someone");
        CHECK(map.creator == "Mapper");
        CHECK(map.version == "Hard: Part 2");
        CHECK(map.size == 3);
        CHECK(map.circles == 1);
    }
    std::remove(path);
}

TEST_CASE("Beatmap - long segmented sliders load without relaxing individual curve limits")
{
    const char* path = "build/long-slider.osu";
    auto writeSlider = [&](const std::string& curve) {
        auto file = std::fopen(path, "wb");
        REQUIRE(file);
        std::fprintf(file, "osu file format v14\n[General]\nAudioFilename: song.mp3\n"
                           "[HitObjects]\n100,100,500,2,0,B%s,1,720\n", curve.c_str());
        std::fclose(file);
    };
    std::string joined;
    for (int i = 1; i <= 720; ++i) {
        int x = i % 360;
        auto anchor = "|" + std::to_string(100 + (x <= 180 ? x : 360 - x)) + ":100";
        joined += anchor + anchor;
    }
    REQUIRE(joined.size() > 4096);
    writeSlider(joined);
    Beatmap map;
    REQUIRE(map.load(path, false));
    REQUIRE(map.sliders == 1);
    REQUIRE(map.load(path, true));
    REQUIRE(map.paths.size() == 1);
    CHECK(map.paths[0].duration() > 0);
    CHECK(map.paths[0].at(map.notes[0].point, .25f).horizontal == doctest::Approx(280));
    CHECK(map.paths[0].at(map.notes[0].point, 1).horizontal == doctest::Approx(100));

    writeSlider(joined + joined);
    CHECK_FALSE(map.load(path, false));
    CHECK_FALSE(map.load(path, true));
    std::string single;
    for (int i = 1; i <= 256; ++i)
        single += "|" + std::to_string(100 + i) + ":100";
    writeSlider(single);
    CHECK_FALSE(map.load(path, true));
    std::remove(path);
}

TEST_CASE("Beatmap - summary, combo colours and spinner metadata")
{
    const char* fixture = "build/combo-test.osu";
    auto file = std::fopen(fixture, "w");
    REQUIRE(file);
    std::fputs("osu file format v5\n[General]\nAudioFilename: song.mp3\nPreviewTime: 12345\n"
               "[Events]\n0,0,\"cover art.jpg\",0,0\n[Difficulty]\nOverallDifficulty:7\n"
               "[Colours]\nCombo1 : 128,64,0\nCombo2: 255,0,0\nCombo3: 0,255,128\n[HitObjects]\n"
               "100,100,500,1,0\n100,120,700,2,0,L|130:120,1,30\n100,150,900,1,0\n200,200,1200,21,0\n"
               "250,160,1500,8,0,1900,0:0:0:0:\n300,190,2000,1,0\n", file);
    std::fclose(file);
    Beatmap combos;
    REQUIRE(combos.load(fixture, false));
    REQUIRE((combos.previewTime == 12345 && combos.background == "build/cover art.jpg"));
    REQUIRE(combos.load(fixture, true));
    REQUIRE((combos.approach == 7 && combos.palette.size() == 3));
    REQUIRE(combos.notes.size() == 6);
    REQUIRE((combos.notes[0].number == 1 && combos.notes[2].number == 3));
    REQUIRE((combos.notes[3].number == 1 && combos.color(combos.notes[3].color).green == 255));
    REQUIRE((combos.notes[4].spinDuration == 400 && distanceSquared(combos.notes[4].point, Spinner::center) == 0));
    REQUIRE((combos.notes[5].number == 1 && combos.color(combos.notes[5].color).red == 128));
    std::remove(fixture);
}

TEST_CASE("Beatmap - relative filenames stay inside song folders")
{
    REQUIRE(relativeFile("root", "../outside.mp3").empty());
    REQUIRE(relativeFile("root", "folder\\audio.ogg") == "root/folder/audio.ogg");
}
