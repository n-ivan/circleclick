#include "beatmap/Beatmap.hpp"
#include "gameplay/Difficulty.hpp"

namespace practice {

Color Beatmap::color(int index) const
{
    constexpr Color defaults[] = {{77, 246, 200}, {255, 167, 88}, {120, 173, 255}, {255, 125, 174}};
    return palette.empty() ? defaults[index % 4] : palette[index % palette.size()];
}

void Beatmap::stackCircles(int format)
{
    auto rules = Difficulty::from(size, approach, difficulty);
    float threshold = rules.preempt * leniency;
    int count = notes.size();
    if (format < 6) {
        for (int index = 0; index < count; ++index) {
            Note& anchor = notes[index];
            int last = anchor.time;
            for (int later = index + 1; later < count && notes[later].time - last <= threshold; ++later) {
                if (distanceSquared(anchor.point, notes[later].point) < 9) {
                    ++anchor.stack;
                    last = notes[later].time;
                }
            }
        }
    } else {
        for (int index = count - 1; index > 0; --index) {
            if (notes[index].stack)
                continue;
            int anchor = index;
            for (int earlier = index - 1; earlier >= 0; --earlier) {
                if (notes[anchor].time - notes[earlier].time > threshold)
                    break;
                if (distanceSquared(notes[anchor].point, notes[earlier].point) < 9) {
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
