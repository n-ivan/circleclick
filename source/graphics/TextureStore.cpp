#include "graphics/TextureStore.hpp"
#include <cstdio>
#include <sys/stat.h>
#include <zlib.h>
#ifdef __3DS__
#include <3ds.h>
#endif

namespace practice {
namespace {

constexpr size_t pixelCount = Image::textureWidth * Image::textureHeight;
constexpr size_t chunk = 16384;

std::uint32_t checksum(const std::uint16_t* pixels)
{
    return crc32(0, reinterpret_cast<const Bytef*>(pixels), pixelCount * sizeof(*pixels));
}

bool roomForTexture()
{
#ifdef __3DS__
    FS_ArchiveResource sd{};
    if (R_FAILED(FSUSER_GetSdmcArchiveResource(&sd)))
        return false;
    return std::uint64_t(sd.freeClusters) * sd.clusterSize >= 17 * 1024 * 1024;
#else
    return true;
#endif
}

}

TextureStore::TextureStore(const std::string& root, const std::string& source)
{
    struct stat info{};
    if (stat(source.c_str(), &info) || info.st_size <= 0)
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
    key.pathHash = crc32(0, reinterpret_cast<const Bytef*>(source.data()), source.size());
    char name[24];
    std::snprintf(name, sizeof(name), "/%08lx.bin", static_cast<unsigned long>(key.pathHash));
    directory = root + "/cache/backgrounds";
    filename = directory + name;
}

bool TextureStore::cached() const
{
    struct stat info{};
    return !filename.empty() && stat(filename.c_str(), &info) == 0 &&
           info.st_size == sizeof(Header) + pixelCount * sizeof(std::uint16_t);
}

bool TextureStore::read(std::uint16_t* pixels, const std::atomic<bool>& cancel) const
{
    if (filename.empty() || cancel)
        return false;
    auto file = std::fopen(filename.c_str(), "rb");
    if (!file)
        return false;
    Header header;
    bool valid = std::fread(&header, sizeof(header), 1, file) == 1 &&
                 header.version == key.version && header.pathHash == key.pathHash &&
                 header.size == key.size && header.modified == key.modified && header.sample == key.sample;
    for (size_t i = 0; valid && !cancel && i < pixelCount; i += chunk)
        valid = std::fread(pixels + i, sizeof(*pixels), chunk, file) == chunk;
    std::fclose(file);
    return valid && !cancel && checksum(pixels) == header.checksum;
}

bool TextureStore::write(const std::uint16_t* pixels, const std::atomic<bool>& cancel) const
{
    if (filename.empty() || cancel || !roomForTexture())
        return false;
    std::string temp = filename + ".tmp";
    auto file = std::fopen(temp.c_str(), "wb");
    if (!file) {
        mkdir(directory.substr(0, directory.rfind('/')).c_str(), 0777);
        mkdir(directory.c_str(), 0777);
        file = std::fopen(temp.c_str(), "wb");
    }
    if (!file)
        return false;
    Header header = key;
    header.checksum = checksum(pixels);
    bool valid = std::fwrite(&header, sizeof(header), 1, file) == 1;
    for (size_t i = 0; valid && !cancel && i < pixelCount; i += chunk)
        valid = std::fwrite(pixels + i, sizeof(*pixels), chunk, file) == chunk;
    if (std::fclose(file) == 0 && valid && !cancel) {
        // The SD filesystem may refuse to rename over a stale entry.
        if (std::rename(temp.c_str(), filename.c_str()) == 0)
            return true;
        if (std::remove(filename.c_str()) == 0 && std::rename(temp.c_str(), filename.c_str()) == 0)
            return true;
    }
    std::remove(temp.c_str());
    return false;
}

}
