#pragma once

#include <array>
#include <cstdint>

namespace practice {

class FrameStats {
public:
    struct Frame {
        std::uint64_t ticks = 0;
        float cpuMs = 0, gpuMs = 0;
    };
    void sample(std::uint64_t tick, std::uint64_t frequency, float cpuMs = 0, float gpuMs = 0);
    Frame peak() const;
    double fps = 0;
    double averageFps = 0;
    double averageMs = 0;

private:
    std::array<Frame, 30> intervals{};
    std::uint64_t last = 0, total = 0;
    unsigned cursor = 0, count = 0;
    bool started = false;
};

}
