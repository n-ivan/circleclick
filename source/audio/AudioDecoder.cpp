#include "audio/AudioDecoder.hpp"
#include "audio/Playback.hpp"
#include <algorithm>
#include <cstdio>

namespace practice {

AudioDecoder::~AudioDecoder()
{
    if (vorbis)
        ov_clear(&ogg);
}

bool AudioDecoder::open(bool useOgg, const char* path)
{
    if (useOgg) {
        auto file = std::fopen(path, "rb");
        if (!file)
            return false;
        if (ov_open(file, &ogg, nullptr, 0) < 0) {
            std::fclose(file);
            return false;
        }
        vorbis = true;
        auto info = ov_info(&ogg, -1);
        if (!info || ov_streams(&ogg) != 1)
            return false;
        rate = info->rate;
        channels = info->channels;
    } else {
        if (!mp3.open(path, stopping))
            return false;
        rate = mp3.rate();
        channels = mp3.channels();
    }
    return rate >= 8000 && rate <= 48000 && (channels == 1 || channels == 2);
}

bool AudioDecoder::seek(std::int64_t frame)
{
    return vorbis ? ov_pcm_seek(&ogg, frame) == 0 : mp3.seek(frame);
}

std::int64_t AudioDecoder::seekTo(int timestamp)
{
    const auto frame = std::int64_t(timestamp) * rate / 1000;
    return seek(frame) ? frame : seek(0) ? 0 : -1;
}

int AudioDecoder::previewLength(int timestamp)
{
    std::int64_t total = vorbis ? ov_pcm_total(&ogg, -1) : mp3.length();
    if (stopping)
        return 0;
    auto start = Preview::startFrame(timestamp, rate, total);
    if (start && !seek(start)) {
        if (!seek(0))
            return 0;
        start = 0;
    }
    int maximum = Preview::seconds * rate;
    return total > 0 ? std::min<std::int64_t>(maximum, total - start) : maximum;
}

int AudioDecoder::read(std::int16_t* dest, int frames)
{
    if (!vorbis)
        return mp3.read(dest, frames);
    int stride = channels * sizeof(*dest);
    int bytes = frames * stride;
    int used = 0;
    while (used < bytes) {
        long count = ov_read(&ogg, reinterpret_cast<char*>(dest) + used, bytes - used, nullptr);
        if (count < 0)
            return -1;
        if (!count)
            break;
        used += count;
    }
    return used / stride;
}

}
