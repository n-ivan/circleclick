#include <doctest/doctest.h>
#include "core/Menu.hpp"

using namespace practice;

TEST_CASE("Home - only moving focus starts the button animation")
{
    Menu menu;
    std::vector<Beatmap> maps(2);
    maps[0].title = "First";
    maps[1].title = "Second";
    menu.group(maps);
    REQUIRE(menu.press(Button::Toggle) == Action::ToggleMusic);
    CHECK(menu.focusPulse == 0);
    menu.press(Button::Next);
    menu.press(Button::Previous);
    menu.move(1);
    menu.press(Button::Left);
    CHECK(menu.focusPulse == 0);

    menu.press(Button::Down);
    REQUIRE(menu.focus == 1);
    int start = menu.focusPulse;
    REQUIRE(start > 0);
    menu.tick();
    int afterTick = menu.focusPulse;
    CHECK(afterTick < start);
    menu.press(Button::Toggle);
    CHECK(menu.focusPulse == afterTick);
    menu.touch(true, Menu::musicColumn, Menu::musicRow);
    REQUIRE(menu.touch(false, 0, 0) == Action::ToggleMusic);
    CHECK(menu.focusPulse == afterTick);
    for (int i = 0; i < 60; ++i)
        menu.tick();
    CHECK(menu.focusPulse == 0);
    menu.press(Button::Right);
    CHECK(menu.focusPulse > 0);
    menu.press(Button::Confirm);
    CHECK(menu.page == Page::Stats);
    CHECK(menu.focusPulse == 0);
}

TEST_CASE("Menu - touch navigation, empty library, settings and grouped difficulties")
{
    Menu menu;
    auto tap = [&](int column, int row) {
        REQUIRE(menu.touch(true, column, row) == Action::None);
        return menu.touch(false, 0, 0);
    };
    REQUIRE(tap(Menu::musicColumn, Menu::musicRow) == Action::None);
    tap(160, 77);
    REQUIRE((menu.page == Page::Library && menu.selected() == -1));
    REQUIRE(menu.press(Button::Confirm) == Action::None);
    REQUIRE(tap(25, 15) == Action::None);
    REQUIRE(menu.page == Page::Home);
    REQUIRE(tap(244, 216) == Action::None);
    tap(64, 154);
    REQUIRE((menu.page == Page::Settings && tap(200, 57) == Action::Mode));
    REQUIRE(tap(30, 90) == Action::BindFirst);
    REQUIRE(tap(30, 130) == Action::BindSecond);
    tap(120, 20);
    REQUIRE((tap(30, Menu::settingsTop + 3 * menu.settingStep() + 10) == Action::Offset && menu.direction == -1));
    REQUIRE(tap(60, 169) == Action::Calibrate);
    tap(160, 20);
    REQUIRE(tap(60, 57) == Action::NoFail);
    REQUIRE(menu.press(Button::Down) == Action::None);
    REQUIRE(menu.press(Button::Right) == Action::Dim);
    CHECK(menu.direction == 1);
    menu.press(Button::Down);
    REQUIRE(menu.press(Button::Confirm) == Action::Performance);
    REQUIRE(tap(60, Menu::settingsTop + 2 * menu.settingStep() + 10) == Action::Performance);
    tap(50, 204);
    menu.press(Button::Right);
    menu.press(Button::Confirm);
    REQUIRE(menu.page == Page::Stats);
    menu.press(Button::Back);
    menu.press(Button::Up);
    menu.press(Button::Confirm);
    REQUIRE(menu.page == Page::Library);
    std::vector<Beatmap> maps(7);
    for (int index = 0; index < 7; ++index) {
        maps[index].title = index < 4 ? "Song A" : "Song B";
        maps[index].audio = index < 4 ? "song.mp3" : std::to_string(index);
        maps[index].circles = 1;
    }
    menu.group(maps);
    menu.show(Page::Home);
    REQUIRE(tap(Menu::musicColumn, Menu::musicRow) == Action::ToggleMusic);
    REQUIRE(menu.press(Button::Toggle) == Action::ToggleMusic);
    REQUIRE((menu.page == Page::Home && menu.selected() == 0));
    tap(Menu::musicColumn - Menu::musicSpacing, Menu::musicRow);
    REQUIRE((menu.song == 3 && menu.selected() == 6));
    tap(Menu::musicColumn + Menu::musicSpacing, Menu::musicRow);
    REQUIRE(menu.song == 0);
    menu.press(Button::Previous);
    REQUIRE(menu.song == 3);
    menu.press(Button::Next);
    REQUIRE(menu.song == 0);
    menu.move(1);
    REQUIRE(menu.selected() == 4);
    tap(290, 44);
    REQUIRE((menu.page == Page::Library && menu.selected() == 4));
    menu.press(Button::Up);
    REQUIRE(menu.page == Page::Library);
    REQUIRE((menu.groups.size() == 4 && menu.circles == 7 && menu.selected() == 0));
    for (int frame = 0; frame < 30; ++frame)
        menu.tick();
    tap(180, 51);
    tap(180, 149);
    REQUIRE(menu.selected() == 2);
    REQUIRE(tap(180, 176) == Action::None);
    REQUIRE(menu.selected() == 3);
    REQUIRE(tap(180, 176) == Action::Play);
    menu.press(Button::Down);
    REQUIRE(menu.selected() == 4);
    menu.press(Button::Up);
    REQUIRE(menu.selected() == 3);
    menu.press(Button::Right);
    REQUIRE(menu.selected() == 3);
    REQUIRE(menu.press(Button::Toggle) == Action::None);
    REQUIRE(menu.page == Page::Mods);
    menu.press(Button::Back);
    REQUIRE(menu.page == Page::Library);
    menu.press(Button::Back);
    REQUIRE(tap(40, 222) == Action::None);
    REQUIRE(menu.page == Page::Home);
}

TEST_CASE("Home - Exit is available only in launcher settings, by touch or buttons")
{
    Menu menu;
    menu.fromLauncher = true;
    menu.press(Button::Back);
    menu.press(Button::Confirm);
    CHECK(menu.page == Page::Library);
    menu.press(Button::Back);
    menu.press(Button::Down);
    menu.press(Button::Confirm);
    REQUIRE(menu.page == Page::Settings);
    menu.press(Button::Up);
    menu.press(Button::Right);
    CHECK(menu.press(Button::Confirm) == Action::Exit);
    menu.press(Button::Left);
    CHECK(menu.press(Button::Confirm) == Action::None);
    CHECK(menu.page == Page::Home);
    menu.show(Page::Settings);
    menu.touch(true, 268, 215);
    CHECK(menu.touch(false, 0, 0) == Action::Exit);
}

TEST_CASE("Settings - the footer returns to the installed game or paused chart")
{
    for (bool paused : {false, true}) {
        Menu menu;
        menu.fromLauncher = paused;
        auto origin = paused ? Page::Pause : Page::Home;
        menu.show(origin);
        menu.show(Page::Settings);
        menu.press(Button::Up);
        menu.press(Button::Right);
        CHECK(menu.press(Button::Confirm) == Action::None);
        CHECK(menu.page == origin);
        menu.show(Page::Settings);
        menu.touch(true, 50, 215);
        CHECK(menu.touch(false, 0, 0) == Action::None);
        CHECK(menu.page == origin);
    }
}

TEST_CASE("Home switches players and Records keeps personal and Mii scores on separate tabs")
{
    Menu menu;
    CHECK(menu.press(Button::Favourite) == Action::SwitchPlayer);
    menu.touch(true, 242, 17);
    CHECK(menu.touch(false, 242, 17) == Action::SwitchPlayer);
    menu.show(Page::Records);
    CHECK(menu.progressionTab == Menu::MyScores);
    menu.progressionRows(4);
    menu.press(Button::Down);
    menu.press(Button::Toggle);
    CHECK(menu.progressionTab == Menu::MyScores);
    CHECK(menu.progressionRow == 1);
    menu.press(Button::Next);
    CHECK(menu.progressionTab == Menu::Miis);
    CHECK(menu.progressionRow == 0);
    menu.touch(true, 270, 220);
    CHECK(menu.touch(false, 270, 220) == Action::None);
    CHECK(menu.progressionTab == Menu::Miis);
}
