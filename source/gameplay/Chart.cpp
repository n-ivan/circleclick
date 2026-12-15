#include "gameplay/Chart.hpp"
#include <cstdlib>

namespace practice {

void Chart::use(const Beatmap& map)
{
    song = &map;
    rules = Difficulty::from(map.size, map.approach, map.difficulty);
    count = map.notes.size();
    end = map.notes.back().time + map.notes.back().spinDuration + 500;
    if (auto path = slider(count - 1))
        end += path->duration();
}

const Slider* Chart::slider(int index) const
{
    if (!song || index < 0 || index >= count || song->notes[index].slider < 0)
        return nullptr;
    return &song->paths[song->notes[index].slider];
}

void Chart::record(Grade grade)
{
    int offset = time - noteTime(next);
    if (grade != Grade::Miss && !slider(next) && spinning != next)
        lastOffset = offset;
    if (song) {
        float change = grade == Grade::Perfect ? 5.f : grade == Grade::Good ? 2.f :
                       grade == Grade::LateOrEarly ? -2.f : -10.f - song->drain;
        health = std::clamp(health + change, 0.f, 100.f);
        failed = !noFail && health <= 0;
    }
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

void Chart::collect(bool success)
{
    if (success) {
        ++tracking.collected;
        best = std::max(best, ++combo);
        checkpoint = true;
    } else {
        combo = 0;
    }
}

Grade Chart::follow(const Slider& path, Point cursor, bool held)
{
    int elapsed = time - noteTime(next);
    Point origin = target(next);
    Point ball = path.at(origin, path.progress(elapsed));
    float reach = rules.hitRadius * 2.4f;
    tracking.following = held && distanceSquared(cursor, ball) <= reach * reach;
    if (elapsed >= path.duration() - std::min(36, path.duration() / 2) && tracking.following)
        tracking.releaseGrace = true;
    while (tracking.event < path.events.size() && elapsed >= path.events[tracking.event].elapsed) {
        const auto& event = path.events[tracking.event++];
        bool tail = tracking.event == path.events.size();
        bool inside = held && distanceSquared(cursor, path.at(origin, event.progress)) <= reach * reach;
        collect(inside || (tail && tracking.releaseGrace));
    }
    if (elapsed < path.duration())
        return Grade::None;
    int total = 1 + path.events.size();
    Grade result = Grade::Miss;
    if (tracking.collected == total) {
        ++perfect;
        result = Grade::Perfect;
    } else if (tracking.collected * 2 >= total) {
        ++good;
        result = Grade::Good;
    } else if (tracking.collected) {
        ++partial;
        result = Grade::LateOrEarly;
    }
    record(result);
    recent[(next - 1) % 4].point = path.at(origin, path.events.back().progress);
    tracking = {};
    return result;
}

Grade Chart::spin(Point cursor, bool engaged)
{
    const Note& note = song->notes[next];
    int elapsed = time - note.time;
    if (elapsed < 0)
        return Grade::None;
    if (spinning != next) {
        spinning = next;
        spinner.begin(note.spinDuration, song->difficulty);
    }
    if (elapsed <= note.spinDuration && spinner.sample(time, cursor, engaged))
        checkpoint = true;
    if (elapsed < note.spinDuration)
        return Grade::None;

    Grade grade = Grade::Miss;
    if (spinner.turns >= spinner.required) {
        grade = Grade::Perfect;
        ++perfect;
    } else if (spinner.progress() >= .75f) {
        grade = Grade::Good;
        ++good;
    } else if (spinner.progress() >= .5f) {
        grade = Grade::LateOrEarly;
        ++partial;
    }
    bonus += spinner.bonus();
    if (grade == Grade::Miss)
        combo = 0;
    else
        best = std::max(best, ++combo);
    record(grade);
    spinning = -1;
    return grade;
}

Grade Chart::update(int now, Point cursor, int presses, bool held, bool touching)
{
    checkpoint = false;
    time = std::max(time, now);
    Grade result = Grade::None;
    while (next < count && !failed) {
        if (song && song->notes[next].spinDuration) {
            Grade judgment = spin(cursor, held && touching);
            if (judgment == Grade::None)
                break;
            result = judgment;
            continue;
        }
        int delta = time - noteTime(next);
        bool hit = presses > 0 && std::abs(delta) <= rules.partial &&
                   distanceSquared(cursor, target(next)) <= rules.hitRadius * rules.hitRadius;
        if (auto path = slider(next)) {
            if (tracking.index != next) {
                if (!hit && delta <= rules.partial && delta < path->duration())
                    break;
                tracking.index = next;
                if (hit) {
                    --presses;
                    lastOffset = delta;
                }
                collect(hit);
            }
            Grade judgment = follow(*path, cursor, held);
            if (judgment == Grade::None)
                break;
            result = judgment;
            continue;
        }
        if (delta > rules.partial) {
            record(Grade::Miss);
            combo = 0;
            result = Grade::Miss;
            continue;
        }
        if (!hit)
            break;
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
