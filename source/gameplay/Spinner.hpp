#pragma once

#include "gameplay/Coordinates.hpp"

namespace practice {

struct Spinner {
    static constexpr Point center = playfieldCenter;
    int required = 1;
    int turns = 0;
    int maxBonus = 0;
    bool tracking = false;

    void begin(int duration, float difficulty);
    bool sample(int time, Point cursor, bool engaged);
    float angle() const { return previous; }
    float progress() const;
    int bonus() const;

private:
    float previous = 0;
    int lastTime = 0;
    float partial = 0;
};

}
