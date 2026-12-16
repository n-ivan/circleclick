#include "graphics/HomeStereo.hpp"
#include <algorithm>
#include <cmath>

namespace practice::home {

float disparity(Layer layer, float u, float v)
{
    switch (layer) {
    case Sky: {
        // Round the planet toward the viewer without pulling its rings apart.
        float x = (u - .70f) / .18f, y = (v - .69f) / .28f;
        float globe = std::max(0.f, 1.f - x * x - y * y);
        return 5.8f - .85f * globe - std::clamp((v - .70f) * 4, 0.f, 1.f);
    }
    case City:
        return 3.9f - .9f * std::clamp((v - .42f) * 2, 0.f, 1.f);
    case Rail:
        return 2.55f - 1.35f * u;
    case Blossoms:
        return .65f - .35f * v;
    case Wordmark:
        return faceDepth;
    }
    return 0;
}

}
