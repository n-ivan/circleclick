#pragma once

#include <array>
#include <atomic>
#include <cstdio>

namespace practice {

// CCV1: one sector of header followed by 15 independent 256x128 ETC1
// textures per second. The reader writes straight into free GPU slots.
class VideoStream {
public:
    static constexpr int width = 256, height = 128, bytes = width * height / 2;
    static constexpr int capacity = 8;
    using Buffers = std::array<void*, capacity>;
    // Pack streams are stored in pass order, each with 1 s of warmup,
    // 30 s of measurements and 1 s of read-ahead. Index zero is static.
    struct Format {
        int fps, scale;
        constexpr int size() const { return bytes * scale * scale; }
    };
    static constexpr Format variants[] = {{0, 0}, {15, 1}, {30, 1}, {60, 1}, {15, 2}, {30, 2}};
    static constexpr int seconds = 32;
    static int offset(int pass);
    explicit VideoStream(int pass = 0);
    ~VideoStream();
    bool open(const char* path);
    void close();
    bool fill(const Buffers& buffers); // Reader thread only; false on I/O error or cancellation.
    void cancel();
    // Call only after the previous GPU queue has drained. An unavailable
    // frame means use the still image, never wait for the reader.
    struct Selection { int slot = -1; bool wake = false; int frame = -1, buffered = 0; };
    Selection select(int songMs, int startMs);

private:
    std::FILE* file = nullptr;
    int next = 0, variant;
    Format format;
    std::atomic<int> frames{0}, wanted{0};
    std::array<std::atomic<int>, capacity> tags;
};

}
