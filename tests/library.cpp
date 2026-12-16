#include <doctest/doctest.h>
#include "core/Menu.hpp"
#include "core/Profile.hpp"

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
        menu.press(Button::Right);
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

TEST_CASE_FIXTURE(LibraryFixture, "Library - sort keeps the same chart and filters use the whole song")
{
    for (auto [order, first] : {std::pair{Order::Artist, 2}, {Order::Recent, 2},
                                {Order::Difficulty, 3}, {Order::Title, 0}}) {
        menu.order = order;
        menu.refresh(songs, profile);
        CHECK(menu.groups.front().first == first);
        CHECK(menu.selected() == 1);
    }
    menu.filter = Filter::Played;
    menu.refresh(songs, profile);
    CHECK(menu.groups.size() == 2);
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
    int column = 40;
    for (auto [button, action] : {std::pair{Button::Previous, Action::Search}, {Button::Next, Action::Sort},
                                 {Button::Filter, Action::Filter}, {Button::Favourite, Action::Favourite}}) {
        CHECK(menu.press(button) == action);
        menu.touch(true, column, 15);
        CHECK(menu.touch(false, 0, 0) == action);
        column += 80;
    }
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - only the selected banner has inline difficulties")
{
    auto countDetails = [&] {
        int count = 0;
        for (auto card : menu.cards()) {
            if (card.difficulty >= 0) {
                CHECK(card.group == menu.song);
                ++count;
            }
        }
        return count;
    };
    REQUIRE(countDetails() == 2);
    menu.touch(true, 85, 146);
    menu.touch(false, 0, 0);
    CHECK(menu.song == 1);
    CHECK(countDetails() == 1);
    for (int frame = 0; frame < 30; ++frame)
        menu.tick();
    CHECK(menu.scrollPosition() <= menu.scrollLimit());
    menu.press(Button::Up);
    CHECK(menu.selected() == 1);
}

TEST_CASE("Library - every difficulty is reachable by scrolling without a release tap")
{
    Menu menu;
    std::vector<Beatmap> maps(24);
    menu.group(maps);
    menu.show(Page::Library);
    for (int swipe = 0; swipe < 6; ++swipe) {
        menu.touch(true, 110, 180);
        menu.touch(true, 110, 36);
        menu.touch(false, 0, 0);
    }
    REQUIRE(menu.selected() == 0);
    CHECK(menu.scrollPosition() == menu.scrollLimit());
    menu.touch(true, 110, 174);
    menu.touch(false, 0, 0);
    REQUIRE(menu.selected() == 23);
    menu.press(Button::Right);
    CHECK(menu.selected() == 0);
    for (int frame = 0; frame < 36; ++frame)
        menu.tick();
    CHECK(menu.scrollPosition() == 0);
}
