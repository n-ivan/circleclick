#include "graphics/TextureStore.hpp"
#include <cstdio>
#include <fcntl.h>
#include <limits>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace practice {
namespace {

constexpr size_t chunk = 16384;

std::uint32_t checksum(const std::uint16_t* pixels)
{
    return crc32(0, reinterpret_cast<const Bytef*>(pixels), TextureStore::pixelCount * sizeof(*pixels));
}

std::uint32_t pathHash(std::string_view source)
{
    return crc32(0, reinterpret_cast<const Bytef*>(source.data()), source.size());
}

}

std::string TextureStore::name(std::string_view source)
{
    char basename[13];
    std::snprintf(basename, sizeof(basename), "%08lx.bin", static_cast<unsigned long>(pathHash(source)));
    return basename;
}

TextureStore::TextureStore(const std::string& directory, const std::string& source)
{
    struct stat info{};
    if (stat(source.c_str(), &info) || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
        std::uint64_t(info.st_size) > std::numeric_limits<std::uint32_t>::max())
        return;
    // FAT timestamps can be coarse or unavailable. Sample the source as well.
    auto file = std::fopen(source.c_str(), "rb");
    if (!file)
        return;
    unsigned char sample[1024];
    auto count = std::fread(sample, 1, sizeof(sample), file);
    std::fclose(file);
    if (!count)
        return;
    key.size = info.st_size;
    key.modified = info.st_mtime;
    key.sample = crc32(0, sample, count);
    key.pathHash = pathHash(source);
    filename = directory + "/" + name(source);
}

bool TextureStore::matches(const Header& header) const
{
    return header.version == key.version && header.pathHash == key.pathHash &&
           header.size == key.size && header.modified == key.modified && header.sample == key.sample;
}

bool TextureStore::cached(std::uint64_t& used) const
{
    if (filename.empty())
        return false;
    auto file = std::fopen(filename.c_str(), "rb");
    if (!file)
        return false;
    struct stat info{};
    Header header;
    bool valid = fstat(fileno(file), &info) == 0 && S_ISREG(info.st_mode) &&
                 (info.st_size == legacyBytes || info.st_size == entryBytes) &&
                 std::fread(&header, sizeof(header), 1, file) == 1 && matches(header);
    used = 0;
    if (valid && info.st_size == entryBytes)
        valid = std::fseek(file, legacyBytes, SEEK_SET) == 0 &&
                std::fread(&used, sizeof(used), 1, file) == 1;
    std::fclose(file);
    return valid;
}

bool TextureStore::read(std::uint16_t* pixels, const std::atomic<bool>& cancel) const
{
    if (filename.empty() || cancel)
        return false;
    auto file = std::fopen(filename.c_str(), "rb");
    if (!file)
        return false;
    Header header;
    bool valid = std::fread(&header, sizeof(header), 1, file) == 1 && matches(header);
    for (size_t i = 0; valid && !cancel && i < pixelCount; i += chunk)
        valid = std::fread(pixels + i, sizeof(*pixels), chunk, file) == chunk;
    std::fclose(file);
    return valid && !cancel && checksum(pixels) == header.checksum;
}

bool TextureStore::write(const std::uint16_t* pixels, const std::atomic<bool>& cancel, std::uint64_t used) const
{
    if (filename.empty() || cancel)
        return false;
    std::string temp = filename + ".tmp";
    int fd = open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0)
        return false;
    auto file = fdopen(fd, "wb");
    if (!file) {
        close(fd);
        unlink(temp.c_str());
        return false;
    }
    Header header = key;
    header.checksum = checksum(pixels);
    bool valid = std::fwrite(&header, sizeof(header), 1, file) == 1;
    for (size_t i = 0; valid && !cancel && i < pixelCount; i += chunk)
        valid = std::fwrite(pixels + i, sizeof(*pixels), chunk, file) == chunk;
    valid = valid && !cancel && std::fwrite(&used, sizeof(used), 1, file) == 1;
    if (std::fclose(file) == 0 && valid && !cancel) {
        // The SD filesystem may refuse to rename over a stale entry.
        if (std::rename(temp.c_str(), filename.c_str()) == 0)
            return true;
        if (unlink(filename.c_str()) == 0 && std::rename(temp.c_str(), filename.c_str()) == 0)
            return true;
    }
    unlink(temp.c_str());
    return false;
}

bool TextureStore::touch(std::uint64_t used) const
{
    auto file = std::fopen(filename.c_str(), "r+b");
    if (!file)
        return false;
    bool valid = std::fseek(file, legacyBytes, SEEK_SET) == 0 &&
                 std::fwrite(&used, sizeof(used), 1, file) == 1;
    return std::fclose(file) == 0 && valid;
}

}
