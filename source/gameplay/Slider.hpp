#pragma once

#include "beatmap/HitSamples.hpp"
#include "gameplay/Coordinates.hpp"
#include <vector>

namespace practice {

struct SliderEvent {
    int elapsed;
    float progress;
    int edge = -1;
};

struct Slider {
    std::vector<Point> path;
    std::vector<SliderEvent> events;
    int spans = 0;
    double spanTime = 0;
    std::vector<HitSample> edgeSamples;

    HitSample edgeSample(HitSample base, int edge) const;
    bool build(Point origin, const char* curve, int repeats, double length,
               double velocity, double tickDistance);
    Point at(Point origin, float progress) const;
    float progress(int elapsed) const;
    int duration() const;
};

}
