#include <doctest/doctest.h>
#include "core/ConsoleState.hpp"
#include "graphics/StereoView.hpp"
#include "input/MenuPad.hpp"

using namespace practice;

TEST_CASE("Console interruption cancels a resume countdown and requires a fresh resume")
{
    Menu menu;
    menu.show(Page::Pause);
    menu.startResume(1000);
    CHECK_FALSE(menu.updateResume(2500));
    REQUIRE(ConsoleLifecycle::pauses(menu.page, true));
    menu.show(Page::Pause);

    CHECK_FALSE(menu.updateResume(60500));
    CHECK(menu.page == Page::Pause);
    CHECK_FALSE(ConsoleLifecycle::pauses(menu.page, true));
    REQUIRE(menu.press(Button::Confirm) == Action::Resume);
    menu.startResume(61000);
    CHECK_FALSE(menu.updateResume(63999));
    CHECK(menu.updateResume(64000));
    CHECK(ConsoleLifecycle::pauses(menu.page, true));
    CHECK_FALSE(ConsoleLifecycle::pauses(menu.page, false));
    CHECK_FALSE(ConsoleLifecycle::pauses(Page::Library, true));
    CHECK_FALSE(ConsoleLifecycle::pauses(Page::Settings, true));
}

TEST_CASE("Console restore discards held input and a touch release from before sleep")
{
    ConsoleLifecycle console;
    Menu menu;
    menu.show(Page::Pause);
    const int resumeRow = Menu::pauseTop + Menu::pauseHeight / 2;
    REQUIRE(menu.touch(true, 160, resumeRow) == Action::None);

    console.interrupt();
    menu.cancelTouch();
    CHECK(console.pending());
    CHECK(console.restore());
    CHECK_FALSE(console.restore());
    CHECK_FALSE(console.acceptInput(true));
    CHECK_FALSE(console.acceptInput(true));
    CHECK_FALSE(console.acceptInput(false));
    CHECK(menu.touch(false, 160, resumeRow) == Action::None);
    REQUIRE(console.acceptInput(true));
    CHECK(menu.touch(true, 160, resumeRow) == Action::None);
    CHECK(menu.touch(false, 160, resumeRow) == Action::Resume);

    console.interrupt();
    CHECK(console.restore());
    CHECK_FALSE(console.acceptInput(true));
}

TEST_CASE("Console cancellation releases the settings slider for a new adjustment")
{
    Menu menu;
    menu.show(Page::Settings);
    menu.tab = 1;
    const int first = Menu::settingsTop + menu.settingStep() / 2;
    const int next = first + menu.settingStep();
    REQUIRE(menu.touch(true, Menu::sliderLeft, first) == Action::MusicVolume);
    CHECK(menu.sliderValue == 0);

    menu.cancelTouch();
    CHECK(menu.touch(false, Menu::sliderLeft, first) == Action::None);
    CHECK(menu.touch(true, Menu::sliderLeft + Menu::sliderWidth, next) == Action::HitVolume);
    CHECK(menu.sliderValue == 100);
}

TEST_CASE("Console battery warns on low unplugged levels and refreshes on wake")
{
    BatteryMonitor battery;
    CHECK(battery.current() == BatteryWarning::None);
    REQUIRE(battery.due(0, false));
    battery.polled(0);
    battery.sample(2, false);
    CHECK(battery.current() == BatteryWarning::Low);
    CHECK_FALSE(battery.due(9999, false));
    CHECK(battery.due(10000, false));

    REQUIRE(battery.due(8000, true));
    battery.polled(8000);
    battery.sample(1, false);
    CHECK(battery.current() == BatteryWarning::Critical);
    CHECK_FALSE(battery.due(10000, false));
    battery.sample(0, false);
    CHECK(battery.current() == BatteryWarning::Critical);
    battery.sample(1, true);
    CHECK(battery.current() == BatteryWarning::None);
    battery.sample(3, false);
    CHECK(battery.current() == BatteryWarning::None);
}

TEST_CASE("Console C-stick serves menus without overriding the Circle Pad")
{
    MenuPad pad;
    Menu menu;
    auto navigate = [&](int y, int cY, bool allowed) {
        return menu.press(pad.updateSticks(0, y, 0, cY, allowed, false));
    };

    navigate(0, -100, false);
    navigate(0, -100, true);
    CHECK(menu.focus == 0);
    navigate(0, 0, true);
    navigate(8, -100, true);
    CHECK(menu.focus == 1);
    navigate(0, 0, true);
    navigate(110, -100, true);
    CHECK(menu.focus == 0);
}

TEST_CASE("Console stereo keeps flat mode near the slider detent and full depth at the top")
{
    CHECK(stereoDepth(0) == 0);
    CHECK(stereoDepth(.02f) == 0);
    CHECK(stereoDepth(.031f) > 0);
    CHECK(stereoDepth(.2f) < stereoDepth(.8f));
    CHECK(stereoDepth(1) == 1);
    CHECK(stereoDepth(1.5f) == 1);
    CHECK(StereoView(false, stereoDepth(1)).backgroundShift() == 0);
}
