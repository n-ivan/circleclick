#include <doctest/doctest.h>
#include "storage/Files.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
using files::Kind;

namespace {

struct Fixture {
    fs::path root;

    Fixture()
    {
        static int fixture = 0;
        root = "build/files-test." + std::to_string(getpid()) + "." + std::to_string(++fixture);
        REQUIRE(fs::create_directory(root));
    }

    ~Fixture()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    std::string path(const std::string& name) const { return (root / name).string(); }

    void write(const std::string& name, const std::string& text) const { std::ofstream(path(name)) << text; }

    std::string read(const std::string& name) const
    {
        std::ifstream file(path(name));
        return {std::istreambuf_iterator<char>(file), {}};
    }
};

}

TEST_CASE("Files - links are never treated as the file or folder they point to")
{
    Fixture fixture;
    fixture.write("file", "kept");
    fs::create_directory(fixture.path("folder"));
    fs::create_symlink("file", fixture.path("file-link"));
    fs::create_directory_symlink("folder", fixture.path("folder-link"));

    CHECK(files::kind(fixture.path("missing")) == Kind::Missing);
    CHECK(files::kind(fixture.path("file")) == Kind::File);
    CHECK(files::kind(fixture.path("folder")) == Kind::Directory);
    CHECK(files::kind(fixture.path("file-link")) == Kind::Other);
    CHECK(files::kind(fixture.path("folder-link")) == Kind::Other);
    CHECK(files::kind(fixture.path("file/child")) == Kind::Other);

    CHECK(files::discard(fixture.path("missing")));
    CHECK_FALSE(files::discard(fixture.path("folder")));
    CHECK_FALSE(files::discard(fixture.path("file-link")));
    CHECK_FALSE(files::ensureDirectory(fixture.path("folder-link")));
    CHECK(fixture.read("file") == "kept");
    CHECK(files::discard(fixture.path("file")));
    CHECK_FALSE(fs::exists(fixture.path("file")));
}

TEST_CASE("Files - listing skips the folder itself and can stop early without failing")
{
    Fixture fixture;
    std::vector<std::string> names;
    const auto collect = [&](std::string_view name) {
        names.emplace_back(name);
        return true;
    };
    CHECK(files::entries(fixture.path(""), collect));
    CHECK(names.empty());
    CHECK_FALSE(files::entries(fixture.path("missing"), collect));

    for (const auto* name : {"a", ".hidden", "c"})
        fixture.write(name, "");
    CHECK(files::entries(fixture.path(""), collect));
    std::sort(names.begin(), names.end());
    CHECK(names == std::vector<std::string>{".hidden", "a", "c"});

    int visits = 0;
    CHECK(files::entries(fixture.path(""), [&](std::string_view) { return ++visits < 2; }));
    CHECK(visits == 2);
}

TEST_CASE("Files - listing with details reports each type and size")
{
    Fixture fixture;
    fixture.write("song.mp3", "audio");
    fs::create_directory(fixture.path("folder"));
    fs::create_symlink("song.mp3", fixture.path("link"));
    std::map<std::string, std::pair<files::Kind, std::uint64_t>> found;
    REQUIRE(files::list(fixture.path(""), [&](const files::Entry& entry) {
        found[std::string(entry.name)] = {entry.kind, entry.bytes};
        return true;
    }));
    CHECK(found == decltype(found){{"song.mp3", {files::Kind::File, 5}},
                                   {"folder", {files::Kind::Directory, 0}},
                                   {"link", {files::Kind::Other, 0}}});
}

TEST_CASE("Files - replacing keeps the previous version and leaves it alone on failure")
{
    Fixture fixture;
    const auto path = fixture.path("save");
    fixture.write("save.new", "one");
    REQUIRE(files::replace(path));
    CHECK(fixture.read("save") == "one");
    CHECK_FALSE(fs::exists(files::pendingPath(path)));
    CHECK_FALSE(fs::exists(files::backupPath(path)));

    fixture.write("save.new", "two");
    REQUIRE(files::replace(path));
    CHECK(fixture.read("save") == "two");
    CHECK(fixture.read("save.backup") == "one");

    fixture.write("save", "damaged");
    fixture.write("save.new", "three");
    REQUIRE(files::replace(path, false));
    CHECK(fixture.read("save") == "three");
    CHECK(fixture.read("save.backup") == "one");

    fs::remove(fixture.path("save.backup"));
    fs::create_directory(fixture.path("save.backup"));
    fixture.write("save.new", "four");
    CHECK_FALSE(files::replace(path));
    CHECK(fixture.read("save") == "three");
}
