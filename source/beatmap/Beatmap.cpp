#include "beatmap/Beatmap.hpp"
#include "gameplay/Difficulty.hpp"
#include <cmath>

namespace practice {

Color Beatmap::color(int index) const
{
    constexpr Color defaults[] = {{77, 246, 200}, {255, 167, 88}, {120, 173, 255}, {255, 125, 174}};
    return palette.empty() ? defaults[index % 4] : palette[index % palette.size()];
}

float Beatmap::playfieldScale(float hitRadius) const
{
    constexpr Point center = playfieldCenter;
    constexpr float padding = 4.f / scale;
    float margin = hitRadius + padding;
    float factor = 1;
    auto include = [&](Point point) {
        float x = std::abs(point.horizontal - center.horizontal);
        float y = std::abs(point.vertical - center.vertical);
        if (x > center.horizontal - margin)
            factor = std::min(factor, (center.horizontal - margin) / x);
        if (y > center.vertical - margin)
            factor = std::min(factor, (center.vertical - margin) / y);
    };
    for (const Note& note : notes) {
        include(note.point);
        if (note.slider >= 0)
            for (Point offset : paths[note.slider].path)
                include({note.point.horizontal + offset.horizontal, note.point.vertical + offset.vertical});
    }
    return factor;
}

void Beatmap::fitPlayfield()
{
    constexpr Point center = playfieldCenter;
    float factor = playfieldScale(Difficulty::from(size, approach, difficulty).hitRadius);
    if (factor == 1)
        return;

    // Slider samples are relative to the stacked head. Keep event times and hit radii unchanged.
    for (Note& note : notes) {
        note.point.horizontal = center.horizontal + (note.point.horizontal - center.horizontal) * factor;
        note.point.vertical = center.vertical + (note.point.vertical - center.vertical) * factor;
    }
    for (Slider& slider : paths)
        for (Point& offset : slider.path) {
            offset.horizontal *= factor;
            offset.vertical *= factor;
        }
}

int Beatmap::endTime(const Note& note) const
{
    return note.time + (note.slider < 0 ? note.spinDuration : paths[note.slider].duration());
}

void Beatmap::stackCircles(int format)
{
    auto rules = Difficulty::from(size, approach, difficulty);
    float threshold = rules.preempt * leniency;
    int count = notes.size();
    auto endPoint = [&](const Note& note) {
        if (note.slider < 0)
            return note.point;
        const Slider& path = paths[note.slider];
        return path.at(note.point, path.events.back().progress);
    };
    if (format < 6) {
        for (int index = 0; index < count; ++index) {
            Note& anchor = notes[index];
            if (anchor.spinDuration || (anchor.stack && anchor.slider < 0))
                continue;
            int last = endTime(anchor);
            int below = 0;
            Point tail = anchor.slider < 0 ? anchor.point : paths[anchor.slider].at(anchor.point, 1);
            for (int later = index + 1; later < count && notes[later].time - last <= threshold; ++later) {
                if (notes[later].spinDuration)
                    continue;
                if (distanceSquared(anchor.point, notes[later].point) < 9) {
                    ++anchor.stack;
                    last = notes[later].time;
                } else if (distanceSquared(tail, notes[later].point) < 9) {
                    notes[later].stack -= ++below;
                    last = notes[later].time;
                }
            }
        }
    } else {
        for (int index = count - 1; index > 0; --index) {
            if (notes[index].stack || notes[index].spinDuration)
                continue;
            int anchor = index;
            bool sliderStack = notes[index].slider >= 0;
            for (int earlier = index - 1; earlier >= 0; --earlier) {
                const Note& before = notes[earlier];
                if (before.spinDuration)
                    continue;
                if (notes[anchor].time - (sliderStack ? before.time : endTime(before)) > threshold)
                    break;
                Point tail = endPoint(before);
                if (!sliderStack && before.slider >= 0 && distanceSquared(tail, notes[anchor].point) < 9) {
                    int offset = notes[anchor].stack - before.stack + 1;
                    for (int later = earlier + 1; later <= index; ++later)
                        if (!notes[later].spinDuration && distanceSquared(tail, notes[later].point) < 9)
                            notes[later].stack -= offset;
                    break;
                }
                if (distanceSquared(notes[anchor].point, sliderStack ? tail : before.point) < 9) {
                    notes[earlier].stack = notes[anchor].stack + 1;
                    anchor = earlier;
                }
            }
        }
    }
    for (Note& note : notes) {
        float shift = note.stack * rules.hitRadius * .1f;
        note.point.horizontal -= shift;
        note.point.vertical -= shift;
    }
}

}
