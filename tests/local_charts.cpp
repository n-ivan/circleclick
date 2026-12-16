#include <doctest/doctest.h>
#include "beatmap/BeatmapParser.hpp"
#include "core/Menu.hpp"
#include "gameplay/Chart.hpp"
#include "spin_point.hpp"
#include "inputs.hpp"
#include <cstdio>

using namespace practice;

static void testBeatmap(const char* path)
{
    Beatmap summary, map;
    REQUIRE((summary.load(path, false) && summary.notes.empty()));
    REQUIRE((map.load(path, true) && map.circles == summary.circles));
    REQUIRE((map.notes.size() == size_t(map.circles + map.sliders + map.spinners) && !map.timing.empty()));
    auto audio = std::fopen(map.audio.c_str(), "rb");
    REQUIRE(audio);
    std::fclose(audio);
    Chart chart;
    chart.use(map);
    if (int skip = chart.skipTarget()) {
        chart.update(skip, {}, 0);
        REQUIRE((chart.next == 0 && chart.health == 100));
    }

    struct Input {
        int time;
        Point cursor;
        int presses;
        bool held;
    };
    std::vector<Input> inputs;
    int checkpoints = 0;
    for (const auto& note : map.notes) {
        if (note.spinDuration) {
            for (int offset = 0; offset < note.spinDuration; offset += 16)
                inputs.push_back({note.time + offset, spinPoint(offset / 200.f), 0, true});
            inputs.push_back({note.time + note.spinDuration, spinPoint(note.spinDuration / 200.f), 0, true});
        } else if (note.slider < 0) {
            inputs.push_back({note.time, note.point, 1, false});
        } else {
            const Slider& slider = map.paths[note.slider];
            inputs.push_back({note.time, note.point, 1, true});
            for (int offset = 16; offset < slider.duration(); offset += 16)
                inputs.push_back({note.time + offset, slider.at(note.point, slider.progress(offset)), 0, true});
            inputs.push_back({note.time + slider.duration(), slider.at(note.point, slider.events.back().progress),
                              0, true});
            checkpoints += slider.events.size();
        }
    }
    std::stable_sort(inputs.begin(), inputs.end(), [](const Input& left, const Input& right) {
        return left.time != right.time ? left.time < right.time : left.presses > right.presses;
    });
    for (const auto& input : inputs) {
        CAPTURE(input.time);
        CAPTURE(chart.pending);
        CAPTURE(chart.combo);
        Grade grade = chart.update(input.time, input.cursor, input.presses, input.held, true);
        REQUIRE((grade == Grade::None || grade == Grade::Perfect));
    }
    chart.update(chart.end, {}, 0);
    REQUIRE((chart.finished() && chart.perfect == chart.count && chart.accuracy() == 100));
    CHECK(chart.best == chart.count + checkpoints);
    std::printf("Radius %.2f, AR %d ms, 300 within %d ms, %zu colours, %zu stacked\n",
                chart.rules.hitRadius, chart.rules.preempt, chart.rules.great, map.palette.size(),
                size_t(std::count_if(map.notes.begin(), map.notes.end(), [](const Note& note) { return note.stack > 0; })));
    std::printf("%s / %s: %d perfect, %d sliders, %d spinners, first %d ms, last %d ms, %zu breaks, %d slider checkpoints\n",
                map.title.c_str(), map.version.c_str(), chart.perfect, map.sliders, map.spinners,
                map.notes.front().time, map.notes.back().time, map.breaks.size(), checkpoints);
}

TEST_CASE("External charts - select and play every supplied difficulty")
{
    REQUIRE_FALSE(testFiles.empty());
    std::vector<Beatmap> library;
    for (auto path : testFiles) {
        CAPTURE(path);
        Beatmap summary;
        REQUIRE(summary.load(path, false));
        library.push_back(std::move(summary));
    }
    Menu menu;
    menu.group(library);
    menu.show(Page::Library);
    size_t selectable = 0;
    for (const auto& group : menu.groups) {
        REQUIRE_FALSE(menu.onDifficulty);
        REQUIRE(menu.press(Button::Confirm) == Action::None);
        for (int tab = 0; tab < group.count; ++tab) {
            menu.press(Button::Down);
            REQUIRE(selectable < library.size());
            REQUIRE(menu.selected() == int(selectable));
            REQUIRE(menu.press(Button::Confirm) == Action::Play);
            ++selectable;
        }
        menu.press(Button::Down);
    }
    CHECK(selectable == library.size());
    std::printf("Menu: %zu songs, %zu selectable charts, %d objects\n",
                menu.groups.size(), library.size(), menu.circles + menu.sliders + menu.spinners);
    for (auto path : testFiles) {
        CAPTURE(path);
        testBeatmap(path);
    }
}
