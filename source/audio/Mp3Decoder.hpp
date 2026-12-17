#pragma once

#include <atomic>
#include <cstdint>
#include <memory>

namespace practice {

class Mp3Decoder {
    struct Stream;
    std::unique_ptr<Stream> stream;

public:
    Mp3Decoder();
    ~Mp3Decoder();

    bool open(const char* path, const std::atomic<bool>& stopping);
    int rate() const;
    int channels() const;
    std::int64_t length();
    bool seek(std::int64_t frame);
    int read(std::int16_t* output, int frames);
};

}
