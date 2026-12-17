#include "audio/Mp3Decoder.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <new>

#define DR_MP3_NO_STDIO
#define DR_MP3_IMPLEMENTATION
#include "audio/vendor/dr_mp3.h"

namespace practice {

struct Mp3Decoder::Stream {
    const std::atomic<bool>& stopping;
    std::FILE* file;
    drmp3 decoder{};
    bool initialized = false;

    Stream(const std::atomic<bool>& stop, const char* path) : stopping(stop), file(std::fopen(path, "rb")) {}

    ~Stream()
    {
        if (initialized)
            drmp3_uninit(&decoder);
        if (file)
            std::fclose(file);
    }

    static size_t readBytes(void* context, void* output, size_t bytes)
    {
        auto& stream = *static_cast<Stream*>(context);
        return stream.stopping ? 0 : std::fread(output, 1, bytes, stream.file);
    }

    static drmp3_bool32 seekBytes(void* context, int offset, drmp3_seek_origin origin)
    {
        auto& stream = *static_cast<Stream*>(context);
        int from = origin == DRMP3_SEEK_SET ? SEEK_SET : origin == DRMP3_SEEK_CUR ? SEEK_CUR : SEEK_END;
        return !stream.stopping && fseeko(stream.file, offset, from) == 0;
    }

    static drmp3_bool32 tell(void* context, drmp3_int64* position)
    {
        auto& stream = *static_cast<Stream*>(context);
        *position = ftello(stream.file);
        return *position >= 0;
    }
};

Mp3Decoder::Mp3Decoder() = default;
Mp3Decoder::~Mp3Decoder() = default;

bool Mp3Decoder::open(const char* path, const std::atomic<bool>& stopping)
{
    stream.reset(new (std::nothrow) Stream(stopping, path));
    if (!stream || !stream->file || stopping)
        return false;
    stream->initialized = drmp3_init(&stream->decoder, Stream::readBytes, Stream::seekBytes, Stream::tell,
                                     nullptr, stream.get(), nullptr);
    return stream->initialized && !stopping && !std::ferror(stream->file);
}

int Mp3Decoder::rate() const { return stream->decoder.sampleRate; }
int Mp3Decoder::channels() const { return stream->decoder.channels; }

std::int64_t Mp3Decoder::length()
{
    return drmp3_get_pcm_frame_count(&stream->decoder);
}

bool Mp3Decoder::seek(std::int64_t frame)
{
    if (frame < 0 || stream->stopping)
        return false;
    auto& decoder = stream->decoder;
    if (!frame)
        return drmp3_seek_to_pcm_frame(&decoder, 0);

    // Default seeking synthesizes the entire intro. Use the pinned decoder's
    // header scan to build just one seek point, retaining the reservoir pre-roll.
    if (!drmp3_seek_to_pcm_frame(&decoder, 0))
        return false;
    constexpr unsigned lead = DRMP3_SEEK_LEADING_MP3_FRAMES;
    std::array<drmp3_uint64, lead + 1> offsets{};
    const drmp3_uint64 target = frame + decoder.delayInPCMFrames;
    drmp3_uint64 position = 0;
    for (unsigned index = 0; !stream->stopping; ++index) {
        offsets[index % offsets.size()] = decoder.streamCursor - decoder.dataSize;
        unsigned samples = drmp3_decode_next_frame_ex(&decoder, nullptr, nullptr, nullptr);
        if (!samples || std::ferror(stream->file))
            return false;
        if (position + samples > target) {
            const auto discard = static_cast<drmp3_uint16>(std::min(index, lead));
            drmp3_seek_point point{offsets[(index - discard) % offsets.size()], target, discard,
                                   static_cast<drmp3_uint16>(target - position)};
            drmp3_bind_seek_table(&decoder, 1, &point);
            bool ok = drmp3_seek_to_pcm_frame(&decoder, frame);
            drmp3_bind_seek_table(&decoder, 0, nullptr);
            return ok && !stream->stopping && !std::ferror(stream->file);
        }
        position += samples;
    }
    return false;
}

int Mp3Decoder::read(std::int16_t* output, int frames)
{
    if (stream->stopping || frames <= 0)
        return 0;
    auto count = drmp3_read_pcm_frames_s16(&stream->decoder, frames, output);
    return std::ferror(stream->file) ? -1 : static_cast<int>(count);
}

}
