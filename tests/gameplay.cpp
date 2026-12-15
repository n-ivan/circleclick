#include "audio/MenuMusic.hpp"
#include "audio/Playback.hpp"
#include "core/Menu.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "gameplay/Chart.hpp"
#include "input/Controls.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace practice;

static void testCircleRules()
{
    for (int level = 0; level <= 10; ++level) {
        Beatmap map;
        map.difficulty = map.approach = map.size = level;
        map.notes = {{{200, 100}, 1000}};
        for (int offset = -201; offset <= 201; ++offset) {
            Chart chart;
            chart.use(map);
            int error = std::abs(offset);
            Grade expected = error < 80 - 6 * level ? Grade::Perfect :
                             error < 140 - 8 * level ? Grade::Good :
                             error < 200 - 10 * level ? Grade::LateOrEarly :
                             offset < 0 ? Grade::None : Grade::Miss;
            assert(chart.update(1000 + offset, {200, 100}, 1) == expected);
            if (expected != Grade::None && expected != Grade::Miss)
                assert(chart.lastOffset == offset);
        }
    }
    assert(Difficulty::from(0, 0, 0).preempt == 1800);
    assert(Difficulty::from(5, 5, 5).preempt == 1200);
    assert(Difficulty::from(10, 10, 10).preempt == 450);
    for (int format : {5, 14}) {
        Beatmap map;
        map.approach = 5;
        map.notes = {{{100, 100}, 1000}, {{300, 300}, 1020}, {{100, 100}, 1050},
                     {{100, 100}, 1100}, {{100, 100}, 2000}};
        map.stackCircles(format);
        assert(map.notes[0].stack == 2 && map.notes[2].stack == 1 && map.notes[4].stack == 0);
        assert(std::abs(map.notes[0].point.horizontal - 93.597f) < .01f);
        Chart chart;
        chart.use(map);
        assert(chart.update(1000, {300, 300}, 1) == Grade::None);
        assert(chart.update(1000, {126, 100}, 1) == Grade::None);
        assert(chart.update(1000, {125, 100}, 1) == Grade::None);
        assert(chart.update(1000, {125, 94}, 1) == Grade::Perfect);
        assert(chart.update(1020, {300, 300}, 1) == Grade::Perfect);
        assert(chart.update(1075, {100, 100}, 2) == Grade::Perfect);
        assert(chart.next == 4 && chart.best == 4);
        assert(chart.recent[2].offset == 25 && chart.recent[3].offset == -25);
    }
    std::puts("Passed: 4433 OD offsets, AR, CS, legacy and modern stacks, overlapping hits");
}

static void testSliders()
{
    Slider arc;
    assert(arc.build({}, "P|50:50|100:0", 1, 157.08, .2, 100));
    assert(distanceSquared(arc.at({}, .5f), {50, 50}) < .1f);
    Slider curve;
    assert(curve.build({}, "B|50:100|100:0|100:0|200:0", 1, 200, .2, 100));
    assert(curve.at({}, .37f).vertical > 49);
    assert(std::abs(curve.at({}, 1).vertical) < .1f);
    Slider smooth;
    assert(smooth.build({}, "C|50:50|100:0", 1, 100, .2, 100));
    assert(smooth.at({}, .5f).vertical > 30);
    Slider invalid;
    assert(!invalid.build({}, "L|0:0", 1, 100, .2, 100));
    assert(!invalid.build({}, "B|bad", 1, 100, .2, 100));
    Beatmap map;
    map.notes = {{{0, 0}, 1000, 1, 0, 0, 0}};
    Slider& slider = map.paths.emplace_back();
    assert(slider.build({}, "L|300:0", 2, 250, .5, 100));
    assert(slider.duration() == 1000 && slider.events.size() == 6);
    assert(slider.events[3].elapsed == 600 && slider.events[4].elapsed == 800);
    assert(slider.at({}, slider.progress(750)).horizontal == 125);
    Chart complete;
    complete.use(map);
    assert(complete.end == 2500);
    assert(complete.update(1000, {}, 1, true) == Grade::None && complete.checkpoint);
    for (int offset = 10; offset <= 980; offset += 10)
        complete.update(1000 + offset, slider.at({}, slider.progress(offset)), 0, true);
    assert(complete.update(2000, {}, 0, false) == Grade::Perfect);
    assert(complete.best == 7 && complete.accuracy() == 100);
    Chart dropped;
    dropped.use(map);
    dropped.update(1000, {}, 1, true);
    assert(dropped.update(2000, {}, 0, false) == Grade::LateOrEarly);
    assert(dropped.combo == 0);
    Chart outside;
    outside.use(map);
    assert(outside.update(2000, {500, 320}, 0, true) == Grade::Miss);
    Chart recovery;
    recovery.use(map);
    for (auto event : slider.events)
        recovery.update(1000 + event.elapsed, slider.at({}, event.progress), 0, true);
    assert(recovery.good == 1 && recovery.combo == 6);
    const char* fixture = "build/speed-test.osu";
    for (int version : {5, 14}) {
        auto file = std::fopen(fixture, "w");
        assert(file);
        std::fprintf(file, "osu file format v%d\n[General]\nAudioFilename: song.mp3\n"
                     "[Difficulty]\nSliderMultiplier:1\nSliderTickRate:1\n"
                     "[TimingPoints]\n0,500,4,0,0,100,1\n1000,-50,4,0,0,100,0\n3000,500,4,0,0,100,1\n"
                     "[HitObjects]\n50,50,1000,2,0,L|350:50,1,300\n350,50,1900,1,0\n"
                     "20,100,3000,2,0,L|320:100,1,300\n", version);
        std::fclose(file);
        Beatmap speed;
        assert(speed.load(fixture, true));
        assert(speed.paths[0].duration() == 750 && speed.paths[1].duration() == 1500);
        assert(speed.paths[0].events.size() == (version < 8 ? 3u : 2u));
        assert(speed.notes[1].stack == -1 && speed.notes[1].point.horizontal > 350);
    }
    std::remove(fixture);
    std::puts("Passed: slider geometry, repeats, tick order, release grace, drops and recovery");
}

static Point spinPoint(float turns)
{
    float angle = 6.2831853f * turns;
    return {256 + 105 * std::cos(angle), 192 + 105 * std::sin(angle)};
}

static void testSpinners()
{
    Spinner spin;
    spin.begin(2000, 0);
    assert(spin.required == 3);
    spin.begin(2000, 10);
    assert(spin.required == 7);
    spin.begin(2000, 5);
    assert(spin.required == 5);
    for (int frame = 0; frame <= 32; ++frame)
        spin.sample(frame * 16, spinPoint(frame / 32.f), true);
    assert(spin.turns == 1);
    for (int frame = 1; frame <= 32; ++frame)
        spin.sample((frame + 32) * 16, spinPoint(-frame / 32.f), true);
    assert(spin.turns == 2);
    spin.sample(1040, {}, false);
    spin.sample(1056, spinPoint(.5f), true);
    spin.sample(1072, Spinner::center, true);
    spin.sample(1088, spinPoint(0), true);
    assert(std::abs(spin.progress() - .4f) < .001f);

    Beatmap map;
    map.notes = {{Spinner::center, 100, 1, 0, 0, -1, 2000}};
    Chart chart;
    chart.use(map);
    assert(chart.end == 2600);
    for (int frame = 0; frame <= 125; ++frame)
        chart.update(100 + frame * 16, spinPoint(frame / 12.f), 0, true, true);
    assert(chart.perfect == 1 && chart.bonus == 3000 && chart.score() == 3300 && chart.accuracy() == 100);
    Chart lifted;
    lifted.use(map);
    for (int frame = 0; frame <= 125; ++frame)
        lifted.update(100 + frame * 16, spinPoint(frame / 12.f), 0, true, false);
    assert(lifted.misses() == 1 && lifted.combo == 0);

    map.notes.clear();
    for (int index = 0; index < 9; ++index)
        map.notes.push_back({{100, 100}, 500 * index});
    Chart failed;
    failed.use(map);
    failed.update(3500, {}, 0);
    assert(failed.finished() && failed.failed && failed.next == 7 && failed.health == 0);
    Chart safe;
    safe.use(map);
    safe.noFail = true;
    safe.update(3500, {}, 0);
    assert(!safe.finished() && !safe.failed && safe.health == 0);
    safe.update(3500, {100, 100}, 1);
    assert(safe.health == 5 && safe.combo == 1);
    std::puts("Passed: spinner difficulty, direction, lift, bonus, failure and No Fail recovery");
}

static void testBeatmap(const char* path)
{
    Beatmap summary, map;
    assert(summary.load(path, false) && summary.notes.empty());
    assert(map.load(path, true) && map.circles == summary.circles);
    assert(map.notes.size() == size_t(map.circles + map.sliders + map.spinners) && !map.timing.empty());
    auto audio = std::fopen(map.audio.c_str(), "rb");
    assert(audio);
    std::fclose(audio);
    Chart chart;
    chart.use(map);
    for (const auto& note : map.notes) {
        if (note.spinDuration) {
            for (int offset = 0; offset < note.spinDuration; offset += 16)
                chart.update(note.time + offset, spinPoint(offset / 200.f), 0, true, true);
            assert(chart.update(note.time + note.spinDuration, spinPoint(note.spinDuration / 200.f),
                                0, true, true) == Grade::Perfect);
            continue;
        }
        if (note.slider < 0) {
            assert(chart.update(note.time, note.point, true) == Grade::Perfect);
            continue;
        }
        const Slider& slider = map.paths[note.slider];
        chart.update(note.time, note.point, 1, true);
        for (int offset = 16; offset < slider.duration(); offset += 16)
            chart.update(note.time + offset, slider.at(note.point, slider.progress(offset)), 0, true);
        assert(chart.update(note.time + slider.duration(), slider.at(note.point, slider.events.back().progress),
                            0, true) == Grade::Perfect);
    }
    chart.update(chart.end, {}, false);
    assert(chart.finished() && chart.perfect == chart.count && chart.accuracy() == 100);
    std::printf("Radius %.2f, AR %d ms, 300 within %d ms, %zu colours, %zu stacked\n",
                chart.rules.hitRadius, chart.rules.preempt, chart.rules.great, map.palette.size(),
                size_t(std::count_if(map.notes.begin(), map.notes.end(), [](const Note& note) { return note.stack > 0; })));
    std::printf("%s / %s: %d perfect, %d sliders, %d spinners, first %d ms, last %d ms\n",
                map.title.c_str(), map.version.c_str(), chart.perfect, map.sliders, map.spinners,
                map.notes.front().time, map.notes.back().time);
}

static void testMenu()
{
    Menu menu;
    auto tap = [&](int column, int row) {
        assert(menu.touch(true, column, row) == Action::None);
        return menu.touch(false, 0, 0);
    };
    assert(tap(Menu::musicColumn, Menu::musicRow) == Action::None);
    tap(160, 77);
    assert(menu.page == Page::Library && menu.selected() == -1);
    assert(menu.press(Button::Confirm) == Action::None);
    assert(tap(160, 210) == Action::None);
    assert(menu.page == Page::Home);
    assert(tap(244, 216) == Action::None);
    tap(64, 154);
    assert(menu.page == Page::Settings && tap(200, 45) == Action::Mode);
    assert(tap(30, 96) == Action::Offset && menu.direction == -1);
    assert(tap(60, 145) == Action::NoFail);
    tap(160, 204);
    menu.press(Button::Right);
    menu.press(Button::Confirm);
    assert(menu.page == Page::Stats);
    menu.press(Button::Back);
    menu.press(Button::Up);
    menu.press(Button::Confirm);
    assert(menu.page == Page::Library);
    std::vector<Beatmap> maps(7);
    for (int index = 0; index < 7; ++index) {
        maps[index].title = index < 4 ? "Song A" : "Song B";
        maps[index].audio = index < 4 ? "song.mp3" : std::to_string(index);
        maps[index].circles = 1;
    }
    menu.group(maps);
    menu.show(Page::Home);
    assert(tap(Menu::musicColumn, Menu::musicRow) == Action::ToggleMusic);
    assert(menu.press(Button::Toggle) == Action::ToggleMusic);
    assert(menu.page == Page::Home && menu.selected() == 0);
    tap(Menu::musicColumn - Menu::musicSpacing, Menu::musicRow);
    assert(menu.song == 3 && menu.selected() == 6);
    tap(Menu::musicColumn + Menu::musicSpacing, Menu::musicRow);
    assert(menu.song == 0);
    menu.press(Button::Previous);
    assert(menu.song == 3);
    menu.press(Button::Next);
    assert(menu.song == 0);
    menu.move(1);
    assert(menu.selected() == 4);
    tap(290, 44);
    assert(menu.page == Page::Library && menu.selected() == 4);
    menu.press(Button::Up);
    assert(menu.page == Page::Library);
    assert(menu.groups.size() == 4 && menu.circles == 7 && menu.selected() == 0);
    tap(275, 166);
    assert(menu.selected() == 2 && menu.firstTab() == 1);
    tap(275, 166);
    assert(menu.selected() == 3 && tap(210, 214) == Action::Play);
    menu.touch(true, 50, 108);
    menu.touch(true, 50, 60);
    menu.touch(false, 0, 0);
    assert(menu.selected() == 4);
    menu.press(Button::Up);
    assert(menu.selected() == 3);
    menu.press(Button::Right);
    assert(menu.selected() == 0);
    menu.press(Button::Up);
    assert(menu.firstRow() == 1 && menu.selected() == 6);
    assert(menu.press(Button::Toggle) == Action::NoFail);
    menu.press(Button::Back);
    assert(tap(40, 222) == Action::Exit);
    std::puts("Passed: touch and D-pad menus, grouped difficulties, swipes, empty library, settings");
}

struct TestStream final : MenuStream {
    const Beatmap* current = nullptr;
    bool preview = false;
    bool finished = false;
    bool busy = false;
    int starts = 0;
    int polls = 0;

    bool tryStop() override
    {
        assert(current);
        ++polls;
        if (busy)
            return false;
        current = nullptr;
        return true;
    }

    void play(const Beatmap& map, bool previewOnly) override
    {
        assert(!current);
        current = &map;
        preview = previewOnly;
        finished = false;
        ++starts;
    }

    bool finishedPlaying() const override { return finished; }
};

static void testMenuMusic()
{
    Menu menu;
    MenuMusic music;
    TestStream stream;
    std::vector<Beatmap> maps(4);
    maps[0].audio = maps[1].audio = "first.mp3";
    maps[2].audio = "second.ogg";
    maps[3].audio = "third.mp3";
    bool paused = true;
    auto tick = [&](int frames = 1) {
        while (frames-- > 0)
            music.update(menu, maps, paused, stream);
    };
    tick();
    menu.group(maps);
    tick(60);
    assert(!stream.current);
    paused = false;
    tick();
    assert(stream.current == &maps[0] && !stream.preview);
    for (int repeat = 0; repeat < 1000; ++repeat) {
        menu.press(Button::Confirm);
        assert(menu.page == Page::Library);
        menu.press(Button::Right);
        tick(repeat % 2 ? 1 : 60);
        menu.press(Button::Back);
        assert(menu.page == Page::Home);
        tick();
    }
    assert(stream.starts == 1 && stream.polls == 0);
    menu.press(Button::Confirm);
    menu.press(Button::Down);
    stream.busy = true;
    tick(60);
    assert(stream.polls == 60 && stream.starts == 1);
    menu.press(Button::Down);
    tick();
    stream.busy = false;
    tick(19);
    assert(!stream.current);
    tick();
    assert(stream.current == &maps[3] && stream.preview && stream.starts == 2);
    stream.finished = true;
    tick(30);
    assert(stream.current == &maps[3] && stream.preview && stream.starts == 3);
    menu.press(Button::Back);
    tick();
    assert(stream.current == &maps[3] && !stream.preview);
    stream.finished = true;
    tick(30);
    assert(menu.song == 0 && stream.current == &maps[0] && !stream.preview);
    paused = true;
    tick(60);
    assert(stream.current == &maps[0]);
    menu.press(Button::Next);
    tick(60);
    assert(!stream.current);
    paused = false;
    tick();
    assert(stream.current == &maps[2] && !stream.preview);
    menu.press(Button::Confirm);
    menu.press(Button::Down);
    tick(10);
    menu.press(Button::Back);
    tick();
    assert(stream.current == &maps[3] && !stream.preview && stream.starts == 7);
    std::puts("Passed: 1000 Home/Play round trips, slow shutdown, preview cancellation, looping, pause and wrap");
}

static void testBeatmapInputs()
{
    const char* path = "build/input-test.osu";
    Beatmap map;
    auto writeMap = [&](const char* audio, int mode, const char* objects) {
        auto file = std::fopen(path, "wb");
        assert(file);
        std::fprintf(file, "\xef\xbb\xbfosu file format v14\r\n[General]\r\nAudioFilename: %s\r\n"
                           "Mode: %d\r\n[HitObjects]\r\n%s\r\n", audio, mode, objects);
        std::fclose(file);
    };
    const char* circle = "100,100,200,1,0";
    for (bool full : {false, true}) {
        for (const char* audio : {"../song.mp3", "sub\\..\\song.ogg", "sdmc:/song.mp3", "/song.mp3", "song.wav"}) {
            writeMap(audio, 0, circle);
            assert(!map.load(path, full));
        }
        writeMap("song.mp3", 3, circle);
        assert(!map.load(path, full));
        for (const char* objects : {"", "bad data", "20,20,-1,1,0", "20,20,86400001,1,0"}) {
            writeMap("song.mp3", 0, objects);
            assert(!map.load(path, full));
        }
        writeMap("audio\\song.OGG", 0, "100,100,300,1,0\r\n100,100,200,1,0");
        assert(map.load(path, full));
        assert(map.audio == "build/audio/song.OGG" && map.circles == 2);
        if (full)
            assert(map.notes.size() == 2 && map.notes.front().time == 200);
        else
            assert(map.notes.empty());
    }
    writeMap("song.mp3", 0, "100,100,500,2,0,L|120:120");
    assert(!map.load(path, true));
    std::remove(path);
    std::puts("Passed: beatmap paths, formats, modes, malformed objects, timestamps and sorting");
}

int main(int argc, char** argv)
{
    assert(Preview::startFrame(1000, 44100, 441000) == 44100);
    assert(Preview::startFrame(0, 44100, 441000) == 0);
    assert(Preview::startFrame(-1, 48000, 480000) == 192000);
    assert(Preview::startFrame(90000, 48000, 480000) == 192000);
    assert(Preview::startFrame(-1, 48000, -1) == 0);
    assert(Preview::gain(0, 48000, 48000) == 0);
    assert(Preview::gain(47999, 48000, 48000) == 0);
    assert(Preview::gain(24000, 48000, 48000) == .65f);
    std::puts("Passed: preview seek, fallback timestamps, fade-in and fade-out");
    testMenu();
    testMenuMusic();
    testBeatmapInputs();
    if (argc > 1) {
        std::vector<Beatmap> library;
        for (int index = 1; index < argc; ++index) {
            Beatmap summary;
            assert(summary.load(argv[index], false));
            library.push_back(std::move(summary));
        }
        Menu menu;
        menu.group(library);
        menu.show(Page::Library);
        for (const auto& group : menu.groups) {
            for (int tab = 0; tab < group.count; ++tab) {
                assert(menu.selected() == group.first + tab);
                assert(menu.press(Button::Confirm) == Action::Play);
                menu.press(Button::Right);
            }
            menu.press(Button::Down);
        }
        std::printf("Menu: %zu songs, %zu selectable charts, %d objects\n",
                    menu.groups.size(), library.size(), menu.circles + menu.sliders + menu.spinners);
    }
    testCircleRules();
    testSliders();
    testSpinners();
    const char* fixture = "build/combo-test.osu";
    auto file = std::fopen(fixture, "w");
    assert(file);
    std::fputs("osu file format v5\n[General]\nAudioFilename: song.mp3\nPreviewTime: 12345\n"
               "[Events]\n0,0,\"cover art.jpg\",0,0\n[Difficulty]\nOverallDifficulty:7\n"
               "[Colours]\nCombo1 : 128,64,0\nCombo2: 255,0,0\nCombo3: 0,255,128\n[HitObjects]\n"
               "100,100,500,1,0\n100,120,700,2,0,L|130:120,1,30\n100,150,900,1,0\n200,200,1200,21,0\n"
               "250,160,1500,8,0,1900,0:0:0:0:\n300,190,2000,1,0\n", file);
    std::fclose(file);
    Beatmap combos;
    assert(combos.load(fixture, false));
    assert(combos.previewTime == 12345 && combos.background == "build/cover art.jpg");
    assert(combos.load(fixture, true));
    assert(combos.approach == 7 && combos.palette.size() == 3);
    assert(combos.notes[0].number == 1 && combos.notes[2].number == 3);
    assert(combos.notes[3].number == 1 && combos.color(combos.notes[3].color).green == 255);
    assert(combos.notes[4].spinDuration == 400 && distanceSquared(combos.notes[4].point, Spinner::center) == 0);
    assert(combos.notes[5].number == 1 && combos.color(combos.notes[5].color).red == 128);
    std::remove(fixture);
    for (int index = 1; index < argc; ++index)
        testBeatmap(argv[index]);
    assert(relativeFile("root", "../outside.mp3").empty());
    assert(relativeFile("root", "folder\\audio.ogg") == "root/folder/audio.ogg");
    Beatmap sample;
    sample.notes = {{{100, 50}, 522}, {{300, 90}, 1593}};
    Chart mapped;
    mapped.use(sample);
    assert(mapped.update(522, {100, 50}, true) == Grade::Perfect);
    assert(mapped.update(1744, {}, false) == Grade::Miss);
    assert(mapped.next == 2 && mapped.accuracy() == 50);
    PlaybackClock clock;
    clock.rate = 44100;
    clock.update(0, false, false);
    assert(clock.underruns == 0);
    clock.update(2205, true, false);
    assert(clock.elapsed == 50);
    clock.update(0, true, false);
    assert(clock.elapsed == 50);
    clock.completed = 4096;
    clock.update(314, true, false);
    assert(clock.elapsed == 100);
    clock.completed = 8192;
    clock.update(0, false, false);
    clock.update(0, false, false);
    assert(clock.underruns == 1);
    clock.update(0, true, false);
    clock.completed = 44100ULL * 600;
    clock.update(0, false, true);
    assert(clock.elapsed == 600000 && clock.underruns == 1);
    assert(adjustedTime(0, 150, 30000) == 0);
    assert(adjustedTime(2100, 100, 30000) == 2000);
    assert(adjustedTime(1900, -100, 30000) == 2000);
    assert(adjustedTime(30000, 250, 30000) == 30000);
    std::puts("Passed: playback clock, underruns, track end, timing offsets");
    Controls controls;
    assert(controls.mode == Mode::Tablet);
    assert(!controls.hit(true, false) && controls.hit(false, true));
    controls.cycle(true);
    assert(controls.mode == Mode::Touch);
    Beatmap taps;
    taps.notes = {{fromTouch(80, 100), 1000}};
    Chart tapping;
    tapping.use(taps);
    assert(tapping.update(950, {}, controls.hit(true, false)) == Grade::None);
    assert(tapping.update(970, fromTouch(80, 100), controls.hit(false, false)) == Grade::None);
    assert(tapping.update(990, fromTouch(80, 100), controls.hit(false, true)) == Grade::None);
    assert(tapping.update(1000, fromTouch(80, 100), controls.hit(true, true)) == Grade::Perfect);
    controls.cycle(true);
    assert(controls.mode == Mode::Hybrid);
    assert(!controls.hit(true, false) && controls.hit(false, true));
    controls.cycle(true);
    assert(controls.mode == Mode::Tablet);
    controls.cycle(false);
    assert(controls.mode == Mode::Hybrid);
    controls.buttons[0] = 4;
    controls.offset = -85;
    controls.noFail = true;
    controls.menuMusicPaused = true;
    controls.buttons[1] = 8;
    const char* path = "build/test-controls.cfg";
    assert(controls.save(path));
    Controls restored;
    assert(restored.load(path));
    assert(restored.offset == -85 && restored.noFail && restored.menuMusicPaused);
    auto previous = std::fopen(path, "w");
    assert(previous);
    std::fputs("v1 2 4 8 -85 1\n", previous);
    std::fclose(previous);
    assert(restored.load(path) && !restored.menuMusicPaused && restored.noFail);
    assert(restored.mode == Mode::Hybrid && restored.buttons[0] == 4 && restored.buttons[1] == 8);
    controls.buttons[1] = 4;
    assert(controls.save(path));
    assert(!restored.load(path) && restored.buttons[1] == 8);
    auto legacy = std::fopen(path, "w");
    assert(legacy);
    std::fputs("v1 1 0 1\n", legacy);
    std::fclose(legacy);
    assert(restored.load(path) && restored.offset == 0 && restored.mode == Mode::Touch && !restored.noFail);
    std::remove(path);
    std::puts("Passed: mode cycling, tap vs drag, button filtering, control settings round trip");

    for (int row = 0; row < 240; ++row) {
        for (int column = 0; column < 320; ++column) {
            Point logical = fromTouch(column, row);
            assert(distanceSquared(screen(logical, true), {column + 40.f, float(row)}) < 0.001f);
            assert(distanceSquared(screen(logical, false), {float(column), float(row)}) < 0.001f);
        }
    }

    std::puts("Passed: 76800 tablet positions");
}
