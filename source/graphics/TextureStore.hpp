#pragma once

#include "graphics/Image.hpp"
#include <string>

namespace practice {

class TextureStore {
public:
    explicit TextureStore(const std::string& root, const std::string& source);
    bool cached() const;
    bool read(std::uint16_t* pixels, const std::atomic<bool>& cancel) const;
    bool write(const std::uint16_t* pixels, const std::atomic<bool>& cancel) const;
    const std::string& path() const { return filename; }

private:
    std::string directory, filename;
    struct Header {
        std::uint32_t version = 1, pathHash = 0, size = 0, modified = 0, sample = 0, checksum = 0;
    } key;
};

}
