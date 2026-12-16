#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Import
{
inline constexpr char sdImportDirectory[] = "sdmc:/3ds/circleclick/Import";
inline constexpr char sdSongsDirectory[] = "sdmc:/3ds/circleclick/Songs";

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
    std::string songDirectory;
    std::string message;
};

struct SongMetadata
{
    std::string title;
    std::string artist;
    std::size_t chartCount = 0;
    std::vector<std::string> artworkPaths; // Relative to the published song directory.
};

struct ArchiveList
{
    std::vector<std::string> paths;
    std::string error;
};

// Creates the Import directory when missing.
ArchiveList scanArchives(const std::string& importDirectory = sdImportDirectory);

// Call from a worker. Give each invocation its own Progress and join before reading its Result.
// Requested metadata is populated on success and cleared on failure.
Result importArchive(const std::string& archivePath, const std::string& songsDirectory,
                     const Options& options, Progress& progress, SongMetadata* metadata = nullptr);
Result importStream(const std::string& archiveName, const std::string& songsDirectory,
                    std::uint64_t length, const std::function<bool(void*, std::size_t)>& readExact,
                    Progress& progress);
}
