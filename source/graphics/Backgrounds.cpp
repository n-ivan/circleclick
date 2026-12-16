#include "graphics/Backgrounds.hpp"
#include "graphics/TextureStore.hpp"
#include "core/Application.hpp"
#include <cstring>

namespace practice {

Backgrounds::~Backgrounds()
{
    if (worker) {
        cancel = true;
        threadJoin(worker, UINT64_MAX);
        threadFree(worker);
    }
    for (auto& slot : slots)
        if (slot.texture.data)
            C3D_TexDelete(&slot.texture);
}

void Backgrounds::load(const std::string& path)
{
    pending = queue.reserve(path);
    if (pending < 0)
        return;
    auto& slot = slots[pending];
    slot.ready = false;
    if (!slot.texture.data && !C3D_TexInit(&slot.texture, Image::textureWidth, Image::textureHeight, GPU_RGB565))
        return;
    C3D_TexSetFilter(&slot.texture, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&slot.texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    cancel = false;
    decoded = false;
    worker = threadCreate([](void* context) {
        auto& cache = *static_cast<Backgrounds*>(context);
        auto pixels = static_cast<std::uint16_t*>(cache.slots[cache.pending].texture.data);
        const auto& source = cache.queue.path(cache.pending);
        TextureStore store("sdmc:/3ds/circleclick", source);
        if (store.read(pixels, cache.cancel)) {
            cache.decoded = true;
            return;
        }
        if (cache.cancel)
            return;
        std::memset(pixels, 0, Image::textureWidth * Image::textureHeight * sizeof(*pixels));
        if (Image::decode(source.c_str(), pixels, &cache.cancel)) {
            // After publication the worker only reads this texture. Drawing
            // can start before the SD write finishes.
            cache.decoded = true;
            store.write(pixels, cache.cancel);
        }
    }, this, 128 * 1024, 0x32, -1, false);
}

void Backgrounds::update(const Application& app)
{
    if (app.loading)
        queue.select(app.selected.background);
    else
        queue.plan(app.menu, app.songs);
    if (worker) {
        bool finished = threadJoin(worker, 0) == 0;
        if (decoded && !slots[pending].ready) {
            C3D_TexFlush(&slots[pending].texture);
            slots[pending].ready = true;
        }
        if (!finished) {
            if (queue.obsolete(pending) && (!decoded || queue.next()))
                cancel = true;
            return;
        }
        threadFree(worker);
        worker = nullptr;
        if (!decoded && cancel)
            queue.discard(pending);
    }
    if (auto path = queue.next())
        load(*path);
}

bool Backgrounds::settled(const std::string& path) const
{
    int index = queue.find(path);
    return path.empty() || (index >= 0 && (slots[index].ready || !worker || pending != index));
}

C2D_Image Backgrounds::get(const std::string& path)
{
    int index = queue.find(path);
    if (index < 0 || !slots[index].ready)
        return {};
    queue.touch(index);
    return {&slots[index].texture, &region};
}

}
