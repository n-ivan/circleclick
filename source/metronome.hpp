#pragma once

#include <3ds.h>
#include <cmath>
#include "rhythm.hpp"

namespace practice {

class Metronome {
    static constexpr int rate = 32000;
    static constexpr int samples = rate / 1000 * Chart::duration;
    static constexpr int pulse = 1280;
    ndspWaveBuf track{};
    ndspWaveBuf sound{};
    u64 started = 0;
    int elapsed = 0;

    static void tone(s16* dest, int frequency)
    {
        for (int index = 0; index < pulse; ++index) {
            float envelope = 1.f - float(index) / pulse;
            dest[index] = static_cast<s16>(12000 * envelope * envelope *
                                          std::sin(6.2831853f * frequency * index / rate));
        }
    }

public:
    Metronome()
    {
        if (R_FAILED(ndspInit()))
            return;
        auto data = static_cast<s16*>(linearAlloc((samples + pulse) * sizeof(s16)));
        if (!data) {
            ndspExit();
            return;
        }
        std::fill_n(data, samples, 0);
        for (int offset = 0; offset < Chart::duration; offset += Chart::beat)
            tone(data + offset * (rate / 1000), offset % 2000 ? 660 : 990);
        tone(data + samples, 1480);
        DSP_FlushDataCache(data, (samples + pulse) * sizeof(s16));
        track.data_pcm16 = data;
        track.nsamples = samples;
        sound.data_pcm16 = data + samples;
        sound.nsamples = pulse;
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        for (int channel = 0; channel < 2; ++channel) {
            ndspChnReset(channel);
            ndspChnSetRate(channel, rate);
            ndspChnSetFormat(channel, NDSP_FORMAT_MONO_PCM16);
            float mix[12] = {0.8f, 0.8f};
            ndspChnSetMix(channel, mix);
        }
    }

    bool available() const { return track.data_pcm16 != nullptr; }

    ~Metronome()
    {
        if (available()) {
            ndspExit();
            linearFree(track.data_pcm16);
        }
    }

    void reset(bool play)
    {
        elapsed = 0;
        started = svcGetSystemTick();
        if (!available())
            return;
        ndspChnWaveBufClear(0);
        ndspChnWaveBufClear(1);
        ndspChnSetPaused(0, false);
        if (play)
            ndspChnWaveBufAdd(0, &track);
    }

    int milliseconds()
    {
        if (!available())
            return elapsed + (svcGetSystemTick() - started) * 1000 / SYSCLOCK_ARM11;
        if (track.status == NDSP_WBUF_DONE)
            return Chart::duration;
        if (track.status == NDSP_WBUF_PLAYING)
            elapsed = ndspChnGetSamplePos(0) / (rate / 1000);
        return elapsed;
    }

    void pause(bool paused)
    {
        if (available())
            ndspChnSetPaused(0, paused);
        else if (paused)
            elapsed = milliseconds();
        else
            started = svcGetSystemTick();
    }

    void hit()
    {
        if (available() && sound.status != NDSP_WBUF_PLAYING && sound.status != NDSP_WBUF_QUEUED)
            ndspChnWaveBufAdd(1, &sound);
    }
};

}
