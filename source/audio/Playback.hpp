#pragma once

#include <cstdint>

namespace practice {

struct Preview {
    static constexpr int seconds = 15;
    static std::int64_t startFrame(int timestamp, unsigned rate, std::int64_t total);
    static float gain(int frame, int length, int rate);
};

int adjustedTime(int elapsed, int offset, int duration);

struct PlaybackClock {
    std::uint64_t completed = 0, origin = 0;
    unsigned rate = 0;
    unsigned underruns = 0;
    int elapsed = 0;
    bool running = false;
    bool paused = false;
    double speed = 1.0;

    int played() const;
    int songDuration(int milliseconds) const;
    void update(unsigned position, bool queued, bool ended);
};

}
