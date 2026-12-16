#include <doctest/doctest.h>
#include "graphics/ArtworkQueue.hpp"

using namespace practice;

TEST_CASE("Artwork - selection preempts a thumbnail and cancelled entries can be retried")
{
    ArtworkQueue queue;
    std::string first = "first", second = "second";
    queue.select(first);
    queue.request(second);
    int pending = queue.reserve(second);
    CHECK(queue.obsolete(pending));
    queue.discard(pending);
    REQUIRE(queue.next());
    CHECK(*queue.next() == first);
    int active = queue.reserve(first);
    CHECK_FALSE(queue.obsolete(active));
    REQUIRE(queue.next());
    CHECK(*queue.next() == second);
    queue.select(second);
    CHECK(queue.obsolete(active));
}

TEST_CASE("Artwork - the least recently drawn unprotected entry is evicted")
{
    ArtworkQueue queue;
    std::string pinned = "0";
    queue.select(pinned);
    for (int i = 0; i < ArtworkQueue::capacity; ++i)
        queue.reserve(std::to_string(i));
    queue.touch(queue.find("1"));
    queue.reserve("new");
    CHECK(queue.find("2") == -1);
    CHECK(queue.find(pinned) >= 0);
    CHECK(queue.find("1") >= 0);
}

TEST_CASE("Artwork - selected difficulty comes first and prefetch wraps in both directions")
{
    Menu menu;
    std::vector<Beatmap> maps(26);
    for (int i = 0; i < 25; ++i) {
        maps[i].background = std::to_string(i);
        menu.groups.push_back({i, 1});
    }
    maps[25].background = "alternate";
    menu.groups.back().count = 2;
    menu.groups.back().difficulty = 1;
    menu.show(Page::Library);
    ArtworkQueue queue;
    queue.plan(menu, maps);
    CHECK((queue.next() && *queue.next() == maps[0].background));
    menu.move(-1);
    queue.plan(menu, maps);
    REQUIRE((queue.next() && *queue.next() == maps[25].background));
    while (auto path = queue.next())
        REQUIRE(queue.reserve(*path) >= 0);
    CHECK(queue.find("23") >= 0);
    menu.move(1);
    queue.plan(menu, maps);
    CHECK(queue.find("0") >= 0);
}

TEST_CASE("Artwork - Home requests the playing song and adjacent music before entering Play")
{
    Menu menu;
    std::vector<Beatmap> maps(5);
    ArtworkQueue queue;
    for (int i = 0; i < 5; ++i) {
        menu.groups.push_back({i, 1});
        maps[i].background = std::to_string(i);
    }
    queue.plan(menu, maps);
    for (int wanted : {0, 1, 4}) {
        REQUIRE((queue.next() && *queue.next() == maps[wanted].background));
        queue.reserve(*queue.next());
    }
    CHECK_FALSE(queue.next());
    menu.show(Page::Library);
    queue.plan(menu, maps);
    CHECK(queue.find(maps[0].background) >= 0);
}

TEST_CASE("Artwork - hold the last background during a load, reverse mid-fade and release it")
{
    ArtworkQueue queue;
    int a = queue.reserve("a"), b = queue.reserve("b");
    auto& fade = queue.fade;
    fade.advance(a, false);
    fade.advance(-1, true);
    REQUIRE(fade.current == a);
    for (int i = 0; i < 3; ++i)
        fade.advance(b, false);
    CHECK(fade.frame == 3);
    CHECK(fade.previous == a);
    for (int i = 0; i < 25; ++i)
        queue.reserve(std::to_string(i));
    CHECK(queue.find("a") == a);
    CHECK(queue.find("b") == b);
    fade.advance(a, false);
    CHECK(fade.frame == ArtworkFade::duration - 2);
    CHECK(fade.current == a);
    CHECK(fade.previous == b);
    fade.advance(a, false);
    fade.advance(a, false);
    CHECK(fade.previous == -1);
    CHECK(fade.frame == ArtworkFade::duration);
    fade.advance(-1, false);
    CHECK(fade.current == -1);
}
