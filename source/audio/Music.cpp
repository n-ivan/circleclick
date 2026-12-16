#include "audio/Music.hpp"
#include "beatmap/BeatmapParser.hpp"
#include <algorithm>
#include <cstdio>
#include <mpg123.h>
#include <tremor/ivorbisfile.h>

namespace practice {

namespace {

class Decoder {
    mpg123_handle* mp3 = nullptr;
    OggVorbis_File ogg{};
    bool vorbis = false;
    bool initialized = false;
    std::FILE* seekFile = nullptr;
    const std::atomic<bool>& stopping;

    // Seeking an unindexed MP3 can scan most of the file. Let a song change
    // interrupt that scan between SD reads, before the decoder returns.
    static mpg123_ssize_t readSeekable(void* handle, void* output, size_t bytes)
    {
        auto& decoder = *static_cast<Decoder*>(handle);
        if (decoder.stopping)
            return 0;
        auto count = std::fread(output, 1, bytes, decoder.seekFile);
        if (!count && std::ferror(decoder.seekFile))
            return -1;
        return count;
    }

    static off_t seekMp3(void* handle, off_t offset, int origin)
    {
        auto& decoder = *static_cast<Decoder*>(handle);
        if (decoder.stopping)
            return -1;
        if (fseeko(decoder.seekFile, offset, origin))
            return -1;
        return ftello(decoder.seekFile);
    }

    bool openMp3(const char* path, bool preview, bool seeking)
    {
        if (!preview && !seeking)
            return mpg123_open(mp3, path) == MPG123_OK;
        seekFile = std::fopen(path, "rb");
        if (!seekFile)
            return false;
        std::setvbuf(seekFile, nullptr, _IOFBF, 32 * 1024);
        if (preview)
            mpg123_param(mp3, MPG123_ADD_FLAGS, MPG123_FUZZY, 0);
        return mpg123_replace_reader_handle(mp3, readSeekable, seekMp3, nullptr) == MPG123_OK &&
               mpg123_open_handle(mp3, this) == MPG123_OK;
    }

public:
    explicit Decoder(const std::atomic<bool>& stop) : stopping(stop) {}

    long rate = 0;
    int channels = 0;

    bool open(bool useOgg, const char* path, bool preview, bool seeking)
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
            if (!mp3 || !openMp3(path, preview, seeking) ||
                mpg123_getformat(mp3, &rate, &channels, &format) != MPG123_OK || format != MPG123_ENC_SIGNED_16)
                return false;
        }
        return rate >= 8000 && rate <= 48000 && (channels == 1 || channels == 2);
    }

    std::int64_t seekTo(int timestamp)
    {
        const auto frame = std::int64_t(timestamp) * rate / 1000;
        if (vorbis)
            return ov_pcm_seek(&ogg, frame) == 0 ? frame : ov_pcm_seek(&ogg, 0) == 0 ? 0 : -1;
        auto actual = mpg123_seek(mp3, frame, SEEK_SET);
        return actual == frame ? actual : mpg123_seek(mp3, 0, SEEK_SET);
    }

    int previewLength(int timestamp)
    {
        std::int64_t total = vorbis ? ov_pcm_total(&ogg, -1) : mpg123_length(mp3);
        if (stopping)
            return 0;
        auto start = Preview::startFrame(timestamp, rate, total);
        if (start && (vorbis ? ov_pcm_seek(&ogg, start) != 0 : mpg123_seek(mp3, start, SEEK_SET) < 0)) {
            if (vorbis ? ov_pcm_seek(&ogg, 0) != 0 : mpg123_seek(mp3, 0, SEEK_SET) < 0)
                return 0;
            start = 0;
        }
        int maximum = Preview::seconds * rate;
        return total > 0 ? std::min<std::int64_t>(maximum, total - start) : maximum;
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
        if (seekFile)
            std::fclose(seekFile);
        if (initialized)
            mpg123_exit();
    }
};

}

void Music::decode()
{
    Decoder decoder(stopping);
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

void Music::start(bool enabled, const std::string& filename, bool previewOnly, int timestamp)
{
    stop();
    preview = previewOnly;
    startTime = timestamp;
    startFrame = 0;
    path = filename;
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
    if (worker)
        ndspChnSetPaused(channel, paused);
}

void Music::update()
{
    if (!worker || stopping || failed || finished)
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
        ndspChnSetRate(channel, rate);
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
