#include "audio/Music.hpp"
#include "beatmap/BeatmapParser.hpp"
#include "audio/AudioDecoder.hpp"
#include <algorithm>

namespace practice {

void Music::decode()
{
    AudioDecoder decoder(stopping);
    if (!decoder.open(ogg, path.c_str(), preview, startTime > 0)) {
        if (!stopping)
            failed = true;
        return;
    }
    if (stopping)
        return;
    rate = decoder.rate;
    channels = decoder.channels;
    int length = preview ? decoder.previewLength(startTime) : 0;
    if (!preview && startTime > 0) {
        auto position = decoder.seekTo(startTime);
        if (position < 0) {
            if (!stopping)
                failed = true;
            return;
        }
        startFrame = position;
    }
    int decoded = 0;
    int index = 0;
    while (!stopping) {
        Block& block = blocks[index];
        if (block.state != Empty) {
            svcSleepThread(2000000);
            continue;
        }
        int requested = preview ? std::min(frames, length - decoded) : frames;
        int count = decoder.read(block.wave.data_pcm16, requested);
        if (stopping)
            return;
        if (count < 0) {
            failed = true;
            return;
        }
        if (count) {
            if (preview) {
                auto samples = block.wave.data_pcm16;
                for (int frame = 0; frame < count; ++frame) {
                    float gain = Preview::gain(decoded + frame, length, rate);
                    for (int side = 0; side < channels; ++side)
                        samples[frame * channels + side] *= gain;
                }
                decoded += count;
            }
            block.wave.nsamples = count;
            DSP_FlushDataCache(block.wave.data_pcm16, count * channels * sizeof(s16));
            block.state = Ready;
        }
        if (count < frames || (preview && decoded == length)) {
            ended = true;
            return;
        }
        index = (index + 1) % slots;
    }
}

void Music::stop()
{
    stop(UINT64_MAX);
}

bool Music::stop(u64 timeout)
{
    clock.running = false;
    if (worker) {
        if (!stopping.exchange(true))
            ndspChnWaveBufClear(channel);
        if (threadJoin(worker, timeout) != 0)
            return false;
        threadFree(worker);
        worker = nullptr;
    }
    if (pcm)
        linearFree(pcm);
    pcm = nullptr;
    return true;
}

void Music::play(const Beatmap& map, bool previewOnly)
{
    ogg = extension(map.audio, ".ogg");
    start(true, map.audio, previewOnly, previewOnly ? map.previewTime : -1);
}

Music::~Music()
{
    stop();
}

void Music::start(bool enabled, const std::string& filename, bool previewOnly, int timestamp, double speed)
{
    stop();
    preview = previewOnly;
    startTime = timestamp;
    startFrame = 0;
    path = filename;
    clock = {};
    clock.speed = speed;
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

void Music::volume(int percent)
{
    gain = .8f * percent / 100;
    if (worker) {
        float mix[12] = {gain, gain};
        ndspChnSetMix(channel, mix);
    }
}

void Music::pause(bool paused)
{
    clock.paused = paused;
    if (worker)
        ndspChnSetPaused(channel, paused);
}

void Music::update()
{
    if (!worker || stopping || failed || finished || clock.paused)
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
        clock.completed = clock.origin = startFrame;
        // The DSP consumes source frames faster or slower. The clock still divides
        // source positions by the decoder rate, including after a seek.
        ndspChnSetRate(channel, rate * clock.speed);
        ndspChnSetFormat(channel, channels == 1 ? NDSP_FORMAT_MONO_PCM16 : NDSP_FORMAT_STEREO_PCM16);
        float mix[12] = {gain, gain};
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

}
