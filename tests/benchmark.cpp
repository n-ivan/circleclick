#include <doctest/doctest.h>
#include "storage/BenchmarkReport.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>

using namespace practice;

TEST_CASE("Benchmark - distinguish late frames, repeats, drops and missed refreshes")
{
    BenchmarkReport report;
    for (int i = 0; i < 1800; ++i) {
        int time = 1000 + i * 1000 / 60;
        int index = time * 30 / 1000;
        if (index == 55) index = 54; // The whole 55th video frame was missed.
        if (i == 60) index = -1;
        report.frames.push_back({i < 18 ? 40. : 16., 4., 6., 1., i < 18 ? 2u : 1u, time,
                                 {0, false, index, 6}});
    }
    REQUIRE(report.finish(2, 3, 24000));
    auto row = report.rows.front();
    CHECK(row.fps == doctest::Approx(1800 / 29.232));
    CHECK(row.low == doctest::Approx(25));
    CHECK(row.missed == 18);
    CHECK(row.underruns == 3);
    CHECK(row.expected == 900);
    CHECK(row.shown == 899);
    CHECK(row.empty == 1);
    CHECK(row.late == 2);
    CHECK(row.buffer == 6);
    CHECK_FALSE(report.finish(3, 0, 0));
}

TEST_CASE("Benchmark - installed movie comparison respects the chart offset and actual resolution")
{
    BenchmarkReport report;
    report.installed = {30, 2, true};
    report.videoStart = -500;
    for (int pass : {0, 1}) {
        for (int i = 0; i < 1800; ++i) {
            int ms = 1000 + i * 1000 / 60;
            int frame = (ms + 500) * 30 / 1000;
            report.frames.push_back({16., 3., 8., 1., 1, ms, {0, false, pass ? frame : -1, 7}});
        }
        REQUIRE(report.finish(pass, 0, 23000));
    }
    CHECK(report.rows.front().expected == 0);
    auto row = report.rows.back();
    CHECK(row.expected == 900);
    CHECK(row.shown == 900);
    CHECK(row.late == 0);
    REQUIRE(report.save("build/test-comparison"));
    std::ifstream csv("build/test-comparison/results.csv");
    std::string line;
    for (int i = 0; i < 3; ++i) REQUIRE(std::getline(csv, line));
    CHECK(line.find("video,1,0,400,240,30,") == 0);
}

TEST_CASE("Benchmark - SD throughput includes slow reads and exports separate rows for music")
{
    BenchmarkReport report;
    std::vector<double> reads(100, 1);
    reads.back() = 101;
    report.reads(16, false, reads);
    report.reads(16, true, reads);
    auto row = report.rows.front();
    CHECK(row.mib == doctest::Approx(7.8125));
    CHECK(row.peak == 101);
    CHECK(row.p95 == 1);
    REQUIRE(report.save("build/test-bench"));
    REQUIRE(report.save("build/test-bench"));
    std::ifstream csv("build/test-bench/results.csv");
    std::string header, silent, audio;
    REQUIRE(std::getline(csv, header));
    REQUIRE(std::getline(csv, silent));
    REQUIRE(std::getline(csv, audio));
    CHECK(silent.find("sd,0,16,") == 0);
    CHECK(audio.find("sd,1,16,") == 0);
    CHECK(std::count(header.begin(), header.end(), ',') == std::count(audio.begin(), audio.end(), ','));
}

TEST_CASE("Benchmark - all rates seek to the correct contiguous stream and hold the last frame")
{
    const char* path = "build/test-pack.ccb";
    const int ends[] = {0, 480, 1440, 3360, 5280, 9120}; // in 16 KiB units
    {
        std::ofstream file(path, std::ios::binary);
        file << "CCB1ETC1";
        for (int i = 1; i <= 5; ++i) {
            file.seekp(512 + ends[i - 1] * 16384);
            file.put(char(i));
            file.seekp(512 + ends[i] * 16384 - 1);
            file.put(char(10 + i));
        }
    }
    for (int pass = 1; pass <= 5; ++pass) {
        VideoStream stream(pass);
        REQUIRE(stream.open(path));
        VideoStream::Buffers buffers;
        int size = pass <= 3 ? 16384 : 65536;
        std::vector<char> pixels(buffers.size() * size);
        for (size_t i = 0; i < buffers.size(); ++i) buffers[i] = pixels.data() + i * size;
        REQUIRE(stream.fill(buffers));
        REQUIRE(stream.select(0, 0).slot == 0);
        CHECK(pixels.front() == pass);
        REQUIRE(stream.select(31999, 0).slot == -1);
        REQUIRE(stream.fill(buffers));
        int last = stream.select(31999, 0).slot;
        REQUIRE(last >= 0);
        CHECK(pixels[(last + 1) * size - 1] == 10 + pass);
        CHECK(stream.select(32000, 0).slot == -1);
    }
    std::filesystem::remove(path);
}
