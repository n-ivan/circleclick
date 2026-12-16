#include "graphics/FrameStats.hpp"

namespace practice {

void FrameStats::sample(std::uint64_t tick, std::uint64_t frequency)
{
    if (started && tick > last) {
        auto interval = tick - last;
        total -= intervals[cursor];
        total += interval;
        intervals[cursor] = interval;
        cursor = (cursor + 1) % intervals.size();
        if (count < intervals.size())
            ++count;
        fps = double(frequency) / interval;
        averageFps = double(frequency) * count / total;
        averageMs = 1000 / averageFps;
    }
    started = true;
    last = tick;
}

}
