#pragma once

#include "gameplay/Coordinates.hpp"

namespace practice {

struct GameplayView {
    bool top;
    float eye;

    constexpr GameplayView(bool upper, float signedDepth = 0)
        : top(upper), eye(upper ? std::clamp(signedDepth, -1.f, 1.f) : 0.f) {}

    // Positive disparity places a layer behind the glass. Aim stays on the glass.
    constexpr Point target(Point logical) const { return screen(logical, top); }
    constexpr float trackShift() const { return .8f * eye; }
    constexpr float hudShift() const { return -eye; }
    constexpr float backgroundShift() const { return 4.f * eye; }
    constexpr float overscan() const { return eye < 0 ? -backgroundShift() : backgroundShift(); }
    constexpr Point approach(Point center, float remaining) const
    {
        return {center.horizontal - 2.5f * eye * std::clamp(remaining, 0.f, 1.f), center.vertical};
    }
    constexpr Point hit(Point center, int age) const
    {
        return {center.horizontal - 3.f * eye * std::clamp(age / 180.f, 0.f, 1.f), center.vertical};
    }
};

}
