#pragma once

#include "beatmap/Beatmap.hpp"

namespace practice {

bool extension(const std::string& path, const char* suffix);
std::string relativeFile(const std::string& folder, std::string name);
std::vector<Beatmap> scanSongs(const char* root);
// Replaces one song folder's charts with those on disk, giving the same list as scanSongs.
void rescanSong(std::vector<Beatmap>& songs, const std::string& root, const std::string& folder);

}
