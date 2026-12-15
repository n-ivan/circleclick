#include "gameplay/Chart.hpp"
#include <cstdlib>

namespace practice {

void Chart::use(const Beatmap& map)
{
    song = &map;
    rules = Difficulty::from(map.size, map.approach, map.difficulty);
    count = map.notes.size();
    end = map.notes.back().time + 500;
}

void Chart::record(Grade grade)
{
    int offset = time - noteTime(next);
    if (grade != Grade::Miss)
        lastOffset = offset;
    recent[next % 4] = {grade, target(next), time, offset};
    ++next;
}

Point Chart::position(int index)
{
    constexpr Point route[] = {
        {112, 192}, {200, 104}, {312, 104}, {400, 192},
        {312, 280}, {200, 280}, {256, 192}, {144, 104},
        {256, 192}, {368, 280}, {400, 160}, {288, 96},
        {176, 128}, {112, 256}, {256, 288}, {320, 176}
    };
    return route[index % 16];
}

Grade Chart::update(int now, Point cursor, int presses)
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

}
