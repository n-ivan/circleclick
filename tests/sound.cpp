#include <doctest/doctest.h>
#include "audio/CustomSamples.hpp"
#include "gameplay/Chart.hpp"
#include "spin_point.hpp"
#include <algorithm>
#include <cstdio>
#include <fstream>

using namespace practice;

namespace {

struct Heard : ChartSound {
    std::vector<SoundCue> shots;
    std::vector<SlideSound> pending, loops;

    void play(const SoundCue& cue) override { shots.push_back(cue); }
    void slide(const SlideSound& sound) override { pending.push_back(sound); }
    void endSlides() override { loops = std::move(pending); pending.clear(); }

    int count(Sound sound) const
    {
        return std::count_if(shots.begin(), shots.end(), [sound](const SoundCue& cue) { return cue.key.sound == sound; });
    }
};

struct Fixture {
    const char* path;
    ~Fixture() { std::remove(path); }
};

}

TEST_CASE("Sound - chart samples resolve timing defaults, additions and edge overrides")
{
    Fixture fixture{"build/sound-samples.osu"};
    std::ofstream(fixture.path) <<
        "osu file format v14\n[General]\nAudioFilename: silent.ogg\nSampleSet: Soft\nSampleVolume: 65\n"
        "[TimingPoints]\n500,500,4,3,2,40,1,0\n3000,-100,4,2,1,70,0,0\n3500,-100,4,1,4,80,0,0\n"
        "[HitObjects]\n256,192,250,1,0\n256,192,1000,1,14,2:1:3:25:fx, loud.wav\n"
        "256,192,1400,1,2\n256,192,2500,2,2,L|456:192,2,200,4|2|8,2:3|0:2|3:0\n"
        "256,192,4700,8,4,5000,0:2:0:90:\n";

    Beatmap map;
    REQUIRE(map.load(fixture.path, true));
    auto defaults = map.hitSounds(map.notes[0].sample, 250);
    REQUIRE(defaults.count == 1);
    CHECK(defaults.cues[0].key.bank == SampleBank::Soft);
    CHECK(defaults.cues[0].volume == 65);

    auto layered = map.hitSounds(map.notes[1].sample, 1000);
    REQUIRE(layered.count == 4);
    CHECK(layered.cues[0].key.bank == SampleBank::Soft);
    REQUIRE(layered.cues[0].key.filename == 1);
    CHECK(map.sampleFiles[0] == "fx, loud.wav");
    CHECK(layered.cues[1].key.sound == Sound::Whistle);
    CHECK(layered.cues[2].key.sound == Sound::Finish);
    CHECK(layered.cues[3].key.sound == Sound::Clap);
    for (const auto& cue : layered) {
        CHECK(cue.key.index == 3);
        CHECK(cue.volume == 25);
        if (cue.key.sound != Sound::Hit) {
            CHECK(cue.key.bank == SampleBank::Normal);
            CHECK(cue.key.filename == 0);
        }
    }
    auto inherited = map.hitSounds(map.notes[2].sample, 1400);
    REQUIRE(inherited.count == 2);
    CHECK(inherited.cues[1].key.bank == SampleBank::Drum);
    CHECK(inherited.cues[1].key.index == 2);
    CHECK(inherited.cues[1].volume == 40);

    const auto& slider = map.notes[3];
    const auto& path = map.paths[slider.slider];
    auto head = map.hitSounds(path.edgeSample(slider.sample, 0), slider.time);
    auto repeat = map.hitSounds(path.edgeSample(slider.sample, 1), 3500);
    auto tail = map.hitSounds(path.edgeSample(slider.sample, 2), 4500);
    REQUIRE((head.count == 2 && repeat.count == 2 && tail.count == 2));
    CHECK(head.cues[1].key.sound == Sound::Finish);
    CHECK(head.cues[1].key.bank == SampleBank::Drum);
    CHECK(repeat.cues[0].key.bank == SampleBank::Normal);
    CHECK(repeat.cues[1].key.sound == Sound::Whistle);
    CHECK(repeat.cues[1].key.bank == SampleBank::Soft);
    CHECK(repeat.cues[1].key.index == 4);
    CHECK(tail.cues[1].key.sound == Sound::Clap);
    CHECK(tail.cues[1].key.bank == SampleBank::Drum);
    CHECK(tail.cues[1].volume == 80);
    auto tick = map.sampleCue(slider.sample, 3000, Sound::Tick);
    CHECK(tick.key.bank == SampleBank::Soft);
    CHECK(tick.volume == 70);
    auto spinner = map.hitSounds(map.notes[4].sample, 5000);
    REQUIRE(spinner.count == 2);
    CHECK(spinner.cues[1].key.bank == SampleBank::Soft);
    CHECK(spinner.cues[1].volume == 90);
}

TEST_CASE("Sound - custom clips stay in the song folder and fall through to the indexed bank")
{
    Beatmap map;
    map.path = "build/chart/track.osu";
    map.sampleFiles = {"fx\\chime.ogg", "../out.wav", "/absolute.wav", "sdmc:elsewhere.wav"};
    SampleKey cue{Sound::Hit, SampleBank::Drum, 2, 1};
    auto paths = customSamplePaths(map, cue);
    REQUIRE(paths.size() == 7);
    CHECK(paths[0] == "build/chart/fx/chime.ogg");
    CHECK(paths[1] == "build/chart/drum-hitnormal2.wav");
    CHECK(paths[2] == "build/chart/drum-hitnormal2.ogg");
    CHECK(paths[4] == "build/chart/drum-hitnormal.wav");
    for (int name : {2, 3, 4}) {
        cue.filename = name;
        CHECK(customSamplePaths(map, cue) == std::vector<std::string>(paths.begin() + 1, paths.end()));
    }
    cue.index = 0;
    CHECK(customSamplePaths(map, cue).empty());
}

TEST_CASE("Sound - PCM samples decode through optional chunks and reject truncated or long clips")
{
    Fixture fixture{"build/sound-clip.wav"};
    std::vector<unsigned char> wave{
        'R', 'I', 'F', 'F', 54, 0, 0, 0, 'W', 'A', 'V', 'E',
        'J', 'U', 'N', 'K', 1, 0, 0, 0, 1, 0,
        'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0, 64, 31, 0, 0, 0, 125, 0, 0, 4, 0, 16, 0,
        'd', 'a', 't', 'a', 8, 0, 0, 0, 0, 128, 255, 127, 255, 255, 0, 0
    };
    auto write = [&](size_t size) {
        std::ofstream file(fixture.path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(wave.data()), size);
    };
    write(wave.size());
    SamplePcm pcm;
    REQUIRE(readWaveSample(fixture.path, pcm));
    CHECK(pcm.rate == 8000);
    CHECK(pcm.channels == 2);
    CHECK(pcm.samples == std::vector<int16_t>{-32768, 32767, -1, 0});

    write(wave.size() - 1);
    CHECK_FALSE(readWaveSample(fixture.path, pcm));
    unsigned size = 4 * (8000 * SamplePcm::maxSeconds + 1);
    wave.resize(54 + size);
    for (int i = 0; i < 4; ++i) {
        wave[4 + i] = (wave.size() - 8) >> (8 * i);
        wave[50 + i] = size >> (8 * i);
    }
    write(wave.size());
    CHECK_FALSE(readWaveSample(fixture.path, pcm));
}

TEST_CASE("Sound - simultaneous hits preserve every layer and use chart time")
{
    Beatmap map;
    map.notes = {{{0, 0}, 1000}, {{0, 0}, 1000}};
    map.samplePoints = {{1000, SampleBank::Drum, 2, 45}};
    map.notes[0].sample.flags = 14;
    map.notes[1].sample.flags = 2;
    Chart chart;
    Heard heard;
    chart.use(map);
    chart.sound = &heard;
    chart.update(990, {}, 2);
    REQUIRE(heard.shots.size() == 6);
    CHECK(heard.count(Sound::Hit) == 2);
    CHECK(heard.count(Sound::Whistle) == 2);
    CHECK(heard.count(Sound::Finish) == 1);
    CHECK(heard.count(Sound::Clap) == 1);
    for (const auto& cue : heard.shots) {
        CHECK(cue.key.bank == SampleBank::Drum);
        CHECK(cue.volume == 45);
    }
    chart.update(1000, {}, 0);
    CHECK(heard.shots.size() == 6);
}

TEST_CASE("Sound - slider ticks and edges play on collection, and loops follow held input")
{
    Beatmap map;
    map.notes = {{{0, 0}, 1000, 1, 0, 0, 0}};
    map.notes[0].sample.flags = 2;
    map.samplePoints = {{1400, SampleBank::Soft, 2, 60}};
    auto& path = map.paths.emplace_back();
    REQUIRE(path.build({}, "L|300:0", 2, 250, .5, 100));
    path.edgeSamples = {{}, {}, {}};
    path.edgeSamples[1].flags = 4;
    path.edgeSamples[2].flags = 8;
    Chart chart;
    Heard heard;
    chart.use(map);
    chart.sound = &heard;
    auto at = [&](int time, int press = 0, bool held = true) {
        return chart.update(time, path.at({}, path.progress(time - 1000)), press, held);
    };
    at(1000, 1);
    REQUIRE(heard.loops.size() == 1);
    CHECK(heard.loops[0].note == 0);
    CHECK(heard.loops[0].whistling);
    CHECK(heard.loops[0].normal.key.sound == Sound::Slide);
    CHECK(heard.loops[0].whistle.key.sound == Sound::SlideWhistle);
    CHECK(heard.shots.size() == 1);
    at(1200);
    CHECK(heard.count(Sound::Tick) == 1);
    at(1400, 0, false);
    CHECK(heard.loops.empty());
    CHECK(heard.count(Sound::Tick) == 1);
    at(1500);
    REQUIRE(heard.loops.size() == 1);
    CHECK(heard.loops[0].normal.key.bank == SampleBank::Soft);
    CHECK(heard.loops[0].normal.key.index == 2);
    CHECK(heard.loops[0].normal.volume == 60);
    CHECK(heard.count(Sound::Finish) == 1);
    at(1600);
    at(1800);
    at(1980);
    CHECK(at(2000, 0, false) == Grade::Good);
    CHECK(heard.count(Sound::Hit) == 3);
    CHECK(heard.count(Sound::Tick) == 3);
    CHECK(heard.count(Sound::Clap) == 1);
    CHECK(heard.loops.empty());
}

TEST_CASE("Sound - a later slider keeps playing when the first slider finishes")
{
    Beatmap map;
    map.notes = {{{0, 0}, 1000, 1, 0, 0, 0}, {{20, 0}, 1200, 1, 0, 0, 1}};
    map.notes[1].sample.flags = 2;
    for (int i = 0; i < 2; ++i)
        REQUIRE(map.paths.emplace_back().build({}, "L|100:0", 1, 100, .1, 100));
    Heard heard;
    Chart chart;
    chart.use(map);
    chart.sound = &heard;
    chart.update(1000, {}, 1, true);
    chart.update(1200, {20, 0}, 1, true);
    REQUIRE(heard.loops.size() == 2);
    chart.update(2000, {100, 0}, 0, true);
    REQUIRE(heard.loops.size() == 1);
    CHECK(heard.loops.front().whistling);
    chart.update(2200, {120, 0}, 0, true);
    CHECK(heard.loops.empty());
    CHECK(chart.perfect == 2);
}

TEST_CASE("Sound - broken combo and failure each play once, with No Fail respecting the setting")
{
    Beatmap map;
    for (int i = 0; i < 30; ++i)
        map.notes.push_back({{}, 200 * i});
    for (bool noFail : {false, true}) {
        Chart chart;
        Heard heard;
        chart.use(map);
        chart.sound = &heard;
        chart.noFail = noFail;
        for (int i = 0; i < 21; ++i)
            chart.update(200 * i, {}, 1);
        chart.update(chart.end, {}, 0);
        chart.update(chart.end, {}, 0);
        CHECK(heard.count(Sound::Hit) == 21);
        CHECK(heard.count(Sound::ComboBreak) == 1);
        CHECK(heard.count(Sound::Fail) == (noFail ? 0 : 1));
    }
}

TEST_CASE("Sound - spinner feedback plays on completion and earned bonus turns")
{
    Beatmap map;
    map.notes = {{Spinner::center, 100, 1, 0, 0, -1, 2000}};
    map.notes[0].sample.flags = 4;
    for (bool engaged : {false, true}) {
        Chart chart;
        Heard heard;
        chart.use(map);
        chart.sound = &heard;
        for (int frame = 0; frame <= 125; ++frame)
            chart.update(100 + frame * 16, spinPoint(frame / 12.f), 0, engaged, engaged);
        CHECK(heard.count(Sound::SpinnerBonus) == chart.bonus / 1000);
        CHECK(heard.count(Sound::SpinnerClear) == int(engaged));
        CHECK(heard.count(Sound::Hit) == int(engaged));
        CHECK(heard.count(Sound::Finish) == int(engaged));
    }
}

TEST_CASE("Sound - Autoplay drives slider loops, edges and spinner feedback")
{
    Beatmap map;
    map.notes = {{{100, 100}, 1000, 1, 0, 0, 0}, {Spinner::center, 2200, 1, 0, 0, -1, 1500}};
    auto& path = map.paths.emplace_back();
    REQUIRE(path.build({100, 100}, "L|200:100", 2, 100, .2, 50));
    Chart chart;
    Heard heard;
    chart.use(map, Mod::Autoplay | Mod::DoubleTime);
    chart.sound = &heard;
    chart.update(1250, {}, 0);
    REQUIRE(heard.loops.size() == 1);
    CHECK(heard.count(Sound::Hit) == 1);
    CHECK(heard.count(Sound::Tick) == 1);

    chart.update(chart.end, {}, 0);
    CHECK(heard.loops.empty());
    CHECK(heard.count(Sound::Hit) == 4);
    CHECK(heard.count(Sound::Tick) == 2);
    CHECK(heard.count(Sound::SpinnerClear) == 1);
    CHECK(heard.count(Sound::SpinnerBonus) == chart.bonus / 1000);
}
