#pragma once

#include "gameplay/Coordinates.hpp"
#include <vector>

namespace practice {

struct SliderEvent {
    int elapsed;
    float progress;
};

struct Slider {
    std::vector<Point> path;
    std::vector<SliderEvent> events;
    int spans = 0;
    double spanTime = 0;

    bool build(Point origin, const char* curve, int repeats, double length,
               double velocity, double tickDistance);
    Point at(Point origin, float progress) const;
    float progress(int elapsed) const;
    int duration() const;
};

}
