#include <doctest/doctest.h>
#include "audio/MenuMusic.hpp"
#include "core/Menu.hpp"
#include "storage/Profile.hpp"

using namespace practice;

struct TestStream final : MenuStream {
    const Beatmap* current = nullptr;
    bool preview = false;
    bool finished = false;
    bool busy = false;
    int starts = 0;

    bool tryStop() override
    {
        REQUIRE(current);
        if (busy)
            return false;
        current = nullptr;
        return true;
    }

    void play(const Beatmap& map, bool previewOnly) override
    {
        REQUIRE(!current);
        current = &map;
        preview = previewOnly;
        finished = false;
        ++starts;
    }

    bool finishedPlaying() const override { return finished; }
};

struct MusicFixture {
    Menu menu;
    MenuMusic music;
    TestStream stream;
    std::vector<Beatmap> maps{4};
    bool paused = false;

    MusicFixture()
    {
        maps[0].audio = maps[1].audio = "first.mp3";
        maps[2].audio = "second.ogg";
        maps[3].audio = "third.mp3";
        menu.group(maps);
    }

    void tick(int frames = 1)
    {
        while (frames-- > 0)
            music.update(menu, maps, paused, stream);
    }
};

TEST_CASE_FIXTURE(MusicFixture, "Menu music - empty library and paused startup")
{
    menu.group({});
    tick();
    REQUIRE_FALSE(stream.current);
    menu.group(maps);
    paused = true;
    tick(60);
    REQUIRE(!stream.current);
    paused = false;
    tick();
    REQUIRE((stream.current == &maps[0] && !stream.preview));
}

TEST_CASE_FIXTURE(MusicFixture, "Menu music - rapid Home and Play navigation keeps one stream")
{
    tick();
    REQUIRE((stream.current == &maps[0] && !stream.preview));
    for (int repeat = 0; repeat < 1000; ++repeat) {
        menu.press(Button::Confirm);
        REQUIRE(menu.page == Page::Library);
        REQUIRE(menu.press(Button::Confirm) == Action::None);
        menu.press(Button::Down);
        menu.press(Button::Down);
        REQUIRE(menu.selected() == 1);
        tick(repeat % 2 ? 1 : 60);
        menu.press(Button::Back);
        REQUIRE(menu.page == Page::Home);
        tick();
    }
    CHECK((stream.current == &maps[0] && !stream.preview));
    CHECK(stream.starts == 1);
}

TEST_CASE_FIXTURE(MusicFixture, "Menu music - filtering preserves playback and empty results release it")
{
    Profile profile;
    tick();
    menu.press(Button::Confirm);
    maps[0].artist = maps[1].artist = "Z";
    menu.query = "Z";
    menu.refresh(maps, profile);
    tick();
    CHECK((stream.current == &maps[0] && !stream.preview));
    CHECK(stream.starts == 1);
    menu.query = "unmatched";
    menu.refresh(maps, profile);
    tick();
    CHECK_FALSE(stream.current);
    menu.press(Button::Back);
    tick();
    CHECK(stream.current == &maps[0]);
}

TEST_CASE_FIXTURE(MusicFixture, "Menu music - slow shutdown discards stale selections")
{
    tick();
    menu.press(Button::Confirm);
    menu.press(Button::Down);
    stream.busy = true;
    tick(60);
    REQUIRE((stream.current == &maps[0] && stream.starts == 1));
    menu.press(Button::Down);
    tick(60);
    REQUIRE((stream.current == &maps[0] && stream.starts == 1));
    stream.busy = false;
    tick(60);
    REQUIRE((stream.current == &maps[3] && stream.preview && stream.starts == 2));
}

TEST_CASE_FIXTURE(MusicFixture, "Menu music - previews loop and full songs advance with wraparound")
{
    tick();
    menu.press(Button::Confirm);
    menu.press(Button::Up);
    tick(20);
    REQUIRE((stream.current == &maps[3] && stream.preview));
    stream.finished = true;
    tick(30);
    REQUIRE((stream.current == &maps[3] && stream.preview && stream.starts == 3));
    menu.press(Button::Back);
    tick();
    REQUIRE((stream.current == &maps[3] && !stream.preview));
    stream.finished = true;
    tick(30);
    REQUIRE((menu.song == 0 && stream.current == &maps[0] && !stream.preview));
}

TEST_CASE_FIXTURE(MusicFixture, "Menu music - paused track changes stay silent until resume")
{
    tick();
    paused = true;
    tick(60);
    REQUIRE(stream.current == &maps[0]);
    menu.press(Button::Next);
    tick(60);
    REQUIRE(!stream.current);
    paused = false;
    tick();
    REQUIRE((stream.current == &maps[2] && !stream.preview));
}

TEST_CASE_FIXTURE(MusicFixture, "Menu music - returning Home cancels a pending preview")
{
    tick();
    menu.press(Button::Confirm);
    menu.press(Button::Up);
    tick(10);
    CHECK_FALSE(stream.current);
    CHECK(stream.starts == 1);
    menu.press(Button::Back);
    tick();
    REQUIRE((stream.current == &maps[3] && !stream.preview));
    CHECK(stream.starts == 2);
}

TEST_CASE_FIXTURE(MusicFixture, "Menu music - cancelling play waits for old preview shutdown without blocking")
{
    menu.show(Page::Library);
    tick(25);
    REQUIRE(stream.preview);
    stream.busy = true;
    music.stop(stream);
    menu.show(Page::Home);
    tick(60);
    CHECK(stream.starts == 1);
    stream.busy = false;
    tick();
    CHECK(stream.starts == 2);
    CHECK_FALSE(stream.preview);
}

TEST_CASE_FIXTURE(MusicFixture, "Menu music - progression keeps the Library preview and selection")
{
    tick();
    menu.press(Button::Confirm);
    menu.press(Button::Down);
    tick(30);
    REQUIRE((stream.current == &maps[2] && stream.preview));
    menu.press(Button::Favourite);
    REQUIRE(menu.page == Page::Records);
    menu.openCollection(-1);
    stream.finished = true;
    tick();
    CHECK(menu.selected() == 2);
    CHECK_FALSE(stream.current);
    stream.finished = false;
    tick(40);
    REQUIRE((stream.current == &maps[2] && stream.preview));
    menu.press(Button::Back);
    menu.press(Button::Back);
    CHECK(menu.page == Page::Library);
    CHECK(menu.selected() == 2);
}
