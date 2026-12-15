#pragma once

#include "practice.hpp"
#include "beatmap.hpp"
#include <cstdlib>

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

    void use(const Beatmap& map)
    {
        song = &map;
        rules = Difficulty::from(map.size, map.approach, map.difficulty);
        count = map.notes.size();
        end = map.notes.back().time + 500;
    }

    int noteTime(int index) const { return song ? song->notes[index].time : due(index); }
    Point target(int index) const { return song ? song->notes[index].point : position(index); }
    int time = 0;
    int next = 0;
    int perfect = 0;
    int good = 0;
    int partial = 0;
    int combo = 0;
    int best = 0;
    Judgment recent[4]{};
    int lastOffset = 0;

    void record(Grade grade)
    {
        int offset = time - noteTime(next);
        if (grade != Grade::Miss)
            lastOffset = offset;
        recent[next % 4] = {grade, target(next), time, offset};
        ++next;
    }

    static constexpr int due(int index) { return 2000 + index * beat; }

    static constexpr Point position(int index)
    {
        constexpr Point route[] = {
            {112, 192}, {200, 104}, {312, 104}, {400, 192},
            {312, 280}, {200, 280}, {256, 192}, {144, 104},
            {256, 192}, {368, 280}, {400, 160}, {288, 96},
            {176, 128}, {112, 256}, {256, 288}, {320, 176}
        };
        return route[index % 16];
    }

    bool finished() const { return time >= end; }
    int misses() const { return next - perfect - good - partial; }
    int score() const { return 300 * perfect + 100 * good + 50 * partial; }
    double accuracy() const { return next ? score() / (3.0 * next) : 100.0; }

    Grade update(int now, Point cursor, int presses)
    {
        time = std::max(time, now);
        Grade result = Grade::None;
        while (next < count && time > noteTime(next) + rules.partial) {
            record(Grade::Miss);
            combo = 0;
            result = Grade::Miss;
        }
        while (next < count && presses > 0 && time >= noteTime(next) - rules.partial &&
               distanceSquared(cursor, target(next)) <= rules.hitRadius * rules.hitRadius) {
            --presses;
            int error = std::abs(time - noteTime(next));
            if (error <= rules.great) {
                ++perfect;
                result = Grade::Perfect;
            } else if (error <= rules.good) {
                ++good;
                result = Grade::Good;
            } else {
                ++partial;
                result = Grade::LateOrEarly;
            }
            record(result);
            best = std::max(best, ++combo);
        }
        return result;
    }
};

}
