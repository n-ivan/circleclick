#include <doctest/doctest.h>
#include "core/Menu.hpp"

using namespace practice;

TEST_CASE("Pause - actions and settings preserve the active library selection")
{
    Menu menu;
    std::vector<Beatmap> maps(3);
    maps[0].audio = "first.mp3";
    maps[1].audio = maps[2].audio = "lost.mp3";
    menu.group(maps);
    menu.show(Page::Library);
    menu.press(Button::Down);
    menu.press(Button::Confirm);
    menu.press(Button::Down);
    menu.press(Button::Down);
    REQUIRE(menu.selected() == 2);
    REQUIRE(menu.press(Button::Confirm) == Action::Play);
    menu.query = "Lost";
    menu.show(Page::Pause);
    CHECK(menu.press(Button::Back) == Action::Resume);
    CHECK(menu.press(Button::Confirm) == Action::Resume);
    menu.press(Button::Down);
    CHECK(menu.press(Button::Confirm) == Action::Restart);
    menu.press(Button::Down);
    menu.press(Button::Confirm);
    REQUIRE(menu.page == Page::Settings);
    CHECK(menu.paused());
    menu.press(Button::Back);
    CHECK(menu.page == Page::Pause);
    CHECK(menu.query == "Lost");
    CHECK(menu.selected() == 2);
    menu.press(Button::Down);
    CHECK(menu.press(Button::Confirm) == Action::Songs);
    menu.show(Page::Home);
    menu.show(Page::Settings);
    CHECK_FALSE(menu.paused());
    menu.press(Button::Back);
    CHECK(menu.page == Page::Home);
}

TEST_CASE("Pause - touch excludes gaps and settings Back restores pause")
{
    Menu menu;
    menu.show(Page::Pause);
    auto tap = [&](int y) {
        menu.touch(true, 160, y);
        return menu.touch(false, 0, 0);
    };
    CHECK(tap(Menu::pauseTop + Menu::pauseHeight) == Action::None);
    CHECK(tap(20) == Action::Resume);
    CHECK(tap(70) == Action::Restart);
    CHECK(tap(165) == Action::Songs);
    tap(120);
    REQUIRE(menu.page == Page::Settings);
    menu.touch(true, 50, Menu::settingsBack + 10);
    menu.touch(false, 0, 0);
    CHECK(menu.page == Page::Pause);
}

TEST_CASE("Pause - resume is timed, cancellable and fires once")
{
    Menu menu;
    menu.startResume(999);
    CHECK_FALSE(menu.updateResume(1998));
    CHECK(menu.countdown() == 3);
    CHECK_FALSE(menu.updateResume(1999));
    CHECK(menu.countdown() == 2);
    menu.show(Page::Pause);
    CHECK_FALSE(menu.updateResume(5000));
    menu.startResume(5000);
    CHECK_FALSE(menu.updateResume(7999));
    CHECK(menu.countdown() == 1);
    CHECK(menu.paused());
    CHECK(menu.updateResume(8000));
    CHECK(menu.page == Page::Hidden);
    CHECK_FALSE(menu.updateResume(8010));
}
