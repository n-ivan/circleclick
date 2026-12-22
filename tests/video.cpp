#include <doctest/doctest.h>
#include "beatmap/Beatmap.hpp"
#include "storage/VideoStream.hpp"
#include <fstream>

using namespace practice;

TEST_CASE("Video - parse safe filenames and signed start times without disturbing artwork")
{
    const char* path = "build/video-test.osu";
    auto write = [path](const char* event) {
        std::ofstream(path) << "osu file format v14\n[General]\nAudioFilename: song.mp3\n[Events]\n"
            << "0,0,\"cover.jpg\"\nVideo,0,\"../escape.avi\"\n" << event
            << "\n[HitObjects]\n128,192,2000,1,0\n";
    };
    Beatmap map;
    write("Video,-500,\"movies\\intro, part 1.avi\",0,0");
    for (bool full : {false, true}) {
        REQUIRE(map.load(path, full));
        CHECK(map.video == "build/movies/intro, part 1.avi");
        CHECK(map.videoStart == -500);
        CHECK(map.background == "build/cover.jpg");
    }
    write("1, 240, \"movie.mp4\"");
    REQUIRE(map.load(path, true));
    CHECK(map.videoStart == 240);
    CHECK(map.video == "build/movie.mp4");
    write("Video,invalid,\"movie.avi\"");
    REQUIRE(map.load(path, true));
    CHECK(map.video.empty());
}

TEST_CASE("Video - follow the audio clock across pauses, stalls, skips and retries")
{
    const char* path = "build/test-video.ccv";
    std::string header("CCV1ETC1");
    header.resize(512);
    {
        std::ofstream file(path, std::ios::binary);
        file << header;
        for (int i = 0; i < 30; ++i)
            file << std::string(VideoStream::bytes, char(i));
    }
    VideoStream video;
    VideoStream::Buffers buffers;
    std::vector<unsigned char> pixels(VideoStream::capacity * VideoStream::bytes);
    for (size_t i = 0; i < buffers.size(); ++i)
        buffers[i] = pixels.data() + i * VideoStream::bytes;
    auto frame = [&](int ms, int start = 0) -> int {
        int slot = video.select(ms, start).slot;
        return slot < 0 ? -1 : pixels[slot * VideoStream::bytes];
    };
    REQUIRE(video.open(path));
    CHECK(frame(0) == -1);
    REQUIRE(video.fill(buffers));
    CHECK(frame(499, 500) == -1);
    CHECK(frame(500, 500) == 0);
    CHECK(frame(66) == 0);
    CHECK(frame(67) == 1);
    CHECK(frame(67) == 1);
    CHECK(frame(0, -200) == 3);
    CHECK(frame(500) == 7);
    CHECK(frame(550) == 7); // Late SD read: hold instead of flashing.
    CHECK(frame(1400) == -1);
    REQUIRE(video.fill(buffers));
    CHECK(frame(1400) == 21);
    CHECK(frame(1850) == 27);
    REQUIRE(video.fill(buffers));
    CHECK(frame(1999) == 29);
    CHECK(frame(2000) == -1);
    CHECK(frame(0) == -1);
    REQUIRE(video.fill(buffers));
    CHECK(frame(0) == 0);
    video.cancel();
    CHECK_FALSE(video.fill(buffers));
}

TEST_CASE("Video - native ETC1 rows retain unchanged tiles across deltas, skips and retries")
{
    constexpr int full = 94 * 512, stride = 64 * 32;
    const char* path = "build/test-packed.ccv";
    std::string header("CCV2ETC1");
    header.resize(512);
    header[8] = char(144);
    header[9] = 1; // 400 pixels wide
    header[10] = 30;
    header[12] = 24;
    std::string payload;
    for (int i = 0; i < 24; ++i) {
        bool key = i % 8 == 0;
        header[16 + i] = key ? 94 : 1;
        if (key) {
            payload += std::string(full, char(1 + i));
        } else {
            std::string delta(512, 0);
            // First tile of row one, and last tile of row 29.
            if (i % 8 == 1) delta[50 / 8] = 1 << (50 % 8);
            if (i % 8 == 2) delta[1499 / 8] = 1 << (1499 % 8);
            delta.replace(188, 32, 32, char(1 + i));
            payload += delta;
        }
    }
    std::ofstream(path, std::ios::binary) << header << payload;
    VideoStream video;
    REQUIRE(video.open(path));
    REQUIRE(video.layout().native);
    REQUIRE(video.layout().fps == 30);
    VideoStream::Buffers buffers;
    std::vector<unsigned char> pixels(buffers.size() * 65536, 255);
    for (size_t i = 0; i < buffers.size(); ++i) buffers[i] = pixels.data() + 65536 * i;
    for (int i : {0, 1, 2, 7, 19, 23, 10, 0}) {
        int ms = (i * 1000 + 29) / 30;
        video.select(ms, 0);
        REQUIRE(video.fill(buffers));
        auto shot = video.select(ms, 0);
        REQUIRE(shot.frame == i);
        REQUIRE(shot.slot >= 0);
        auto data = static_cast<unsigned char*>(buffers[shot.slot]);
        int value = 1 + i - i % 8;
        CHECK(data[0] == value);
        CHECK(data[50 * 32] == 255); // Untouched GPU padding
        CHECK(data[stride] == value + (i % 8 >= 1));
        CHECK(data[29 * stride + 50 * 32 - 1] == value + (i % 8 >= 2 ? 2 : 0));
    }
    CHECK(video.select(800, 0).slot == -1);
    video.close();
    // A seek must never trust a key entry which claims to be a delta.
    header[16 + 8] = 1;
    std::ofstream(path, std::ios::binary) << header << payload;
    VideoStream invalid;
    CHECK_FALSE(invalid.open(path));
    invalid.close();
    header[16 + 8] = 94;
    payload[full] = char(255);
    payload[full + 1] = char(255); // More changed tiles than fit in one sector
    std::ofstream(path, std::ios::binary) << header << payload;
    VideoStream corrupt;
    REQUIRE(corrupt.open(path));
    CHECK_FALSE(corrupt.fill(buffers));
    CHECK(corrupt.select(34, 0).frame == 0); // Never publish a partial texture
}

TEST_CASE("Video - reject unknown or truncated textures and leave artwork available")
{
    const char* path = "build/invalid-video.ccv";
    for (auto magic : {"CCV1ETC1", "CCV0ETC1"}) {
        std::string data(magic);
        data.resize(512 + VideoStream::bytes - (magic[3] == '1' ? 1 : 0));
        std::ofstream(path, std::ios::binary) << data;
        VideoStream video;
        CHECK_FALSE(video.open(path));
        CHECK(video.select(0, 0).slot == -1);
    }
}
