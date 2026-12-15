#pragma once

#include <3ds.h>

namespace practice {

class Metronome {
    static constexpr int rate = 32000;
    static constexpr int pulse = 1280;
    ndspWaveBuf track{};
    ndspWaveBuf sound{};
    u64 started = 0;
    int elapsed = 0;

    static void tone(s16* dest, int frequency);

public:
    Metronome();
    bool available() const { return track.data_pcm16 != nullptr; }

    ~Metronome();
    Metronome(const Metronome&) = delete;
    Metronome& operator=(const Metronome&) = delete;
    void reset(bool play);
    int milliseconds();
    void pause(bool paused);
    void hit();
};

}
