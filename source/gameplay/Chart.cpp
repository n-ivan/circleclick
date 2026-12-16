#include "gameplay/Chart.hpp"
#include <cmath>
#include <limits>

namespace practice {

namespace {
constexpr int never = std::numeric_limits<int>::max();
constexpr int shortestBreak = 650;

Grade circleGrade(int error, const Difficulty& rules)
{
    if (error <= rules.great)
        return Grade::Perfect;
    return error <= rules.good ? Grade::Good : Grade::LateOrEarly;
}
}

void Chart::use(const Beatmap& map)
{
    *this = {};
    song = &map;
    rules = Difficulty::from(map.size, map.approach, map.difficulty);
    count = map.notes.size();
    if (!count)
        return;
    for (const auto& note : map.notes)
        lastObject = std::max(lastObject, map.endTime(note));
    end = lastObject + 500;
    heads.resize(count);
    setBreaks();

    if (map.countdown >= 1 && map.countdown <= 3) {
        double beat = 500;
        for (const auto& timing : map.timing) {
            if (timing.time > noteTime(0))
                break;
            if (timing.uninherited && timing.length > 0)
                beat = timing.length;
        }
        double speed = map.countdown == 2 ? 2. : map.countdown == 3 ? .5 : 1.;
        countdownBeat = std::lround(std::clamp(beat * speed, 200., 1500.));
        countdownEnd = noteTime(0) - countdownBeat * std::clamp(map.countdownOffset, 0, 16);
    }
}

void Chart::setBreaks()
{
    // Intersect declared breaks with gaps that have no hittable objects, including slider tails.
    int covered = std::max(song->endTime(song->notes.front()), noteTime(0) + rules.partial + 1);
    size_t first = 0;
    for (int index = 1; index < count; ++index) {
        int nextWindow = noteTime(index) - rules.partial;
        if (nextWindow - covered >= shortestBreak) {
            while (first < song->breaks.size() && song->breaks[first].end <= covered)
                ++first;
            for (size_t i = first; i < song->breaks.size() && song->breaks[i].start < nextWindow; ++i) {
                BreakPeriod clipped{std::max(covered, song->breaks[i].start), std::min(nextWindow, song->breaks[i].end)};
                if (clipped.end - clipped.start < shortestBreak)
                    continue;
                if (!breaks.empty() && clipped.start <= breaks.back().end)
                    breaks.back().end = std::max(breaks.back().end, clipped.end);
                else
                    breaks.push_back(clipped);
            }
        }
        covered = std::max({covered, song->endTime(song->notes[index]), noteTime(index) + rules.partial + 1});
    }
}

const BreakPeriod* Chart::currentBreak() const
{
    return breakIndex < breaks.size() && breaks[breakIndex].start <= time ? &breaks[breakIndex] : nullptr;
}

int Chart::countdown() const
{
    int remaining = countdownEnd - time;
    return countdownBeat && remaining > 0 && remaining <= 3 * countdownBeat
        ? (remaining + countdownBeat - 1) / countdownBeat : 0;
}

int Chart::skipTarget() const
{
    if (!count)
        return 0;
    int target = noteTime(0) - rules.preempt;
    if (countdownBeat && countdownEnd > 0)
        target = std::min(target, countdownEnd - 3 * countdownBeat);
    target -= 250;
    return target - time >= 1200 ? target : 0;
}

FollowPoints Chart::followPoints(int index) const
{
    if (index <= 0 || index >= count)
        return {};
    const Note& before = song->notes[index - 1];
    const Note& note = song->notes[index];
    int start = song->endTime(before);
    if (before.spinDuration || note.spinDuration || note.number == 1 || note.time <= start)
        return {};
    auto period = std::upper_bound(breaks.begin(), breaks.end(), start,
                                   [](int time, BreakPeriod item) { return time < item.end; });
    if (period != breaks.end() && period->start < note.time)
        return {};
    Point from = before.point;
    if (auto path = slider(index - 1))
        from = path->at(from, path->events.back().progress);
    float length = std::sqrt(distanceSquared(from, note.point));
    int dots = int((length - 2 * rules.hitRadius) / 30.f);
    return {from, note.point, start, note.time, std::clamp(dots, 0, 16)};
}

const Slider* Chart::slider(int index) const
{
    if (!song || index < 0 || index >= count || song->notes[index].slider < 0)
        return nullptr;
    return &song->paths[song->notes[index].slider];
}

const Chart::Active* Chart::activeObject(int index) const
{
    auto item = std::find_if(active.begin(), active.end(), [index](const Active& object) { return object.index == index; });
    return item == active.end() ? nullptr : &*item;
}

void Chart::interruptInput()
{
    previous = {};
    for (auto& object : active) {
        object.following = false;
        object.spinner.tracking = false;
    }
}

void Chart::advanceTime(int at)
{
    int from = std::max(time, noteTime(0));
    int to = std::min(at, lastObject);
    const float rate = (1.f + .3f * song->drain) / 1000.f;
    while (from < to) {
        int until = to;
        if (breakIndex < breaks.size()) {
            const auto& period = breaks[breakIndex];
            if (from >= period.start) {
                from = std::min(to, period.end);
                if (from == period.end)
                    ++breakIndex;
                continue;
            }
            until = std::min(until, period.start);
        }
        float loss = (until - from) * rate;
        if (!noFail && loss >= health) {
            time = from + int(std::ceil(health / rate));
            health = 0;
            failed = true;
            return;
        }
        health = std::max(0.f, health - loss);
        from = until;
    }
    time = at;
    while (breakIndex < breaks.size() && breaks[breakIndex].end <= time)
        ++breakIndex;
}

int Chart::headDeadline(int index) const
{
    int limit = noteTime(index) + rules.partial + 1;
    if (auto path = slider(index))
        limit = std::min(limit, noteTime(index) + path->duration());
    return limit;
}

int Chart::nextEvent() const
{
    int at = started < count ? noteTime(started) : never;
    if (pending < count)
        at = std::min(at, headDeadline(pending));
    for (const auto& object : active) {
        const Note& note = song->notes[object.index];
        if (auto path = slider(object.index)) {
            at = std::min(at, note.time + path->events[object.event].elapsed);
            if (!heads[object.index])
                at = std::min(at, headDeadline(object.index));
        } else
            at = std::min(at, song->endTime(note));
    }
    return at;
}

Chart::Sample Chart::atTime(const Sample& sample) const
{
    if (time == sample.time)
        return sample;
    if (previous.time > time || sample.time - previous.time > 50)
        return {time};
    float fraction = float(time - previous.time) / (sample.time - previous.time);
    Point cursor = previous.cursor;
    if (previous.touching && sample.touching) {
        cursor.horizontal += (sample.cursor.horizontal - cursor.horizontal) * fraction;
        cursor.vertical += (sample.cursor.vertical - cursor.vertical) * fraction;
    }
    return {time, cursor, previous.held, previous.touching};
}

void Chart::timedHit(int offset)
{
    lastOffset = offset;
    offsetSum += offset;
    ++timedHits;
    ++timing[std::clamp((offset + 210) / 20, 0, 20)];
}

void Chart::playHit(const HitSample& sample, int timestamp)
{
    if (sound)
        for (const auto& cue : song->hitSounds(sample, timestamp))
            sound->play(cue);
}

void Chart::breakCombo()
{
    if (sound && combo > 20)
        sound->play({{Sound::ComboBreak}});
    combo = 0;
}

void Chart::record(int index, Grade grade, Point point, bool timed)
{
    int offset = time - noteTime(index);
    if (timed)
        timedHit(offset);
    heads[index] = true;
    perfect += grade == Grade::Perfect;
    good += grade == Grade::Good;
    partial += grade == Grade::LateOrEarly;
    float change = grade == Grade::Perfect ? 5.f : grade == Grade::Good ? 2.f :
                   grade == Grade::LateOrEarly ? -2.f : -10.f - song->drain;
    health = std::clamp(health + change, 0.f, 100.f);
    failed = !noFail && health <= 0;
    recent[judgmentSlot++ % 4] = {grade, point, time, offset};
    ++next;
}

void Chart::collect(Active& object, bool success)
{
    if (success) {
        ++object.collected;
        best = std::max(best, ++combo);
        checkpoint = true;
    } else {
        breakCombo();
    }
}

Grade Chart::follow(Active& object, const Slider& path, const Sample& sample)
{
    int elapsed = time - noteTime(object.index);
    Point origin = target(object.index);
    float reach = rules.hitRadius * 2.4f;
    auto inside = [&](Point point) { return sample.held && distanceSquared(sample.cursor, point) <= reach * reach; };
    object.following = elapsed >= 0 && inside(path.at(origin, path.progress(elapsed)));
    if (elapsed >= path.duration() - std::min(36, path.duration() / 2) && object.following)
        object.releaseGrace = true;
    while (object.event < path.events.size() && elapsed >= path.events[object.event].elapsed) {
        const auto& event = path.events[object.event++];
        bool tail = object.event == path.events.size();
        bool success = inside(path.at(origin, event.progress)) || (tail && object.releaseGrace);
        collect(object, success);
        if (success && sound) {
            const auto& note = song->notes[object.index];
            int timestamp = note.time + event.elapsed;
            if (event.edge >= 0)
                playHit(path.edgeSample(note.sample, event.edge), timestamp);
            else
                sound->play(song->sampleCue(note.sample, timestamp, Sound::Tick));
        }
    }
    if (object.event < path.events.size())
        return Grade::None;
    int total = 1 + path.events.size();
    Grade grade = object.collected == total ? Grade::Perfect : object.collected * 2 >= total ? Grade::Good :
                  object.collected ? Grade::LateOrEarly : Grade::Miss;
    record(object.index, grade, path.at(origin, path.events.back().progress));
    return grade;
}

Grade Chart::spin(Active& object, const Sample& sample)
{
    auto& spinner = object.spinner;
    if (spinner.sample(time, sample.cursor, sample.held && sample.touching)) {
        checkpoint = true;
        int earned = spinner.turns - spinner.required - 2;
        if (sound && earned > 0 && earned <= spinner.maxBonus)
            sound->play({{Sound::SpinnerBonus}});
    }
    if (time < song->endTime(song->notes[object.index]))
        return Grade::None;
    Grade grade = spinner.turns >= spinner.required ? Grade::Perfect : spinner.progress() >= .75f ? Grade::Good :
                  spinner.progress() >= .5f ? Grade::LateOrEarly : Grade::Miss;
    bonus += spinner.bonus();
    if (grade == Grade::Miss)
        breakCombo();
    else {
        best = std::max(best, ++combo);
        const auto& note = song->notes[object.index];
        playHit(note.sample, note.time + note.spinDuration);
        if (sound)
            sound->play({{Sound::SpinnerClear}});
    }
    record(object.index, grade, target(object.index));
    return grade;
}

Grade Chart::step(int presses, const Sample& sample)
{
    while (started < count && noteTime(started) <= time) {
        const auto& note = song->notes[started];
        if (note.spinDuration || (note.slider >= 0 && !heads[started])) {
            Active& object = active.emplace_back();
            object.index = started;
            if (note.spinDuration)
                object.spinner.begin(note.spinDuration, song->difficulty);
        }
        ++started;
    }

    Grade result = Grade::None;
    while (pending < count && !failed) {
        int index = pending;
        if (song->notes[index].spinDuration || heads[index]) {
            ++pending;
            continue;
        }
        int delta = time - noteTime(index);
        Point point = target(index);
        auto path = slider(index);
        int deadline = headDeadline(index);
        bool hit = presses > 0 && time <= deadline && std::abs(delta) <= rules.partial &&
                   distanceSquared(sample.cursor, point) <= rules.hitRadius * rules.hitRadius;
        if (!hit && time < deadline)
            break;

        ++pending;
        heads[index] = true;
        if (hit) {
            --presses;
            const auto& note = song->notes[index];
            playHit(path ? path->edgeSample(note.sample, 0) : note.sample, note.time);
        }
        if (path) {
            auto object = std::find_if(active.begin(), active.end(), [index](const Active& item) { return item.index == index; });
            if (object == active.end()) {
                active.emplace_back().index = index;
                object = std::prev(active.end());
            }
            if (hit)
                timedHit(delta);
            collect(*object, hit);
        } else {
            result = hit ? circleGrade(std::abs(delta), rules) : Grade::Miss;
            record(index, result, point, hit);
            if (hit)
                best = std::max(best, ++combo);
            else
                breakCombo();
        }
    }
    for (auto object = active.begin(); object != active.end() && !failed;) {
        auto path = slider(object->index);
        if (path && !heads[object->index] && time >= headDeadline(object->index)) {
            heads[object->index] = true;
            collect(*object, false);
        }
        Grade grade = path ? follow(*object, *path, sample) : spin(*object, sample);
        if (grade == Grade::None)
            ++object;
        else {
            result = grade;
            object = active.erase(object);
        }
    }
    return result;
}

Grade Chart::update(int now, Point cursor, int presses, bool held, bool touching)
{
    checkpoint = false;
    if (!count || finished())
        return Grade::None;
    Sample sample{std::clamp(now, time, end), cursor, held, touching};
    Grade result = Grade::None;
    for (int due = nextEvent(); due < sample.time && !failed; due = nextEvent()) {
        advanceTime(due);
        if (!failed) {
            Grade grade = step(0, atTime(sample));
            if (grade != Grade::None)
                result = grade;
        }
    }
    if (!failed) {
        advanceTime(sample.time);
        if (!failed) {
            Grade grade = step(presses, sample);
            if (grade != Grade::None)
                result = grade;
        }
    }
    if (sound) {
        if (failed)
            sound->play({{Sound::Fail}});
        if (!finished()) {
            for (const auto& object : active) {
                if (!object.following)
                    continue;
                const auto& hit = song->notes[object.index].sample;
                sound->slide({object.index, song->sampleCue(hit, time, Sound::Slide),
                              song->sampleCue(hit, time, Sound::SlideWhistle), bool(hit.flags & 2)});
            }
        }
        sound->endSlides();
    }
    previous = sample;
    return result;
}

}
