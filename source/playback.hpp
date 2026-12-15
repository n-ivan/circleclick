#pragma once

#include <algorithm>
#include <cstdint>

namespace practice {

inline int adjustedTime(int elapsed, int offset, int duration)
{
    if (elapsed >= duration)
        return duration;
    return std::clamp(elapsed - offset, 0, duration - 1);
}

struct PlaybackClock {
    std::uint64_t completed = 0;
    unsigned rate = 0;
    unsigned underruns = 0;
    int elapsed = 0;
    bool running = false;

    void update(unsigned position, bool queued, bool ended)
    {
        if (running && !queued && !ended)
            ++underruns;
        running = queued;
        if (rate)
            elapsed = std::max(elapsed, int((completed + position) * 1000 / rate));
    }
};

}
