#include <doctest/doctest.h>
#include "beatmap/BeatmapParser.hpp"
#include "core/StorageSession.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <unistd.h>

using namespace practice;
namespace fs = std::filesystem;

namespace {

const std::string chart = "osu file format v14\n[General]\nAudioFilename: song.ogg\n"
                          "[Metadata]\nTitle: Song\nVersion: Easy\n"
                          "[HitObjects]\n256,192,1000,1,0,0:0:0:0:\n";

// Stands in for the console: real files, but no renderer, audio or network.
struct Console : StorageHost {
    fs::path root;
    Controls current;
    Profile profile;
    std::vector<Beatmap> library;
    bool cacheWorks = true, cardWritable = true, resetComplete = false;
    int cacheLimit = -1;
    bool cacheCleared = false;
    const char* wirelessError = nullptr;

    Console()
    {
        static int fixture = 0;
        root = "build/session-test." + std::to_string(getpid()) + "." + std::to_string(++fixture);
        REQUIRE(fs::create_directory(root));
    }

    ~Console() override
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    std::string songs() const { return (root / "Songs").string(); }

    void song(const std::string& name, std::initializer_list<const char*> difficulties)
    {
        fs::create_directories(root / "Songs" / name);
        std::ofstream(root / "Songs" / name / "song.ogg") << "audio";
        for (const auto* difficulty : difficulties)
            std::ofstream(root / "Songs" / name / (std::string(difficulty) + ".osu")) << chart;
    }

    bool listed(const std::string& path) const
    {
        return std::any_of(library.begin(), library.end(), [&](const auto& map) { return map.path == songs() + "/" + path; });
    }

    std::string playerDirectory() const override { return (root / "player").string(); }
    const Controls& controls() const override { return current; }
    void refreshLibrary() override { library = scanSongs(songs().c_str()); }
    void refreshSong(const std::string& folder) override { rescanSong(library, songs(), folder); }
    bool manageCache(bool clear) override
    {
        cacheLimit = current.cacheMiB;
        cacheCleared = clear;
        return cacheWorks;
    }
    const char* startWireless() override { return wirelessError; }
    bool saveSettings(const Controls& next) override
    {
        if (cardWritable)
            current = next;
        return cardWritable;
    }
    Profile::Reset resetScores() override { return profile.resetScores((root / "profile").string()); }
    void resetPlayers(bool complete) override { resetComplete = complete; }
};

struct Fixture {
    Console console;
    StorageSession session{console.root.string()};

    void open()
    {
        console.refreshLibrary();
        session.open();
        REQUIRE(session.busy());
        session.run(console);
        REQUIRE_FALSE(session.busy());
    }

    void act(Action action)
    {
        session.request(action);
        session.run(console);
        CHECK_FALSE(session.busy());
    }

    std::string_view message() const { return session.message ? session.message : ""; }

    void confirm(Button button)
    {
        CHECK(session.view.press(session.files, button) == Action::None);
        session.view.press(session.files, Button::Right);
        act(session.view.press(session.files, Button::Confirm));
    }
};

}

TEST_CASE_FIXTURE(Fixture, "Storage session - deleting a chart then its song updates the library, list and size")
{
    console.song("One", {"easy", "hard"});
    console.song("Two", {"easy"});
    open();
    CHECK(session.usage.songs == 3 * chart.size() + 10);
    act(Action::ManageBeatmaps);
    CHECK(session.view.screen == StorageView::Screen::Folders);
    CHECK(session.view.press(session.files, Button::Confirm) == Action::None);
    REQUIRE(session.view.folder == "One");

    confirm(Button::Toggle);
    CHECK(message() == "Deleted. Records kept.");
    CHECK_FALSE(console.listed("One/easy.osu"));
    CHECK(console.listed("One/hard.osu"));
    CHECK(session.usage.songs == 2 * chart.size() + 10);
    CHECK(session.view.screen == StorageView::Screen::Charts);

    session.view.press(session.files, Button::Back);
    session.view.focus = 0;
    const auto name = session.files.folders.front().name;
    console.cacheWorks = false;
    confirm(Button::Toggle);
    CHECK(message() == "Deleted. Cache cleanup failed.");
    CHECK_FALSE(fs::exists(fs::path(console.songs()) / name));
    CHECK(session.files.folders.size() == 1);
    CHECK(console.library.size() == 1);
    CHECK(session.usage.songs == chart.size() + 5);
}

TEST_CASE_FIXTURE(Fixture, "Storage session - a delete that fails is reported and the lists show what is left")
{
    console.song("One", {"easy"});
    open();
    act(Action::ManageBeatmaps);
    session.view.press(session.files, Button::Confirm);
    // Someone else removed the chart after it was listed.
    fs::remove(fs::path(console.songs()) / "One/easy.osu");
    confirm(Button::Toggle);
    CHECK(message() == "Delete incomplete. Library refreshed.");
    CHECK(console.library.empty());
    CHECK(session.view.count(session.files) == 0);
}

TEST_CASE_FIXTURE(Fixture, "Storage session - an incomplete scan is flagged until a full scan succeeds")
{
    if (geteuid() == 0)
        return; // Root can read every folder.
    console.song("One", {"easy", "hard"});
    console.song("Two", {"easy"});
    const auto locked = fs::path(console.songs()) / "Two";
    open();
    fs::permissions(locked, fs::perms::none);
    act(Action::ManageBeatmaps);
    CHECK(session.incomplete());
    fs::permissions(locked, fs::perms::owner_all);

    session.view.focus = 0;
    REQUIRE(session.files.folders.front().name == "One");
    confirm(Button::Toggle);
    CHECK_FALSE(session.incomplete());
    CHECK(console.listed("Two/easy.osu"));
    CHECK(session.usage.songs == chart.size() + 5);
}

TEST_CASE_FIXTURE(Fixture, "Storage session - settings apply only once written and cache limits take effect")
{
    open();
    console.current.offset = 40;
    session.view.direction = 1;
    act(Action::StorageBudget);
    CHECK(message() == "Cache limit saved");
    CHECK(console.current.cacheMiB == 128);
    CHECK(console.current.offset == 40);
    CHECK(console.cacheLimit == 128);

    console.cardWritable = false;
    act(Action::ResetSettings);
    CHECK(message() == "Settings could not be saved");
    CHECK(console.current.offset == 40);

    console.cardWritable = true;
    act(Action::ResetSettings);
    CHECK(message() == "Settings reset");
    CHECK(console.current.offset == 0);
    CHECK(console.cacheLimit == Controls{}.cacheMiB);

    console.cacheWorks = false;
    act(Action::ResetSettings);
    CHECK(message() == "Settings saved. Cache cleanup failed.");
}

TEST_CASE_FIXTURE(Fixture, "Storage session - cache and score actions report their result")
{
    open();
    act(Action::CleanCache);
    CHECK(message() == "Unused artwork cleaned");
    CHECK_FALSE(console.cacheCleared);
    act(Action::ClearCache);
    CHECK(message() == "Artwork cache cleared");
    CHECK(console.cacheCleared);
    console.cacheWorks = false;
    act(Action::ClearCache);
    CHECK(message() == "Cache cleanup failed");

    act(Action::ResetScores);
    CHECK(message() == "Scores reset");
    fs::remove(console.root / "profile.a");
    fs::create_directory(console.root / "profile.a");
    act(Action::ResetScores);
    CHECK(message() == "Scores could not be reset");
}

TEST_CASE_FIXTURE(Fixture, "Storage session - a finished import or transfer shows new songs")
{
    open();
    console.song("Imported", {"easy"});
    session.finishImport(console);
    CHECK(console.listed("Imported/easy.osu"));
    CHECK(session.usage.songs == chart.size() + 5);
    CHECK(message().empty());

    act(Action::StartWireless);
    CHECK(message().empty());
    console.song("Sent", {"easy"});
    session.view.screen = StorageView::Screen::Wireless;
    session.finishWireless(console, false);
    CHECK(session.view.screen == StorageView::Screen::Overview);
    CHECK(console.listed("Sent/easy.osu"));
    CHECK(session.usage.songs == 2 * (chart.size() + 5));
    CHECK(message() == "Wireless transfer stopped");
    session.finishWireless(console, true);
    CHECK(message() == "Wireless transfer ended early");
    console.cacheWorks = false;
    session.finishWireless(console, true);
    CHECK(message() == "Wireless error. Cache cleanup failed.");
    session.finishImport(console);
    CHECK(message() == "Library updated. Cache cleanup failed");
}

TEST_CASE_FIXTURE(Fixture, "Storage session - suspending cancels a pending transfer or explains a stopped one")
{
    open();
    session.view.screen = StorageView::Screen::Wireless;
    session.request(Action::StartWireless);
    session.suspend(false);
    CHECK_FALSE(session.busy());
    CHECK(session.view.screen == StorageView::Screen::Overview);
    CHECK(message() == "Wireless start canceled during suspend");

    // Other requested actions still run after the console wakes.
    session.request(Action::CleanCache);
    session.suspend(false);
    CHECK(session.busy());
    session.run(console);
    CHECK(message() == "Unused artwork cleaned");

    session.suspend(true);
    session.finishWireless(console, true);
    CHECK(message() == "Wireless stopped during suspend");
    session.finishWireless(console, false);
    CHECK(message() == "Wireless transfer stopped");

    console.wirelessError = "No Wi-Fi";
    session.view.screen = StorageView::Screen::Wireless;
    act(Action::StartWireless);
    CHECK(message() == "No Wi-Fi");
    CHECK(session.view.screen == StorageView::Screen::Overview);
}

TEST_CASE_FIXTURE(Fixture, "Storage session - a full reset reports whether everything was removed")
{
    console.song("One", {"easy"});
    open();
    act(Action::ResetAppData);
    CHECK(console.resetComplete);
    CHECK_FALSE(fs::exists(console.songs()));

    fs::create_directory(console.root / "elsewhere");
    fs::create_directory_symlink("elsewhere", console.songs());
    act(Action::ResetAppData);
    CHECK_FALSE(console.resetComplete);
    CHECK(fs::exists(console.root / "elsewhere"));
}
