#pragma once

#include "graphics/Image.hpp"
#include <string>
#include <string_view>

namespace practice {

class TextureStore {
    struct Header {
        std::uint32_t version = 1, pathHash = 0, size = 0, modified = 0, sample = 0, checksum = 0;
    } key;

public:
    static constexpr std::size_t pixelCount = Image::textureWidth * Image::textureHeight;
    static constexpr std::size_t legacyBytes = sizeof(Header) + pixelCount * sizeof(std::uint16_t);
    static constexpr std::size_t entryBytes = legacyBytes + sizeof(std::uint64_t);
    static std::string name(std::string_view source);

    TextureStore(const std::string& directory, const std::string& source);
    bool cached(std::uint64_t& used) const;
    bool read(std::uint16_t* pixels, const std::atomic<bool>& cancel) const;
    bool write(const std::uint16_t* pixels, const std::atomic<bool>& cancel, std::uint64_t used) const;
    bool touch(std::uint64_t used) const;
    const std::string& path() const { return filename; }

private:
    std::string filename;
    bool matches(const Header& header) const;
};

}
