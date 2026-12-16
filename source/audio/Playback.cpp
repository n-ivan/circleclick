#include "audio/Playback.hpp"
#include <algorithm>
#include <cmath>

namespace practice {

std::int64_t Preview::startFrame(int timestamp, unsigned rate, std::int64_t total)
{
    std::int64_t requested = std::int64_t(timestamp) * rate / 1000;
    if (timestamp >= 0 && (total <= 0 || requested < total))
        return requested;
    return total > 0 ? total * 2 / 5 : 0;
}

float Preview::gain(int frame, int length, int rate)
{
    int margin = std::min(frame, length - 1 - frame);
    return .65f * std::clamp(margin / (rate * .25f), 0.f, 1.f);
}

int adjustedTime(int elapsed, int offset, int duration)
{
    if (elapsed >= duration)
        return duration;
    return std::clamp(elapsed - offset, 0, duration - 1);
}

int PlaybackClock::played() const
{
    return rate ? std::lround((elapsed - int(origin * 1000 / rate)) / speed) : 0;
}

int PlaybackClock::songDuration(int milliseconds) const
{
    return std::lround(milliseconds * speed);
}

void PlaybackClock::update(unsigned position, bool queued, bool ended)
{
    if (paused)
        return;
    if (running && !queued && !ended)
        ++underruns;
    running = queued;
    if (rate)
        elapsed = std::max(elapsed, int((completed + position) * 1000 / rate));
}

}
