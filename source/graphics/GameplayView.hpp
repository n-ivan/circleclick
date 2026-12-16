#pragma once

#include "gameplay/Coordinates.hpp"
#include "graphics/StereoView.hpp"

namespace practice {

struct GameplayView : StereoView {
    using StereoView::StereoView;

    constexpr Point target(Point logical) const { return screen(logical, top); }
    constexpr float trackShift() const { return .8f * eye; }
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
