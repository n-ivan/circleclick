#pragma once

#include "beatmap/Beatmap.hpp"

namespace practice {

struct SamplePcm {
    static constexpr int maxFileBytes = 512 * 1024;
    static constexpr int maxSeconds = 2;
    int rate = 0;
    int channels = 0;
    std::vector<int16_t> samples;
};

std::vector<std::string> customSamplePaths(const Beatmap& map, const SampleKey& key);
bool readWaveSample(const std::string& path, SamplePcm& pcm);
bool isSampleFile(const std::string& path);

}
