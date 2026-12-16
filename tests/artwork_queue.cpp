#include <doctest/doctest.h>
#include "graphics/ArtworkQueue.hpp"
#include <algorithm>
#include <cstdlib>

using namespace practice;

TEST_CASE("Artwork - selection preempts a thumbnail and cancelled entries can be retried")
{
    ArtworkQueue queue;
    std::string first = "first", second = "second";
    queue.select(first);
    queue.request(second);
    int pending = queue.reserve(second);
    REQUIRE(pending >= 0);
    CHECK(queue.obsolete(pending));
    queue.discard(pending);
    REQUIRE((queue.next() && *queue.next() == first));
    int active = queue.reserve(first);
    REQUIRE(active >= 0);
    CHECK_FALSE(queue.obsolete(active));
    REQUIRE((queue.next() && *queue.next() == second));
    pending = queue.reserve(second);
    REQUIRE(pending >= 0);
    queue.select(second);
    CHECK(queue.obsolete(active));
    CHECK_FALSE(queue.obsolete(pending));
    CHECK_FALSE(queue.next());
}

TEST_CASE("Artwork - the least recently drawn unprotected entry is evicted")
{
    ArtworkQueue queue;
    std::string pinned = "0";
    queue.select(pinned);
    for (int i = 0; i < ArtworkQueue::capacity; ++i)
        REQUIRE(queue.reserve(std::to_string(i)) >= 0);
    int recentlyDrawn = queue.find("1");
    REQUIRE(recentlyDrawn >= 0);
    queue.touch(recentlyDrawn);
    REQUIRE(queue.reserve("new") >= 0);
    CHECK(queue.find("new") >= 0);
    CHECK(queue.find("2") == -1);
    CHECK(queue.find(pinned) >= 0);
    CHECK(queue.find("1") >= 0);
}

TEST_CASE("Artwork - selected difficulty comes first and prefetch wraps in both directions")
{
    Menu menu;
    std::vector<Beatmap> maps(26);
    for (int i = 0; i < 26; ++i) {
        maps[i].background = std::to_string(i);
        maps[i].audio = std::to_string(std::min(i, 24)) + ".mp3";
    }
    menu.group(maps);
    menu.show(Page::Library);
    menu.press(Button::Up);
    REQUIRE(menu.press(Button::Confirm) == Action::None);
    menu.press(Button::Down);
    menu.press(Button::Down);
    REQUIRE(menu.selected() == 25);

    auto prefetch = [&](ArtworkQueue& queue, int direction, int selected) {
        queue.plan(menu, maps);
        menu.move(direction);
        REQUIRE(menu.selected() == selected);
        queue.plan(menu, maps);
        REQUIRE((queue.next() && *queue.next() == maps[selected].background));
        for (int request = 0; queue.next() && request < ArtworkQueue::capacity; ++request)
            REQUIRE(queue.reserve(*queue.next()) >= 0);
        CHECK_FALSE(queue.next());
    };
    ArtworkQueue forward;
    prefetch(forward, 1, 0);
    CHECK(forward.find(maps[25].background) >= 0);
    CHECK(forward.find(maps[2].background) >= 0);

    ArtworkQueue backward;
    prefetch(backward, -1, 25);
    CHECK(backward.find(maps[0].background) >= 0);
    CHECK(backward.find(maps[23].background) >= 0);
}

TEST_CASE("Artwork - Home requests the playing song and adjacent music before entering Play")
{
    Menu menu;
    std::vector<Beatmap> maps(5);
    ArtworkQueue queue;
    for (int i = 0; i < 5; ++i) {
        maps[i].audio = std::to_string(i) + ".mp3";
        maps[i].background = std::to_string(i);
    }
    menu.group(maps);
    menu.press(Button::Next);
    queue.plan(menu, maps);
    REQUIRE((queue.next() && *queue.next() == maps[1].background));
    for (int request = 0; queue.next() && request < ArtworkQueue::capacity; ++request)
        REQUIRE(queue.reserve(*queue.next()) >= 0);
    REQUIRE_FALSE(queue.next());
    for (int adjacent : {0, 2})
        CHECK(queue.find(maps[adjacent].background) >= 0);
    for (int distant : {3, 4})
        CHECK(queue.find(maps[distant].background) < 0);
    menu.press(Button::Confirm);
    REQUIRE(menu.page == Page::Library);
    queue.plan(menu, maps);
    REQUIRE(queue.next());
    CHECK(*queue.next() != maps[1].background);
}

TEST_CASE("Artwork - hold the last background during a load, reverse mid-fade and release it")
{
    ArtworkQueue queue;
    int a = queue.reserve("a"), b = queue.reserve("b");
    REQUIRE(a >= 0);
    REQUIRE(b >= 0);
    auto& fade = queue.fade;
    fade.advance(a, false);
    fade.advance(-1, true);
    CHECK(fade.current == a);
    for (int frame = 0; frame < 3; ++frame)
        fade.advance(b, false);
    REQUIRE(fade.current == b);
    int beforeReverse = fade.frame;
    CHECK(beforeReverse > 0);
    CHECK(beforeReverse < ArtworkFade::duration);
    CHECK(fade.previous == a);
    for (int i = 0; i < ArtworkQueue::capacity * 2; ++i)
        REQUIRE(queue.reserve(std::to_string(i)) >= 0);
    CHECK(queue.find("a") >= 0);
    CHECK(queue.find("b") >= 0);
    fade.advance(a, false);
    CHECK(fade.current == a);
    CHECK(fade.previous == b);
    CHECK(std::abs(fade.frame + beforeReverse - ArtworkFade::duration) <= 1);
    for (int frame = 0; fade.holds(b) && frame < ArtworkFade::duration; ++frame)
        fade.advance(a, false);
    CHECK_FALSE(fade.holds(b));
    CHECK(fade.frame == ArtworkFade::duration);
    REQUIRE(queue.reserve("after fade") >= 0);
    CHECK(queue.find("b") < 0);
    fade.advance(-1, false);
    CHECK_FALSE(fade.holds(a));
}
