#pragma once

#include "gameplay/Coordinates.hpp"

namespace practice {

struct Difficulty {
    float hitRadius = radius;
    int preempt = 1000;
    int great = 50, good = 100, partial = 150;

    static Difficulty from(float size, float approach, float overall);
};

}
