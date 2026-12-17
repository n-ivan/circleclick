#pragma once

#include "audio/Mp3Decoder.hpp"
#include <tremor/ivorbisfile.h>

namespace practice {

class AudioDecoder {
    Mp3Decoder mp3;
    OggVorbis_File ogg{};
    bool vorbis = false;
    const std::atomic<bool>& stopping;

    bool seek(std::int64_t frame);

public:
    explicit AudioDecoder(const std::atomic<bool>& stop) : stopping(stop) {}
    ~AudioDecoder();

    long rate = 0;
    int channels = 0;

    bool open(bool useOgg, const char* path);
    std::int64_t seekTo(int timestamp);
    int previewLength(int timestamp);
    int read(std::int16_t* dest, int frames);
};

}
