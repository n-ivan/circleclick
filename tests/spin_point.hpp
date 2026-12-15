#pragma once

#include "gameplay/Coordinates.hpp"
#include <cmath>

inline practice::Point spinPoint(float turns)
{
    float angle = 6.2831853f * turns;
    return {256 + 105 * std::cos(angle), 192 + 105 * std::sin(angle)};
}
