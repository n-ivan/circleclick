#pragma once

#include "graphics/TextureStore.hpp"
#include <map>
#include <vector>

namespace practice {

class ArtworkCache {
public:
    struct Space {
        std::uint64_t freeBytes;
        std::uint64_t allocationUnit;
    };
    using SpaceQuery = Space (*)(const std::string& root);

    static constexpr std::uint64_t reserveBytes = 16 * 1024 * 1024;
    explicit ArtworkCache(std::string root, SpaceQuery query = diskSpace);
    bool manage(int limitMiB, bool clear, const std::vector<std::string_view>& sources);
    bool hasWarmSpace() const { return indexed && entries.size() < capacity; }
    bool canWarm(const std::string& source) const;
    bool read(const std::string& source, std::uint16_t* pixels, const std::atomic<bool>& cancel);
    bool write(const std::string& source, const std::uint16_t* pixels, const std::atomic<bool>& cancel, bool idle);

private:
    struct Entry {
        std::uint64_t used;
        std::int64_t modified;
        bool hasRecency;
    };
    using Entries = std::map<std::string, Entry>;
    std::string root, directory;
    SpaceQuery query;
    Entries entries;
    std::size_t capacity = 0;
    std::uint64_t clock = 0;
    bool indexed = false;

    static Space diskSpace(const std::string& root);
    bool roomForEntry() const;
    bool erase(Entries::iterator entry);
    bool trim(std::size_t count, const std::atomic<bool>& cancel);
};

}
