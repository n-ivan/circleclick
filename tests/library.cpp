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
    CHECK(menu.press(Button::Confirm) == Action::Reset);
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
    auto tap = [&](int column) {
        menu.touch(true, column, 15);
        return menu.touch(false, 0, 0);
    };
    CHECK(menu.press(Button::Previous) == Action::Search);
    CHECK(tap(LibraryCards::modsRight) == Action::Search);
    CHECK(tap(LibraryCards::searchRight - 1) == Action::Search);
    menu.press(Button::Filter);
    CHECK(menu.choosingFilter);
    menu.press(Button::Back);
    tap(LibraryCards::searchRight);
    CHECK(menu.choosingFilter);
    menu.press(Button::Back);
    tap(LibraryCards::modsRight - 1);
    REQUIRE(menu.page == Page::Mods);
    menu.press(Button::Back);
    menu.press(Button::Favourite);
    REQUIRE(menu.page == Page::Records);
    menu.press(Button::Back);
    REQUIRE(menu.page == Page::Library);
    tap(LibraryCards::filterRight);
    CHECK(menu.page == Page::Records);
    menu.press(Button::Back);
    tap(LibraryCards::backWidth - 1);
    CHECK(menu.page == Page::Home);
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - A clears everything that hid the songs")
{
    REQUIRE(profile.createCollection("Mine"));
    menu.collectionFilter = "Mine";
    menu.filter = Filter::Played;
    menu.query = "missing";
    menu.refresh(songs, profile);
    REQUIRE(menu.groups.empty());
    REQUIRE(menu.press(Button::Confirm) == Action::Reset);
    menu.query.clear();
    menu.collectionFilter.clear();
    menu.filter = Filter::All;
    menu.refresh(songs, profile);
    CHECK(menu.groups.size() == 3);
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - the filter list chooses with buttons or a tap")
{
    auto tap = [&](int column, int row) {
        menu.touch(true, column, row);
        return menu.touch(false, 0, 0);
    };
    auto rowAt = [](int index) { return Menu::filterTop + index * Menu::filterStep + 10; };
    int song = menu.selected();
    menu.press(Button::Filter);
    REQUIRE(menu.choosingFilter);
    for (auto button : {Button::Toggle, Button::Previous, Button::Next, Button::Favourite, Button::Left})
        CHECK(menu.press(button) == Action::None);
    CHECK(menu.page == Page::Library);
    CHECK(menu.selected() == song);
    menu.press(Button::Down);
    menu.press(Button::Down);
    CHECK(menu.selected() == song);
    REQUIRE(menu.press(Button::Confirm) == Action::Filter);
    CHECK(menu.filter == Filter::Played);
    CHECK_FALSE(menu.choosingFilter);

    for (auto button : {Button::Back, Button::Filter}) {
        menu.press(Button::Filter);
        menu.press(Button::Down);
        menu.press(button);
        CHECK_FALSE(menu.choosingFilter);
        CHECK(menu.filter == Filter::Played);
        CHECK(menu.page == Page::Library);
    }

    menu.press(Button::Filter);
    CHECK(tap(160, rowAt(3)) == Action::Filter);
    CHECK(menu.filter == Filter::Unplayed);

    // Taps and drags while the list is open never reach the library behind it.
    menu.refresh(songs, profile);
    int scroll = menu.scrollPosition();
    for (auto [column, row] : {std::pair{20, 15}, {70, 15}, {300, 15}, {10, 100}, {310, 230}}) {
        menu.press(Button::Filter);
        CHECK(tap(column, row) == Action::None);
        CHECK_FALSE(menu.choosingFilter);
        CHECK(menu.page == Page::Library);
        CHECK(menu.expanded == -1);
    }
    menu.press(Button::Filter);
    menu.touch(true, 160, rowAt(0));
    menu.touch(true, 160, 40);
    CHECK(menu.touch(false, 0, 0) == Action::None);
    CHECK(menu.choosingFilter);
    CHECK(menu.scrollPosition() == scroll);
    CHECK(menu.filter == Filter::Unplayed);
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - the filter list can leave a collection")
{
    REQUIRE(profile.createCollection("Mine"));
    REQUIRE(profile.toggleCollectionSong(0, songs[0].audio));
    menu.collectionFilter = "Mine";
    menu.refresh(songs, profile);
    REQUIRE(menu.groups.size() == 1);
    menu.press(Button::Filter);
    menu.press(Button::Up);
    REQUIRE(menu.press(Button::Confirm) == Action::Filter);
    CHECK(menu.collectionFilter.empty());
    CHECK(menu.filter == Filter::All);
    menu.refresh(songs, profile);
    CHECK(menu.groups.size() == 3);
    CHECK(menu.filterRows() == 4);
}

TEST_CASE_FIXTURE(LibraryFixture, "Library - R adds and removes favourites without losing your place")
{
    REQUIRE(menu.press(Button::Next) == Action::ToggleFavourite);
    menu.toggleFavourite(songs, profile);
    CHECK(profile.favourite(songs[0].audio));
    CHECK(menu.selected() == 1);
    menu.toggleFavourite(songs, profile);
    CHECK_FALSE(profile.favourite(songs[0].audio));

    for (int index : {0, 2, 3})
        profile.toggleFavourite(songs[index].audio);
    menu.filter = Filter::Favourites;
    menu.refresh(songs, profile);
    menu.move(1);
    REQUIRE(menu.selected() == 2);
    menu.toggleFavourite(songs, profile);
    CHECK(menu.selected() == 3);
    menu.toggleFavourite(songs, profile);
    CHECK(menu.selected() == 1);
    menu.toggleFavourite(songs, profile);
    CHECK(menu.groups.empty());
    CHECK(menu.press(Button::Next) == Action::None);
}

TEST_CASE("Library - an empty library has no search, filter or favourite")
{
    Menu menu;
    menu.show(Page::Library);
    for (auto button : {Button::Previous, Button::Filter, Button::Next, Button::Confirm})
        CHECK(menu.press(button) == Action::None);
    for (int column : {120, 200}) {
        menu.touch(true, column, 15);
        CHECK(menu.touch(false, 0, 0) == Action::None);
    }
    CHECK_FALSE(menu.choosingFilter);
    CHECK(menu.page == Page::Library);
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
