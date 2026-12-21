#pragma once

#include "storage/VideoStream.hpp"
#include <string>
#include <vector>

namespace practice {

struct BenchmarkReport {
    static constexpr int beginMs = 1000, endMs = 31000;
    struct Row {
        int pass = -1, blockKiB = 0;
        bool music = false;
        unsigned samples = 0, missed = 0, underruns = 0, linearKiB = 0;
        double seconds = 0, mib = 0, p95 = 0, peak = 0, fps = 0, low = 0;
        double cpu = 0, cpuMax = 0, gpu = 0, gpuMax = 0, depth = 1;
        int expected = 0, shown = 0, empty = 0, late = 0, minBuffer = VideoStream::capacity;
        double buffer = 0;
    };
    struct Frame {
        double ms, cpu, gpu, depth;
        unsigned blanks;
        int songMs;
        VideoStream::Selection video;
    };
    std::vector<Row> rows;
    std::vector<Frame> frames;
    void reads(int kib, bool music, std::vector<double>& timings);
    bool finish(int pass, unsigned underruns, unsigned linearKiB);
    bool save(const std::string& directory) const;
};

}
