#pragma once

#include <algorithm>
#include <cstdint>

namespace practice {

constexpr float hiddenHeadOpacity(int remaining, int preempt)
{
    float phase = float(remaining) / std::max(1, preempt);
    return std::clamp(std::min((1 - phase) / .32f, (phase - .25f) / .34f), 0.f, 1.f);
}

constexpr float hiddenTrackOpacity(int elapsed, int preempt, float duration)
{
    if (elapsed < 0)
        return std::clamp((1 + float(elapsed) / std::max(1, preempt)) / .32f, 0.f, 1.f);
    return std::clamp(1 - elapsed / std::max(1.f, duration), 0.f, 1.f);
}

constexpr std::uint32_t modTint(std::uint32_t color, float opacity)
{
    return (color & 0xffffff) | (std::uint32_t((color >> 24) * opacity) << 24);
}

constexpr float flashlightRadius(int combo)
{
    return 105 - std::clamp(combo, 0, 200) * .24f;
}

}
