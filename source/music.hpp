#pragma once

#include <3ds.h>
#include <atomic>
#include <cstdio>
#include <string>
#include <mpg123.h>
#include <tremor/ivorbisfile.h>
#include "playback.hpp"

namespace practice {

class Decoder {
    mpg123_handle* mp3 = nullptr;
    OggVorbis_File ogg{};
    bool vorbis = false;
    bool initialized = false;

public:
    long rate = 0;
    int channels = 0;

    bool open(bool useOgg, const char* path)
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
            initialized = mpg123_init() == MPG123_OK;
            if (!initialized)
                return false;
            mp3 = mpg123_new(nullptr, nullptr);
            int format = 0;
            if (!mp3 || mpg123_open(mp3, path) != MPG123_OK ||
                mpg123_getformat(mp3, &rate, &channels, &format) != MPG123_OK || format != MPG123_ENC_SIGNED_16)
                return false;
        }
        return rate >= 8000 && rate <= 48000 && (channels == 1 || channels == 2);
    }

    int read(s16* dest, int frames)
    {
        int stride = channels * sizeof(s16);
        int bytes = frames * stride;
        int used = 0;
        while (used < bytes) {
            char* output = reinterpret_cast<char*>(dest) + used;
            if (vorbis) {
                long count = ov_read(&ogg, output, bytes - used, nullptr);
                if (count < 0)
                    return -1;
                if (!count)
                    break;
                used += count;
            } else {
                size_t count = 0;
                int status = mpg123_read(mp3, reinterpret_cast<unsigned char*>(output), bytes - used, &count);
                used += count;
                if (status == MPG123_DONE)
                    break;
                if (status != MPG123_OK || !count)
                    return -1;
            }
        }
        return used / stride;
    }

    ~Decoder()
    {
        if (vorbis)
            ov_clear(&ogg);
        if (mp3) {
            mpg123_close(mp3);
            mpg123_delete(mp3);
        }
        if (initialized)
            mpg123_exit();
    }
};

class Music {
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
    std::atomic<bool> stopping{false};
    std::atomic<bool> ended{false};
    std::atomic<bool> failed{false};
    unsigned rate = 0;
    int channels = 0;
    int head = 0;
    int queued = 0;

    void decode()
    {
        Decoder decoder;
        if (!decoder.open(ogg, path.c_str())) {
            failed = true;
            return;
        }
        rate = decoder.rate;
        channels = decoder.channels;
        int index = 0;
        while (!stopping) {
            Block& block = blocks[index];
            if (block.state != Empty) {
                svcSleepThread(2000000);
                continue;
            }
            int count = decoder.read(block.wave.data_pcm16, frames);
            if (count < 0) {
                failed = true;
                return;
            }
            if (count) {
                block.wave.nsamples = count;
                DSP_FlushDataCache(block.wave.data_pcm16, count * channels * sizeof(s16));
                block.state = Ready;
            }
            if (count < frames) {
                ended = true;
                return;
            }
            index = (index + 1) % slots;
        }
    }

public:
    PlaybackClock clock;
    bool ogg = false;
    bool finished = false;

    void stop()
    {
        if (worker) {
            stopping = true;
            threadJoin(worker, UINT64_MAX);
            threadFree(worker);
            worker = nullptr;
            ndspChnWaveBufClear(channel);
        }
        if (pcm)
            linearFree(pcm);
        pcm = nullptr;
    }

    ~Music() { stop(); }

    void start(bool enabled, const std::string& filename = {})
    {
        stop();
        path = filename.empty() ? (ogg ? "sdmc:/3ds/circleclick/music.ogg" : "sdmc:/3ds/circleclick/music.mp3") : filename;
        clock = {};
        head = queued = 0;
        stopping = false;
        ended = false;
        finished = false;
        failed = false;
        if (enabled)
            pcm = static_cast<s16*>(linearAlloc(slots * frames * 2 * sizeof(s16)));
        if (!pcm) {
            failed = true;
            return;
        }
        for (int index = 0; index < slots; ++index) {
            blocks[index].state = Empty;
            blocks[index].wave = {};
            blocks[index].wave.data_pcm16 = pcm + index * frames * 2;
        }
        ndspChnReset(channel);
        ndspChnSetPaused(channel, false);
        worker = threadCreate([](void* context) { static_cast<Music*>(context)->decode(); },
                              this, 128 * 1024, 0x31, -1, false);
        if (!worker)
            failed = true;
    }

    void pause(bool paused)
    {
        if (worker)
            ndspChnSetPaused(channel, paused);
    }

    bool error() const { return failed; }

    void update()
    {
        if (failed || finished)
            return;
        bool eof = ended;
        if (!clock.rate) {
            if (blocks[2].state != Ready && !eof)
                return;
            if (blocks[0].state != Ready) {
                failed = true;
                return;
            }
            clock.rate = rate;
            ndspChnSetRate(channel, rate);
            ndspChnSetFormat(channel, channels == 1 ? NDSP_FORMAT_MONO_PCM16 : NDSP_FORMAT_STEREO_PCM16);
            float mix[12] = {0.8f, 0.8f};
            ndspChnSetMix(channel, mix);
        }
        while (queued && blocks[head].wave.status == NDSP_WBUF_DONE) {
            clock.completed += blocks[head].wave.nsamples;
            blocks[head].state = Empty;
            head = (head + 1) % slots;
            --queued;
        }
        if (!queued)
            clock.update(0, false, eof);
        while (queued < slots) {
            Block& block = blocks[(head + queued) % slots];
            if (block.state != Ready)
                break;
            block.state = Queued;
            ndspChnWaveBufAdd(channel, &block.wave);
            ++queued;
        }
        if (queued) {
            auto& wave = blocks[head].wave;
            unsigned position = ndspChnGetSamplePos(channel);
            clock.update(ndspChnGetWaveBufSeq(channel) == wave.sequence_id ? position : 0, true, false);
        }
        finished = eof && !queued;
    }
};

}
