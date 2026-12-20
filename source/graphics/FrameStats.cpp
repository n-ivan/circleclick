#include "graphics/FrameStats.hpp"
#include <algorithm>

namespace practice {

FrameStats::Frame FrameStats::peak() const
{
    return *std::max_element(intervals.begin(), intervals.end(),
                             [](Frame a, Frame b) { return a.ticks < b.ticks; });
}

void FrameStats::sample(std::uint64_t tick, std::uint64_t frequency, float cpuMs, float gpuMs)
{
    if (started && tick > last) {
        auto interval = tick - last;
        total -= intervals[cursor].ticks;
        total += interval;
        intervals[cursor] = {interval, cpuMs, gpuMs};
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
