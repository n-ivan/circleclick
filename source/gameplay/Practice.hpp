#pragma once

#include "gameplay/Coordinates.hpp"
#include <cstdint>

namespace practice {

enum class Result { None, Hit, Miss };

class Session {
public:
    explicit Session(std::uint32_t seed);
    Point cursor{256, 192};
    Point target{256, 192};
    unsigned hits = 0;
    unsigned misses = 0;
    bool paused = false;

    Result update(bool touching, int column, int row, bool pressed);

private:
    std::uint32_t state;

    unsigned random();
    void advance();
};

}
