#include <doctest/doctest.h>
#include "input/MenuPad.hpp"

using namespace practice;

TEST_CASE("Circle Pad - drift, diagonals, reversal and return to center")
{
    MenuPad pad;
    CHECK(pad.update(40, -30, true, true) == Button::None);
    CHECK(pad.update(10, 120, true, true) == Button::Up);
    CHECK(pad.update(92, 90, true, true) == Button::None);
    CHECK(pad.update(120, 30, true, true) == Button::Right);
    CHECK(pad.update(50, 0, true, true) == Button::None);
    CHECK(pad.update(90, 0, true, true) == Button::None);
    CHECK(pad.update(-90, 0, true, true) == Button::Left);
    CHECK(pad.update(0, 0, true, true) == Button::None);
    CHECK(pad.update(0, -95, true, true) == Button::Down);
}

TEST_CASE("Circle Pad - held navigation accelerates and toggles do not repeat")
{
    MenuPad pad;
    REQUIRE(pad.update(85, 0, true, true) == Button::Right);
    int previous = 0;
    int firstInterval = 0;
    int interval = 0;
    for (int frame = 1; frame < 150; ++frame) {
        if (pad.update(85, 0, true, true) == Button::Right) {
            if (firstInterval)
                CHECK(frame - previous <= interval);
            else
                firstInterval = frame - previous;
            interval = frame - previous;
            previous = frame;
        }
    }
    REQUIRE(firstInterval > 1);
    CHECK(interval < firstInterval);
    pad.update(0, 0, true, false);
    CHECK(pad.update(100, 0, true, false) == Button::Right);
    for (int frame = 0; frame < 150; ++frame)
        CHECK(pad.update(100, 0, true, false) == Button::None);
}

TEST_CASE("Circle Pad - held gameplay input cannot carry over to a menu")
{
    MenuPad pad;
    Menu menu;
    CHECK(pad.update(0, -100, false, false) == Button::None);
    CHECK(pad.update(0, -100, true, false) == Button::None);
    pad.update(0, 0, true, false);
    menu.press(pad.update(0, -100, true, false));
    CHECK(menu.focus == 1);
    menu.press(pad.update(110, 0, true, false));
    CHECK(menu.focus == 2);
}
