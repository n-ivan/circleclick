#include <doctest/doctest.h>
#include "storage/Players.hpp"
#include <cstdint>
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
        root = fs::temp_directory_path() /
               ("circleclick-players." + std::to_string(getpid()) + "." + std::to_string(++fixture));
        REQUIRE(fs::create_directory(root));
    }

    ~Fixture()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }
};

const Player first{"0123456789abcdef01234567", "Name \"one\"\nnext"};
const Player second{"abcdef0123456789abcdef01", "Second"};

}

TEST_CASE("Players creates a fresh root and remembers the selected player")
{
    Fixture fixture;
    const auto root = fixture.root / "missing" / "data";
    Players players(root.string());
    CHECK(players.last().id.empty());

    REQUIRE(players.select(first));
    CHECK(players.directory(first) == (root / "players" / first.id).string());
    CHECK(fs::is_directory(players.directory(first)));
    const auto remembered = Players(root.string()).last();
    CHECK(remembered.id == first.id);
    CHECK(remembered.name == first.name);
    CHECK_FALSE(remembered.guest);

    const auto profile = fs::path(players.directory(first)) / "profile.a";
    std::ofstream(profile) << "player data";
    REQUIRE(players.select(second));
    CHECK(Players(root.string()).last().id == second.id);
    REQUIRE(players.select(first));
    std::string data;
    std::ifstream saved(profile);
    std::getline(saved, data);
    CHECK(data == "player data");
}

TEST_CASE("Players guests leave storage alone and invalid IDs are rejected")
{
    Fixture fixture;
    const auto root = fixture.root / "missing";
    Players players(root.string());
    const Player guest{"", "Guest", true};
    CHECK(players.select(guest));
    CHECK_FALSE(fs::exists(root));
    for (const auto* id : {"", "../outside", "0123456789ABCDEF01234567"}) {
        const Player invalid{id, ""};
        CHECK(players.directory(invalid).empty());
        CHECK_FALSE(players.select(invalid));
        CHECK_FALSE(fs::exists(root));
    }

    REQUIRE(players.select(first));
    auto namedGuest = second;
    namedGuest.guest = true;
    CHECK(players.select(namedGuest));
    CHECK_FALSE(fs::exists(players.directory(second)));
    CHECK(Players(root.string()).last().id == first.id);
}

TEST_CASE("Players recovers the backup during replacement and rejects a corrupt current record")
{
    Fixture fixture;
    Players players(fixture.root.string());
    REQUIRE(players.select(first));
    const auto current = fixture.root / "last-player";
    fs::rename(current, fixture.root / "last-player.backup");
    CHECK(players.last().id == first.id);

    REQUIRE(players.select(second));
    CHECK(players.last().id == second.id);
    std::ofstream(current, std::ios::trunc) << "42\ncorrupt";
    CHECK(players.last().id.empty());
    REQUIRE(players.select(first));
    CHECK(players.last().id == first.id);
}

TEST_CASE("Players refuses folders and redirected files where a selection belongs")
{
    Fixture fixture;
    Players players(fixture.root.string());
    REQUIRE(players.select(first));
    const auto current = fixture.root / "last-player";
    const auto moved = fixture.root / "elsewhere";
    fs::rename(current, moved);

    fs::create_symlink(moved, current);
    CHECK(players.last().id.empty());
    CHECK_FALSE(players.select(second));
    CHECK(fs::is_symlink(current));

    fs::remove(current);
    fs::create_directory(current);
    CHECK_FALSE(players.select(second));
    CHECK(fs::is_directory(current));

    fs::remove(current);
    fs::rename(moved, current);
    CHECK(players.last().id == first.id);
}

TEST_CASE("Each difficulty ranks one best clear per Mii and honours renames and score resets")
{
    Fixture fixture;
    Players players(fixture.root.string());
    auto clear = [](int hits) {
        Chart chart;
        chart.next = chart.perfect = chart.best = hits;
        return chart;
    };
    Player a{first.id, "Sam"}, b{second.id, "Sam"};
    REQUIRE(players.select(a));
    Profile mine;
    REQUIRE(mine.finish("easy", clear(3), 500));
    REQUIRE(mine.finish("easy", clear(9), 500));
    REQUIRE(mine.finish("hard", clear(12), 500));
    REQUIRE(mine.save(players.directory(a) + "/profile"));
    REQUIRE(players.select(b));
    Profile other;
    REQUIRE(other.finish("easy", clear(5), 500));
    REQUIRE(other.save(players.directory(b) + "/profile"));
    auto board = players.leaderboard("easy");
    REQUIRE(board.size() == 2);
    CHECK(board[0].player.id == a.id);
    CHECK(board[0].result.score == clear(9).score());
    CHECK(board[1].player.id == b.id);
    CHECK(players.leaderboard("hard").size() == 1);
    CHECK(players.leaderboard("unplayed").empty());
    a.name = "Renamed";
    REQUIRE(players.select(a));
    board = players.leaderboard("easy");
    REQUIRE(board.size() == 2);
    CHECK(board[0].player.name == "Renamed");
    REQUIRE(mine.resetScores(players.directory(a) + "/profile") == Profile::Reset::Complete);
    board = players.leaderboard("easy");
    REQUIRE(board.size() == 1);
    CHECK(board[0].player.id == b.id);
}
