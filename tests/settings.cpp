#include <doctest/doctest.h>
#include "core/Menu.hpp"
#include "input/Calibration.hpp"

using namespace practice;

TEST_CASE("Settings - drag across a full volume range without activating adjacent rows")
{
    Menu menu;
    menu.show(Page::Settings);
    menu.press(Button::Next);
    CHECK(menu.touch(true, 120, 60) == Action::MusicVolume);
    CHECK(menu.sliderValue == 0);
    CHECK(menu.touch(true, 184, 95) == Action::MusicVolume);
    CHECK(menu.sliderValue == 50);
    CHECK(menu.touch(true, 319, 190) == Action::MusicVolume);
    CHECK(menu.sliderValue == 100);
    CHECK(menu.touch(false, 0, 0) == Action::None);
    menu.press(Button::Down);
    CHECK(menu.press(Button::Left) == Action::HitVolume);
    CHECK(menu.sliderValue == -1);
    menu.press(Button::Down);
    CHECK(menu.press(Button::Right) == Action::UiVolume);
    int menuSounds = Menu::settingsTop + 2 * menu.settingStep() + 10;
    CHECK(menu.touch(true, 153, menuSounds) == Action::UiVolume);
    CHECK(menu.sliderValue == 25);
    CHECK(menu.touch(false, 0, 0) == Action::None);
    menu.press(Button::Next);
    menu.press(Button::Next);
    CHECK(menu.touch(true, 184, 60) == Action::Dim);
    CHECK(menu.sliderValue == 50);
}

TEST_CASE("Timing calibration - ignore lead-in, duplicates and outliers for early and late taps")
{
    for (int delta : {-67, 52}) {
        Calibration cal;
        cal.start(1000);
        CHECK(cal.update(1500, true));
        CHECK_FALSE(cal.update(1501, true));
        CHECK(cal.count == 0);
        for (int beat = 3; beat <= 10; ++beat) {
            int time = 1000 + beat * 500 + (beat == 5 ? 180 : delta);
            cal.update(time, true);
            cal.update(time + 1, true);
        }
        CHECK(cal.ready());
        CHECK(cal.offset == delta);
        CHECK_FALSE(cal.update(7000, true));
        cal.start(8000);
        CHECK_FALSE(cal.ready());
        CHECK(cal.count == 0);
    }
}
