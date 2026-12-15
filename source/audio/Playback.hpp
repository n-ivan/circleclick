#pragma once

#include <cstdint>

namespace practice {

int adjustedTime(int elapsed, int offset, int duration);

struct PlaybackClock {
    std::uint64_t completed = 0;
    unsigned rate = 0;
    unsigned underruns = 0;
    int elapsed = 0;
    bool running = false;

    void update(unsigned position, bool queued, bool ended);
};

}
