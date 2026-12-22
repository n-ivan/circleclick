#pragma once

#include "storage/BenchmarkReport.hpp"
#include "input/Controls.hpp"
#include <3ds.h>
#include <atomic>

namespace practice {

struct Benchmark {
    enum Phase { Idle, Ready, Silent, WithMusic, Loading, Playing, Stopping, Done } phase = Idle;
    ~Benchmark();
    const char* message = nullptr;
    int pass = 0;
    bool compare = false;
    int passes() const { return compare ? 2 : int(std::size(VideoStream::variants)); }
    bool active() const { return phase != Idle; }
    bool running() const { return active() && phase != Stopping && phase != Done; }
    bool playing() const { return phase == Playing; }
    bool probing() const { return phase == Silent || phase == WithMusic; }
    BenchmarkReport report;
    Controls saved;
    bool debug = false;
    std::string pack;
    bool launchProbe();
    bool pollProbe();
    void cancelProbe() { cancel = true; }
    void stopProbe();
    bool complete = false;
    std::atomic<int> block{0};
    std::atomic<unsigned> underruns{0};
    bool failed = false;
    u64 started = 0;
    void sample(VideoStream::Selection video, float depth, u64 now, u32 blank);
    int previousMs = -1;
    u64 previousTick = 0;
    u32 previousBlank = 0;

private:
    void probe();
    Thread worker = nullptr;
    std::atomic<bool> cancel{false};
};

}
