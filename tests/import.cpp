#include <doctest/doctest.h>
#include "beatmap/BeatmapParser.hpp"
#include "storage/Import.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>
#include <zlib.h>

namespace
{
namespace fs = std::filesystem;

constexpr char chart[] = R"(osu file format v14

[General]
AudioFilename: audio.mp3
Mode: 0

[Metadata]
Title: Import Fixture
Artist: CircleClick
Creator: Test
Version: Normal

[Difficulty]
CircleSize: 4
OverallDifficulty: 5
ApproachRate: 7
SliderMultiplier: 1.4

[Events]
0,0,"background.jpg",0,0
Video,0,"clip.MP4"

[TimingPoints]
0,500,4,2,0,100,1,0

[HitObjects]
256,192,1000,1,0,0:0:0:0:
)";

struct Fixture
{
    fs::path root = "build/import-test-XXXXXX";
    fs::path inbox;
    fs::path songs;

    Fixture()
    {
        auto location = root.string();
        REQUIRE(mkdtemp(location.data()));
        root = location;
        inbox = root / "circleclick" / "Import";
        songs = root / "circleclick" / "Songs";
    }

    ~Fixture()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }
};

struct Member
{
    std::string name;
    std::string bytes;
    bool descriptor = false;
    std::uint32_t attributes = 0;
    bool badCrc = false;
};

void word(std::string& out, std::uint16_t value)
{
    out += static_cast<char>(value);
    out += static_cast<char>(value >> 8);
}

void dword(std::string& out, std::uint32_t value)
{
    word(out, value);
    word(out, value >> 16);
}

std::string deflated(const std::string& data)
{
    z_stream stream{};
    REQUIRE(deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
    std::string bytes(deflateBound(&stream, data.size()), '\0');
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    stream.avail_in = data.size();
    stream.next_out = reinterpret_cast<Bytef*>(bytes.data());
    stream.avail_out = bytes.size();
    const auto status = deflate(&stream, Z_FINISH);
    bytes.resize(stream.total_out);
    deflateEnd(&stream);
    REQUIRE(status == Z_STREAM_END);
    return bytes;
}

void writeArchive(const fs::path& path, const std::vector<Member>& members)
{
    fs::create_directories(path.parent_path());
    std::string zip, index;
    for (const auto& member : members) {
        const auto offset = zip.size();
        const auto data = member.descriptor ? deflated(member.bytes) : member.bytes;
        const auto crc = crc32(0, reinterpret_cast<const Bytef*>(member.bytes.data()), member.bytes.size()) ^
            (member.badCrc ? 1 : 0);
        const std::uint16_t flags = member.descriptor ? 0x0808 : 0x0800;
        const std::uint16_t method = member.descriptor ? 8 : 0;
        dword(zip, 0x04034b50);
        word(zip, 20);
        word(zip, flags);
        word(zip, method);
        dword(zip, 0);
        dword(zip, member.descriptor ? 0 : crc);
        dword(zip, member.descriptor ? 0 : data.size());
        dword(zip, member.descriptor ? 0 : member.bytes.size());
        word(zip, member.name.size());
        word(zip, 0);
        zip += member.name;
        zip += data;
        if (member.descriptor) {
            dword(zip, 0x08074b50);
            dword(zip, crc);
            dword(zip, data.size());
            dword(zip, member.bytes.size());
        }

        dword(index, 0x02014b50);
        word(index, 0x0314);
        word(index, 20);
        word(index, flags);
        word(index, method);
        dword(index, 0);
        dword(index, crc);
        dword(index, data.size());
        dword(index, member.bytes.size());
        word(index, member.name.size());
        word(index, 0);
        word(index, 0);
        word(index, 0);
        word(index, 0);
        dword(index, member.attributes);
        dword(index, offset);
        index += member.name;
    }

    const auto central = zip.size();
    zip += index;
    dword(zip, 0x06054b50);
    word(zip, 0);
    word(zip, 0);
    word(zip, members.size());
    word(zip, members.size());
    dword(zip, index.size());
    dword(zip, central);
    word(zip, 7);
    zip += "fixture";
    std::ofstream file(path, std::ios::binary);
    file.write(zip.data(), zip.size());
    file.close();
    REQUIRE(file.good());
}

std::vector<Member> song()
{
    return {{"map.osu", chart, true}, {"audio.mp3", "test audio"}, {"background.jpg", "test image"},
            {"clip.MP4", "test video"}, {"clip.MP4.CCV", "converted"}, {"scene.OSB", "test storyboard"},
            {"hits\\normal.wav", "test hit sound"}, {"hits/", ""}};
}

std::string contents(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file.good());
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

bool noStage(const Fixture& fixture)
{
    if (!fs::exists(fixture.songs))
        return true;
    for (const auto& entry : fs::directory_iterator(fixture.songs)) {
        if (entry.path().filename().string().find(".cc-import-") == 0)
            return false;
    }
    return true;
}
}

TEST_CASE("Native import creates and scans Import and publishes a library-loadable song")
{
    Fixture fixture;
    auto scan = Import::scanArchives(fixture.inbox.string());
    REQUIRE(scan.error.empty());
    CHECK(scan.paths.empty());
    REQUIRE(fs::is_directory(fixture.inbox));

    const auto archive = fixture.inbox / "Example.OSZ";
    writeArchive(archive, song());
    std::ofstream(fixture.inbox / "notes.txt") << "ignored";
    fs::create_directory(fixture.inbox / "folder.osz");
    fs::create_symlink(archive.filename(), fixture.inbox / "link.osz");
    scan = Import::scanArchives(fixture.inbox.string());
    CHECK(scan.error.empty());
    REQUIRE(scan.paths == std::vector<std::string>{archive.string()});

    Import::Progress progress;
    Import::Result result;
    std::thread worker([&] {
        result = Import::importArchive(scan.paths.front(), fixture.songs.string(), {}, progress);
    });
    worker.join();

    INFO(result.message);
    REQUIRE(result.status == Import::Status::Imported);
    CHECK(progress.phase.load() == Import::Phase::Finished);
    CHECK(progress.completed.load() == Import::Progress::total);
    CHECK(result.songDirectory == (fixture.songs / "Example").string());
    CHECK(contents(fs::path(result.songDirectory) / "map.osu") == chart);
    CHECK(contents(fs::path(result.songDirectory) / "hits" / "normal.wav") == "test hit sound");
    CHECK(fs::exists(fs::path(result.songDirectory) / "clip.MP4"));
    CHECK(fs::exists(fs::path(result.songDirectory) / "scene.OSB"));
    CHECK(fs::exists(archive));
    CHECK(noStage(fixture));

    const auto library = practice::scanSongs(fixture.songs.c_str());
    REQUIRE(library.size() == 1);
    CHECK(library.front().title == "Import Fixture");
    CHECK(fs::is_regular_file(library.front().audio));
    CHECK(fs::is_regular_file(library.front().background));
}

TEST_CASE("Native import creates nested folders and refuses a redirected one")
{
    Fixture fixture;
    const auto nested = fixture.inbox.parent_path() / "new/deeper/Import";
    CHECK(Import::scanArchives(nested.string() + "/").error.empty());
    CHECK(fs::is_directory(nested));
    CHECK_FALSE(Import::scanArchives("").error.empty());

    const auto link = nested.parent_path() / "Linked";
    fs::create_directory_symlink(fs::absolute(nested), link);
    REQUIRE(fs::is_directory(link));
    CHECK_FALSE(Import::scanArchives(link.string()).error.empty());
    CHECK_FALSE(Import::scanArchives(link.string() + "/").error.empty());

    const auto file = nested.parent_path() / "file";
    std::ofstream(file) << "kept";
    CHECK_FALSE(Import::scanArchives(file.string()).error.empty());
    CHECK_FALSE(Import::scanArchives((file / "Import").string()).error.empty());
    CHECK(contents(file) == "kept");
}

TEST_CASE("Native import applies video and storyboard options independently")
{
    Fixture fixture;
    Import::Options options;
    SUBCASE("Skip video only") { options.skipVideo = true; }
    SUBCASE("Skip storyboard only") { options.skipStoryboard = true; }
    SUBCASE("Skip both") { options = {true, true}; }
    const auto archive = fixture.inbox / "Select.osz";
    writeArchive(archive, song());
    Import::Progress progress;

    const auto result = Import::importArchive(archive.string(), fixture.songs.string(), options, progress);
    INFO(result.message);
    REQUIRE(result.status == Import::Status::Imported);
    const fs::path folder = result.songDirectory;
    CHECK(fs::exists(folder / "clip.MP4") == !options.skipVideo);
    CHECK(fs::exists(folder / "clip.MP4.CCV") == !options.skipVideo);
    CHECK(fs::exists(folder / "scene.OSB") == !options.skipStoryboard);
    CHECK(contents(folder / "map.osu") == chart);
    CHECK(fs::is_regular_file(folder / "background.jpg"));
}

TEST_CASE("Native import skips an existing destination and preserves its files")
{
    Fixture fixture;
    const auto archive = fixture.inbox / "Example.osz";
    writeArchive(archive, song());
    const auto existing = fixture.songs / "EXAMPLE";
    fs::create_directories(existing);
    std::ofstream(existing / "map.osu") << "original";

    Import::Progress progress;
    const auto result = Import::importArchive(archive.string(), fixture.songs.string(), {}, progress);
    CHECK(result.status == Import::Status::Duplicate);
    CHECK(fs::equivalent(result.songDirectory, existing));
    CHECK(contents(existing / "map.osu") == "original");
    CHECK_FALSE(fs::exists(existing / "audio.mp3"));
    CHECK(noStage(fixture));
    CHECK(progress.phase.load() == Import::Phase::Finished);
}

TEST_CASE("Native import publishes once when two workers import the same destination")
{
    Fixture fixture;
    const auto archive = fixture.inbox / "Concurrent.osz";
    const auto secondArchive = fixture.root / "second" / "CONCURRENT.osz";
    writeArchive(archive, song());
    writeArchive(secondArchive, song());
    Import::Progress firstProgress, secondProgress;
    Import::Result first, second;
    std::thread worker([&] {
        first = Import::importArchive(archive.string(), fixture.songs.string(), {}, firstProgress);
    });
    second = Import::importArchive(secondArchive.string(), fixture.songs.string(), {}, secondProgress);
    worker.join();

    INFO(first.message);
    INFO(second.message);
    CHECK(((first.status == Import::Status::Imported && second.status == Import::Status::Duplicate) ||
           (second.status == Import::Status::Imported && first.status == Import::Status::Duplicate)));
    REQUIRE(fs::equivalent(first.songDirectory, second.songDirectory));
    CHECK(contents(fs::path(first.songDirectory) / "map.osu") == chart);
    CHECK(noStage(fixture));
}

TEST_CASE("Native import rejects unsafe paths and archive link entries")
{
    Fixture fixture;
    const auto archive = fixture.inbox / "Unsafe.osz";
    const std::vector<Member> unsafe{
        {"../escaped", "payload"}, {"/absolute", "payload"}, {"C:\\drive", "payload"},
        {"sub/../escaped", "payload"}, {"sub//file", "payload"}, {"sub/.. /escaped", "payload"},
        {"sub/NUL.txt", "payload"}, {std::string("bad\0name", 8), "payload"},
        {"link", "../../target", false, 0120777u << 16}, {"HITS/NORMAL.wav", "collision"},
        {"hits", "file instead of directory"}, {"map.osu", chart}
    };
    for (const auto& member : unsafe) {
        CAPTURE(member.name);
        auto members = song();
        members.push_back(member);
        writeArchive(archive, members);
        Import::Progress progress;
        const auto result = Import::importArchive(archive.string(), fixture.songs.string(), {}, progress);
        CHECK(result.status == Import::Status::Failed);
        CHECK(fs::is_empty(fixture.songs));
        CHECK_FALSE(fs::exists(fixture.root / "circleclick" / "escaped"));
    }
}

TEST_CASE("Native import discards staged output on CRC or chart validation failure")
{
    Fixture fixture;
    const auto archive = fixture.inbox / "Broken.osz";
    auto members = song();
    SUBCASE("Archive payload is corrupt") { members[1].badCrc = true; }
    SUBCASE("Audio is missing") { members.erase(members.begin() + 1); }
    SUBCASE("Audio is empty") { members[1].bytes.clear(); }
    SUBCASE("Audio points above the song folder") {
        members[0].bytes.replace(members[0].bytes.find("audio.mp3"), 9, ".. /audio.mp3");
        fs::create_directories(fixture.songs);
        std::ofstream(fixture.songs / "audio.mp3") << "external audio";
    }
    SUBCASE("The only chart is for another mode") {
        members[0].bytes.replace(members[0].bytes.find("Mode: 0"), 7, "Mode: 3");
    }
    writeArchive(archive, members);
    Import::Progress progress;
    const auto result = Import::importArchive(archive.string(), fixture.songs.string(), {}, progress);
    CHECK(result.status == Import::Status::Failed);
    CHECK(progress.completed.load() < Import::Progress::total);
    CHECK(progress.phase.load() == Import::Phase::Finished);
    CHECK_FALSE(fs::exists(fixture.songs / "Broken"));
    CHECK(noStage(fixture));
    CHECK(fs::exists(archive));
}

TEST_CASE("Native import honours cancellation requested before its worker starts")
{
    Fixture fixture;
    const auto archive = fixture.inbox / "Cancelled.osz";
    writeArchive(archive, song());
    Import::Progress progress;
    progress.cancelRequested = true;
    const auto result = Import::importArchive(archive.string(), fixture.songs.string(), {}, progress);
    CHECK(result.status == Import::Status::Cancelled);
    CHECK(progress.phase.load() == Import::Phase::Finished);
    CHECK(progress.completed.load() == 0);
    CHECK_FALSE(fs::exists(fixture.songs));
    CHECK(fs::exists(archive));
}

TEST_CASE("Native import installs only the files a skin uses and leaves the archive")
{
    Fixture fixture;
    const auto skins = fixture.inbox.parent_path() / "Skins";
    const auto archive = fixture.inbox / "Night Rail.OSK";
    writeArchive(archive, {{"Night Rail/skin.ini", "[General]\nName: Night Rail\n", true}, {"Night Rail/hitcircle@2x.png", "image"},
                           {"Night Rail/fonts/hit-0.png", "image"}, {"Night Rail/menu/menu-background.jpg", "image"},
                           {"Night Rail/normal-hitnormal.wav", "sound"}, {"__MACOSX/Night Rail/._hitcircle.png", "junk"}});
    CHECK(Import::scanArchives(fixture.inbox.string()).paths == std::vector<std::string>{archive.string()});
    Import::Progress progress;
    auto result = Import::importArchive(archive.string(), skins.string(), {}, progress);
    INFO(result.message);
    REQUIRE(result.status == Import::Status::Imported);
    const auto folder = skins / "Night Rail" / "Night Rail";
    CHECK(fs::exists(folder / "skin.ini"));
    CHECK(fs::exists(folder / "hitcircle@2x.png"));
    CHECK(fs::exists(folder / "fonts/hit-0.png"));
    CHECK_FALSE(fs::exists(folder / "menu"));
    CHECK_FALSE(fs::exists(folder / "normal-hitnormal.wav"));
    CHECK_FALSE(fs::exists(skins / "Night Rail/__MACOSX"));
    CHECK(fs::exists(archive));

    Import::Progress again;
    result = Import::importArchive(archive.string(), skins.string(), {}, again);
    CHECK(result.status == Import::Status::Duplicate);
    CHECK(result.message == "This skin is already installed.");
}

TEST_CASE("Native import rejects a skin with nothing to draw or an unsafe path")
{
    Fixture fixture;
    const auto skins = fixture.inbox.parent_path() / "Skins";
    const auto archive = fixture.inbox / "Bad.osk";
    SUBCASE("Only sounds") { writeArchive(archive, {{"normal-hitnormal.wav", "sound"}}); }
    SUBCASE("Settings that change nothing") { writeArchive(archive, {{"skin.ini", "[General]\nName: Empty\n"}}); }
    SUBCASE("Path above the skin") { writeArchive(archive, {{"../hitcircle.png", "image"}}); }
    SUBCASE("Damaged image") { writeArchive(archive, {{"hitcircle.png", "image", false, 0, true}}); }
    Import::Progress progress;
    const auto result = Import::importArchive(archive.string(), skins.string(), {}, progress);
    CHECK(result.status == Import::Status::Failed);
    CHECK((!fs::exists(skins) || fs::is_empty(skins)));
}
