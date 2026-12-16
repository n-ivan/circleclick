#include <doctest/doctest.h>
#include "wireless/Library.hpp"

#include <cstdint>
#include <cstdlib>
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
        return wireless::handle(root.string(), method, target, body, stop);
    }

    wireless::Response install(const std::string& name)
    {
        return request("POST", "/api/install?name=" + name, (root / ".wireless/upload.osz").string());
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

std::string storedSong()
{
    std::string zip, directory;
    const auto member = [&](std::string_view name, std::string_view bytes) {
        const auto offset = zip.size();
        const auto crc = crc32(0, reinterpret_cast<const Bytef*>(bytes.data()), bytes.size());
        std::string header;
        littleEndian(header, 20, 2);
        littleEndian(header, 0x0800, 2);
        littleEndian(header, 0, 2);
        littleEndian(header, 0, 4);
        littleEndian(header, crc, 4);
        littleEndian(header, bytes.size(), 4);
        littleEndian(header, bytes.size(), 4);
        littleEndian(header, name.size(), 2);
        littleEndian(header, 0, 2);

        littleEndian(zip, 0x04034b50, 4);
        zip += header;
        zip.append(name);
        zip.append(bytes);

        littleEndian(directory, 0x02014b50, 4);
        littleEndian(directory, 0x0314, 2);
        directory += header;
        directory.append(10, '\0');
        littleEndian(directory, offset, 4);
        directory.append(name);
    };
    member("Easy.osu", chart);
    member("song.ogg", "audio");

    const auto centralOffset = zip.size();
    zip += directory;
    littleEndian(zip, 0x06054b50, 4);
    littleEndian(zip, 0, 4);
    littleEndian(zip, 2, 2);
    littleEndian(zip, 2, 2);
    littleEndian(zip, directory.size(), 4);
    littleEndian(zip, centralOffset, 4);
    littleEndian(zip, 0, 2);
    return zip;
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
                                  ",\"cache\":5,\"settings\":8,\"scores\":6,\"archives\":7,\"free\":"));

    const auto artwork = fixture.request("GET", "/api/art?song=Space%20%2B%20%26%25%20%C3%A9");
    REQUIRE(artwork.status == 200);
    CHECK(artwork.type == "image/png");
    CHECK(artwork.file == (fixture.root / folder / "art/Cover.PNG").string());
    CHECK(artwork.body.empty());
    checkError(fixture.request("GET", "/api/art?song=Broken"), 404);
    checkError(fixture.request("GET", "/api/art?song=%GG"), 400);
    checkError(fixture.request("GET", "/api/art?song=Broken&song=Missing"), 400);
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

TEST_CASE("Wireless library rejects traversal, forged uploads and symlink targets")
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
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / ".wireless");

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
    checkError(fixture.request("POST", "/api/install?name=link.osz",
                               (fixture.base / "outside/link.osz").string()), 400);
    fixture.write("../outside/upload.osz", "private");
    checkError(fixture.install("New.osz"), 400);
    CHECK(fs::exists(fixture.base / "outside/upload.osz"));

    CHECK(fixture.request("POST", "/api/delete", "kind=song&song=Inside").status == 200);
    CHECK_FALSE(fs::exists(fixture.root / "Songs/Inside"));
    CHECK(fs::exists(fixture.base / "outside/Cover.PNG"));
    CHECK(fs::exists(fixture.base / "outside/song.ogg"));
    CHECK(fs::exists(fixture.base / "outside/Outside.osu"));
    CHECK(fs::exists(fixture.base / "outside/link.osz"));
    CHECK(fs::exists(fixture.base / "outside/backgrounds/12345678.bin"));
}

TEST_CASE("Wireless library installs prepared ZIPs and cleans up invalid, duplicate and stopped uploads")
{
    Fixture fixture;
    const auto upload = fs::path(".wireless/upload.osz");
    const auto zip = storedSong();
    fixture.write(upload, zip);
    fixture.write(".wireless/Name + test.OSZ", "unrelated");
    fixture.write(".wireless/.install-0/keep", "unrelated");
    CHECK(fixture.install("Name%20%2B%20test.OSZ").body == "{\"ok\":true}");
    CHECK(fs::exists(fixture.root / "Songs/Name + test/Easy.osu"));
    CHECK(fs::exists(fixture.root / "Songs/Name + test/song.ogg"));
    CHECK(fs::exists(fixture.root / ".wireless/Name + test.OSZ"));
    CHECK(fs::exists(fixture.root / ".wireless/.install-0/keep"));

    fixture.write(upload, zip);
    checkError(fixture.install("name%20%2B%20test.osz"), 409);
    fixture.write(upload, "not a ZIP");
    checkError(fixture.install("Broken.osz"), 422);
    CHECK_FALSE(fs::exists(fixture.root / "Songs/Broken"));
    fixture.write(upload, zip);
    checkError(fixture.install("..%2FUnsafe.osz"), 400);
    fixture.write(upload, zip);
    CHECK(fixture.install("upload.osz").status == 200);
    CHECK(fs::exists(fixture.root / "Songs/upload/Easy.osu"));

    fixture.write(upload, zip);
    fixture.stop = true;
    checkError(fixture.install("Stopped.osz"), 503);
    CHECK_FALSE(fs::exists(fixture.root / "Songs/Stopped"));
    CHECK_FALSE(fs::exists(fixture.root / upload));
    CHECK_FALSE(fs::exists(fixture.root / ".wireless/.install-1"));

    fixture.stop = false;
    checkError(fixture.request("GET", "/api/install?name=Stopped.osz"), 405);
    checkError(fixture.request("GET", "/api/unknown"), 404);
    checkError(fixture.request("POST", "/api/delete", "kind=cache&kind=song"), 400);
}

TEST_CASE("Wireless library preserves files behind cache and staging symlinks")
{
    Fixture fixture;
    fixture.write("../outside/12345678.bin", "private");
    fixture.write("../outside/upload.osz", "private");
    REQUIRE(fs::create_directory(fixture.root / "cache"));
    REQUIRE(fs::create_directory(fixture.root / ".wireless"));
    fs::create_directory_symlink(fixture.base / "outside", fixture.root / "cache/backgrounds");
    fs::create_symlink(fixture.base / "outside/upload.osz", fixture.root / ".wireless/upload.osz");

    checkError(fixture.request("POST", "/api/delete", "kind=cache"), 500);
    checkError(fixture.install("New.osz"), 400);
    CHECK(fs::is_symlink(fixture.root / ".wireless/upload.osz"));
    CHECK(fs::exists(fixture.base / "outside/upload.osz"));
    CHECK(fs::exists(fixture.base / "outside/12345678.bin"));
}
