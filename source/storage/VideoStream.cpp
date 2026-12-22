#include "storage/VideoStream.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <new>

namespace practice {
namespace {
constexpr int header = 512, keyInterval = 8, tileBytes = 32;
constexpr int padded(int bytes) { return (bytes + header - 1) / header * header; }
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
    if (std::fseek(file, 0, SEEK_END)) return false;
    long size = std::ftell(file);
    unsigned char first[header];
    if (size <= header || size > 512 * 1024 * 1024 || std::fseek(file, 0, SEEK_SET) ||
        std::fread(first, 1, header, file) != header)
        return false;
    if (!variant && !std::memcmp(first, "CCV2ETC1", 8)) {
        frames = openPacked(first, size);
        return ready();
    }
    if (std::memcmp(first, variant ? "CCB1ETC1" : "CCV1ETC1", 8) || (size - header) % bytes ||
        (variant && (size != offset(std::size(variants)) || std::fseek(file, offset(variant), SEEK_SET))))
        return false;
    frames = variant ? seconds * format.fps : int((size - header) / bytes);
    return true;
}

int VideoStream::openPacked(const unsigned char* first, long size)
{
    int w = first[8] | first[9] << 8;
    int rate = first[10];
    int count = first[12] | first[13] << 8;
    if ((w != 256 && w != 400 && w != 512) || (rate != 30 && !(w == 256 && rate == 15)) ||
        first[11] || !count || first[14] || first[15]) return 0;
    format = {rate, w == 256 ? 1 : 2, w == 400};
    int full = padded(format.size());
    offsets.reset(new (std::nothrow) std::uint32_t[count + 1]);
    scratch.reset(new (std::nothrow) unsigned char[2 * full]);
    if (!offsets || !scratch) return 0;
    // One sector count per frame. Validate the entire index, including each
    // required key, before making any textures available for playback.
    int at = padded(16 + count);
    unsigned char sector[header];
    for (int i = 0; i < count; ++i) {
        int index = (16 + i) % header;
        if (!index && std::fread(sector, 1, header, file) != header) return 0;
        int length = (i + 16 < header ? first : sector)[index] * header;
        if (!length || length > full || (i % keyInterval == 0 && length != full) || at + length > size)
            return 0;
        offsets[i] = at;
        at += length;
    }
    offsets[count] = at;
    return at == size ? count : 0;
}

bool VideoStream::readPacked(int frame, void* output)
{
    int full = padded(format.size());
    auto decoded = scratch.get();
    auto patch = decoded + full;
    // Sequential playback reuses the previous decoded frame, never a live
    // GPU slot. Seeks need at most one group, even when retrying backwards.
    int key = frame - frame % keyInterval;
    if (next > frame || next < key) {
        if (std::fseek(file, offsets[key], SEEK_SET)) return false;
        next = key;
    }
    while (next <= frame) {
        if (wanted < 0) return false;
        int length = offsets[next + 1] - offsets[next];
        if (length == full) {
            if (std::fread(decoded, 1, full, file) != size_t(full)) return false;
        } else {
            if (std::fread(patch, 1, length, file) != size_t(length)) return false;
            int tiles = format.size() / tileBytes;
            int cursor = (tiles + 7) / 8;
            for (int i = 0; i < tiles; ++i) {
                if (!(patch[i / 8] & (1 << (i % 8)))) continue;
                if (cursor + tileBytes > length) return false;
                std::memcpy(decoded + i * tileBytes, patch + cursor, tileBytes);
                cursor += tileBytes;
            }
            if (padded(cursor) != length) return false;
        }
        ++next;
    }
    if (format.native) {
        // ETC1 is already in 8x8 PICA order. Expand just the row stride
        // from 50 to 64 tiles; the unused texture border is never sampled.
        for (int row = 0; row < 240 / 8; ++row)
            std::memcpy(static_cast<unsigned char*>(output) + row * 64 * tileBytes,
                        decoded + row * 50 * tileBytes, 50 * tileBytes);
    } else {
        std::memcpy(output, decoded, format.size());
    }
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
        if (offsets) {
            if (!readPacked(i, buffers[slot])) return false;
        } else {
            if (next != i && std::fseek(file, offset(variant) + i * format.size(), SEEK_SET))
                return false;
            size_t length = format.size();
            if (std::fread(buffers[slot], 1, length, file) != length)
                return false;
            next = i + 1;
        }
        tags[slot] = i; // Publish only after the complete read.
    }
    return true;
}

VideoStream::Selection VideoStream::select(int songMs, int startMs)
{
    if (!ready()) return {};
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
