#include "audio/CustomSamples.hpp"
#include "beatmap/BeatmapParser.hpp"
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

namespace practice {

std::vector<std::string> customSamplePaths(const Beatmap& map, const SampleKey& key)
{
    static constexpr const char* banks[] = {"normal", "normal", "soft", "drum"};
    static constexpr const char* names[] = {
        "hitnormal", "hitwhistle", "hitfinish", "hitclap", "slidertick", "sliderslide", "sliderwhistle"
    };
    auto slash = map.path.find_last_of('/');
    std::string folder = slash == map.path.npos ? "." : map.path.substr(0, slash);
    std::vector<std::string> candidates;
    auto add = [&](const std::string& name) {
        auto path = relativeFile(folder, name);
        if (path.empty())
            return;
        if (extension(path, ".wav") || extension(path, ".ogg") || extension(path, ".mp3")) {
            candidates.push_back(std::move(path));
        } else {
            auto nameStart = path.find_last_of('/') + 1;
            if (path.find('.', nameStart) == path.npos)
                for (auto suffix : {".wav", ".ogg", ".mp3"})
                    candidates.push_back(path + suffix);
        }
    };
    if (key.filename && key.filename <= map.sampleFiles.size())
        add(map.sampleFiles[key.filename - 1]);
    if (key.index > 0 && key.sound <= Sound::SlideWhistle) {
        std::string base = std::string(banks[static_cast<int>(key.bank)]) + "-" + names[static_cast<int>(key.sound)];
        if (key.index > 1)
            add(base + std::to_string(key.index));
        add(base);
    }
    return candidates;
}

bool isSampleFile(const std::string& path)
{
    struct stat info{};
    return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) &&
           info.st_size > 0 && info.st_size <= SamplePcm::maxFileBytes;
}

namespace {

uint32_t littleEndian(const uint8_t* bytes, int width)
{
    uint32_t value = 0;
    for (int i = 0; i < width; ++i)
        value |= uint32_t(bytes[i]) << (8 * i);
    return value;
}

}

bool readWaveSample(const std::string& path, SamplePcm& pcm)
{
    if (!isSampleFile(path))
        return false;
    auto file = std::fopen(path.c_str(), "rb");
    if (!file)
        return false;
    std::vector<uint8_t> bytes(SamplePcm::maxFileBytes + 1);
    auto size = std::fread(bytes.data(), 1, bytes.size(), file);
    bool read = !std::ferror(file);
    std::fclose(file);
    if (!read || size < 12 || size > SamplePcm::maxFileBytes ||
        std::memcmp(bytes.data(), "RIFF", 4) || std::memcmp(bytes.data() + 8, "WAVE", 4))
        return false;
    size_t riff = littleEndian(bytes.data() + 4, 4);
    if (riff < 4 || riff > size - 8)
        return false;

    const uint8_t* data = nullptr;
    uint32_t dataSize = 0;
    unsigned rate = 0, channels = 0, bits = 0, stride = 0;
    for (size_t offset = 12, end = riff + 8; end - offset >= 8;) {
        const auto* header = bytes.data() + offset;
        const auto* body = header + 8;
        size_t count = littleEndian(header + 4, 4);
        offset += 8;
        if (count > end - offset || count + (count & 1) > end - offset)
            return false;
        if (!std::memcmp(header, "fmt ", 4)) {
            if (count < 16 || littleEndian(body, 2) != 1)
                return false;
            channels = littleEndian(body + 2, 2);
            rate = littleEndian(body + 4, 4);
            stride = littleEndian(body + 12, 2);
            bits = littleEndian(body + 14, 2);
        } else if (!std::memcmp(header, "data", 4)) {
            data = body;
            dataSize = count;
        }
        offset += count + (count & 1);
    }
    if (!dataSize || (channels != 1 && channels != 2) || rate < 8000 || rate > 48000 ||
        (bits != 8 && bits != 16 && bits != 24 && bits != 32) ||
        stride != channels * (bits / 8) || dataSize % stride ||
        dataSize / stride > rate * SamplePcm::maxSeconds)
        return false;
    pcm.rate = rate;
    pcm.channels = channels;
    unsigned width = bits / 8;
    pcm.samples.resize(dataSize / width);
    for (auto& sample : pcm.samples) {
        int value = width == 1 ? (*data - 128) * 256 : int(littleEndian(data + width - 2, 2));
        sample = value < 32768 ? value : value - 65536;
        data += width;
    }
    return true;
}

}
