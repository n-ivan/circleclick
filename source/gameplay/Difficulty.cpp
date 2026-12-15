#include "gameplay/Difficulty.hpp"

namespace practice {

Difficulty Difficulty::from(float size, float approach, float overall)
{
    float circleSize = std::clamp(size, 0.f, 10.f);
    float speed = std::clamp(approach, 0.f, 10.f);
    float precision = std::clamp(overall, 0.f, 10.f);
    return {32.f * (1.f - .14f * (circleSize - 5)) * 1.00041f,
            int(speed < 5 ? 1800 - 120 * speed : 1950 - 150 * speed),
            int(80 - 6 * precision) - 1, int(140 - 8 * precision) - 1,
            int(200 - 10 * precision) - 1};
}

}
