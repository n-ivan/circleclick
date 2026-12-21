#pragma once

#include "storage/VideoStream.hpp"
#include <citro2d.h>
#include <memory>
#include <string>

namespace practice {

class VideoBackground {
public:
    ~VideoBackground();
    void suspend();
    C2D_Image update(const std::string* movie, int songMs, int startMs, int pass = 0);
    VideoStream::Selection selection{};

private:
    std::array<C3D_Tex, VideoStream::capacity> textures{};
    Tex3DS_SubTexture region{400, 240, 0, 1, 1, 0};
    std::unique_ptr<VideoStream> stream;
    std::string source;
    Thread worker = nullptr;
    LightEvent request{};
    bool stopping = false, allocationFailed = false;
    std::atomic<bool> buffersReady{false};
    int variant = 0;
    bool stop(std::uint64_t timeout);
    void start();
    bool allocate(VideoStream::Format format);
    void read();
};

}
