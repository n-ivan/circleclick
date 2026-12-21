#pragma once

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <memory>

namespace practice {

// CCV1/CCB1 contain flat ETC1 streams. CCV2 stores an indexed sequence of
// full frames and lossless tile changes. Only the reader touches SD or deltas.
class VideoStream {
public:
    static constexpr int width = 256, height = 128, bytes = width * height / 2;
    static constexpr int capacity = 8;
    using Buffers = std::array<void*, capacity>;
    // Pack streams are stored in pass order, each with 1 s of warmup,
    // 30 s of measurements and 1 s of read-ahead. Index zero is static.
    struct Format {
        int fps, scale;
        bool native;
        constexpr int pixelWidth() const { return native ? 400 : width * scale; }
        constexpr int pixelHeight() const { return native ? 240 : height * scale; }
        constexpr int size() const { return pixelWidth() * pixelHeight() / 2; }
    };
    static constexpr Format variants[] = {
        {0, 0, false}, {15, 1, false}, {30, 1, false}, {60, 1, false}, {15, 2, false}, {30, 2, false}
    };
    static constexpr int seconds = 32;
    static int offset(int pass);
    explicit VideoStream(int pass = 0);
    ~VideoStream();
    bool open(const char* path);
    void close();
    bool fill(const Buffers& buffers); // Reader thread only; false on I/O error or cancellation.
    void cancel();
    // The worker publishes the immutable format before the main thread
    // allocates matching textures. No SD accesses are required to query it.
    bool ready() const { return frames.load() > 0; }
    int count() const { return frames.load(); }
    Format layout() const { return format; }
    // Call only after the previous GPU queue has drained. An unavailable
    // frame means use the still image, never wait for the reader.
    struct Selection { int slot = -1; bool wake = false; int frame = -1, buffered = 0; };
    Selection select(int songMs, int startMs);

private:
    std::FILE* file = nullptr;
    int next = 0, variant;
    Format format;
    std::unique_ptr<std::uint32_t[]> offsets;
    std::unique_ptr<unsigned char[]> scratch;
    int openPacked(const unsigned char* first, long size);
    bool readPacked(int frame, void* output);
    std::atomic<int> frames{0}, wanted{0};
    std::array<std::atomic<int>, capacity> tags;
};

}
