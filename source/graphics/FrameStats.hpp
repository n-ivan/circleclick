#pragma once

#include <array>
#include <cstdint>

namespace practice {

class FrameStats {
public:
    void sample(std::uint64_t tick, std::uint64_t frequency);
    double fps = 0;
    double averageFps = 0;
    double averageMs = 0;

private:
    std::array<std::uint64_t, 30> intervals{};
    std::uint64_t last = 0, total = 0;
    unsigned cursor = 0, count = 0;
    bool started = false;
};

}
