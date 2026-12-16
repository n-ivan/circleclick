#pragma once

#include "audio/Playback.hpp"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <mpg123.h>
#include <tremor/ivorbisfile.h>

namespace practice {

class AudioDecoder {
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
        auto& decoder = *static_cast<AudioDecoder*>(handle);
        if (decoder.stopping)
            return 0;
        auto count = std::fread(output, 1, bytes, decoder.seekFile);
        if (!count && std::ferror(decoder.seekFile))
            return -1;
        return count;
    }

    static off_t seekMp3(void* handle, off_t offset, int origin)
    {
        auto& decoder = *static_cast<AudioDecoder*>(handle);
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
    explicit AudioDecoder(const std::atomic<bool>& stop) : stopping(stop) {}

    long rate = 0;
    int channels = 0;

    bool open(bool useOgg, const char* path, bool preview, bool seeking = false)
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

    ~AudioDecoder()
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
