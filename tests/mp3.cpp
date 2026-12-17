#include <doctest/doctest.h>
#include "audio/Mp3Decoder.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>

using namespace practice;

namespace {

constexpr auto tones = "tests/fixtures/two-tones.mp3";

}

TEST_CASE("MP3 - a short hitsound plays both tones without encoder delay or trailing padding")
{
    std::atomic<bool> stop{false};
    Mp3Decoder decoder;
    REQUIRE(decoder.open(tones, stop));
    REQUIRE(decoder.rate() == 22050);
    REQUIRE(decoder.channels() == 1);
    constexpr int frames = 11025;
    CHECK(decoder.length() == frames);
    std::vector<std::int16_t> samples(frames + 1);
    REQUIRE(decoder.read(samples.data(), frames + 1) == frames);
    auto cycles = [&](int start) {
        int count = 0;
        for (int i = start; i < start + 4410; ++i)
            if (samples[i - 1] <= 0 && samples[i] > 0)
                ++count;
        return count;
    };
    CHECK(std::abs(cycles(500) - 88) <= 1);
    CHECK(std::abs(cycles(6000) - 176) <= 1);
}

TEST_CASE("MP3 - seeking forwards and backwards resumes at the same samples as uninterrupted playback")
{
    std::atomic<bool> stop{false};
    Mp3Decoder decoder;
    REQUIRE(decoder.open(tones, stop));
    std::vector<std::int16_t> reference(11025);
    REQUIRE(decoder.read(reference.data(), 4096) == 4096);
    const int remaining = int(reference.size()) - 4096;
    REQUIRE(decoder.read(reference.data() + 4096, remaining) == remaining);
    std::array<std::int16_t, 512> chunk;
    for (int frame : {10301, 5512, 1, 0}) {
        CAPTURE(frame);
        REQUIRE(decoder.seek(frame));
        REQUIRE(decoder.read(chunk.data(), chunk.size()) == int(chunk.size()));
        CHECK(std::equal(chunk.begin(), chunk.end(), reference.begin() + frame));
    }
    CHECK_FALSE(decoder.seek(reference.size() + 1));
    REQUIRE(decoder.seek(0));
    CHECK(decoder.read(chunk.data(), 1) == 1);
}

TEST_CASE("MP3 - cancelling a preview stops reads even with buffered samples")
{
    std::atomic<bool> stop{false};
    Mp3Decoder decoder;
    REQUIRE(decoder.open(tones, stop));
    std::int16_t sample;
    REQUIRE(decoder.read(&sample, 1) == 1);
    stop = true;
    CHECK_FALSE(decoder.seek(5000));
    CHECK(decoder.read(&sample, 1) == 0);
}
