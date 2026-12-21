#include "storage/BenchmarkReport.hpp"
#include <algorithm>
#include <numeric>
#include <sys/stat.h>

namespace practice {

void BenchmarkReport::reads(int kib, bool music, std::vector<double>& timings)
{
    Row row;
    row.blockKiB = kib;
    row.music = music;
    row.samples = timings.size();
    row.seconds = std::accumulate(timings.begin(), timings.end(), 0.) / 1000;
    row.mib = kib * row.samples / 1024. / row.seconds;
    std::sort(timings.begin(), timings.end());
    row.p95 = timings[(row.samples * 95 - 1) / 100];
    row.peak = timings.back();
    rows.push_back(row);
}

bool BenchmarkReport::finish(int pass, unsigned underruns, unsigned linearKiB)
{
    if (frames.empty())
        return false;
    Row row;
    row.pass = pass;
    row.music = true;
    row.samples = frames.size();
    row.underruns = underruns;
    row.linearKiB = linearKiB;
    row.format = format(pass);
    auto frameAt = [&](int ms) { return int((std::int64_t(ms) - videoStart) * row.format.fps / 1000); };
    const int first = frameAt(beginMs), end = frameAt(endMs);
    row.expected = end - first;
    int last = -1;
    unsigned blanks = 0;
    for (const auto& f : frames) {
        row.seconds += f.ms / 1000;
        blanks += f.blanks;
        row.cpu += f.cpu;
        row.cpuMax = std::max(row.cpuMax, f.cpu);
        row.gpu += f.gpu;
        row.gpuMax = std::max(row.gpuMax, f.gpu);
        row.depth = std::min(row.depth, f.depth);
        if (pass) {
            // Count distinct source frames actually submitted, not repeated
            // presentations. A late frame is not a drop if it still appeared.
            int n = f.video.frame;
            if (n >= first && n < end && n > last) {
                ++row.shown;
                last = n;
            }
            row.empty += n < 0;
            row.late += n >= 0 && n < frameAt(f.songMs);
            row.buffer += f.video.buffered;
            row.minBuffer = std::min(row.minBuffer, f.video.buffered);
        }
    }
    row.missed = blanks > row.samples ? blanks - row.samples : 0;
    row.fps = row.samples / row.seconds;
    row.cpu /= row.samples;
    row.gpu /= row.samples;
    row.buffer /= row.samples;
    if (!pass) row.minBuffer = 0;
    std::sort(frames.begin(), frames.end(), [](const Frame& a, const Frame& b) { return a.ms > b.ms; });
    row.peak = frames.front().ms;
    row.p95 = frames[row.samples / 20].ms;
    int slowest = (row.samples + 99) / 100;
    double slowMs = 0;
    for (int i = 0; i < slowest; ++i)
        slowMs += frames[i].ms;
    row.low = 1000 * slowest / slowMs;
    rows.push_back(row);
    frames.clear();
    return true;
}

bool BenchmarkReport::save(const std::string& directory) const
{
    mkdir(directory.c_str(), 0777);
    auto path = directory + "/results.csv";
    auto temp = directory + "/results.tmp";
    auto file = std::fopen(temp.c_str(), "wb");
    if (!file)
        return false;
    std::fputs("test,music,block_kib,video_width,video_height,video_fps,samples,seconds,read_mib_s,"
               "p95_ms,max_ms,avg_fps,low_1pct_fps,missed_vblanks,cpu_avg_ms,cpu_max_ms,gpu_avg_ms,gpu_max_ms,"
               "underruns,video_expected,video_shown,video_dropped,video_empty_draws,video_late_draws,"
               "buffer_avg_of_8,buffer_min,linear_free_kib,min_depth\n", file);
    for (const Row& r : rows) {
        auto format = r.format;
        std::fprintf(file, "%s,%d,%d,%d,%d,%d,%u,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%.3f,%.3f,%.3f,%.3f,"
                           "%u,%d,%d,%d,%d,%d,%.2f,%d,%u,%.3f\n",
                     r.pass < 0 ? "sd" : r.pass ? "video" : "static", r.music, r.blockKiB,
                     format.pixelWidth(), format.pixelHeight(), format.fps,
                     r.samples, r.seconds, r.mib, r.p95, r.peak, r.fps, r.low, r.missed,
                     r.cpu, r.cpuMax, r.gpu, r.gpuMax, r.underruns, r.expected, r.shown,
                     r.expected - r.shown, r.empty, r.late, r.buffer, r.minBuffer, r.linearKiB, r.depth);
    }
    bool ok = !std::ferror(file);
    if (std::fclose(file) || !ok)
        return false;
    // Some SD filesystems refuse to rename onto an existing destination.
    if (!std::rename(temp.c_str(), path.c_str())) return true;
    auto previous = directory + "/previous.csv";
    std::remove(previous.c_str());
    if (std::rename(path.c_str(), previous.c_str())) return false;
    if (!std::rename(temp.c_str(), path.c_str())) return true;
    std::rename(previous.c_str(), path.c_str());
    return false;
}

}
