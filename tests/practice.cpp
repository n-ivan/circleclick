#include "audio/Playback.hpp"
#include "core/Menu.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "gameplay/Chart.hpp"
#include "gameplay/Practice.hpp"
#include "input/Controls.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace practice;

static void testChart()
{
    for (int offset = -151; offset <= 151; ++offset) {
        Chart chart;
        int error = std::abs(offset);
        Grade expected = error <= 50 ? Grade::Perfect : error <= 100 ? Grade::Good :
                         error <= 150 ? Grade::LateOrEarly : offset > 0 ? Grade::Miss : Grade::None;
        assert(chart.update(Chart::due(0) + offset, Chart::position(0), true) == expected);
    }
    Chart chart;
    assert(chart.update(2000, {0, 0}, true) == Grade::None);
    assert(chart.update(2000, Chart::position(0), true) == Grade::Perfect);
    assert(chart.update(2000, Chart::position(0), true) == Grade::None);
    assert(chart.update(2600, Chart::position(1), true) == Grade::Good);
    assert(chart.update(3150, Chart::position(2), true) == Grade::LateOrEarly);
    assert(chart.update(3651, {}, false) == Grade::Miss);
    assert(chart.combo == 0 && chart.best == 3 && chart.score() == 450 && chart.accuracy() == 37.5);
    chart.update(Chart::duration, {}, false);
    assert(chart.finished() && chart.misses() == 53);

    Chart perfect;
    Chart idle;
    for (int frame = 0; frame <= 1800; ++frame) {
        int now = frame * 1000 / 60;
        bool press = perfect.next < perfect.count && now == Chart::due(perfect.next);
        perfect.update(now, Chart::position(perfect.next), press);
        idle.update(now, {}, false);
    }
    assert(perfect.finished() && perfect.best == 56 && perfect.score() == 16800);
    assert(perfect.accuracy() == 100 && idle.misses() == 56 && idle.accuracy() == 0);
    std::puts("Passed: 303 timing offsets, combo breaks, perfect and idle 30-second charts");
}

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
    assert(tap(230, 210) == Action::Practice);
    tap(45, 208);
    assert(menu.page == Page::Home);
    assert(tap(244, 216) == Action::Practice);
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
    tap(290, 44);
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
    assert(menu.press(Button::Practice) == Action::Practice);
    menu.press(Button::Back);
    assert(tap(40, 222) == Action::Exit);
    std::puts("Passed: touch and D-pad menus, grouped difficulties, swipes, empty library, settings");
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
    testChart();
    Controls controls;
    assert(controls.mode == Mode::Tablet);
    assert(!controls.hit(true, false) && controls.hit(false, true));
    controls.cycle(true);
    assert(controls.mode == Mode::Touch);
    Session tapping(42);
    tapping.target = fromTouch(80, 100);
    assert(tapping.update(true, 0, 0, controls.hit(true, false)) == Result::Miss);
    assert(tapping.update(true, 80, 100, controls.hit(false, false)) == Result::None);
    assert(tapping.update(true, 80, 100, controls.hit(false, true)) == Result::None);
    assert(tapping.update(false, 0, 0, controls.hit(false, false)) == Result::None);
    assert(tapping.update(true, 80, 100, controls.hit(true, true)) == Result::Hit);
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

    Session game(0);
    game.target = {256, 192};
    assert(game.update(true, 176, 120, false) == Result::None);
    assert(game.update(false, 0, 0, true) == Result::Miss);
    assert(game.cursor.horizontal == fromTouch(176, 120).horizontal);
    assert(game.update(true, 175, 120, true) == Result::Hit);
    game.paused = true;
    assert(game.update(true, 0, 0, true) == Result::None);
    assert(game.cursor.horizontal == 280);
    game.paused = false;

    for (int round = 0; round < 1000; ++round) {
        Point previous = game.target;
        Point touch = screen(previous, false);
        assert(touch.horizontal >= 20 && touch.horizontal <= 299);
        assert(touch.vertical >= 20 && touch.vertical <= 219);
        assert(game.update(true, int(touch.horizontal), int(touch.vertical), false) == Result::None);
        assert(game.update(false, 0, 0, true) == Result::Hit);
        assert(distanceSquared(previous, game.target) >= 96.f * 96.f);
    }
    assert(game.hits == 1001 && game.misses == 1);
    std::puts("Passed: 76800 tablet positions, lift, pause, hit boundary, 1000 targets");
}
