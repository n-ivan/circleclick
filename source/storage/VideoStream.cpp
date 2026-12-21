#include "storage/VideoStream.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace practice {
namespace {
constexpr int header = 512;
}

int VideoStream::offset(int pass)
{
    int pos = header;
    for (int i = 1; i < pass; ++i)
        pos += variants[i].size() * variants[i].fps * seconds;
    return pos;
}

VideoStream::VideoStream(int pass) : variant(pass), format(variants[pass ? pass : 1])
{
    for (auto& tag : tags)
        tag = -1;
}

VideoStream::~VideoStream()
{
    close();
}

void VideoStream::close()
{
    if (file) {
        std::fclose(file);
        file = nullptr;
    }
}

bool VideoStream::open(const char* path)
{
    file = std::fopen(path, "rb");
    if (!file)
        return false;
    std::setvbuf(file, nullptr, _IONBF, 0);
    char magic[8];
    if (std::fread(magic, 1, sizeof(magic), file) != sizeof(magic) || std::memcmp(magic, variant ? "CCB1ETC1" : "CCV1ETC1", 8) ||
        std::fseek(file, 0, SEEK_END))
        return false;
    long size = std::ftell(file);
    if (size <= header || size > 512 * 1024 * 1024 || (size - header) % bytes ||
        (variant && size != offset(std::size(variants))) || std::fseek(file, offset(variant), SEEK_SET))
        return false;
    frames = variant ? seconds * format.fps : int((size - header) / bytes);
    return true;
}

void VideoStream::cancel()
{
    wanted = -1;
}

bool VideoStream::fill(const Buffers& buffers)
{
    int first = wanted;
    if (first < 0)
        return false;
    int limit = std::min(first + capacity, frames.load());
    for (int i = first; i < limit; ++i) {
        if (wanted != first)
            break; // A new request is already signalled; don't read stale frames.
        int slot = i % capacity;
        if (tags[slot] != -1)
            continue;
        if (next != i && std::fseek(file, offset(variant) + i * format.size(), SEEK_SET))
            return false;
        size_t length = format.size();
        if (std::fread(buffers[slot], 1, length, file) != length)
            return false;
        next = i + 1;
        tags[slot] = i; // Publish only after the complete read.
    }
    return true;
}

VideoStream::Selection VideoStream::select(int songMs, int startMs)
{
    std::int64_t elapsed = std::int64_t(songMs) - startMs;
    int target = int(std::max<std::int64_t>(0, elapsed) * format.fps / 1000);
    if (target >= frames)
        return {-1, false};
    bool wake = wanted != target;
    if (wake)
        wanted = target;
    // Hold the last frame for at most two ticks on slow media. Never show
    // an old scene after a seek or recycle the currently sampled texture.
    int best = -1;
    for (int age = 0; age <= 2 && age <= target; ++age) {
        int frame = target - age;
        if (tags[frame % capacity] == frame) {
            best = frame;
            break;
        }
    }
    int buffered = 0;
    for (auto& tag : tags) {
        int frame = tag;
        if (frame >= target && frame < target + capacity)
            ++buffered;
        if (frame >= 0 && frame != best && (frame < target || frame >= target + capacity)) {
            tag = -1;
            wake = true;
        }
    }
    return {elapsed < 0 || best < 0 ? -1 : best % capacity, wake, best, buffered};
}

}
