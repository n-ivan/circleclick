#include "graphics/VinylModel.hpp"
#include "graphics/Image.hpp"
#include "graphics/RecordMesh.hpp"
#include <citro3d.h>
#include <array>
#include <cstring>
#include <memory>
#include <new>

namespace practice {
namespace {

struct Vertex {
    float column, row, disparity;
    float u, v;
};

constexpr int paletteSize = 8;
constexpr std::array<std::uint32_t, static_cast<std::size_t>(record::Color::Count)> colors{
    0x09051bff, 0xff007bff, 0x06efffff, 0xfff5deff, 0xfffcffff, 0xe0f5ffff, 0x009ebdff,
};
static_assert(colors.size() <= paletteSize);

}

struct VinylModel::Geometry {
    void* buffer = nullptr;
    const record::Mesh::Index* indices = nullptr;
    int indexCount = 0;
    C3D_Tex palette{};

    ~Geometry()
    {
        if (palette.data)
            C3D_TexDelete(&palette);
        if (buffer)
            linearFree(buffer);
    }
};

VinylModel::VinylModel()
{
    std::unique_ptr<Geometry> storage(new (std::nothrow) Geometry);
    if (!storage || !C3D_TexInit(&storage->palette, paletteSize, paletteSize, GPU_RGBA8))
        return;

    auto mesh = record::makeMesh();
    constexpr std::size_t alignment = 128;
    std::size_t indexOffset = (mesh.vertices.size() * sizeof(Vertex) + alignment - 1) & ~(alignment - 1);
    std::size_t indexBytes = mesh.indices.size() * sizeof(record::Mesh::Index);
    std::size_t size = indexOffset + indexBytes;
    storage->buffer = linearMemAlign(size, alignment);
    if (!storage->buffer)
        return;

    auto pixels = static_cast<std::uint32_t*>(storage->palette.data);
    std::memset(pixels, 0, paletteSize * paletteSize * sizeof(*pixels));
    for (std::size_t i = 0; i < colors.size(); ++i)
        pixels[Image::offset(i, 0, paletteSize)] = colors[i];
    C3D_TexSetFilter(&storage->palette, GPU_NEAREST, GPU_NEAREST);
    C3D_TexFlush(&storage->palette);

    auto vertices = static_cast<Vertex*>(storage->buffer);
    for (const auto& vertex : mesh.vertices) {
        float u = (static_cast<int>(vertex.color) + .5f) / paletteSize;
        new (vertices) Vertex{vertex.position.x, vertex.position.y, record::disparity(vertex.position),
                              u, 1 - .5f / paletteSize};
        ++vertices;
    }
    auto indexBuffer = static_cast<unsigned char*>(storage->buffer) + indexOffset;
    std::memcpy(indexBuffer, mesh.indices.data(), indexBytes);
    storage->indices = reinterpret_cast<const record::Mesh::Index*>(indexBuffer);
    storage->indexCount = static_cast<int>(mesh.indices.size());
    GSPGPU_FlushDataCache(storage->buffer, size);
    geometry = storage.release();
}

VinylModel::~VinylModel()
{
    delete geometry;
}

void VinylModel::draw() const
{
    auto buffers = C3D_GetBufInfo();
    BufInfo_Init(buffers);
    BufInfo_Add(buffers, geometry->buffer, sizeof(Vertex), 2, 0x10);
    C3D_TexBind(0, &geometry->palette);
    C3D_DrawElements(GPU_TRIANGLES, geometry->indexCount, C3D_UNSIGNED_SHORT, geometry->indices);
}

}
