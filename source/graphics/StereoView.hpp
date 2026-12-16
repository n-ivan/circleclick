#pragma once

#include <algorithm>

namespace practice {

constexpr float stereoDepth(float slider)
{
    constexpr float off = .03f;
    return slider > off ? (std::min(slider, 1.f) - off) / (1.f - off) : 0.f;
}

struct StereoView {
    bool top;
    float eye;

    constexpr StereoView(bool upper, float signedDepth = 0)
        : top(upper), eye(upper ? std::clamp(signedDepth, -1.f, 1.f) : 0.f) {}

    // Each eye moves the background outward and foreground layers inward.
    constexpr float hudShift() const { return -eye; }
    constexpr float backgroundShift() const { return 4.f * eye; }
    constexpr float overscan() const { return eye < 0 ? -backgroundShift() : backgroundShift(); }
    constexpr float badgeShift() const { return -1.5f * eye; }
    constexpr float letterShift() const { return -2.5f * eye; }
};

}
