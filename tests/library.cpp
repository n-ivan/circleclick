#include <doctest/doctest.h>
#include "core/Menu.hpp"
#include "storage/Profile.hpp"

using namespace practice;

struct LibraryFixture {
    Menu menu;
    Profile profile;
    std::vector<Beatmap> songs{4};

    LibraryFixture()
    {
        for (int index = 0; index < 4; ++index) {
            auto& map = songs[index];
            map.title = index < 2 ? "Coast" : index == 2 ? "Night" : "Sunrise";
            map.audio = map.title + ".mp3";
            map.artist = index < 2 ? "Zed" : index == 2 ? "Alpha" : "Bee";
            map.path = std::to_string(index) + ".osu";
            map.difficulty = index == 3 ? 1 : index + 4;
        }
        songs[1].creator = "Blue Sky";
        songs[1].version = "Insane";
        menu.group(songs);
        menu.show(Page::Library);
        menu.press(Button::Confirm);
        menu.press(Button::Down);
        menu.press(Button::Down);
        Chart chart;
        chart.next = chart.perfect = 1;
        profile.finish(songs[0].path, chart, 500);
        profile.finish(songs[2].path, chart, 500);
    }
};

TEST_CASE_FIXTURE(LibraryFixture, "Library - searches match metadata and preserve difficulty after no results")
{
    for (const char* query : {"cOa", "ZED", "blue sky", "INSANE"}) {
        menu.query = query;
        menu.refresh(songs, profile);
        REQUIRE(menu.groups.size() == 1);
        CHECK(menu.selected() == 1);
    }
    menu.query = "missing";
    menu.refresh(songs, profile);
    CHECK(menu.selected() == -1);
    CHECK(menu.press(Button::Confirm) == Action::None);
    menu.touch(true, 160, 123);
    CHECK(menu.touch(false, 0, 0) == Action::Reset);
    menu.press(Button::Back);
    CHECK(menu.query.empty());
    CHECK(menu.groups.size() == 3);
    CHECK(menu.selected() == 1);
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - filters use the whole song")
{
    menu.filter = Filter::Played;
    menu.refresh(songs, profile);
    REQUIRE(menu.selected() == 1);
    menu.move(1);
    REQUIRE(menu.selected() == 2);
    menu.move(1);
    CHECK(menu.selected() == 1);
    menu.filter = Filter::Unplayed;
    menu.refresh(songs, profile);
    REQUIRE(menu.selected() == 3);
    profile.toggleFavourite(songs[0].audio);
    menu.filter = Filter::Favourites;
    menu.refresh(songs, profile);
    CHECK(menu.selected() == 1);
    profile.toggleFavourite(songs[0].audio);
    menu.refresh(songs, profile);
    CHECK(menu.groups.empty());
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - toolbar and buttons select the same actions")
{
    int column = 120;
    for (auto [button, action] : {std::pair{Button::Previous, Action::Search},
                                 {Button::Filter, Action::Filter}}) {
        CHECK(menu.press(button) == action);
        menu.touch(true, column, 15);
        CHECK(menu.touch(false, 0, 0) == action);
        column += 80;
    }
    menu.press(Button::Favourite);
    REQUIRE(menu.page == Page::Records);
    menu.press(Button::Back);
    REQUIRE(menu.page == Page::Library);
    menu.touch(true, column, 15);
    menu.touch(false, 0, 0);
    CHECK(menu.page == Page::Records);
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - navigation follows visible rows and only confirmation expands songs")
{
    menu.show(Page::Home);
    menu.show(Page::Library);
    CHECK(menu.expanded == -1);
    menu.press(Button::Down);
    CHECK(menu.song == 1);
    CHECK(menu.expanded == -1);
    menu.press(Button::Up);
    CHECK(menu.press(Button::Confirm) == Action::None);
    CHECK(menu.expanded == 0);
    CHECK_FALSE(menu.onDifficulty);
    REQUIRE(menu.cards().count == 5);
    menu.press(Button::Down);
    REQUIRE(menu.onDifficulty);
    CHECK(menu.selected() == 0);
    menu.press(Button::Right);
    CHECK(menu.selected() == 0);
    menu.press(Button::Down);
    CHECK(menu.selected() == 1);
    CHECK(menu.press(Button::Confirm) == Action::Play);
    menu.press(Button::Down);
    CHECK_FALSE(menu.onDifficulty);
    CHECK(menu.song == 1);
    CHECK(menu.expanded == 0);
    menu.press(Button::Up);
    CHECK(menu.onDifficulty);
    CHECK(menu.selected() == 1);
    menu.press(Button::Up);
    menu.press(Button::Up);
    CHECK_FALSE(menu.onDifficulty);
    CHECK(menu.press(Button::Confirm) == Action::None);
    CHECK(menu.expanded == -1);
    CHECK(menu.cards().count == 3);
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - double tap plays only the same difficulty without intervening input")
{
    auto tap = [&](int row) {
        menu.touch(true, 140, row);
        return menu.touch(false, 0, 0);
    };
    CHECK(tap(85) == Action::None);
    CHECK(tap(116) == Action::None);
    CHECK(tap(116) == Action::Play);
    CHECK(tap(116) == Action::None);
    for (int frame = 0; frame < 25; ++frame)
        menu.tick();
    CHECK(tap(116) == Action::None);
    menu.touch(true, 140, 116);
    menu.touch(true, 145, 116);
    CHECK(menu.touch(false, 0, 0) == Action::None);
    CHECK(tap(116) == Action::None);
    menu.press(Button::Down);
    menu.press(Button::Up);
    CHECK(tap(116) == Action::None);
    CHECK(tap(55) == Action::None);
    CHECK(menu.expanded == -1);
    CHECK(tap(90) == Action::None);
    CHECK(menu.expanded == 1);
    CHECK(tap(90) == Action::None);
    CHECK(menu.expanded == -1);
    CHECK(tap(225) == Action::None);
    CHECK(menu.page == Page::Library);
    menu.touch(true, 20, 15);
    menu.touch(false, 0, 0);
    CHECK(menu.page == Page::Home);
}

TEST_CASE("Library - a long difficulty list scrolls to the last chart without playing on release")
{
    Menu menu;
    std::vector<Beatmap> maps(24);
    menu.group(maps);
    menu.show(Page::Library);
    menu.press(Button::Confirm);
    for (int swipe = 0; swipe < 6; ++swipe) {
        menu.touch(true, 110, 180);
        menu.touch(true, 110, 36);
        CHECK(menu.touch(false, 0, 0) == Action::None);
    }
    REQUIRE(menu.selected() == 0);
    CHECK(menu.scrollPosition() == menu.scrollLimit());
    menu.touch(true, 110, 224);
    CHECK(menu.touch(false, 0, 0) == Action::None);
    REQUIRE(menu.selected() == 23);
    CHECK(menu.press(Button::Confirm) == Action::Play);
    menu.press(Button::Down);
    CHECK_FALSE(menu.onDifficulty);
    CHECK(menu.expanded == 0);
    for (int frame = 0; frame < 36; ++frame)
        menu.tick();
    CHECK(menu.scrollPosition() == 0);
}
