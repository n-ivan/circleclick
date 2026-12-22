#include "graphics/VideoBackground.hpp"
#include <new>

namespace practice {

VideoBackground::~VideoBackground()
{
    suspend();
    for (auto& texture : textures)
        if (texture.data)
            C3D_TexDelete(&texture);
}

void VideoBackground::suspend()
{
    stop(UINT64_MAX);
}

bool VideoBackground::stop(std::uint64_t timeout)
{
    if (worker) {
        if (!stopping) {
            stopping = true;
            stream->cancel();
            LightEvent_Signal(&request);
        }
        if (threadJoin(worker, timeout) != 0)
            return false;
        threadFree(worker);
        worker = nullptr;
    }
    buffersReady = false;
    allocationFailed = false;
    stream.reset();
    source.clear();
    stopping = false;
    return true;
}

bool VideoBackground::allocate(VideoStream::Format format)
{
    int scale = format.scale;
    // Clamp native frames to the last covered texel centre. Linear filtering
    // must never cross into the texture's unused right or bottom padding.
    region.right = format.native ? 399.5f / 512 : 1;
    region.bottom = format.native ? 1 - 239.5f / 256 : 0;
    for (auto& texture : textures) {
        if (texture.data && texture.width == VideoStream::width * scale)
            continue;
        if (texture.data) {
            C3D_TexDelete(&texture);
            texture = {};
        }
        if (!C3D_TexInit(&texture, VideoStream::width * scale, VideoStream::height * scale, GPU_ETC1))
            return false;
        C3D_TexSetFilter(&texture, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    }
    return true;
}

void VideoBackground::start()
{
    stream.reset(new (std::nothrow) VideoStream(variant));
    if (!stream)
        return;
    LightEvent_Init(&request, RESET_ONESHOT);
    // Lower priority than music decoding. The GPU samples these same linear
    // buffers; C3D_FrameEnd(0) flushes linear memory before queue submission.
    worker = threadCreate([](void* context) { static_cast<VideoBackground*>(context)->read(); },
                          this, 32 * 1024, 0x33, -1, false);
}

void VideoBackground::read()
{
    if (stream->open((source + (variant ? ".ccb" : ".ccv")).c_str())) {
        // The render thread allocates the textures after we publish the layout.
        // Cancellation also signals this event, even during the first read.
        LightEvent_Wait(&request);
        if (buffersReady) {
            VideoStream::Buffers buffers;
            for (size_t i = 0; i < textures.size(); ++i)
                buffers[i] = textures[i].data;
            while (stream->fill(buffers))
                LightEvent_Wait(&request);
        }
    }
    stream->close();
}

C2D_Image VideoBackground::update(const std::string* movie, int songMs, int startMs, int pass)
{
    selection = {};
    if (stopping || (!source.empty() && (!movie || source != *movie || variant != pass))) {
        if (!stop(0))
            return {};
    }
    if (!movie || movie->empty())
        return {};
    if (source.empty()) {
        source = *movie;
        variant = pass;
        start();
    }
    if (!worker || allocationFailed || !stream->ready())
        return {};
    bool first = !buffersReady;
    if (first) {
        if (!allocate(stream->layout())) {
            stream->cancel();
            LightEvent_Signal(&request);
            allocationFailed = true;
            return {};
        }
        buffersReady = true;
    }
    selection = stream->select(songMs, startMs);
    if (first || selection.wake)
        LightEvent_Signal(&request);
    if (selection.slot < 0)
        return {};
    return {&textures[selection.slot], &region};
}

}
