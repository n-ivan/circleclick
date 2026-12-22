#include <doctest/doctest.h>
#include "beatmap/BeatmapParser.hpp"
#include "core/StorageController.hpp"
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
        root = "build/controller-test." + std::to_string(getpid()) + "." + std::to_string(++fixture);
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
    StorageController controller{console.root.string()};

    void open()
    {
        console.refreshLibrary();
        controller.open();
        REQUIRE(controller.busy());
        controller.run(console);
        REQUIRE_FALSE(controller.busy());
    }

    void act(Action action)
    {
        controller.request(action);
        controller.run(console);
        CHECK_FALSE(controller.busy());
    }

    std::string_view message() const { return controller.message ? controller.message : ""; }

    void confirm(Button button)
    {
        CHECK(controller.view.press(controller.files, button) == Action::None);
        controller.view.press(controller.files, Button::Right);
        act(controller.view.press(controller.files, Button::Confirm));
    }
};

}

TEST_CASE_FIXTURE(Fixture, "Storage controller - deleting a chart then its song updates the library, list and size")
{
    console.song("One", {"easy", "hard"});
    console.song("Two", {"easy"});
    open();
    CHECK(controller.usage.songs == 3 * chart.size() + 10);
    act(Action::ManageBeatmaps);
    CHECK(controller.view.screen == StorageView::Screen::Folders);
    CHECK(controller.view.press(controller.files, Button::Confirm) == Action::None);
    REQUIRE(controller.view.folder == "One");

    confirm(Button::Toggle);
    CHECK(message() == "Deleted. Records kept.");
    CHECK_FALSE(console.listed("One/easy.osu"));
    CHECK(console.listed("One/hard.osu"));
    CHECK(controller.usage.songs == 2 * chart.size() + 10);
    CHECK(controller.view.screen == StorageView::Screen::Charts);

    controller.view.press(controller.files, Button::Back);
    controller.view.focus = 0;
    const auto name = controller.files.folders.front().name;
    console.cacheWorks = false;
    confirm(Button::Toggle);
    CHECK(message() == "Deleted. Cache cleanup failed.");
    CHECK_FALSE(fs::exists(fs::path(console.songs()) / name));
    CHECK(controller.files.folders.size() == 1);
    CHECK(console.library.size() == 1);
    CHECK(controller.usage.songs == chart.size() + 5);
}

TEST_CASE_FIXTURE(Fixture, "Storage controller - a delete that fails is reported and the lists show what is left")
{
    console.song("One", {"easy"});
    open();
    act(Action::ManageBeatmaps);
    controller.view.press(controller.files, Button::Confirm);
    // Someone else removed the chart after it was listed.
    fs::remove(fs::path(console.songs()) / "One/easy.osu");
    confirm(Button::Toggle);
    CHECK(message() == "Delete incomplete. Library refreshed.");
    CHECK(console.library.empty());
    CHECK(controller.view.count(controller.files) == 0);
}

TEST_CASE_FIXTURE(Fixture, "Storage controller - an incomplete scan is flagged until a full scan succeeds")
{
    if (geteuid() == 0)
        return; // Root can read every folder.
    console.song("One", {"easy", "hard"});
    console.song("Two", {"easy"});
    const auto locked = fs::path(console.songs()) / "Two";
    open();
    fs::permissions(locked, fs::perms::none);
    act(Action::ManageBeatmaps);
    CHECK(controller.incomplete());
    fs::permissions(locked, fs::perms::owner_all);

    controller.view.focus = 0;
    REQUIRE(controller.files.folders.front().name == "One");
    confirm(Button::Toggle);
    CHECK_FALSE(controller.incomplete());
    CHECK_FALSE(console.listed("One/easy.osu"));
    CHECK(console.listed("Two/easy.osu"));
    CHECK(controller.usage.songs == chart.size() + 5);
}

TEST_CASE_FIXTURE(Fixture, "Storage controller - settings apply only once written and cache limits take effect")
{
    open();
    console.current.offset = 40;
    controller.view.direction = 1;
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

TEST_CASE_FIXTURE(Fixture, "Storage controller - cache and score actions report their result")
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

TEST_CASE_FIXTURE(Fixture, "Storage controller - a finished import or transfer shows new songs")
{
    open();
    console.song("Imported", {"easy"});
    controller.finishImport(console);
    CHECK(console.listed("Imported/easy.osu"));
    CHECK(controller.usage.songs == chart.size() + 5);
    CHECK(message().empty());

    act(Action::StartWireless);
    CHECK(message().empty());
    console.song("Sent", {"easy"});
    controller.view.screen = StorageView::Screen::Wireless;
    controller.finishWireless(console, false);
    CHECK(controller.view.screen == StorageView::Screen::Overview);
    CHECK(console.listed("Sent/easy.osu"));
    CHECK(controller.usage.songs == 2 * (chart.size() + 5));
    CHECK(message() == "Wireless transfer stopped");
    controller.finishWireless(console, true);
    CHECK(message() == "Wireless transfer ended early");
    console.cacheWorks = false;
    controller.finishWireless(console, true);
    CHECK(message() == "Wireless error. Cache cleanup failed.");
    controller.finishImport(console);
    CHECK(message() == "Library updated. Cache cleanup failed");
}

TEST_CASE_FIXTURE(Fixture, "Storage controller - suspending cancels a pending transfer or explains a stopped one")
{
    open();
    controller.view.screen = StorageView::Screen::Wireless;
    controller.request(Action::StartWireless);
    controller.suspend(false);
    CHECK_FALSE(controller.busy());
    CHECK(controller.view.screen == StorageView::Screen::Overview);
    CHECK(message() == "Wireless start canceled during suspend");

    // Other requested actions still run after the console wakes.
    controller.request(Action::CleanCache);
    controller.suspend(false);
    CHECK(controller.busy());
    controller.run(console);
    CHECK(message() == "Unused artwork cleaned");

    controller.suspend(true);
    controller.finishWireless(console, true);
    CHECK(message() == "Wireless stopped during suspend");
    controller.finishWireless(console, false);
    CHECK(message() == "Wireless transfer stopped");

    console.wirelessError = "No Wi-Fi";
    controller.view.screen = StorageView::Screen::Wireless;
    act(Action::StartWireless);
    CHECK(message() == "No Wi-Fi");
    CHECK(controller.view.screen == StorageView::Screen::Overview);
}

TEST_CASE_FIXTURE(Fixture, "Storage controller - a full reset reports whether everything was removed")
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
