// Decode one movie in order with FFmpeg and encode each output frame to ETC1. This is a
// separate module so ordinary imports never download it. Create a new instance per movie.
#include <cstdint>
#include <cstring>
#include <algorithm>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

extern "C" void* cc_pixels();
extern "C" void* cc_encode(int layout);

namespace {
struct Movie {
    const uint8_t* data = nullptr;
    int64_t size = 0, at = 0;
    AVFormatContext* format = nullptr;
    AVCodecContext* codec = nullptr;
    SwsContext* scale = nullptr;
    AVPacket* packet = nullptr;
    AVFrame *shown = nullptr, *next = nullptr;
    int stream = -1;
    double origin = 0, nextTime = 0;
    bool haveShown = false, haveNext = false, draining = false;
} movie;

int readBytes(void*, uint8_t* out, int count)
{
    const auto left = movie.size - movie.at;
    if (left <= 0)
        return AVERROR_EOF;
    count = int(std::min<int64_t>(left, count));
    std::memcpy(out, movie.data + movie.at, count);
    movie.at += count;
    return count;
}

int64_t seekBytes(void*, int64_t to, int whence)
{
    if (whence & AVSEEK_SIZE)
        return movie.size;
    whence &= ~AVSEEK_FORCE;
    to += whence == SEEK_CUR ? movie.at : whence == SEEK_END ? movie.size : 0;
    if (to < 0 || to > movie.size)
        return -1;
    return movie.at = to;
}

// Damaged packets are skipped, as players do.
bool decodeNext()
{
    while (true) {
        const int got = avcodec_receive_frame(movie.codec, movie.next);
        if (!got) {
            const auto time = movie.next->best_effort_timestamp;
            const auto base = av_q2d(movie.format->streams[movie.stream]->time_base);
            if (time != AV_NOPTS_VALUE)
                movie.nextTime = time * base - movie.origin;
            return true;
        }
        if (got != AVERROR(EAGAIN))
            return false;
        while (true) {
            const int read = av_read_frame(movie.format, movie.packet);
            if (read < 0) {
                if (movie.draining)
                    return false;
                movie.draining = true;
                avcodec_send_packet(movie.codec, nullptr);
                break;
            }
            const bool ours = movie.packet->stream_index == movie.stream;
            if (ours)
                avcodec_send_packet(movie.codec, movie.packet);
            av_packet_unref(movie.packet);
            if (ours)
                break;
        }
    }
}
}

// Returns the duration in milliseconds, or a negative FFmpeg error.
extern "C" int cc_open(const uint8_t* data, int size)
{
    av_log_set_level(AV_LOG_QUIET);
    movie = {};
    movie.data = data;
    movie.size = size;
    constexpr int block = 32768;
    movie.format = avformat_alloc_context();
    movie.format->pb = avio_alloc_context(static_cast<uint8_t*>(av_malloc(block)), block, 0, nullptr,
                                          readBytes, nullptr, seekBytes);
    int error = avformat_open_input(&movie.format, nullptr, nullptr, nullptr);
    if (error < 0 || (error = avformat_find_stream_info(movie.format, nullptr)) < 0)
        return error;
    const AVCodec* decoder = nullptr;
    movie.stream = av_find_best_stream(movie.format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
    if (movie.stream < 0)
        return movie.stream;
    auto* stream = movie.format->streams[movie.stream];
    movie.codec = avcodec_alloc_context3(decoder);
    avcodec_parameters_to_context(movie.codec, stream->codecpar);
    if ((error = avcodec_open2(movie.codec, decoder, nullptr)) < 0)
        return error;
    movie.packet = av_packet_alloc();
    movie.shown = av_frame_alloc();
    movie.next = av_frame_alloc();
    // As in osu!, the first frame is time zero even when the file starts later.
    if (stream->start_time != AV_NOPTS_VALUE)
        movie.origin = stream->start_time * av_q2d(stream->time_base);
    movie.haveNext = decodeNext();
    return !movie.haveNext ? AVERROR_INVALIDDATA :
           movie.format->duration > 0 ? int(movie.format->duration / 1000) : 0;
}

// Advances to the frame on screen at the given time. Returns its ETC1 texture, or null at the end.
extern "C" void* cc_frame(double seconds, int layout)
{
    static void* texture = nullptr;
    bool changed = !movie.haveShown;
    while (movie.haveNext && (!movie.haveShown || movie.nextTime <= seconds)) {
        std::swap(movie.shown, movie.next);
        movie.haveShown = changed = true;
        movie.haveNext = decodeNext();
    }
    if (!movie.haveShown)
        return nullptr;
    if (!changed)
        return texture; // The same source frame again needs no new work.
    const int width = layout == 2 ? 400 : layout == 1 ? 512 : 256;
    const int height = layout == 2 ? 240 : width / 2;
    // Crop to the screen's 5:3 shape, on even pixels so subsampled colour stays aligned.
    auto* frame = movie.shown;
    const auto ratio = av_guess_sample_aspect_ratio(movie.format, movie.format->streams[movie.stream], frame);
    const double pixel = ratio.num > 0 && ratio.den > 0 ? av_q2d(ratio) : 1; // Pixels may not be square.
    const int cropWidth = int(std::min<double>(frame->width, frame->height * 5 / (3 * pixel))) & ~1;
    const int cropHeight = int(std::min<double>(frame->height, frame->width * pixel * 3 / 5)) & ~1;
    if (cropWidth < 2 || cropHeight < 2)
        return texture = nullptr;
    const int left = ((frame->width - cropWidth) / 2) & ~1, top = ((frame->height - cropHeight) / 2) & ~1;
    frame->crop_left = left;
    frame->crop_right = frame->width - cropWidth - left;
    frame->crop_top = top;
    frame->crop_bottom = frame->height - cropHeight - top;
    av_frame_apply_cropping(frame, AV_FRAME_CROP_UNALIGNED);
    movie.scale = sws_getCachedContext(movie.scale, frame->width, frame->height, AVPixelFormat(frame->format),
                                       width, height, AV_PIX_FMT_RGBA, SWS_AREA | SWS_ACCURATE_RND, nullptr, nullptr, nullptr);
    if (!movie.scale)
        return texture = nullptr;
    // Untagged movies follow the usual convention: BT.601 for SD, BT.709 for HD.
    const int space = frame->colorspace != AVCOL_SPC_UNSPECIFIED ? frame->colorspace :
                      movie.codec->height >= 720 ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M;
    sws_setColorspaceDetails(movie.scale, sws_getCoefficients(space), frame->color_range == AVCOL_RANGE_JPEG,
                             sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
    uint8_t* out[4] = {static_cast<uint8_t*>(cc_pixels())};
    int stride[4] = {width * 4};
    sws_scale(movie.scale, frame->data, frame->linesize, 0, frame->height, out, stride);
    return texture = cc_encode(layout);
}
