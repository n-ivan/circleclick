#pragma once

#include <3ds.h>

namespace practice {

class Audio {
public:
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool available() const { return initialized; }
    void volume(int percent);
    void hit();
    void clear();

private:
    bool initialized = false;
    ndspWaveBuf sound{};
};

}
