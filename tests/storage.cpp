#include <doctest/doctest.h>
#include "beatmap/BeatmapParser.hpp"
#include "storage/Profile.hpp"
#include "core/StorageView.hpp"
#include "input/Controls.hpp"
#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace practice;
namespace fs = std::filesystem;

namespace {

struct Fixture {
    fs::path root;

    Fixture()
    {
        static int fixture = 0;
        root = "build/storage-test." + std::to_string(getpid()) + "." + std::to_string(++fixture);
        REQUIRE(fs::create_directory(root));
    }

    ~Fixture()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    void write(const fs::path& path, const std::string& data)
    {
        auto target = root / path;
        fs::create_directories(target.parent_path());
        std::ofstream file(target, std::ios::binary);
        file << data;
        file.close();
        REQUIRE(file.good());
    }
};

const std::string chart = "osu file format v14\n[General]\nAudioFilename: song.ogg\n"
                          "[Metadata]\nTitle: First song\nVersion: Easy\n"
                          "[HitObjects]\n256,192,1000,1,0,0:0:0:0:\n";

}

TEST_CASE("Storage - report usage and sort folders and difficulties with broken chart warnings")
{
    Fixture fixture;
    fixture.write("Songs/Large/effects/hit.wav", std::string(2048, 'x'));
    fixture.write("Songs/Large/song.ogg", "audio");
    fixture.write("Songs/Large/easy.osu", chart);
    fixture.write("Songs/Large/slider.osu", chart + "0,0,1500,2,0,invalid\n");
    fixture.write("Songs/Small/missing.OSU", chart);
    fixture.write("cache/backgrounds/texture.bin", "texture");
    Storage storage(fixture.root.string());

    fixture.write("profile.a", "first");
    fixture.write("profile.b", "second");
    fixture.write("controls.cfg", "settings");
    fixture.write("Import/song.osz", "zip");
    auto usage = storage.usage();
    CHECK(usage.scores == 11);
    CHECK(usage.settings == 8);
    CHECK(usage.archives == 3);
    CHECK(usage.songsKnown);
    CHECK(usage.songs == 2048 + 5 + chart.size() * 3 + std::string("0,0,1500,2,0,invalid\n").size());
    CHECK(usage.cacheKnown);
    CHECK(usage.cache == 7);
    CHECK(usage.freeKnown);
    REQUIRE(storage.scan());
    REQUIRE(storage.folders.size() == 2);
    CHECK(storage.folders[0].name == "Large");
    CHECK(storage.folders[0].broken == 1);
    REQUIRE(storage.folders[0].charts.size() == 2);
    CHECK(storage.folders[0].charts[0].file == "slider.osu");
    CHECK(storage.folders[0].charts[0].issue == StorageChart::Issue::Invalid);
    CHECK(storage.folders[0].charts[1].name == "Easy");
    REQUIRE(storage.folders[1].charts.size() == 1);
    CHECK(storage.folders[1].charts[0].issue == StorageChart::Issue::MissingAudio);
}

TEST_CASE("Storage - refresh an empty library and delete only the confirmed files while keeping records")
{
    Fixture fixture;
    Storage storage(fixture.root.string());
    const auto songsPath = (fixture.root / "Songs").string();
    const auto profilePath = (fixture.root / "profile").string();
    const auto easy = songsPath + "/One/easy.osu";
    Profile profile;
    Menu menu;
    auto refresh = [&] {
        auto maps = scanSongs(songsPath.c_str());
        menu.group(maps);
        menu.refresh(maps, profile);
        return maps;
    };
    CHECK(refresh().empty());
    CHECK(menu.selected() == -1);
    CHECK(storage.scan());

    fixture.write("Songs/One/song.ogg", "audio");
    fixture.write("Songs/One/easy.osu", chart);
    fixture.write("Songs/One/hard.osu", chart);
    fixture.write("Songs/One/effects/hit.wav", "audio");
    fixture.write("Songs/outside.osu", "untouchable");
    fs::create_symlink("../outside.osu", fixture.root / "Songs/One/linked.osu");
    fs::create_directory_symlink("One", fixture.root / "Songs/Alias");
    const auto added = refresh();
    REQUIRE(added.size() == 2);
    REQUIRE(menu.selected() == 0);
    CHECK(added[menu.selected()].title == "First song");

    Chart run;
    run.next = run.perfect = 1;
    REQUIRE(profile.finish(easy, run, 1000));
    profile.toggleFavourite(added[menu.selected()].audio);
    REQUIRE(profile.save(profilePath));

    CHECK_FALSE(storage.removeChart("One", "../outside.osu"));
    CHECK_FALSE(storage.removeChart("One", "linked.osu"));
    CHECK_FALSE(storage.removeFolder("Alias"));
    CHECK_FALSE(storage.removeFolder(".."));
    CHECK_FALSE(storage.removeChart("One", "song.ogg"));
    REQUIRE(storage.removeChart("One", "easy.osu"));
    CHECK(fs::is_regular_file(fixture.root / "Songs/One/song.ogg"));
    CHECK(refresh().size() == 1);
    REQUIRE(storage.removeFolder("One"));
    CHECK(refresh().empty());
    CHECK(menu.selected() == -1);
    CHECK(fs::is_regular_file(fixture.root / "Songs/outside.osu"));
    Profile restored;
    REQUIRE(restored.load(profilePath));
    CHECK(restored.record(easy).plays == 1);
    CHECK(restored.totals.plays == 1);
    CHECK(restored.favourite(songsPath + "/One/song.ogg"));
}

TEST_CASE("Storage - updating one song after a delete matches a full rescan")
{
    Fixture fixture;
    const auto songsPath = (fixture.root / "Songs").string();
    const std::string twin = chart + "256,192,2000,1,0,0:0:0:0:\n";
    for (const std::string name : {"One", "One more", "Two"}) {
        fixture.write("Songs/" + name + "/song.ogg", "audio");
        fixture.write("Songs/" + name + "/easy.osu", chart);
        fixture.write("Songs/" + name + "/twin.osu", twin);
        fixture.write("Songs/" + name + "/broken.osu", "corrupt");
        fixture.write("Songs/" + name + "/effects/hit.wav", std::string(name.size() * 100, 'x'));
    }
    fixture.write("Songs/loose.txt", "loose");
    Storage storage(fixture.root.string());
    REQUIRE(storage.scan());
    auto maps = scanSongs(songsPath.c_str());
    REQUIRE(maps.size() == 6);

    auto matchesFullScan = [&](const std::string& name) {
        CAPTURE(name);
        REQUIRE(storage.rescan(name));
        rescanSong(maps, songsPath, name);
        Storage fresh(fixture.root.string());
        REQUIRE(fresh.scan());
        REQUIRE(storage.folders.size() == fresh.folders.size());
        for (size_t index = 0; index < fresh.folders.size(); ++index) {
            const auto& left = storage.folders[index];
            const auto& right = fresh.folders[index];
            CHECK(left.name == right.name);
            CHECK(left.bytes == right.bytes);
            CHECK(left.broken == right.broken);
            REQUIRE(left.charts.size() == right.charts.size());
            for (size_t row = 0; row < right.charts.size(); ++row) {
                CHECK(left.charts[row].file == right.charts[row].file);
                CHECK(left.charts[row].issue == right.charts[row].issue);
            }
        }
        const auto scanned = scanSongs(songsPath.c_str());
        REQUIRE(maps.size() == scanned.size());
        for (size_t index = 0; index < scanned.size(); ++index)
            CHECK(maps[index].path == scanned[index].path);
    };

    REQUIRE(storage.removeChart("One", "easy.osu"));
    matchesFullScan("One");
    CHECK(maps.size() == 5);
    REQUIRE(storage.removeChart("Two", "broken.osu"));
    matchesFullScan("Two");
    CHECK(storage.find("Two")->broken == 0);
    // A folder delete can stop part way and leave the song without audio.
    fs::remove(fixture.root / "Songs/Two/song.ogg");
    matchesFullScan("Two");
    CHECK(storage.find("Two")->broken == 2);
    REQUIRE(storage.removeFolder("One"));
    matchesFullScan("One");
    CHECK(storage.find("One") == nullptr);
    CHECK(maps.size() == 4);
    CHECK(maps.front().path == songsPath + "/One more/easy.osu");
    REQUIRE(storage.removeFolder("One more"));
    matchesFullScan("One more");
    REQUIRE(storage.removeFolder("Two"));
    matchesFullScan("Two");
    CHECK(maps.empty());
    CHECK_FALSE(storage.rescan("../outside"));

    const auto known = storage.usage({}, 1234);
    CHECK(known.songsKnown);
    CHECK(known.songs == 1234);
    CHECK(storage.usage().songs == 5);
}

TEST_CASE("Storage - settings recover an interrupted replacement and only apply a written reset")
{
    Fixture fixture;
    const auto path = (fixture.root / "controls.cfg").string();
    Controls modified;
    modified.offset = 38;
    modified.musicVolume = 25;
    REQUIRE(saveSettings(modified, path));
    fs::rename(path, path + ".backup");
    fixture.write("controls.cfg.new", "incomplete");
    Controls loaded;
    REQUIRE(loadSettings(loaded, path));
    CHECK(loaded.offset == 38);
    CHECK(loaded.musicVolume == 25);

    fs::remove(path + ".new");
    fs::create_directory(path + ".new");
    CHECK_FALSE(saveSettings(Controls{}, path));
    REQUIRE(loadSettings(loaded, path));
    CHECK(loaded.offset == 38);

    fs::remove(path + ".new");
    REQUIRE(saveSettings(Controls{}, path));
    REQUIRE(loadSettings(loaded, path));
    CHECK(loaded.offset == 0);
    CHECK(loaded.musicVolume == 100);
    CHECK_FALSE(fs::exists(path + ".backup"));
    CHECK(stepCacheLimit(64, -1) == 32);
    CHECK(stepCacheLimit(0, -1) == 256);
    CHECK(stepCacheLimit(256, 1) == 0);
}

TEST_CASE("Storage - settings replace damaged files but never a folder or a redirected file")
{
    Fixture fixture;
    const auto path = (fixture.root / "controls.cfg").string();
    Controls modified, loaded;
    modified.offset = 38;

    fixture.write("controls.cfg", "damaged");
    REQUIRE(saveSettings(modified, path));
    REQUIRE(loadSettings(loaded, path));
    CHECK(loaded.offset == 38);

    fs::create_directory(path + ".backup");
    CHECK_FALSE(saveSettings(Controls{}, path));
    REQUIRE(loadSettings(loaded, path));
    CHECK(loaded.offset == 38);
    CHECK_FALSE(fs::exists(path + ".new"));
    fs::remove(path + ".backup");

    fs::rename(path, fixture.root / "elsewhere.cfg");
    fs::create_symlink("elsewhere.cfg", path);
    CHECK_FALSE(loadSettings(loaded, path));
    CHECK_FALSE(saveSettings(Controls{}, path));
    CHECK(fs::is_symlink(path));
    REQUIRE(loadSettings(loaded, (fixture.root / "elsewhere.cfg").string()));
    CHECK(loaded.offset == 38);
}

TEST_CASE("Storage - an unreadable song is reported without hiding the others")
{
    if (geteuid() == 0)
        return; // Root can read every folder.
    Fixture fixture;
    for (const auto* song : {"Songs/One", "Songs/Two", "Songs/Three"})
        fixture.write(fs::path(song) / "easy.osu", chart);
    fs::permissions(fixture.root / "Songs/Two", fs::perms::none);
    Storage storage(fixture.root.string());
    CHECK_FALSE(storage.scan());
    CHECK(storage.find("One"));
    CHECK(storage.find("Two"));
    CHECK(storage.find("Three"));
    CHECK_FALSE(storage.usage().songsKnown);
    fs::permissions(fixture.root / "Songs/Two", fs::perms::owner_all);
    CHECK(storage.scan());
}

TEST_CASE("Storage - score reset preserves favourites and neither slot restores removed scores")
{
    Fixture fixture;
    const auto base = (fixture.root / "profile").string();
    Profile profile;
    Chart run;
    run.next = run.perfect = 1;
    REQUIRE(profile.finish("deleted difficulty", run, 500));
    profile.toggleFavourite("music.ogg");
    REQUIRE(profile.save(base));
    fs::create_directory(base + ".b");
    CHECK(profile.resetScores(base) == Profile::Reset::Failed);
    CHECK(profile.record("deleted difficulty").plays == 1);
    fs::remove(base + ".b");
    REQUIRE(profile.save(base));
    REQUIRE(profile.resetScores(base) == Profile::Reset::Complete);
    CHECK(profile.totals.plays == 0);
    for (auto slot : {".a", ".b"}) {
        const auto file = base + slot;
        fs::rename(file, file + ".held");
        Profile restored;
        REQUIRE(restored.load(base));
        CHECK(restored.record("deleted difficulty").plays == 0);
        CHECK(restored.totals.milliseconds == 0);
        CHECK(restored.favourite("music.ogg"));
        fs::rename(file + ".held", file);
    }
    fixture.write("profile.a", "corrupt");
    fixture.write("profile.b", "corrupt");
    Profile damaged;
    CHECK_FALSE(damaged.load(base));
    REQUIRE(damaged.resetScores(base) == Profile::Reset::Complete);
    CHECK(damaged.load(base));
}

namespace {

int menuRow(int index)
{
    return StorageView::menuTop + index * StorageView::menuStep + 5;
}

Action tapStorage(StorageView& view, const Storage& storage, int column, int row)
{
    REQUIRE(view.touch(storage, true, column, row) == Action::None);
    return view.touch(storage, false, 0, 0);
}

}

TEST_CASE("Storage - Home-only settings, import action and explicit destructive confirmations")
{
    Menu menu;
    menu.show(Page::Pause);
    menu.show(Page::Settings);
    CHECK(menu.visibleTabs() == 3);
    menu.press(Button::Previous);
    CHECK(menu.tab == 2);
    menu.show(Page::Storage);
    CHECK(menu.page == Page::Settings);
    menu.press(Button::Back);
    CHECK(menu.page == Page::Pause);

    menu.show(Page::Home);
    menu.show(Page::Settings);
    CHECK(menu.visibleTabs() == 4);
    REQUIRE(menu.press(Button::Previous) == Action::OpenStorage);
    menu.show(Page::Storage);
    REQUIRE(menu.page == Page::Storage);

    Storage storage("unused");
    StorageView view;
    auto tap = [&](int column, int row) { return tapStorage(view, storage, column, row); };
    CHECK(tap(80, menuRow(1)) == Action::Import);
    CHECK(tap(80, menuRow(2)) == Action::ManageBeatmaps);
    CHECK(tap(80, menuRow(StorageView::cacheRow)) == Action::None);
    REQUIRE(view.screen == StorageView::Screen::Cache);
    CHECK(tap(290, menuRow(0)) == Action::StorageBudget);
    CHECK(tap(30, menuRow(0)) == Action::StorageBudget);
    CHECK(view.direction == -1);
    CHECK(tap(80, menuRow(1)) == Action::None);
    REQUIRE(view.confirmation == Action::CleanCache);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(view.confirmation == Action::None);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(tap(230, 160) == Action::CleanCache);
    CHECK(view.press(storage, Button::Down) == Action::None);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    REQUIRE(view.confirmation == Action::ClearCache);
    CHECK(view.press(storage, Button::Right) == Action::None);
    CHECK(view.press(storage, Button::Confirm) == Action::ClearCache);

    storage.folders = {{"Example", 100, {{"hard.osu", "Hard", 100}}}};
    view.showFolders(storage);
    CHECK(tap(240, StorageView::footer + 5) == Action::None);
    CHECK(view.confirmation == Action::DeleteFolder);
    CHECK(view.press(storage, Button::Back) == Action::None);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    REQUIRE(view.screen == StorageView::Screen::Charts);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(view.confirmation == Action::DeleteChart);
    CHECK(tap(230, 160) == Action::DeleteChart);
    menu.leaveStorage(-1);
    CHECK(menu.page == Page::Home);
    CHECK(menu.focus == 1);
}

TEST_CASE("Storage - the overview changes tabs like any other Settings tab")
{
    Storage storage("unused");
    Menu menu;
    menu.show(Page::Settings);
    auto visit = [&](Button button) {
        REQUIRE(menu.press(button) == Action::OpenStorage);
        menu.show(Page::Storage);
    };

    StorageView view;
    visit(Button::Previous);
    REQUIRE(view.press(storage, Button::Previous) == Action::CloseStorage);
    menu.leaveStorage(view.leaveTab);
    CHECK(menu.page == Page::Settings);
    CHECK(menu.tab == 2);
    CHECK(menu.focus == 0);

    visit(Button::Next);
    REQUIRE(view.press(storage, Button::Next) == Action::CloseStorage);
    menu.leaveStorage(view.leaveTab);
    CHECK(menu.page == Page::Settings);
    CHECK(menu.tab == 0);

    visit(Button::Previous);
    CHECK(tapStorage(view, storage, 280, 20) == Action::None);
    REQUIRE(tapStorage(view, storage, 100, 20) == Action::CloseStorage);
    menu.leaveStorage(view.leaveTab);
    CHECK(menu.tab == 1);

    CHECK(menu.press(Button::Next) == Action::None);
    visit(Button::Next);
    REQUIRE(view.press(storage, Button::Back) == Action::CloseStorage);
    menu.leaveStorage(view.leaveTab);
    CHECK(menu.page == Page::Home);
    menu.show(Page::Settings);
    CHECK(menu.tab == 0);
}

TEST_CASE("Storage - sub-screens return to the row they came from and L/R stay inside them")
{
    Storage storage("unused");
    storage.folders.resize(StorageView::rows * 2);
    StorageView view;
    auto open = [&](int row) {
        while (view.focus < row)
            view.press(storage, Button::Down);
        while (view.focus > row)
            view.press(storage, Button::Up);
        return view.press(storage, Button::Confirm);
    };
    CHECK(open(StorageView::cacheRow) == Action::None);
    REQUIRE(view.screen == StorageView::Screen::Cache);
    CHECK(view.press(storage, Button::Next) == Action::None);
    CHECK(view.press(storage, Button::Back) == Action::None);
    CHECK(view.focus == StorageView::cacheRow);

    CHECK(open(StorageView::resetRow) == Action::None);
    REQUIRE(view.screen == StorageView::Screen::Reset);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(view.confirmation == Action::ResetSettings);
    view.press(storage, Button::Back);
    view.press(storage, Button::Down);
    view.press(storage, Button::Confirm);
    CHECK(view.confirmation == Action::ResetScores);
    view.press(storage, Button::Back);
    CHECK(view.press(storage, Button::Back) == Action::None);
    CHECK(view.focus == StorageView::resetRow);

    CHECK(open(2) == Action::ManageBeatmaps);
    view.showFolders(storage);
    CHECK(view.press(storage, Button::Next) == Action::None);
    CHECK(view.focus == StorageView::rows);
    CHECK(view.press(storage, Button::Previous) == Action::None);
    CHECK(view.focus == 0);
    CHECK(view.press(storage, Button::Back) == Action::None);
    CHECK(view.screen == StorageView::Screen::Overview);
    CHECK(view.focus == 2);
    CHECK(tapStorage(view, storage, 200, StorageView::footer + 5) == Action::None);
    CHECK(view.screen == StorageView::Screen::Overview);
}

TEST_CASE("Storage - wireless transfer opens from the overview and stays modal until stopped")
{
    Storage storage("unused");
    StorageView view;
    auto tap = [&](int column, int row) { return tapStorage(view, storage, column, row); };
    REQUIRE(view.press(storage, Button::Confirm) == Action::StartWireless);
    CHECK(view.screen == StorageView::Screen::Wireless);
    CHECK(view.confirmation == Action::None);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(view.press(storage, Button::Down) == Action::None);
    CHECK(view.press(storage, Button::Next) == Action::None);
    CHECK(tap(80, menuRow(1)) == Action::None);
    CHECK(tap(100, 20) == Action::None);
    CHECK(tap(240, StorageView::footer + 5) == Action::None);
    CHECK(view.press(storage, Button::Back) == Action::StopWireless);
    CHECK(view.screen == StorageView::Screen::Wireless);

    view.closeWireless();
    CHECK(view.screen == StorageView::Screen::Overview);
    CHECK(view.focus == 0);
    REQUIRE(tap(80, menuRow(0)) == Action::StartWireless);
    CHECK(view.touch(storage, true, 80, StorageView::footer + 5) == Action::None);
    CHECK(view.touch(storage, true, 140, StorageView::footer + 5) == Action::None);
    CHECK(view.touch(storage, false, 0, 0) == Action::None);
    CHECK(tap(80, StorageView::footer + 5) == Action::StopWireless);
    CHECK(view.screen == StorageView::Screen::Wireless);
    view.closeWireless();
    CHECK(view.press(storage, Button::Back) == Action::CloseStorage);
    CHECK(view.leaveTab == -1);
}

TEST_CASE("Storage - stopping wireless asks first only while a song is arriving")
{
    Storage storage("unused");
    StorageView view;
    view.screen = StorageView::Screen::Wireless;
    auto tap = [&](int column, int row) {
        REQUIRE(view.touch(storage, true, column, row) == Action::None);
        return view.touch(storage, false, 0, 0);
    };
    CHECK(view.press(storage, Button::Back) == Action::StopWireless);

    view.receiving = true;
    CHECK(view.press(storage, Button::Back) == Action::None);
    REQUIRE(view.confirmation == Action::StopWireless);
    // Focus starts on Cancel, and B also cancels.
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(view.confirmation == Action::None);
    view.press(storage, Button::Back);
    CHECK(view.press(storage, Button::Back) == Action::None);
    CHECK(view.confirmation == Action::None);

    view.press(storage, Button::Back);
    view.press(storage, Button::Right);
    CHECK(view.press(storage, Button::Confirm) == Action::StopWireless);
    CHECK(view.screen == StorageView::Screen::Wireless);

    CHECK(tap(60, StorageView::footer + 5) == Action::None);
    CHECK(tap(80, 160) == Action::None);
    CHECK(view.confirmation == Action::None);
    CHECK(tap(60, StorageView::footer + 5) == Action::None);
    CHECK(tap(240, 160) == Action::StopWireless);

    // The question stays when the song finishes, so it can still be answered between songs.
    view.press(storage, Button::Back);
    view.receiving = false;
    CHECK(view.confirmation == Action::StopWireless);
    view.press(storage, Button::Right);
    CHECK(view.press(storage, Button::Confirm) == Action::StopWireless);

    // Ending the session for another reason drops the question.
    view.receiving = true;
    view.press(storage, Button::Back);
    view.closeWireless();
    CHECK(view.confirmation == Action::None);
    CHECK(view.screen == StorageView::Screen::Overview);
}

TEST_CASE("Storage - startup removes interrupted imports and leaves everything else in Songs")
{
    Fixture fixture;
    Storage storage(fixture.root.string());
    storage.removeInterruptedImports();
    CHECK_FALSE(fs::exists(fixture.root / "Songs"));

    fixture.write("outside/keep.osu", "untouched");
    const std::vector<fs::path> kept = {
        "Songs/Real/song.ogg", "Songs/Real/.cc-import-0/nested.wav", "Songs/.cc-import-/a", "Songs/.cc-import-1x/a",
        "Songs/.cc-import-01/a", "Songs/.cc-import-4096/a", "Songs/.cc-import--1/a", "Songs/.cc-import-1 copy/a",
        "Songs/cc-import-1/a", "Songs/.CC-IMPORT-1/a", "Songs/.cc-import-99999999999999999999/a",
        "Songs/.cc-import-5", ".cc-import-0/a", "Import/.cc-import-0/a"};
    for (const auto& path : kept)
        fixture.write(path, "untouched");
    fs::create_directory_symlink("../outside", fixture.root / "Songs/.cc-import-7");
    const auto before = storage.usage();
    REQUIRE(before.songsKnown);

    fixture.write("Songs/.cc-import-0/map.osu", chart);
    fixture.write("Songs/.cc-import-0/effects/deep/hit.wav", std::string(2048, 'x'));
    fs::create_directory_symlink("../../outside", fixture.root / "Songs/.cc-import-0/link");
    fs::create_directory(fixture.root / "Songs/.cc-import-12");
    fixture.write("Songs/.cc-import-4095/song.ogg", "audio");
    CHECK(storage.usage().songs > before.songs + 2048);

    CHECK(storage.removeInterruptedImports());
    for (auto name : {".cc-import-0", ".cc-import-12", ".cc-import-4095"})
        CHECK_FALSE(fs::exists(fixture.root / "Songs" / name));
    CHECK(storage.usage().songs == before.songs);
    for (const auto& path : kept) {
        CAPTURE(path.string());
        CHECK(fs::is_regular_file(fixture.root / path));
    }
    CHECK(fs::is_symlink(fixture.root / "Songs/.cc-import-7"));
    CHECK(fs::is_regular_file(fixture.root / "outside/keep.osu"));
    CHECK(storage.removeInterruptedImports());
}

TEST_CASE("Storage - interrupted import cleanup does not follow a redirected song directory")
{
    Fixture fixture;
    fixture.write("elsewhere/.cc-import-0/map.osu", chart);
    fs::create_directory_symlink("elsewhere", fixture.root / "Songs");
    CHECK_FALSE(Storage(fixture.root.string()).removeInterruptedImports());
    CHECK(fs::exists(fixture.root / "elsewhere/.cc-import-0/map.osu"));
}

TEST_CASE("Storage - full reset clears every player and installed song but preserves imports and unrelated data")
{
    Fixture fixture;
    for (auto path : {"players/a/profile.a", "players/b/controls.cfg", "last-player", "last-player.new",
                      "last-player.backup", "Songs/set/audio.mp3", "cache/backgrounds/art", "Import/set.osz",
                      "notes.txt", "other/keep"})
        fixture.write(path, "existing");
    Storage storage(fixture.root.string());
    REQUIRE(storage.scan());
    REQUIRE(storage.resetAppData());
    CHECK(storage.folders.empty());
    for (auto path : {"players", "Songs", "cache", "last-player", "last-player.new", "last-player.backup"})
        CHECK_FALSE(fs::exists(fixture.root / path));
    for (auto path : {"Import/set.osz", "notes.txt", "other/keep"})
        CHECK(fs::file_size(fixture.root / path) == 8);
    CHECK(storage.resetAppData());
}

TEST_CASE("Storage - full reset refuses a redirected song directory")
{
    Fixture fixture;
    fixture.write("Import/song.osz", "original");
    fs::create_directory_symlink("Import", fixture.root / "Songs");
    Storage storage(fixture.root.string());
    CHECK_FALSE(storage.resetAppData());
    CHECK(fs::exists(fixture.root / "Import/song.osz"));
}

TEST_CASE("Storage - full reset requires explicit confirmation and ignores taps between buttons")
{
    Storage storage("unused");
    StorageView view;
    auto tap = [&](int x, int y) { return tapStorage(view, storage, x, y); };
    CHECK(tap(80, menuRow(StorageView::resetRow)) == Action::None);
    REQUIRE(view.screen == StorageView::Screen::Reset);
    CHECK(tap(80, menuRow(2)) == Action::None);
    REQUIRE(view.confirmation == Action::ResetAppData);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(view.confirmation == Action::None);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(tap(161, 162) == Action::None);
    CHECK(view.press(storage, Button::Back) == Action::None);
    CHECK(view.confirmation == Action::None);
    CHECK(view.press(storage, Button::Confirm) == Action::None);
    CHECK(tap(225, 162) == Action::ResetAppData);
}
