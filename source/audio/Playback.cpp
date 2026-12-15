#include "audio/Playback.hpp"
#include <algorithm>

namespace practice {

int adjustedTime(int elapsed, int offset, int duration)
{
    if (elapsed >= duration)
        return duration;
    return std::clamp(elapsed - offset, 0, duration - 1);
}

void PlaybackClock::update(unsigned position, bool queued, bool ended)
{
    if (running && !queued && !ended)
        ++underruns;
    running = queued;
    if (rate)
        elapsed = std::max(elapsed, int((completed + position) * 1000 / rate));
}

}
