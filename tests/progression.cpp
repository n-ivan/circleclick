#include <doctest/doctest.h>
#include "core/Menu.hpp"
#include "storage/Profile.hpp"
#include "gameplay/Mods.hpp"
#include <filesystem>
#include <fstream>

using namespace practice;

namespace {
struct ProfileFiles {
    std::filesystem::path directory;
    std::string base;

    explicit ProfileFiles(const char* name) : directory(std::filesystem::path("build") / name), base((directory / "profile").string())
    {
        REQUIRE(std::filesystem::create_directories(directory));
    }

    ~ProfileFiles()
    {
        std::error_code error;
        std::filesystem::remove_all(directory, error);
    }

    void slot(const char* suffix, const std::string& body) const
    {
        std::uint32_t hash = 2166136261u;
        for (unsigned char c : body)
            hash = (hash ^ c) * 16777619u;
        std::ofstream file(base + suffix, std::ios::binary);
        file.write(reinterpret_cast<const char*>(&hash), sizeof(hash));
        file << body;
        REQUIRE(bool(file.flush()));
    }
};

Chart clear(int hits, unsigned mods = 0)
{
    Chart chart;
    chart.next = chart.perfect = chart.best = hits;
    chart.activeMods = mods;
    return chart;
}
}

TEST_CASE("Progression - chart leaderboards rank displayed scores and keep exact mod bests")
{
    Profile profile;
    const std::string path = "song/hard.osu";
    auto hidden = clear(1, Mod::Hidden);
    auto hiddenHardRock = clear(1, Mod::Hidden | Mod::HardRock);
    REQUIRE(profile.finish(path, hidden, 220));
    profile.finish(path, hiddenHardRock, 220);
    for (int hits = 10; hits < 24; ++hits)
        REQUIRE(profile.finish(path, clear(hits), 250));
    REQUIRE(profile.finish("song/easy.osu", clear(4), 20));

    const auto& hard = profile.record(path);
    REQUIRE(hard.top.size() == Profile::topLimit);
    CHECK(hard.top.front().score == Result::from(clear(23)).score);
    CHECK(hard.top.back().score == Result::from(clear(14)).score);
    CHECK(hard.byMods.size() == 3);
    CHECK(hard.modBest(Mod::Hidden).score == hidden.score());
    CHECK(hard.modBest(Mod::Hidden | Mod::HardRock).score == hiddenHardRock.score());
    CHECK(hard.modBest(Mod::HardRock).rank == Rank::Failed);
    auto improved = profile.comparison(path, clear(2, Mod::Hidden));
    CHECK_FALSE(improved.newOverall);
    CHECK(improved.newSameMods);
    CHECK(improved.sameMods.score == hidden.score());
    CHECK(improved.overall.score == hard.top.front().score);
    CHECK_FALSE(profile.finish(path, clear(2, Mod::Hidden), 220));
    CHECK(hard.modBest(Mod::Hidden).score == clear(2, Mod::Hidden).score());
    CHECK(profile.record("song/easy.osu").top.size() == 1);
    CHECK(profile.totals.chartsCleared == 2);
}

TEST_CASE("Progression - a No Fail clear ranks by the adjusted score")
{
    Profile profile;
    const auto assisted = clear(3, Mod::NoFail);
    const auto manual = clear(3);
    REQUIRE(assisted.score() < manual.score());
    REQUIRE(profile.finish("chart", assisted, 50));
    auto compare = profile.comparison("chart", manual);
    CHECK(compare.newOverall);
    CHECK(compare.newSameMods);
    CHECK(compare.overall.score == assisted.score());
    CHECK(compare.sameMods.rank == Rank::Failed);
    REQUIRE(profile.finish("chart", manual, 50));
    CHECK(profile.record("chart").top.front().mods == 0);
    CHECK(profile.record("chart").modBest(Mod::NoFail).score == assisted.score());
}

TEST_CASE("Progression - equal scores are ordered by accuracy and failed plays stay in history")
{
    Profile profile;
    Chart lower = clear(1);
    lower.next = 2;
    REQUIRE(profile.finish("chart", lower, 10));
    REQUIRE(profile.comparison("chart", clear(1)).newOverall);
    REQUIRE(profile.finish("chart", clear(1), 10));
    Chart failed = clear(1, Mod::HalfTime);
    failed.next = 2;
    failed.failed = true;
    CHECK_FALSE(profile.finish("chart", failed, 123, "Imported chart / Easy"));
    const auto& entry = profile.record("chart");
    REQUIRE(entry.top.size() == 2);
    CHECK(entry.top[0].accuracy == 10000);
    CHECK(entry.top[1].accuracy == 5000);
    CHECK(entry.modBest(Mod::HalfTime).rank == Rank::Failed);
    REQUIRE(profile.history().size() == 3);
    CHECK(profile.history().front().result.rank == Rank::Failed);
    CHECK(profile.history().front().elapsed == 123);
    CHECK(profile.history().front().label == "Imported chart / Easy");
    CHECK(profile.totals.accuracy() == doctest::Approx(60));
}

TEST_CASE("Progression - autoplay affects neither records, history nor lifetime accuracy")
{
    Profile profile;
    auto assisted = clear(3, Mod::Autoplay);
    CHECK_FALSE(profile.comparison("auto", assisted).tracked);
    CHECK_FALSE(profile.finish("auto", assisted, 600));
    CHECK(profile.history().empty());
    CHECK(profile.totals.plays == 0);
    CHECK(profile.record("auto").plays == 0);
    const auto manual = clear(3, Mod::NoFail | Mod::Hidden);
    REQUIRE(profile.finish("manual", manual, 200));
    CHECK(profile.totals.accuracy() == 100);
    CHECK(profile.record("manual").best.score == manual.score());
    CHECK(profile.record("manual").best.mods == (Mod::NoFail | Mod::Hidden));
    CHECK(profile.totals.moddedClears == 1);
}

TEST_CASE("Progression - bounded history retains latest attempts and lifetime achievements survive save")
{
    const ProfileFiles files("progression-history-test");
    Profile profile;
    for (unsigned play = 0; play < Profile::historyLimit + 12; ++play)
        profile.finish("chart" + std::to_string(play % 5), clear(150, Mod::Hidden), 60000);
    REQUIRE(profile.history().size() == Profile::historyLimit);
    CHECK(profile.history().back().play == 13);
    CHECK(profile.history().front().play == Profile::historyLimit + 12);
    auto awards = achievements(profile.totals);
    for (const auto& award : awards)
        CHECK(award.unlocked());
    REQUIRE(profile.save(files.base));
    Profile loaded;
    REQUIRE(loaded.load(files.base));
    CHECK(loaded.totals.perfectClears == Profile::historyLimit + 12);
    CHECK(loaded.totals.chartsCleared == 5);
    CHECK(loaded.history().back().play == 13);
    CHECK(loaded.history().front().result.mods == Mod::Hidden);
    CHECK(loaded.record("chart0").top.size() == Profile::topLimit);
    for (const auto& award : achievements(loaded.totals))
        CHECK(award.unlocked());
}

TEST_CASE("Progression - compatible CC1 upgrade and fallback from malformed newer slot")
{
    const ProfileFiles files("progression-upgrade-test");
    files.slot(".a", "CC1 9 4 3 25 12000 100 27000 2 1\n"
                    "\"a chart.osu\" 2 4 900 10000 3 6 1\n"
                    "\"another chart.osu\" 1 1 0 0 0 0 0\n"
                    "\"my track.ogg\"\n");
    files.slot(".b", "CC2 10 4 3 25 12000 100 27000 1 1 1 99999 0 0 0\n");

    Profile profile;
    REQUIRE(profile.load(files.base));
    REQUIRE(profile.record("a chart.osu").top.size() == 1);
    CHECK(profile.record("a chart.osu").best.score == clear(3, Mod::NoFail).score());
    CHECK(profile.record("a chart.osu").modBest(Mod::NoFail).rank == Rank::SS);
    CHECK(profile.record("another chart.osu").best.rank == Rank::Failed);
    CHECK(profile.totals.accuracy() == 90);
    CHECK(profile.totals.chartsCleared == 1);
    CHECK(profile.totals.perfectClears == 1);
    CHECK(profile.history().empty());
    CHECK(profile.favourite("my track.ogg"));
    REQUIRE(profile.createCollection("Warm ups"));
    REQUIRE(profile.toggleCollectionSong(0, "my track.ogg"));
    REQUIRE(profile.finish("a chart.osu", clear(5, Mod::Hidden), 88));
    REQUIRE(profile.save(files.base));

    Profile upgraded;
    REQUIRE(upgraded.load(files.base));
    CHECK(upgraded.record("a chart.osu").byMods.size() == 2);
    CHECK(upgraded.record("a chart.osu").plays == 3);
    CHECK(upgraded.history().front().play == 5);
    CHECK(upgraded.contains("Warm ups", "my track.ogg"));
    CHECK(upgraded.favourite("my track.ogg"));
}

TEST_CASE("Progression - collections validate names, bound membership and reset preserves organization")
{
    const ProfileFiles files("progression-collections-test");
    Profile first;
    REQUIRE(first.load(files.base));
    REQUIRE(first.createCollection("  Warm ups  "));
    CHECK_FALSE(first.createCollection("WARM UPS"));
    CHECK_FALSE(first.createCollection("Favourites"));
    CHECK_FALSE(first.createCollection(" "));
    REQUIRE(first.renameCollection(0, "warm ups"));
    for (size_t i = 0; i < Profile::collectionSongLimit; ++i)
        REQUIRE(first.toggleCollectionSong(0, "folder/" + std::to_string(i) + ".ogg"));
    CHECK_FALSE(first.toggleCollectionSong(0, "one more.ogg"));
    REQUIRE(first.toggleCollectionSong(0, "folder/6.ogg"));
    CHECK_FALSE(first.contains("warm ups", "folder/6.ogg"));
    REQUIRE(first.toggleCollectionSong(0, "one more.ogg"));
    REQUIRE(first.createCollection("練習"));
    CHECK(first.collection("練習"));
    CHECK_FALSE(first.renameCollection(1, "WARM UPS"));
    first.deleteCollection(1);
    CHECK(first.collections().size() == 1);
    REQUIRE(first.createCollection("練習"));
    REQUIRE(first.toggleCollectionSong(1, "二曲.ogg"));
    REQUIRE(first.toggleFavourite("one more.ogg"));
    REQUIRE(first.finish("chart", clear(4, Mod::Hidden), 800));
    REQUIRE(first.save(files.base));
    REQUIRE(first.resetScores(files.base) == Profile::Reset::Complete);

    for (auto suffix : {".a", ".b"}) {
        auto path = files.base + suffix;
        std::filesystem::rename(path, path + ".held");
        Profile restored;
        REQUIRE(restored.load(files.base));
        CHECK(restored.totals.plays == 0);
        CHECK(restored.record("chart").top.empty());
        CHECK(restored.record("chart").byMods.empty());
        CHECK(restored.history().empty());
        CHECK_FALSE(achievements(restored.totals).front().unlocked());
        CHECK(restored.favourite("one more.ogg"));
        CHECK(restored.contains("warm ups", "one more.ogg"));
        CHECK(restored.contains("練習", "二曲.ogg"));
        std::filesystem::rename(path + ".held", path);
    }
}

TEST_CASE("Progression - Library collection filtering keeps difficulties and composes with search")
{
    Profile profile;
    REQUIRE(profile.createCollection("My collection"));
    REQUIRE(profile.toggleCollectionSong(0, "a.ogg"));
    std::vector<Beatmap> maps(3);
    for (int index = 0; index < 3; ++index) {
        auto& map = maps[index];
        map.title = index < 2 ? "Rhythm" : "Timing";
        map.audio = index < 2 ? "a.ogg" : "b.ogg";
        map.path = std::to_string(index) + ".osu";
        map.version = index == 1 ? "Hard" : "Easy";
    }

    Menu menu;
    menu.group(maps);
    menu.show(Page::Library);
    menu.collectionFilter = "My collection";
    menu.query = "hard";
    menu.refresh(maps, profile);
    REQUIRE(menu.groups.size() == 1);
    CHECK(menu.groups.front().count == 2);
    menu.filter = Filter::Played;
    menu.refresh(maps, profile);
    CHECK(menu.groups.empty());
    REQUIRE(profile.finish(maps[1].path, clear(1), 87));
    menu.refresh(maps, profile);
    REQUIRE(menu.groups.size() == 1);
    CHECK(menu.groups.front().lastPlay == 1);
    menu.show(Page::Home);
    CHECK(menu.collectionFilter.empty());
    CHECK(menu.groups.size() == 2);
}

TEST_CASE("Progression - physical and touch controls reach scores, collection actions and stats tabs")
{
    Menu menu;
    auto tap = [&](int column, int row) {
        CHECK(menu.touch(true, column, row) == Action::None);
        return menu.touch(false, 0, 0);
    };
    auto rowY = [](int row) { return Menu::progressionTop + row * Menu::progressionStep + 8; };
    menu.group(std::vector<Beatmap>(1));
    menu.show(Page::Library);
    menu.press(Button::Favourite);
    REQUIRE(menu.page == Page::Records);
    CHECK(menu.progressionTab == Menu::MyScores);
    menu.progressionRows(7);
    menu.press(Button::Right);
    CHECK(menu.progressionRow == 5);
    menu.press(Button::Down);
    CHECK(menu.progressionRow == 6);
    menu.press(Button::Right);
    CHECK(menu.progressionRow == 6);
    tap(86, 220);
    CHECK(menu.progressionRow == 0);
    tap(166, 220);
    CHECK(menu.progressionRow == 5);
    for (int tab : {Menu::Miis, Menu::ByMods, Menu::Collections, Menu::MyScores}) {
        menu.press(Button::Next);
        CHECK(menu.progressionTab == tab);
    }
    menu.press(Button::Previous);
    CHECK(menu.progressionTab == Menu::Collections);
    for (int tab : {Menu::MyScores, Menu::Miis, Menu::ByMods, Menu::Collections}) {
        tap(tab * 80 + 40, 20);
        CHECK(menu.progressionTab == tab);
    }
    menu.progressionRows(3);
    CHECK(tap(270, 220) == Action::NewCollection);
    CHECK(tap(120, rowY(2)) == Action::OpenCollection);
    menu.openCollection(0);
    menu.progressionRows(6);
    CHECK(tap(270, 220) == Action::None);
    CHECK(tap(90, rowY(1)) == Action::ToggleCollectionSong);
    CHECK(tap(90, rowY(2)) == Action::RenameCollection);
    menu.press(Button::Back);
    CHECK(menu.page == Page::Records);
    CHECK(menu.progressionTab == Menu::Collections);
    CHECK(menu.progressionRow == 2);
    menu.press(Button::Back);
    CHECK(menu.page == Page::Library);
    tap(270, 15);
    CHECK(menu.page == Page::Records);

    menu.show(Page::Stats);
    tap(156, 20);
    CHECK(menu.progressionTab == Menu::History);
    CHECK(tap(270, 220) == Action::None);
    menu.press(Button::Next);
    CHECK(menu.progressionTab == Menu::Achievements);
    menu.press(Button::Next);
    CHECK(menu.progressionTab == Menu::Overview);
    menu.press(Button::Back);
    CHECK(menu.page == Page::Home);
}

TEST_CASE("Progression - deleting a collection and removing a song start on Cancel")
{
    Menu menu;
    auto tap = [&](int column, int row) {
        menu.touch(true, column, row);
        return menu.touch(false, 0, 0);
    };
    auto rowY = [](int row) { return Menu::progressionTop + row * Menu::progressionStep + 8; };
    menu.openCollection(0);
    menu.progressionRows(6);
    const struct { int row; Action action; } cases[] = {{3, Action::DeleteCollection}, {4, Action::RemoveCollectionSong}};
    for (const auto& item : cases) {
        auto ask = [&] {
            CHECK(tap(90, rowY(item.row)) == Action::None);
            REQUIRE(menu.progressionConfirmation == item.action);
        };
        ask();
        CHECK(menu.press(Button::Confirm) == Action::None);
        CHECK(menu.progressionConfirmation == Action::None);

        ask();
        CHECK(menu.press(Button::Right) == Action::None);
        CHECK(menu.press(Button::Confirm) == item.action);
        ask();
        CHECK(menu.press(Button::Confirm) == Action::None);

        ask();
        menu.press(Button::Right);
        CHECK(menu.press(Button::Back) == Action::None);
        CHECK(menu.progressionConfirmation == Action::None);
        CHECK(menu.page == Page::Collection);

        ask();
        menu.press(Button::Right);
        menu.press(Button::Left);
        CHECK(menu.press(Button::Confirm) == Action::None);

        ask();
        for (auto [column, row] : {std::pair{160, 160}, std::pair{90, 140}, std::pair{230, 190},
                                  std::pair{29, 220}, std::pair{90, rowY(1)}}) {
            CHECK(tap(column, row) == Action::None);
            CHECK(menu.progressionConfirmation == item.action);
        }
        CHECK(tap(87, 163) == Action::None);
        CHECK(menu.progressionConfirmation == Action::None);
        ask();
        CHECK(tap(232, 163) == item.action);
        CHECK(menu.progressionConfirmation == Action::None);
    }
}
