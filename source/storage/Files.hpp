#pragma once

#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <sys/stat.h>

namespace files {

struct Closer {
    void operator()(std::FILE* file) const { std::fclose(file); }
};

using File = std::unique_ptr<std::FILE, Closer>;

// Other covers links, special files and paths that could not be checked.
enum class Kind { Missing, File, Directory, Other };

// Like stat, but reports a link itself instead of following it.
int status(const std::string& path, struct stat& info);

// Fills info only when the path exists.
Kind kind(const std::string& path, struct stat* info = nullptr);

// Visits each name except "." and "..". Returning false from visit stops early without
// counting as an error. The result says whether the directory could be read.
bool entries(const std::string& directory, const std::function<bool(std::string_view)>& visit);

struct Entry {
    std::string_view name;
    Kind kind;
    std::uint64_t bytes; // Zero unless this is a file.
};

// Like entries, but includes each item's type and size. The console reads these with the names,
// which avoids a slow SD lookup for every file.
bool list(const std::string& directory, const std::function<bool(const Entry&)>& visit);

// Creates missing parents too. An existing link is refused.
bool ensureDirectory(std::string path);

// Deletes a regular file. A missing file counts as success.
bool discard(const std::string& path);

// Where replace keeps the pending and previous versions of a file.
std::string pendingPath(const std::string& path);
std::string backupPath(const std::string& path);

// Installs the pending file at path. FAT cannot rename over an existing file, so the current
// one is moved to the backup first, or deleted if keepCurrent is false. After an interruption
// or failure, readers can fall back to the backup.
bool replace(const std::string& path, bool keepCurrent = true);

}
