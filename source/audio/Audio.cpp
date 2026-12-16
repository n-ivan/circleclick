#include "audio/Audio.hpp"
#include <cmath>

namespace practice {

static constexpr int hitChannel = 1;

Audio::Audio()
{
    if (R_FAILED(ndspInit()))
        return;
    initialized = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);

    constexpr int rate = 32000;
    constexpr int samples = 1280;
    auto data = static_cast<s16*>(linearAlloc(samples * sizeof(s16)));
    if (!data)
        return;
    for (int index = 0; index < samples; ++index) {
        float envelope = 1.f - float(index) / samples;
        data[index] = static_cast<s16>(12000 * envelope * envelope *
                                      std::sin(6.2831853f * 1480 * index / rate));
    }
    DSP_FlushDataCache(data, samples * sizeof(s16));
    sound.data_pcm16 = data;
    sound.nsamples = samples;
    ndspChnReset(hitChannel);
    ndspChnSetRate(hitChannel, rate);
    ndspChnSetFormat(hitChannel, NDSP_FORMAT_MONO_PCM16);
    volume(100);
}

void Audio::volume(int percent)
{
    if (!sound.data_pcm16)
        return;
    float gain = .8f * percent / 100;
    float mix[12] = {gain, gain};
    ndspChnSetMix(hitChannel, mix);
}

Audio::~Audio()
{
    if (initialized)
        ndspExit();
    if (sound.data_pcm16)
        linearFree(sound.data_pcm16);
}

void Audio::clear()
{
    if (sound.data_pcm16)
        ndspChnWaveBufClear(hitChannel);
}

void Audio::hit()
{
    if (sound.data_pcm16 && sound.status != NDSP_WBUF_PLAYING && sound.status != NDSP_WBUF_QUEUED)
        ndspChnWaveBufAdd(hitChannel, &sound);
}

}
