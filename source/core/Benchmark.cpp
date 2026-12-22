#include "core/Application.hpp"
#include "graphics/Renderer.hpp"
#include "beatmap/BeatmapParser.hpp"
#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <sys/stat.h>

namespace practice {

Benchmark::~Benchmark() { stopProbe(); }

void Benchmark::stopProbe()
{
    if (!worker) return;
    cancel = true;
    threadJoin(worker, UINT64_MAX);
    threadFree(worker);
    worker = nullptr;
}

bool Benchmark::launchProbe()
{
    cancel = false;
    failed = false;
    block = -1;
    underruns = 0;
    worker = threadCreate([](void* context) { static_cast<Benchmark*>(context)->probe(); },
                          this, 32 * 1024, 0x33, -1, false);
    return worker;
}

bool Benchmark::pollProbe()
{
    if (worker && threadJoin(worker, 0)) return false;
    if (worker) threadFree(worker);
    worker = nullptr;
    return true;
}

void Benchmark::probe()
{
    std::unique_ptr<char[]> buffer(new (std::nothrow) char[128 * 1024]);
    auto file = std::fopen(pack.c_str(), "rb");
    if (!file) {
        failed = true;
        return;
    }
    std::setvbuf(file, nullptr, _IONBF, 0);
    // Use different contiguous sectors in each probe. Neither the render
    // thread nor the audio decoder waits for a batch of reads to complete.
    bool music = phase == WithMusic;
    failed = !buffer || std::fread(buffer.get(), 1, 512, file) != 512 ||
             std::memcmp(buffer.get(), "CCB1ETC1", 8) || (music && std::fseek(file, 64 * 1024 * 1024, SEEK_CUR));
    std::vector<double> timings;
    timings.reserve(128);
    for (int kib : {4, 16, 32, 64, 128}) {
        if (failed || cancel) break;
        block = kib;
        timings.clear();
        unsigned before = underruns;
        size_t bytes = kib * 1024;
        for (int i = 0; i < 128 && !cancel; ++i) {
            auto tick = svcGetSystemTick();
            size_t got = std::fread(buffer.get(), 1, bytes, file);
            auto duration = svcGetSystemTick() - tick;
            if (got != bytes) {
                failed = true;
                break;
            }
            timings.push_back(1000. * duration / SYSCLOCK_ARM11);
        }
        if (failed || cancel) break;
        report.reads(kib, music, timings);
        report.rows.back().underruns = underruns - before;
    }
    std::fclose(file);
}

void Benchmark::sample(VideoStream::Selection video, float depth, u64 now, u32 blank)
{
    if (previousMs >= BenchmarkReport::beginMs && previousMs < BenchmarkReport::endMs && previousTick) {
        report.frames.push_back({1000. * (now - previousTick) / SYSCLOCK_ARM11,
                                 C3D_GetProcessingTime(), C3D_GetDrawingTime(), depth,
                                 blank - previousBlank, previousMs, video});
    }
    previousTick = now;
    previousBlank = blank;
}

void Application::openBenchmark(Renderer& renderer, const Beatmap* compare)
{
    auto& test = benchmark;
    flushControlSlider();
    test.saved = controls;
    test.debug = debug;
    test.message = nullptr;
    test.report = {};
    test.pass = 0;
    menuMusic.stop(music);
    renderer.suspendArtwork();
    test.compare = compare != nullptr;
    if (compare) {
        VideoStream movie;
        if (!selected.load(compare->path, true) || selected.notes.empty() || selected.notes.back().time < 32000 ||
            !movie.open((selected.video + ".ccv").c_str())) {
            endBenchmark("Need an installed video and a 32s+ chart");
            return;
        }
        int start = selected.videoStart;
        if (start > BenchmarkReport::beginMs || std::int64_t(movie.count()) * 1000 <
            (std::int64_t(BenchmarkReport::endMs) - start) * movie.layout().fps) {
            endBenchmark("Video must cover song time 1-31s");
            return;
        }
        test.report.installed = movie.layout();
        test.report.videoStart = start;
        test.phase = Benchmark::Ready;
        return;
    }
    // Pick the densest difficulty in a benchmark pack, not an arbitrary
    // preview from the library. Only zero-offset clips fit this fixed window.
    const Beatmap* best = nullptr;
    auto objects = [](const Beatmap& m) { return m.circles + m.sliders + m.spinners; };
    for (const auto& song : songs) {
        if (song.video.empty() || song.videoStart || (best && objects(song) <= objects(*best))) continue;
        auto pack = song.video + ".ccb";
        struct stat info{};
        if (stat(pack.c_str(), &info) == 0 && S_ISREG(info.st_mode) &&
            info.st_size == VideoStream::offset(std::size(VideoStream::variants))) {
            best = &song;
            test.pack = pack;
        }
    }
    if (!best || !selected.load(best->path, true) || selected.notes.empty() || selected.notes.back().time < 32000) {
        endBenchmark("Import a 32s+ benchmark pack (video at 0 ms)");
        return;
    }
    test.phase = Benchmark::Ready;
}

void Application::endBenchmark(const char* message, bool complete)
{
    auto& test = benchmark;
    // The SD reader and music decoder may be in the middle of a read. Ask both to stop and
    // finish from a later frame so the screen keeps updating.
    test.cancelProbe();
    music.tryStop();
    controls = test.saved;
    debug = test.debug;
    loading = restarting = pauseAfterRestart = false;
    menu.show(Page::Settings);
    menu.tab = 3;
    menu.focus = 2;
    test.message = message;
    test.complete = complete;
    test.phase = Benchmark::Stopping;
    waitForLift = hidKeysHeld() & KEY_TOUCH;
}

void Application::finishBenchmark()
{
    auto& test = benchmark;
    const bool readerStopped = test.pollProbe();
    if (!music.tryStop() || !readerStopped)
        return;
    menuMusic = {};
    audio.unload();
    if (test.complete && !test.report.save(std::string(paths::root) + "/benchmarks"))
        test.message = "Could not save results.csv";
    test.phase = Benchmark::Done;
}

bool Application::benchmarkInput(u32 down)
{
    auto& test = benchmark;
    menu.tick(); // Finish the page fade, which normal menu input would do.
    if (test.phase == Benchmark::Stopping) {
        finishBenchmark();
        return true;
    }
    if (test.phase == Benchmark::Done) {
        if (down & (KEY_A | KEY_B | KEY_START)) {
            test.phase = Benchmark::Idle;
            if (test.compare) browse();
        }
        return true;
    }
    if (down & KEY_B) {
        endBenchmark("Cancelled - no report written");
        return true;
    }
    if (test.phase == Benchmark::Ready) {
        if (!(down & (KEY_A | KEY_START))) return true;
        if (!audio.available()) {
            endBenchmark("DSP audio unavailable");
            return true;
        }
        controls.mode = Mode::Tablet;
        controls.offset = 0;
        controls.backgroundDim = 70;
        controls.performance = true;
        debug = false;
        test.report.frames.reserve(2048);
        if (test.compare) {
            test.phase = Benchmark::Loading;
            loading = true;
        } else {
            test.phase = Benchmark::Silent;
            if (!test.launchProbe()) endBenchmark("Cannot start SD reader");
        }
        return true;
    }
    if (test.phase == Benchmark::Loading) return true;
    if (test.phase == Benchmark::WithMusic) {
        music.update();
        test.underruns = music.clock.underruns;
        if (music.error() || music.finished) {
            endBenchmark("Music unavailable during SD test");
            return true;
        }
        if (!test.block) {
            if (music.clock.running && music.clock.elapsed >= 500) {
                if (!test.launchProbe()) endBenchmark("Cannot start SD reader");
            }
            return true;
        }
    }
    if (test.probing()) {
        if (!test.pollProbe()) return true;
        if (test.failed) {
            endBenchmark("Benchmark SD read failed");
        } else if (test.phase == Benchmark::Silent) {
            test.phase = Benchmark::WithMusic;
            test.block = 0;
            music.play(selected, false);
        } else {
            test.phase = Benchmark::Loading;
            loading = true;
        }
        return true;
    }
    if (music.error() || music.finished || chart.finished() || svcGetSystemTick() - test.started > 90ULL * SYSCLOCK_ARM11) {
        endBenchmark("Audio or chart ended before test completed");
        return true;
    }
    if (test.previousMs < BenchmarkReport::endMs) return false; // Normal audio clock and Autoplay path.
    auto& report = test.report;
    if (!report.finish(test.pass, music.clock.underruns, linearSpaceFree() / 1024)) {
        endBenchmark("No frame samples collected");
    } else if (++test.pass == test.passes()) {
        endBenchmark(nullptr, true);
    } else {
        test.phase = Benchmark::Loading;
        loading = true;
    }
    return true;
}

}
