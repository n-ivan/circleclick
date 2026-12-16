#include <doctest/doctest.h>
#include "core/Menu.hpp"

using namespace practice;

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
    REQUIRE(tap(160, 210) == Action::None);
    REQUIRE(menu.page == Page::Home);
    REQUIRE(tap(244, 216) == Action::None);
    tap(64, 154);
    REQUIRE((menu.page == Page::Settings && tap(200, 45) == Action::Mode));
    REQUIRE((tap(30, 70) == Action::Offset && menu.direction == -1));
    REQUIRE(tap(60, 111) == Action::NoFail);
    menu.press(Button::Down);
    REQUIRE(menu.press(Button::Confirm) == Action::Performance);
    REQUIRE(tap(60, 155) == Action::Performance);
    tap(160, 204);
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
    tap(275, 166);
    REQUIRE((menu.selected() == 2 && menu.firstTab() == 1));
    tap(275, 166);
    REQUIRE((menu.selected() == 3 && tap(210, 214) == Action::Play));
    menu.touch(true, 50, 108);
    menu.touch(true, 50, 60);
    menu.touch(false, 0, 0);
    REQUIRE(menu.selected() == 4);
    menu.press(Button::Up);
    REQUIRE(menu.selected() == 3);
    menu.press(Button::Right);
    REQUIRE(menu.selected() == 0);
    menu.press(Button::Up);
    REQUIRE((menu.firstRow() == 1 && menu.selected() == 6));
    REQUIRE(menu.press(Button::Toggle) == Action::NoFail);
    menu.press(Button::Back);
    REQUIRE(tap(40, 222) == Action::Exit);
}
