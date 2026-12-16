#pragma once

#include <array>
#include <cstdint>

namespace practice {

struct Calibration {
    static constexpr int interval = 500, required = 8;
    bool active = false;
    int count = 0;
    int offset = 0;
    int phase = 0;

    void start(std::uint64_t now);
    bool update(std::uint64_t now, bool tap);
    bool ready() const { return count == required; }

private:
    std::uint64_t startTime = 0;
    int beat = 0;
    int lastTap = 0;
    std::array<int, required> samples{};
};

}
