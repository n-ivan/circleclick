#pragma once

#include "beatmap/Beatmap.hpp"
#include "gameplay/Difficulty.hpp"
#include "gameplay/Spinner.hpp"
#include <array>

namespace practice {

enum class Grade { None, Perfect, Good, LateOrEarly, Miss };

struct Judgment {
    Grade grade = Grade::None;
    Point point{};
    int time = 0;
    int offset = 0;
};

struct Chart {
    Difficulty rules;
    const Beatmap* song = nullptr;
    int count = 0;
    int end = 0;

    int time = 0;
    int next = 0;
    int perfect = 0;
    int good = 0;
    int partial = 0;
    int combo = 0;
    int best = 0;
    Judgment recent[4]{};
    int lastOffset = 0;
    std::array<int, 21> timing{};
    int timedHits = 0;
    int offsetSum = 0;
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
    int noteTime(int index) const { return song->notes[index].time; }
    Point target(int index) const { return song->notes[index].point; }
    bool finished() const { return failed || time >= end; }
    int misses() const { return next - perfect - good - partial; }
    int score() const { return 300 * perfect + 100 * good + 50 * partial + bonus; }
    double accuracy() const { return next ? (score() - bonus) / (3.0 * next) : 100.0; }

    Grade update(int now, Point cursor, int presses, bool held = false, bool touching = false);

private:
    void timedHit(int offset);
    void record(Grade grade);
    Grade spin(Point cursor, bool engaged);
    void collect(bool success);
    Grade follow(const Slider& path, Point cursor, bool held);
};

}
