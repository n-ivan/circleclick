#include "audio/Audio.hpp"
#include "audio/AudioDecoder.hpp"
#include "audio/CustomSamples.hpp"
#include "beatmap/BeatmapParser.hpp"
#include <cmath>
#include <cstring>
#include <set>

namespace practice {
namespace {

constexpr float turn = 6.283185307f;
constexpr int effectRate = 24000;
constexpr int clipBudget = 64;
constexpr unsigned pcmBudget = 2 * 1024 * 1024;

SamplePcm synthesize(Sound sound, SampleBank bank)
{
    static constexpr int durations[] = {70, 100, 170, 78, 35, 160, 160, 240, 195, 110, 420, 40, 100, 95};
    SamplePcm pcm;
    pcm.rate = effectRate;
    pcm.channels = 1;
    pcm.samples.resize(effectRate * durations[static_cast<int>(sound)] / 1000);
    int count = pcm.samples.size();
    uint32_t noise = 0x53ad3d21;
    float tone = bank == SampleBank::Soft ? 1.25f : bank == SampleBank::Drum ? .62f : 1.f;
    float grit = bank == SampleBank::Soft ? .04f : bank == SampleBank::Drum ? .35f : .16f;
    for (int i = 0; i < count; ++i) {
        float t = float(i) / effectRate;
        float phase = float(i) / count;
        float decay = (1 - phase) * (1 - phase);
        float fade = std::min(1.f, i / 24.f) * decay;
        noise ^= noise << 13;
        noise ^= noise >> 17;
        noise ^= noise << 5;
        float random = float(noise >> 16) / 32768 - 1;
        auto wave = [t](float hz) { return std::sin(turn * hz * t); };
        float value = 0;
        switch (sound) {
        case Sound::Hit:
            value = .62f * wave(tone * (360 - 135 * phase)) + grit * random * decay;
            break;
        case Sound::Whistle:
            value = .34f * wave(tone * (1250 + 470 * phase)) + .09f * wave(tone * 2440);
            break;
        case Sound::Finish:
            value = .36f * wave(tone * 670) + .22f * wave(tone * 1081) + .1f * wave(tone * 1649);
            break;
        case Sound::Clap:
            value = (.44f + grit) * random * (.65f + .35f * wave(119)) + .1f * wave(tone * 420);
            break;
        case Sound::Tick:
            value = .25f * wave(tone * 1760);
            break;
        case Sound::Slide:
            value = (.05f * std::sin(turn * (19 + 7 * int(bank)) * phase) +
                     .024f * std::sin(turn * (61 + 5 * int(bank)) * phase)) * (.82f + .18f * std::cos(turn * phase));
            fade = 1;
            break;
        case Sound::SlideWhistle:
            value = .034f * std::sin(turn * (101 + 15 * int(bank)) * phase) * (.75f + .25f * std::cos(turn * phase));
            fade = 1;
            break;
        case Sound::ComboBreak: value = .42f * wave(385 - 180 * phase) + .24f * wave(244 - 106 * phase); break;
        case Sound::SpinnerClear: value = phase < .33f ? .42f * wave(784) : .5f * wave(1175); break;
        case Sound::SpinnerBonus: value = .33f * wave(1320 + 140 * phase); break;
        case Sound::Fail: value = .6f * wave(227 - 110 * phase) + .25f * wave(164 - 91 * phase); break;
        case Sound::Move: value = .3f * wave(960 + 210 * phase); break;
        case Sound::Confirm: value = wave(880) * .23f + wave(1320) * .22f; break;
        case Sound::Back: value = .36f * wave(850 - 310 * phase); break;
        case Sound::Count: break;
        }
        pcm.samples[i] = static_cast<int16_t>(28000 * std::clamp(value * fade, -1.f, 1.f));
    }
    return pcm;
}

bool decodeSample(const std::string& path, SamplePcm& pcm)
{
    if (extension(path, ".wav"))
        return readWaveSample(path, pcm);
    if (!isSampleFile(path))
        return false;
    const std::atomic<bool> stopping{false};
    AudioDecoder decoder(stopping);
    if (!decoder.open(extension(path, ".ogg"), path.c_str(), false))
        return false;
    pcm.rate = decoder.rate;
    pcm.channels = decoder.channels;
    int limit = pcm.rate * SamplePcm::maxSeconds;
    pcm.samples.resize((limit + 1) * pcm.channels);
    int frames = decoder.read(pcm.samples.data(), limit + 1);
    if (frames <= 0 || frames > limit)
        return false;
    pcm.samples.resize(frames * pcm.channels);
    return true;
}

}

Audio::Audio()
{
    if (R_FAILED(ndspInit()))
        return;
    initialized = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (int i = 0; i < int(voices.size()); ++i) {
        ndspChnReset(firstChannel + i);
        ndspChnSetInterp(firstChannel + i, NDSP_INTERP_LINEAR);
    }
    for (int i = 0; i < static_cast<int>(Sound::Count); ++i) {
        auto sound = static_cast<Sound>(i);
        for (auto bank : {SampleBank::Normal, SampleBank::Soft, SampleBank::Drum}) {
            builtin[builtinIndex(sound, bank)] = upload(synthesize(sound, bank));
            if (i >= bankedSounds)
                break;
        }
    }
}

Audio::~Audio()
{
    if (initialized)
        ndspExit();
    releaseClips();
    for (const auto& clip : builtin)
        if (clip.pcm)
            linearFree(clip.pcm);
}

unsigned Audio::builtinIndex(Sound sound, SampleBank bank)
{
    int type = static_cast<int>(sound);
    int layer = std::max(0, static_cast<int>(bank) - 1);
    return type < bankedSounds ? type + bankedSounds * layer : type + bankedSounds * 2;
}

Audio::Clip Audio::upload(const SamplePcm& pcm)
{
    unsigned bytes = pcm.samples.size() * sizeof(s16);
    auto data = static_cast<s16*>(linearAlloc(bytes));
    if (!data)
        return {};
    std::memcpy(data, pcm.samples.data(), bytes);
    DSP_FlushDataCache(data, bytes);
    return {data, unsigned(pcm.samples.size() / pcm.channels), unsigned(pcm.rate), pcm.channels};
}

const Audio::Clip& Audio::clip(const SampleKey& key) const
{
    if (key.custom()) {
        auto found = custom.find(key);
        if (found != custom.end())
            return clips[found->second];
    }
    return builtin[builtinIndex(key.sound, key.bank)];
}

void Audio::releaseClips()
{
    for (const auto& clip : clips)
        linearFree(clip.pcm);
    clips.clear();
    custom.clear();
}

void Audio::unload()
{
    clear();
    releaseClips();
}

void Audio::prepare(const Beatmap& map)
{
    unload();
    if (!initialized)
        return;
    if (map.sampleFiles.empty() &&
        std::none_of(map.samplePoints.begin(), map.samplePoints.end(), [](const auto& point) { return point.index > 0; }) &&
        std::none_of(map.notes.begin(), map.notes.end(), [](const auto& note) { return note.sample.index > 0; }))
        return;
    unsigned bytesUsed = 0;
    std::set<SampleKey> attempted;
    std::map<std::string, int> files;
    auto room = [&] {
        return attempted.size() < 192 && files.size() < 384 && clips.size() < clipBudget && bytesUsed < pcmBudget;
    };
    auto warm = [&](const SoundCue& cue) {
        if (!cue.volume || !cue.key.custom() || !room() || !attempted.insert(cue.key).second)
            return;
        for (const auto& path : customSamplePaths(map, cue.key)) {
            auto known = files.find(path);
            if (known == files.end()) {
                if (files.size() == 384)
                    break;
                int index = -1;
                SamplePcm pcm;
                if (decodeSample(path, pcm)) {
                    unsigned bytes = pcm.samples.size() * sizeof(s16);
                    if (bytes <= pcmBudget - bytesUsed) {
                        auto clip = upload(pcm);
                        if (clip.pcm) {
                            index = clips.size();
                            clips.push_back(clip);
                            bytesUsed += bytes;
                        }
                    }
                }
                known = files.emplace(path, index).first;
            }
            if (known->second >= 0) {
                custom.emplace(cue.key, known->second);
                break;
            }
        }
    };
    auto warmHit = [&](const HitSample& sample, int time) {
        for (const auto& cue : map.hitSounds(sample, time))
            warm(cue);
    };

    for (const auto& note : map.notes) {
        if (!room())
            break;
        if (note.slider < 0) {
            warmHit(note.sample, note.time + note.spinDuration);
            continue;
        }
        const auto& path = map.paths[note.slider];
        warmHit(path.edgeSample(note.sample, 0), note.time);
        auto warmSlide = [&](double time) {
            warm(map.sampleCue(note.sample, time, Sound::Slide));
            if (note.sample.flags & 2)
                warm(map.sampleCue(note.sample, time, Sound::SlideWhistle));
        };
        warmSlide(note.time);
        auto point = std::upper_bound(map.samplePoints.begin(), map.samplePoints.end(), note.time,
                                      [](double time, const SamplePoint& sample) { return time < sample.time; });
        for (; point != map.samplePoints.end() && point->time < note.time + path.duration() && room(); ++point)
            warmSlide(point->time);
        for (const auto& event : path.events) {
            if (!room())
                break;
            int time = note.time + event.elapsed;
            if (event.edge >= 0)
                warmHit(path.edgeSample(note.sample, event.edge), time);
            else
                warm(map.sampleCue(note.sample, time, Sound::Tick));
        }
    }
}

void Audio::mix(int voice, int percent)
{
    float gain = .72f * percent * voices[voice].volume / 10000.f;
    float sides[12] = {gain, gain};
    ndspChnSetMix(firstChannel + voice, sides);
}

void Audio::volume(int percent)
{
    hitPercent = percent;
    if (initialized)
        for (int i = 0; i <= failVoice; ++i)
            if (i < uiStart || i >= feedbackStart)
                mix(i, hitPercent);
}

void Audio::uiVolume(int percent)
{
    uiPercent = percent;
    if (initialized)
        for (int i = uiStart; i < feedbackStart; ++i)
            mix(i, uiPercent);
}

void Audio::stop(int voice)
{
    auto& state = voices[voice];
    if (state.clip) {
        ndspChnWaveBufClear(firstChannel + voice);
        state.clip = nullptr;
    }
}

void Audio::clear(bool includeMenu)
{
    heldCount = 0;
    owners.fill(-1);
    if (initialized)
        for (int i = 0; i <= failVoice; ++i)
            if (includeMenu || i < uiStart || i >= feedbackStart)
                stop(i);
}

void Audio::start(int voice, const Clip& clip, int percent, bool loop)
{
    auto& state = voices[voice];
    int channel = firstChannel + voice;
    state.clip = &clip;
    state.volume = percent;
    state.wave = {};
    state.wave.data_pcm16 = clip.pcm;
    state.wave.nsamples = clip.frames;
    state.wave.looping = loop;
    ndspChnSetRate(channel, clip.rate);
    ndspChnSetFormat(channel, clip.channels == 1 ? NDSP_FORMAT_MONO_PCM16 : NDSP_FORMAT_STEREO_PCM16);
    mix(voice, voice >= uiStart && voice < feedbackStart ? uiPercent : hitPercent);
    ndspChnWaveBufAdd(channel, &state.wave);
}

void Audio::oneShot(const SoundCue& cue, int first, int end)
{
    if (!initialized || !cue.volume)
        return;
    const auto& pcm = clip(cue.key);
    if (!pcm.pcm)
        return;
    for (int i = first; i < end; ++i) {
        auto status = voices[i].wave.status;
        if (status == NDSP_WBUF_FREE || status == NDSP_WBUF_DONE) {
            start(i, pcm, cue.volume, false);
            return;
        }
    }
}

void Audio::play(const SoundCue& cue)
{
    if (!hitPercent)
        return;
    if (cue.key.sound == Sound::Fail)
        oneShot(cue, failVoice, failVoice + 1);
    else if (cue.key.sound >= Sound::ComboBreak)
        oneShot(cue, feedbackStart, failVoice);
    else
        oneShot(cue, 0, loopStart);
}

void Audio::hit()
{
    play({{Sound::Hit}});
}

void Audio::menu(Sound sound)
{
    if (uiPercent)
        oneShot({{sound}}, uiStart, feedbackStart);
}

void Audio::setLoop(int voice, const SoundCue* cue)
{
    if (!cue || !cue->volume || !hitPercent) {
        stop(voice);
        return;
    }
    const auto& pcm = clip(cue->key);
    if (!pcm.pcm) {
        stop(voice);
        return;
    }
    auto& state = voices[voice];
    if (state.clip != &pcm || state.wave.status == NDSP_WBUF_DONE) {
        stop(voice);
        start(voice, pcm, cue->volume, true);
    } else if (state.volume != cue->volume) {
        state.volume = cue->volume;
        mix(voice, hitPercent);
    }
}

void Audio::slide(const SlideSound& sound)
{
    for (int i = 0; i < heldCount; ++i) {
        if (held[i].note == sound.note) {
            held[i] = sound;
            return;
        }
    }
    if (heldCount < loopPairs)
        held[heldCount++] = sound;
}

void Audio::endSlides()
{
    if (!initialized) {
        heldCount = 0;
        return;
    }
    std::array<const SlideSound*, loopPairs> next{};
    for (int i = 0; i < heldCount; ++i) {
        auto slot = std::find(owners.begin(), owners.end(), held[i].note);
        if (slot != owners.end())
            next[slot - owners.begin()] = &held[i];
    }
    for (int i = 0; i < heldCount; ++i) {
        if (std::find(next.begin(), next.end(), &held[i]) == next.end())
            *std::find(next.begin(), next.end(), nullptr) = &held[i];
    }
    for (int i = 0; i < loopPairs; ++i) {
        const auto* sound = next[i];
        int channel = loopStart + 2 * i;
        int owner = sound ? sound->note : -1;
        if (owners[i] != owner) {
            stop(channel);
            stop(channel + 1);
            owners[i] = owner;
        }
        setLoop(channel, sound ? &sound->normal : nullptr);
        setLoop(channel + 1, sound && sound->whistling ? &sound->whistle : nullptr);
    }
    heldCount = 0;
}

}
