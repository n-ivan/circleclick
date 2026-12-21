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
