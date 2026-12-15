#pragma once

#include "beatmap/Beatmap.hpp"

namespace practice {

bool extension(const std::string& path, const char* suffix);
std::string relativeFile(const std::string& folder, std::string name);
std::vector<Beatmap> scanSongs(const char* root);

}
