#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Import
{
struct Options
{
    bool skipVideo = false;
    bool skipStoryboard = false;
};

enum class Phase { Idle, Inspecting, Extracting, Publishing, Finished };

struct Progress
{
    static constexpr std::uint32_t total = 10000;

    std::atomic<Phase> phase{Phase::Idle};
    std::atomic<std::uint32_t> completed{0};
    std::atomic<bool> cancelRequested{false};
    const std::atomic<bool>* sessionStop = nullptr;

    bool cancelled() const { return cancelRequested || (sessionStop && *sessionStop); }
};

enum class Status { Imported, Duplicate, Cancelled, Failed };

struct Result
{
    Status status = Status::Failed;
    std::string songDirectory; // The skin's folder for an .osk archive.
    std::string message;
};

struct SongMetadata
{
    std::string title;
    std::string artist; // The author for a skin.
    std::size_t chartCount = 0;
    std::vector<std::string> artworkPaths, videoPaths; // Relative to the published song directory.
};

struct ArchiveList
{
    std::vector<std::string> paths;
    std::string error;
};

// Matches only the folder names that an import creates inside Songs while extracting.
bool isStagingFolder(std::string_view name);

// Skins are .osk archives. Everything else is treated as a song.
bool isSkin(std::string_view archive);

// Lists .osz and .osk archives. Creates the Import directory when missing.
ArchiveList scanArchives(const std::string& importDirectory);

// Call from a worker. Give each invocation its own Progress and join before reading its Result.
// Requested metadata is populated on success and cleared on failure.
// Songs and skins publish into the directory given, so pass the one that matches the archive.
Result importArchive(const std::string& archivePath, const std::string& songsDirectory,
                     const Options& options, Progress& progress, SongMetadata* metadata = nullptr);
Result importStream(const std::string& archiveName, const std::string& songsDirectory,
                    std::uint64_t length, const std::function<bool(void*, std::size_t)>& readExact,
                    Progress& progress);
}
