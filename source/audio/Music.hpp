#pragma once

#include "audio/MenuMusic.hpp"
#include "audio/Playback.hpp"
#include <3ds.h>
#include <atomic>
#include <string>

namespace practice {

class Music : public MenuStream {
    static constexpr int channel = 2;
    static constexpr int frames = 4096;
    static constexpr int slots = 5;
    enum State { Empty, Ready, Queued };
    struct Block {
        ndspWaveBuf wave{};
        std::atomic<int> state{Empty};
    } blocks[slots];
    s16* pcm = nullptr;
    Thread worker = nullptr;
    std::string path;
    bool preview = false;
    int startTime = -1;
    std::uint64_t startFrame = 0;
    std::atomic<bool> stopping{false};
    std::atomic<bool> ended{false};
    std::atomic<bool> failed{false};
    unsigned rate = 0;
    int channels = 0;
    int head = 0;
    int queued = 0;
    float gain = .8f;

    void decode();
    bool stop(u64 timeout);

public:
    PlaybackClock clock;
    bool ogg = false;
    bool finished = false;

    void stop();
    bool tryStop() override { return stop(0); }
    void play(const Beatmap& map, bool previewOnly) override;
    bool finishedPlaying() const override { return finished; }
    ~Music();
    void start(bool enabled, const std::string& filename, bool previewOnly = false, int timestamp = -1,
               double speed = 1.0);
    void volume(int percent);
    void pause(bool paused);
    bool error() const { return failed; }

    void update();
};

}
