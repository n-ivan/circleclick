#pragma once

#include "beatmap/Beatmap.hpp"
#include "gameplay/Difficulty.hpp"
#include "gameplay/Spinner.hpp"

namespace practice {

enum class Grade { None, Perfect, Good, LateOrEarly, Miss };

struct Judgment {
    Grade grade = Grade::None;
    Point point{};
    int time = 0;
    int offset = 0;
};

struct Chart {
    static constexpr int duration = 30000;
    static constexpr int beat = 500;
    Difficulty rules;
    const Beatmap* song = nullptr;
    int count = 56;
    int end = duration;

    int time = 0;
    int next = 0;
    int perfect = 0;
    int good = 0;
    int partial = 0;
    int combo = 0;
    int best = 0;
    Judgment recent[4]{};
    int lastOffset = 0;
    struct Tracking {
        int index = -1;
        int collected = 0;
        size_t event = 0;
        bool following = false;
        bool releaseGrace = false;
    } tracking;
    bool checkpoint = false;
    Spinner spinner;
    int spinning = -1;
    int bonus = 0;
    float health = 100;
    bool noFail = false;
    bool failed = false;

    const Slider* slider(int index) const;

    void use(const Beatmap& map);
    int noteTime(int index) const { return song ? song->notes[index].time : due(index); }
    Point target(int index) const { return song ? song->notes[index].point : position(index); }

    static constexpr int due(int index) { return 2000 + index * beat; }

    static Point position(int index);
    bool finished() const { return failed || time >= end; }
    int misses() const { return next - perfect - good - partial; }
    int score() const { return 300 * perfect + 100 * good + 50 * partial + bonus; }
    double accuracy() const { return next ? (score() - bonus) / (3.0 * next) : 100.0; }

    Grade update(int now, Point cursor, int presses, bool held = false, bool touching = false);

private:
    void record(Grade grade);
    Grade spin(Point cursor, bool engaged);
    void collect(bool success);
    Grade follow(const Slider& path, Point cursor, bool held);
};

}
