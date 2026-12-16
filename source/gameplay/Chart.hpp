#pragma once

#include "audio/ChartSound.hpp"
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

struct FollowPoints {
    Point from{}, to{};
    int start = 0, end = 0, count = 0;
};

struct Chart {
    struct Active {
        int index = -1;
        int collected = 0;
        size_t event = 0;
        bool following = false;
        bool releaseGrace = false;
        Spinner spinner;
    };

    static constexpr int skipLeft = 192, skipTop = 200;

    Difficulty rules;
    const Beatmap* song = nullptr;
    int count = 0;
    int end = 0;

    int time = 0;
    int next = 0; // Count of judged objects. Heads and slider results can arrive out of order.
    int pending = 0;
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
    std::vector<Active> active;
    bool checkpoint = false;
    int bonus = 0;
    float health = 100;
    bool noFail = false;
    bool failed = false;
    ChartSound* sound = nullptr;

    const Slider* slider(int index) const;

    void use(const Beatmap& map);
    void interruptInput();
    const Active* activeObject(int index) const;
    const BreakPeriod* currentBreak() const;
    FollowPoints followPoints(int index) const;
    int countdown() const;
    int skipTarget() const;
    int noteTime(int index) const { return song->notes[index].time; }
    int upcoming() const { return std::min(started, pending); }
    bool headJudged(int index) const { return heads[index]; }
    Point target(int index) const { return song->notes[index].point; }
    bool finished() const { return failed || time >= end; }
    int misses() const { return next - perfect - good - partial; }
    int score() const { return 300 * perfect + 100 * good + 50 * partial + bonus; }
    double accuracy() const { return next ? (score() - bonus) / (3.0 * next) : 100.0; }

    Grade update(int now, Point cursor, int presses, bool held = false, bool touching = false);

private:
    struct Sample {
        int time = 0;
        Point cursor{};
        bool held = false, touching = false;
    } previous;
    std::vector<BreakPeriod> breaks;
    std::vector<bool> heads;
    size_t breakIndex = 0;
    int started = 0;
    int lastObject = 0;
    int countdownEnd = 0, countdownBeat = 0;
    int judgmentSlot = 0;

    void setBreaks();
    void advanceTime(int at);
    int nextEvent() const;
    int headDeadline(int index) const;
    Sample atTime(const Sample& sample) const;
    Grade step(int presses, const Sample& sample);
    void playHit(const HitSample& sample, int time);
    void breakCombo();
    void timedHit(int offset);
    void record(int index, Grade grade, Point point, bool timed = false);
    void collect(Active& object, bool success);
    Grade follow(Active& object, const Slider& path, const Sample& sample);
    Grade spin(Active& object, const Sample& sample);
};

}
