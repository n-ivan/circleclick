#include "input/MenuPad.hpp"
#include <cstdlib>

namespace practice {

namespace {
constexpr int neutral = 38;
}

Button MenuPad::updateSticks(int horizontal, int vertical, int cHorizontal, int cVertical,
                             bool enabled, bool repeatHorizontal)
{
    if (std::max(std::abs(horizontal), std::abs(vertical)) < neutral) {
        horizontal = cHorizontal;
        vertical = cVertical;
    }
    return update(horizontal, vertical, enabled, repeatHorizontal);
}

Button MenuPad::update(int horizontal, int vertical, bool enabled, bool repeatHorizontal)
{
    int across = std::abs(horizontal);
    int up = std::abs(vertical);
    int strength = std::max(across, up);
    if (strength < neutral) {
        *this = {};
        return Button::None;
    }
    if (!enabled && strength >= 62)
        blocked = true;
    if (!enabled || blocked || (held == Button::None && strength < 62))
        return Button::None;

    // Keep the current axis near diagonals so a small wobble doesn't change difficulty.
    bool sideways = held == Button::Left || held == Button::Right;
    if (held == Button::None || std::abs(across - up) > 18)
        sideways = across > up;
    Button direction = sideways ? (horizontal > 0 ? Button::Right : Button::Left)
                                : (vertical > 0 ? Button::Up : Button::Down);
    if (held != direction) {
        held = direction;
        frames = 0;
        nextRepeat = 22;
        return held;
    }
    if ((sideways && !repeatHorizontal) || ++frames < nextRepeat)
        return Button::None;
    nextRepeat = frames + (frames < 60 ? 9 : frames < 120 ? 6 : 4);
    return held;
}

}
