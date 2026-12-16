#pragma once

#include "core/Menu.hpp"

namespace practice {

class MenuPad {
public:
    Button update(int horizontal, int vertical, bool enabled, bool repeatHorizontal);

private:
    Button held = Button::None;
    int frames = 0;
    int nextRepeat = 0;
    bool blocked = false;
};

}
