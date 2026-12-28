#include <doctest/doctest.h>
#include "beatmap/BeatmapParser.hpp"
#include "storage/ChartIndex.hpp"
#include "wireless/Library.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <utility>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <zlib.h>

namespace {
namespace fs = std::filesystem;

struct Fixture {
    fs::path base;
    fs::path root;
    std::atomic<bool> stop{false};
    practice::ChartIndex charts;

    Fixture()
    {
        std::string location = "build/wireless-library-XXXXXX";
        REQUIRE(mkdtemp(location.data()));
        base = location;
        root = base / "library";
        REQUIRE(fs::create_directory(root));
    }

    ~Fixture()
    {
        std::error_code error;
        fs::remove_all(base, error);
    }

    void write(const fs::path& file, std::string_view bytes)
    {
        const auto path = root / file;
        fs::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary);
        output.write(bytes.data(), bytes.size());
        output.close();
        REQUIRE(output.good());
    }

    wireless::Response request(const std::string& method, const std::string& target,
                               const std::string& body = {})
    {
        return wireless::handle(root.string(), method, target, body, charts, stop);
    }

    wireless::Response install(const std::string& name, std::string_view bytes,
                               std::size_t declaredLength = 0)
    {
        return wireless::installStream(root.string(), "/api/install?name=" + name,
            declaredLength ? declaredLength : bytes.size(), [&](void* dest, std::size_t size) {
                if (size > bytes.size())
                    return false;
                std::memcpy(dest, bytes.data(), size);
                bytes.remove_prefix(size);
                return true;
            }, stop);
    }
};

const std::string chart = "osu file format v14\n[General]\nAudioFilename: song.ogg\n"
                          "[Metadata]\nTitle: A \"song\"\nArtist: C\\C\nVersion: Easy\n"
                          "[Events]\n0,0,\"art\\Cover.PNG\",0,0\n"
                          "[HitObjects]\n256,192,1000,1,0,0:0:0:0:\n";

bool contains(const std::string& body, const std::string& fragment)
{
    return body.find(fragment) != body.npos;
}

void checkError(const wireless::Response& response, int status)
{
    CHECK(response.status == status);
    CHECK(response.type == "application/json");
    CHECK(response.file.empty());
    CHECK(response.body.rfind("{\"error\":\"", 0) == 0);
}

void littleEndian(std::string& out, std::uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; ++i) {
        out += static_cast<char>(value & 0xff);
        value >>= 8;
    }
}

std::uint32_t checksum(std::string_view bytes)
{
    return crc32(0, reinterpret_cast<const Bytef*>(bytes.data()), bytes.size());
}

std::string stream(std::initializer_list<std::pair<std::string_view, std::string_view>> files)
{
    std::string header = "CCS1", payload;
    littleEndian(header, files.size(), 4);
    for (auto [name, data] : files) {
        littleEndian(header, name.size(), 2);
        littleEndian(header, data.size(), 4);
        littleEndian(header, checksum(data), 4);
        header += name;
        payload += data;
    }
    littleEndian(header, checksum(header), 4);
    return header + payload;
}

}

TEST_CASE("Wireless library reports literal IDs, escaped metadata, broken charts and lazy artwork")
{
    Fixture fixture;
    const std::string id = "Space + &% é";
    const auto folder = fs::path("Songs") / id;
    fixture.write(folder / "easy #.osu", chart);
    fixture.write(folder / "song.ogg", "audio");
    fixture.write(folder / "art/Cover.PNG", "image");
    fixture.write("Songs/Broken/bad.osu", "corrupt");
    fixture.write("Songs/Missing/missing.OSU", chart);
    fixture.write("Import/Keep & Try.OSZ", "zip");
    fixture.write("Import/readme.txt", "note");
    fixture.write("cache/backgrounds/12345678.bin", "cache");
    fixture.write("controls.cfg", "settings");
    fixture.write("profile.a", "scores");

    const auto response = fixture.request("GET", "/api/library");
    REQUIRE(response.status == 200);
    CHECK(response.type == "application/json");
    CHECK(response.file.empty());
    CHECK(contains(response.body, "\"id\":\"Space + &% é\",\"title\":\"A \\\"song\\\"\",\"artist\":\"C\\\\C\""));
    CHECK(contains(response.body, "\"bytes\":" + std::to_string(chart.size() + 10) + ",\"art\":true"));
    CHECK(contains(response.body, "\"id\":\"easy #.osu\",\"name\":\"Easy\",\"bytes\":" +
                                  std::to_string(chart.size()) + ",\"issue\":\"\""));
    CHECK(contains(response.body, "\"id\":\"Broken\",\"title\":\"Broken\""));
    CHECK(contains(response.body, "\"id\":\"bad.osu\",\"name\":\"bad.osu\",\"bytes\":7,"
                                  "\"issue\":\"Invalid or unsupported chart\""));
    CHECK(contains(response.body, "\"issue\":\"Audio missing or empty\""));
    CHECK(contains(response.body, "\"archives\":[{\"id\":\"Keep & Try.OSZ\",\"bytes\":3}]"));
    CHECK(contains(response.body, "\"usage\":{\"songs\":" + std::to_string(chart.size() * 2 + 17) +
                                  ",\"skins\":0,\"cache\":5,\"settings\":8,\"scores\":6,\"archives\":7,\"free\":"));

    const auto artwork = fixture.request("GET", "/api/art?song=Space%20%2B%20%26%25%20%C3%A9");
    REQUIRE(artwork.status == 200);
    CHECK(artwork.type == "image/png");
    CHECK(artwork.file == (fixture.root / folder / "art/Cover.PNG").string());
    CHECK(artwork.body.empty());
    checkError(fixture.request("GET", "/api/art?song=Broken"), 404);
    checkError(fixture.request("GET", "/api/art?song=%GG"), 400);
    checkError(fixture.request("GET", "/api/art?song=Broken&song=Missing"), 400);
}

TEST_CASE("Wireless library names songs from a playable chart and keeps details from broken ones")
{
    Fixture fixture;
    const auto variant = [](const std::string& title, const std::string& object) {
        return "osu file format v14\n[General]\nAudioFilename: song.ogg\n[Metadata]\nTitle:" + title +
               "\nArtist:" + title + " artist\nVersion:" + title + "\n[Events]\n0,0,\"" + title +
               ".png\",0,0\n[HitObjects]\n" + object + "\n";
    };
    const std::string broken = "256,192,-1,1,0";
    const std::string playable = "256,192,1000,1,0\n256,192,2000,1,0";
    fixture.write("Songs/Mixed/broken.osu", variant("Broken", broken));
    fixture.write("Songs/Mixed/good.osu", variant("Good", playable));
    fixture.write("Songs/Mixed/song.ogg", "audio");
    fixture.write("Songs/Mixed/Broken.png", "image");
    fixture.write("Songs/Unplayable/broken.osu", variant("Lonely", broken));

    const auto response = fixture.request("GET", "/api/library");
    REQUIRE(response.status == 200);
    CHECK(contains(response.body, "\"id\":\"Mixed\",\"title\":\"Good\",\"artist\":\"Good artist\""));
    CHECK(contains(response.body, "\"art\":true,\"charts\":[{\"id\":\"good.osu\",\"name\":\"Good\""));
    CHECK(contains(response.body, "\"id\":\"broken.osu\",\"name\":\"Broken\""));
    CHECK(contains(response.body, "\"id\":\"Unplayable\",\"title\":\"Lonely\",\"artist\":\"Lonely artist\""));
}

TEST_CASE("Wireless library lists charts it already knows without reading them again")
{
    Fixture fixture;
    fixture.write("Songs/Known/song.ogg", "audio");
    fixture.write("Songs/Known/art/Cover.PNG", "image");
    fixture.write("Songs/Known/easy.osu", chart);
    fixture.write("Songs/Broken/bad.osu", "corrupt");
    fixture.write("Songs/loose.txt", "extra");
    fixture.write("Songs/.hidden/file", "extra");
    // Other programs can change the free space between requests.
    const auto listing = [&] {
        const auto body = fixture.request("GET", "/api/library").body;
        return body.substr(0, body.find("\"free\":"));
    };
    const auto cold = listing();
    const auto songs = (fixture.root / "Songs").string();

    SUBCASE("After the first request") {}
    SUBCASE("From the songs the game has loaded")
    {
        fixture.charts = practice::ChartIndex(practice::scanSongs(songs.c_str()), songs);
    }
    const auto path = fixture.root / "Songs/Known/easy.osu";
    fs::permissions(path, fs::perms::none);
    CHECK(listing() == cold);
    CHECK(fixture.request("GET", "/api/art?song=Known").status == 200);
    fs::permissions(path, fs::perms::owner_all);

    fs::remove(fixture.root / "Songs/Known/song.ogg");
    CHECK(contains(fixture.request("GET", "/api/library").body, "Audio missing or empty"));
}

TEST_CASE("Wireless library notices charts that change")
{
    Fixture fixture;
    const auto named = [](std::string title) {
        auto text = chart;
        return text.replace(text.find("A \"song\""), 8, title);
    };
    fixture.write("Songs/One/song.ogg", "audio");
    fixture.write("Songs/One/easy.osu", chart);
    REQUIRE(contains(fixture.request("GET", "/api/library").body, "\"title\":\"A "));

    SUBCASE("Edited to another size") { fixture.write("Songs/One/easy.osu", named("Longer title")); }
    SUBCASE("Deleted and replaced by one of the same size")
    {
        REQUIRE(fixture.request("POST", "/api/delete", "kind=song&song=One").status == 200);
        const auto text = named("Longer t");
        REQUIRE(fixture.install("One.osz", stream({{"song.ogg", "audio"}, {"easy.osu", text}})).status == 200);
    }
    CHECK(contains(fixture.request("GET", "/api/library").body, "\"title\":\"Longer t"));
}

TEST_CASE("Wireless library deletes selected entries and clears only generated artwork cache files")
{
    Fixture fixture;
    fixture.write("Songs/Song + chart/easy & #.osu", "broken");
    fixture.write("Songs/Song + chart/hard.osu", chart);
    fixture.write("Songs/Song + chart/song.ogg", "audio");
    fixture.write("Import/Archive + name.osz", "broken");
    fixture.write("Import/readme.txt", "note");
    fixture.write("Import/.broken.osz", "broken");
    fixture.write("controls.cfg", "settings");
    fixture.write("cache/backgrounds/0123abcd.bin", "generated");
    fixture.write("cache/backgrounds/deadbeef.bin.tmp", "pending");
    fixture.write("cache/backgrounds/DEADBEEF.bin", "uppercase on case-sensitive hosts");
    fixture.write("cache/backgrounds/f00dcafe.bin/nested", "keep");
    fixture.write("cache/backgrounds/DEADBEEF.bin.bak", "keep");
    fixture.write("cache/backgrounds/notes.bin", "keep");
    fixture.write("cache/12345678.bin", "keep");
    fs::create_symlink("../../controls.cfg", fixture.root / "cache/backgrounds/12345678.bin");

    const auto remove = [&](const std::string& form) { return fixture.request("POST", "/api/delete", form); };
    CHECK(remove("kind=chart&song=Song+%2B+chart&chart=easy+%26+%23.osu").body == "{\"ok\":true}");
    CHECK_FALSE(fs::exists(fixture.root / "Songs/Song + chart/easy & #.osu"));
    CHECK(fs::exists(fixture.root / "Songs/Song + chart/hard.osu"));
    CHECK(fs::exists(fixture.root / "Songs/Song + chart/song.ogg"));
    checkError(remove("kind=chart&song=Song+%2B+chart&chart=easy+%26+%23.osu"), 404);
    CHECK(remove("kind=song&song=Song+%2B+chart").status == 200);
    CHECK_FALSE(fs::exists(fixture.root / "Songs/Song + chart"));
    CHECK(remove("kind=archive&archive=Archive+%2B+name.osz").status == 200);
    CHECK_FALSE(fs::exists(fixture.root / "Import/Archive + name.osz"));
    CHECK(fs::exists(fixture.root / "Import/readme.txt"));
    CHECK(remove("kind=archive&archive=.broken.osz").status == 200);

    CHECK(remove("kind=cache").status == 200);
    CHECK(remove("kind=cache").status == 200);
    CHECK_FALSE(fs::exists(fixture.root / "cache/backgrounds/0123abcd.bin"));
    CHECK_FALSE(fs::exists(fixture.root / "cache/backgrounds/deadbeef.bin.tmp"));
    CHECK(fs::exists(fixture.root / "cache/backgrounds/DEADBEEF.bin"));
    CHECK(fs::exists(fixture.root / "cache/backgrounds/f00dcafe.bin/nested"));
    CHECK(fs::exists(fixture.root / "cache/backgrounds/DEADBEEF.bin.bak"));
    CHECK(fs::exists(fixture.root / "cache/backgrounds/notes.bin"));
    CHECK(fs::exists(fixture.root / "cache/12345678.bin"));
    CHECK(fs::is_symlink(fixture.root / "cache/backgrounds/12345678.bin"));
    CHECK(fs::exists(fixture.root / "controls.cfg"));
}

TEST_CASE("Wireless library rejects traversal and symlink targets")
{
    Fixture fixture;
    fixture.write("../outside/Outside.osu", chart);
    fixture.write("../outside/song.ogg", "audio");
    fixture.write("../outside/Cover.PNG", "private");
    fixture.write("../outside/link.osz", "archive");
    fixture.write("../outside/backgrounds/12345678.bin", "private");
    fixture.write("Songs/Inside/map.osu", chart);
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / "Songs/Linked");
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / "Songs/Inside/art");
    fs::create_symlink(fixture.base / "outside/song.ogg", fixture.root / "Songs/Inside/song.ogg");
    fs::create_symlink(fixture.base / "outside/Outside.osu", fixture.root / "Songs/Inside/link.osu");
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / "Import");
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / "cache");

    const auto listing = fixture.request("GET", "/api/library");
    REQUIRE(listing.status == 200);
    CHECK_FALSE(contains(listing.body, "\"id\":\"Linked\""));
    CHECK_FALSE(contains(listing.body, "\"id\":\"link.osu\""));
    CHECK(contains(listing.body, "\"art\":false"));
    CHECK(contains(listing.body, "\"issue\":\"Audio missing or empty\""));
    CHECK(contains(listing.body, "\"archives\":[]"));

    checkError(fixture.request("GET", "/api/art?song=Inside"), 404);
    checkError(fixture.request("GET", "/api/art?song=Linked"), 404);
    checkError(fixture.request("GET", "/api/art?song=..%2Foutside"), 400);
    checkError(fixture.request("POST", "/api/delete", "kind=song&song=Inside%00"), 400);
    checkError(fixture.request("POST", "/api/delete", "kind=song&song=..%5Coutside"), 400);
    checkError(fixture.request("POST", "/api/delete", "kind=song&song=Linked"), 404);
    checkError(fixture.request("POST", "/api/delete", "kind=chart&song=Inside&chart=link.osu"), 404);
    checkError(fixture.request("POST", "/api/delete", "kind=archive&archive=link.osz"), 404);
    checkError(fixture.request("POST", "/api/delete", "kind=cache"), 500);
    CHECK(fixture.request("POST", "/api/delete", "kind=song&song=Inside").status == 200);
    CHECK_FALSE(fs::exists(fixture.root / "Songs/Inside"));
    CHECK(fs::exists(fixture.base / "outside/Cover.PNG"));
    CHECK(fs::exists(fixture.base / "outside/song.ogg"));
    CHECK(fs::exists(fixture.base / "outside/Outside.osu"));
    CHECK(fs::exists(fixture.base / "outside/link.osz"));
    CHECK(fs::exists(fixture.base / "outside/backgrounds/12345678.bin"));
}

TEST_CASE("Wireless streams a playable folder once and refuses to overwrite it")
{
    Fixture fixture;
    const auto songs = fixture.root / "Songs";
    const std::string sound(130000, '\x83');
    const auto bytes = stream({{"Easy.osu", chart}, {"song.ogg", sound},
                               {"art/Cover.PNG", "cover"}, {"empty", ""}});
    REQUIRE(fixture.install("Name%20%2B%20test.OSZ", bytes).status == 200);
    const auto folder = songs / "Name + test";
    CHECK(fs::file_size(folder / "empty") == 0);
    CHECK(fs::file_size(folder / "art/Cover.PNG") == 5);
    CHECK(contains(fixture.request("GET", "/api/library").body, "\"name\":\"Easy\""));
    const auto replacement = stream({{"Easy.osu", chart}, {"song.ogg", "different"}});
    checkError(fixture.install("name%20%2B%20test.osz", replacement), 409);
    std::ifstream audio(folder / "song.ogg", std::ios::binary);
    const std::string installed{std::istreambuf_iterator<char>(audio), {}};
    CHECK(installed == sound);
    CHECK_FALSE(fs::exists(fixture.root / ".wireless"));
}

TEST_CASE("Wireless rejects damaged manifests, corrupt data and incomplete songs without leaving files")
{
    Fixture fixture;
    const auto songs = fixture.root / "Songs";
    fs::create_directory(songs);
    const auto valid = stream({{"Easy.osu", chart}, {"song.ogg", std::string(90000, 'a')}});
    auto broken = valid;
    broken[broken.find("Easy.osu")] = 'X';
    checkError(fixture.install("Changed.osz", broken), 422);
    broken = valid;
    broken.back() ^= 1;
    checkError(fixture.install("Corrupt.osz", broken), 422);
    checkError(fixture.install("Truncated.osz", std::string_view(valid).substr(0, valid.size() - 1), valid.size()), 422);
    checkError(fixture.install("Trailing.osz", valid + "x"), 422);
    checkError(fixture.install("Missing.osz", stream({{"Easy.osu", chart}})), 422);
    checkError(fixture.install("..%2FUnsafe.osz", valid), 400);
    checkError(fixture.install("Escape.osz", stream({{"Easy.osu", chart}, {"song.ogg", "a"},
                                                    {"../escape.txt", "x"}})), 422);
    checkError(fixture.install("Alias.osz", stream({{"Easy.osu", chart}, {"song.ogg", "a"},
                                                   {"Song.ogg", "b"}})), 422);
    CHECK(fs::is_empty(songs));
    CHECK_FALSE(fs::exists(fixture.root / "escape.txt"));
    REQUIRE(fixture.install("Truncated.osz", valid).status == 200);
}

TEST_CASE("Wireless installs skins beside songs and never overwrites one")
{
    Fixture fixture;
    fixture.write("Import/Old.osk", "zip");
    const auto skin = stream({{"hitcircle.png", "circle"}, {"fonts/ice-0.png", "zero"}});
    REQUIRE(fixture.install("Night%20Rail.OSK", skin).status == 200);
    CHECK(fs::file_size(fixture.root / "Skins/Night Rail/fonts/ice-0.png") == 4);
    CHECK_FALSE(fs::exists(fixture.root / "Songs"));
    checkError(fixture.install("night%20rail.osk", stream({{"cursor.png", "other"}})), 409);
    CHECK_FALSE(fs::exists(fixture.root / "Skins/Night Rail/cursor.png"));

    // A song may share a skin's name.
    REQUIRE(fixture.install("Night%20Rail.osz", stream({{"Easy.osu", chart}, {"song.ogg", "a"}})).status == 200);
    const auto listed = fixture.request("GET", "/api/library").body;
    CHECK(contains(listed, R"("skins":["Night Rail"])"));
    CHECK(contains(listed, R"("skins":10,)"));
    CHECK(contains(listed, R"("id":"Old.osk")"));
    CHECK(fixture.request("POST", "/api/delete", "kind=archive&archive=Old.osk").status == 200);
}

TEST_CASE("Wireless rejects skins it can't show without leaving files")
{
    Fixture fixture;
    checkError(fixture.install("Sounds.osk", stream({{"normal-hitnormal.wav", "a"}})), 422);
    checkError(fixture.install("Song.osk", stream({{"Easy.osu", chart}, {"song.ogg", "a"}})), 422);
    checkError(fixture.install("Escape.osk", stream({{"cursor.png", "a"}, {"../cursor.png", "b"}})), 422);
    CHECK(fs::is_empty(fixture.root / "Skins"));
    fs::remove(fixture.root / "Skins");
    fs::create_directory(fixture.base / "outside");
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / "Skins");
    checkError(fixture.install("New.osk", stream({{"cursor.png", "a"}})), 500);
    CHECK(fs::is_empty(fixture.base / "outside"));
}

TEST_CASE("Stopping a wireless transfer during a file removes the unfinished song")
{
    Fixture fixture;
    const auto bytes = stream({{"Easy.osu", chart}, {"song.ogg", std::string(150000, 'a')}});
    std::size_t sent = 0;
    const auto response = wireless::installStream(fixture.root.string(), "/api/install?name=Stop.osz",
        bytes.size(), [&](void* dest, std::size_t size) {
            if (size > bytes.size() - sent)
                return false;
            std::memcpy(dest, bytes.data() + sent, size);
            sent += size;
            if (sent > 70000)
                fixture.stop = true;
            return true;
        }, fixture.stop);
    checkError(response, 503);
    CHECK(sent < bytes.size());
    CHECK(fs::is_empty(fixture.root / "Songs"));
}

TEST_CASE("Wireless storage rejects symlinks and unsupported requests")
{
    Fixture fixture;
    fixture.write("../outside/12345678.bin", "private");
    REQUIRE(fs::create_directory(fixture.root / "cache"));
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / "cache/backgrounds");
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / "Songs");
    checkError(fixture.request("POST", "/api/delete", "kind=cache"), 500);
    CHECK(fs::exists(fixture.base / "outside/12345678.bin"));
    checkError(fixture.install("New.osz", stream({{"Easy.osu", chart}, {"song.ogg", "a"}})), 500);
    CHECK_FALSE(fs::exists(fixture.base / "outside/New"));
    checkError(fixture.request("GET", "/api/install?name=Stopped.osz"), 405);
    checkError(fixture.request("GET", "/api/unknown"), 404);
    checkError(fixture.request("POST", "/api/delete", "kind=cache&kind=cache"), 400);
}
