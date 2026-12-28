#include <doctest/doctest.h>
#include "inputs.hpp"
#include "graphics/Image.hpp"
#include "graphics/ArtworkCache.hpp"
#include "graphics/SkinArt.hpp"
#include "input/Controls.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <png.h>
#include <unistd.h>
#include <vector>

using practice::Image;

TEST_CASE("Images - texture offsets are unique and within bounds")
{
    CHECK(Image::offset(1, 0) == 1);
    CHECK(Image::offset(0, 1) == 2);
    CHECK(Image::offset(7, 7) == 63);
    CHECK(Image::offset(8, 0) == 64);
    CHECK(Image::offset(0, 8) == 8 * Image::textureWidth);
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight);
    for (int row = 0; row < Image::height; ++row) {
        for (int column = 0; column < Image::width; ++column) {
            auto index = Image::offset(column, row);
            REQUIRE(pixels.at(index) == 0);
            pixels[index] = 1;
        }
    }
}

TEST_CASE("Images - invalid and missing files fail to decode")
{
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight);
    CHECK_FALSE(Image::decode("Makefile", pixels.data()));
    CHECK_FALSE(Image::decode("build/missing.jpg", pixels.data()));
}

TEST_CASE("External images - decode supplied artwork")
{
    REQUIRE_FALSE(testFiles.empty());
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight);
    for (auto path : testFiles) {
        CAPTURE(path);
        std::fill(pixels.begin(), pixels.end(), 0x0000);
        REQUIRE(Image::decode(path, pixels.data()));
        const auto first = pixels;
        std::fill(pixels.begin(), pixels.end(), 0xffff);
        REQUIRE(Image::decode(path, pixels.data()));
        bool complete = true;
        for (int row = 0; row < Image::height && complete; ++row) {
            for (int column = 0; column < Image::width && complete; ++column) {
                auto index = Image::offset(column, row);
                complete = pixels[index] == first[index];
            }
        }
        CHECK(complete);
        std::printf("Decoded %s\n", path);
    }
}

TEST_CASE("Images - cancelled requests skip decoding")
{
    std::atomic<bool> cancel{true};
    std::vector<std::uint16_t> pixels(Image::textureWidth * Image::textureHeight, 42);
    CHECK_FALSE(Image::decode("assets/ocean.png", pixels.data(), &cancel));
    CHECK(std::all_of(pixels.begin(), pixels.end(), [](auto value) { return value == 42; }));
}

namespace {

namespace fs = std::filesystem;
using practice::ArtworkCache;
using practice::TextureStore;

struct CacheFixture {
    CacheFixture()
    {
        char path[] = "build/cache-test.XXXXXX";
        auto created = mkdtemp(path);
        REQUIRE(created);
        root = created;
    }

    ~CacheFixture()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    std::string source(const std::string& name)
    {
        auto path = root + "/" + name;
        put(path, "first");
        return path;
    }

    static void put(const std::string& path, const char* contents)
    {
        std::ofstream output(path, std::ios::binary);
        output << contents;
        output.close();
        REQUIRE(static_cast<bool>(output));
    }

    std::string directory() const { return root + "/cache/backgrounds"; }
    std::string entry(const std::string& source) const { return directory() + "/" + TextureStore::name(source); }

    std::string root;
    std::atomic<bool> cancel{false};
    std::vector<std::uint16_t> pixels = std::vector<std::uint16_t>(TextureStore::pixelCount);
    std::vector<std::uint16_t> restored = pixels;
};

ArtworkCache::Space available{1ULL << 30, 1024 * 1024};

ArtworkCache::Space space(const std::string&)
{
    return available;
}

}

TEST_CASE("Artwork cache - texture round trip, legacy entries, cancellation and damaged data")
{
    CacheFixture fixture;
    auto source = fixture.source("art.jpg");
    const auto entry = fixture.entry(source);
    REQUIRE(Image::decode("assets/ocean.png", fixture.pixels.data()));
    ArtworkCache cache(fixture.root);
    REQUIRE(cache.manage(64, false, {source}));
    REQUIRE(cache.write(source, fixture.pixels.data(), fixture.cancel, false));

    fs::resize_file(entry, TextureStore::legacyBytes);
    REQUIRE(cache.manage(64, false, {source}));
    REQUIRE(cache.read(source, fixture.restored.data(), fixture.cancel));
    CHECK(fixture.pixels == fixture.restored);

    fixture.cancel = true;
    std::fill(fixture.restored.begin(), fixture.restored.end(), 0);
    CHECK_FALSE(cache.write(source, fixture.restored.data(), fixture.cancel, false));
    CHECK_FALSE(cache.read(source, fixture.restored.data(), fixture.cancel));
    fixture.cancel = false;
    REQUIRE(cache.read(source, fixture.restored.data(), fixture.cancel));

    CHECK(fixture.restored == fixture.pixels);
    CacheFixture::put(source, "other");
    CHECK_FALSE(cache.read(source, fixture.restored.data(), fixture.cancel));
    REQUIRE(cache.write(source, fixture.pixels.data(), fixture.cancel, false));
    auto file = std::fopen(entry.c_str(), "r+b");
    REQUIRE(file);
    REQUIRE(std::fseek(file, TextureStore::legacyBytes - 1, SEEK_SET) == 0);
    int value = std::fgetc(file);
    REQUIRE(value != EOF);
    REQUIRE(std::fseek(file, -1, SEEK_CUR) == 0);
    std::fputc(value ^ 0xff, file);
    REQUIRE(std::fclose(file) == 0);
    CHECK_FALSE(cache.read(source, fixture.restored.data(), fixture.cancel));
    REQUIRE(cache.write(source, fixture.pixels.data(), fixture.cancel, false));
    REQUIRE(cache.read(source, fixture.restored.data(), fixture.cancel));
    CHECK(fixture.pixels == fixture.restored);
}

TEST_CASE("Artwork cache - restart and foreground inserts honor LRU while idle warming never evicts")
{
    CacheFixture fixture;
    available = {1ULL << 30, 1024 * 1024};
    std::vector<std::string> sources;
    for (int index = 0; index < 19; ++index)
        sources.push_back(fixture.source(std::to_string(index)));
    std::vector<std::string_view> live(sources.begin(), sources.end());

    ArtworkCache cache(fixture.root, space);
    REQUIRE(cache.manage(32, false, live));
    REQUIRE(cache.canWarm(sources.front()));
    REQUIRE(cache.write(sources.front(), fixture.pixels.data(), fixture.cancel, true));
    CHECK_FALSE(cache.canWarm(sources.front()));
    for (int index = 1; index < 18; ++index)
        REQUIRE(cache.write(sources[index], fixture.pixels.data(), fixture.cancel, false));
    REQUIRE(cache.read(sources.front(), fixture.restored.data(), fixture.cancel));

    ArtworkCache restarted(fixture.root, space);
    REQUIRE(restarted.manage(16, false, live));
    CHECK(fs::exists(fixture.entry(sources[0])));
    CHECK_FALSE(fs::exists(fixture.entry(sources[1])));
    CHECK_FALSE(fs::exists(fixture.entry(sources[2])));
    REQUIRE(fs::exists(fixture.entry(sources[3])));

    CHECK_FALSE(restarted.canWarm(sources.back()));
    CHECK_FALSE(restarted.write(sources.back(), fixture.pixels.data(), fixture.cancel, true));
    CHECK(fs::exists(fixture.entry(sources[3])));
    fixture.cancel = true;
    CHECK_FALSE(restarted.write(sources.back(), fixture.pixels.data(), fixture.cancel, false));
    CHECK(fs::exists(fixture.entry(sources[3])));
    fixture.cancel = false;
    REQUIRE(restarted.write(sources.back(), fixture.pixels.data(), fixture.cancel, false));
    CHECK_FALSE(fs::exists(fixture.entry(sources[3])));
    CHECK(fs::exists(fixture.entry(sources.back())));
    CHECK(fs::exists(fixture.entry(sources.front())));
    CHECK(std::distance(fs::directory_iterator(fixture.directory()), fs::directory_iterator{}) == 16);
}

TEST_CASE("Artwork cache - reindex and clear only remove generated files")
{
    CacheFixture fixture;
    auto live = fixture.source("live");
    auto orphan = fixture.source("orphan");
    auto stale = fixture.source("stale");
    auto broken = fixture.source("broken");
    ArtworkCache cache(fixture.root);
    REQUIRE(cache.manage(64, false, {live, orphan, stale, broken}));
    for (const auto* source : {&live, &orphan, &stale, &broken})
        REQUIRE(cache.write(*source, fixture.pixels.data(), fixture.cancel, false));

    auto temp = fixture.entry(live) + ".tmp";
    auto unrelated = fixture.directory() + "/notes.bin";
    auto folder = fixture.directory() + "/abcdef01.bin";
    CacheFixture::put(stale, "changed");
    CacheFixture::put(fixture.entry(broken), "");
    CacheFixture::put(temp, "interrupted");
    CacheFixture::put(unrelated, "unrelated");
    REQUIRE(fs::create_directory(folder));

    REQUIRE(cache.manage(64, false, {live, live, stale, broken}));
    CHECK(fs::exists(fixture.entry(live)));
    CHECK_FALSE(fs::exists(fixture.entry(orphan)));
    CHECK_FALSE(fs::exists(fixture.entry(stale)));
    CHECK_FALSE(fs::exists(fixture.entry(broken)));
    CHECK_FALSE(fs::exists(temp));
    CHECK(fs::exists(orphan));
    CHECK(fs::exists(stale));
    REQUIRE(cache.manage(64, true, {live}));
    CHECK_FALSE(fs::exists(fixture.entry(live)));
    CHECK(fs::exists(live));
    CHECK(fs::exists(unrelated));
    CHECK(fs::is_directory(folder));
    REQUIRE(cache.write(live, fixture.pixels.data(), fixture.cancel, false));
}

TEST_CASE("Artwork cache - reserve blocks writes and RAM-only mode clears the disk cache")
{
    CacheFixture fixture;
    auto source = fixture.source("art");
    auto missing = fixture.source("other");
    constexpr std::uint64_t cluster = 32 * 1024;
    available = {ArtworkCache::reserveBytes + 10 * cluster, cluster};
    ArtworkCache cache(fixture.root, space);
    REQUIRE(cache.manage(64, false, {source, missing}));
    REQUIRE(cache.write(source, fixture.pixels.data(), fixture.cancel, false));

    --available.freeBytes;
    CHECK_FALSE(cache.canWarm(missing));
    CHECK_FALSE(cache.write(missing, fixture.pixels.data(), fixture.cancel, false));
    CHECK(cache.read(source, fixture.restored.data(), fixture.cancel));
    CHECK_FALSE(fs::exists(fixture.entry(missing)));

    available = {1ULL << 30, cluster};
    REQUIRE(cache.manage(0, false, {source}));
    CHECK_FALSE(cache.canWarm(source));
    CHECK_FALSE(cache.write(source, fixture.pixels.data(), fixture.cancel, false));
    CHECK_FALSE(cache.read(source, fixture.restored.data(), fixture.cancel));
    CHECK_FALSE(fs::exists(fixture.entry(source)));
    CHECK(fs::exists(source));
}

TEST_CASE("Artwork cache - unusable directory reports failure and can be reindexed after repair")
{
    CacheFixture fixture;
    auto source = fixture.source("art");
    REQUIRE(fs::create_directory(fixture.root + "/cache"));
    CacheFixture::put(fixture.directory(), "unrelated");
    ArtworkCache cache(fixture.root);
    CHECK_FALSE(cache.manage(64, false, {source}));
    CHECK_FALSE(cache.write(source, fixture.pixels.data(), fixture.cancel, false));
    CHECK(fs::is_regular_file(fixture.directory()));
    REQUIRE(fs::remove(fixture.directory()));
    REQUIRE(cache.manage(64, false, {source}));
    CHECK(cache.write(source, fixture.pixels.data(), fixture.cancel, false));
}

TEST_CASE("Artwork cache - a cache folder redirected after indexing is not written through")
{
    CacheFixture fixture;
    const auto source = fixture.source("art");
    ArtworkCache cache(fixture.root, space);
    REQUIRE(cache.manage(64, false, {source}));
    REQUIRE(fs::create_directories(fixture.root + "/elsewhere/backgrounds"));
    fs::create_directory_symlink("elsewhere", fixture.root + "/cache");
    CHECK_FALSE(cache.write(source, fixture.pixels.data(), fixture.cancel, false));
    CHECK(fs::is_empty(fixture.root + "/elsewhere/backgrounds"));
}

TEST_CASE("Artwork cache - settings persist all limits and default for older or invalid values")
{
    CacheFixture fixture;
    const auto path = fixture.root + "/test.cfg";
    practice::Controls controls, restored;
    CHECK(controls.cacheMiB == 64);
    for (int limit : {0, 16, 32, 64, 128, 256}) {
        controls.cacheMiB = limit;
        REQUIRE(controls.save(path.c_str()));
        REQUIRE(restored.load(path.c_str()));
        CHECK(restored.cacheMiB == limit);
    }
    CacheFixture::put(path, "v1 1 0 1 0 0 0 0 70 100 40\n");
    REQUIRE(restored.load(path.c_str()));
    CHECK(restored.cacheMiB == 64);
    CHECK(restored.hitVolume == 40);
    for (const auto* invalid : {"48", "-16", "0bad", "100000000000000000000"}) {
        CacheFixture::put(path, (std::string("v1 1 0 1 0 0 0 0 70 100 40 ") + invalid + "\n").c_str());
        restored.cacheMiB = 0;
        REQUIRE(restored.load(path.c_str()));
        CHECK(restored.cacheMiB == 64);
    }
}

namespace {
struct SkinFolder {
    std::filesystem::path root = "build/skin-art-test";
    SkinFolder() { std::filesystem::remove_all(root); std::filesystem::create_directories(root); }
    ~SkinFolder() { std::filesystem::remove_all(root); }

    void draw(const std::string& name, int size, const std::function<std::uint32_t(float, float)>& color)
    {
        std::vector<unsigned char> rgba;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                for (int shift : {24, 16, 8, 0})
                    rgba.push_back(color((x + .5f) / size - .5f, (y + .5f) / size - .5f) >> shift);
        png_image image{};
        image.version = PNG_IMAGE_VERSION;
        image.width = image.height = size;
        image.format = PNG_FORMAT_RGBA;
        REQUIRE(png_image_write_to_file(&image, (root / name).c_str(), 0, rgba.data(), 0, nullptr));
    }
    void disc(const std::string& name, int size, std::uint32_t color, float radius = .45f)
    {
        draw(name, size, [=](float x, float y) { return std::hypot(x, y) < radius ? color : 0; });
    }
};

using practice::SkinArt;
int alpha(std::uint32_t pixel) { return pixel & 255; }
}

TEST_CASE("Skins - tinting a shaded circle matches multiplying it by the combo colour")
{
    SkinFolder folder;
    folder.disc("hitcircle.png", 128, 0x808080ff);
    SkinArt art;
    REQUIRE(art.load(folder.root.string()));
    const auto shape = art.pixel(SkinArt::Circle, 32, 32), shade = art.pixel(SkinArt::NextHead, 32, 32);
    CHECK(shape == 0xffffffff);
    CHECK((shade >> 8) == 0);
    // Half grey leaves about half of the tint underneath.
    CHECK(std::abs(255 - alpha(shade) - 0x80) <= 1);
    CHECK(alpha(art.pixel(SkinArt::Circle, 2, 2)) == 0);
    CHECK_FALSE(art.has[SkinArt::Ball]);
    CHECK_FALSE(art.numbers);
}

TEST_CASE("Skins - high resolution art lands at the same size as normal art")
{
    SkinFolder folder;
    SkinArt normal, sharp;
    folder.disc("sliderb.png", 128, 0x20c0ffff);
    REQUIRE(normal.load(folder.root.string()));
    std::filesystem::remove(folder.root / "sliderb.png");
    folder.disc("sliderb@2x.png", 256, 0x20c0ffff);
    REQUIRE(sharp.load(folder.root.string()));
    // Compare the width of the disc, since each size rounds its edge differently.
    int widths[2]{};
    for (int i = 0; i < 64; ++i) {
        widths[0] += alpha(normal.pixel(SkinArt::Ball, i, 32));
        widths[1] += alpha(sharp.pixel(SkinArt::Ball, i, 32));
    }
    CHECK(std::abs(widths[0] - widths[1]) < 255);
    CHECK(widths[0] / 255 == doctest::Approx(.9 * 64 * .875).epsilon(.03));
    // A clear pixel next to the edge keeps the edge's colour, so filtering adds no dark outline.
    for (int i = 1; i < 32; ++i)
        if (!alpha(sharp.pixel(SkinArt::Ball, i, 32)) && alpha(sharp.pixel(SkinArt::Ball, i + 1, 32)))
            CHECK((sharp.pixel(SkinArt::Ball, i, 32) >> 8) == 0x20c0ff);
}

TEST_CASE("Skins - unusable images fall back on their own")
{
    SkinFolder folder;
    folder.disc("hitcircle.png", 128, 0xffffffff);
    folder.disc("sliderb.png", 1200, 0xffffffff);
    std::ofstream(folder.root / "approachcircle.png") << "not a png";
    folder.disc("cursor.png", 64, 0xffffff00);
    folder.disc("cursortrail.png", 32, 0xffffffff);
    SkinArt art;
    REQUIRE(art.load(folder.root.string()));
    CHECK(art.has[SkinArt::Circle]);
    CHECK_FALSE(art.has[SkinArt::Ball]);
    CHECK_FALSE(art.has[SkinArt::Approach]);
    // An invisible cursor would leave no way to see where the stylus points.
    CHECK_FALSE(art.has[SkinArt::Cursor]);
    CHECK_FALSE(art.has[SkinArt::Trail]);
}

TEST_CASE("Skins - only an approach circle with a clear middle skips it")
{
    SkinFolder folder;
    folder.draw("approachcircle.png", 128, [](float x, float y) { return std::abs(std::hypot(x, y) - .46f) < .02f ? 0xffffffff : 0u; });
    SkinArt art;
    REQUIRE(art.load(folder.root.string()));
    CHECK(art.hollowApproach);
    folder.disc("approachcircle.png", 128, 0xffffff40);
    REQUIRE(art.load(folder.root.string()));
    CHECK_FALSE(art.hollowApproach);
}

TEST_CASE("Skins - a cancelled load reports nothing to use")
{
    SkinFolder folder;
    folder.disc("hitcircle.png", 128, 0xffffffff);
    std::atomic<bool> cancel{true};
    CHECK_FALSE(SkinArt{}.load(folder.root.string(), &cancel));
}
