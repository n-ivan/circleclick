#include "graphics/Backgrounds.hpp"
#include "graphics/TextureStore.hpp"
#include "core/Application.hpp"
#include <algorithm>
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

void Backgrounds::load(const std::string& path, bool idle)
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
    warming = idle;
    skipped = false;
    cancel = false;
    decoded = false;
    worker = threadCreate([](void* context) {
        auto& cache = *static_cast<Backgrounds*>(context);
        auto pixels = static_cast<std::uint16_t*>(cache.slots[cache.pending].texture.data);
        const auto& source = cache.queue.path(cache.pending);
        TextureStore store("sdmc:/3ds/circleclick", source);
        if (cache.warming && store.cached()) {
            cache.skipped = true;
            return;
        }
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
    bool library = app.menu.page == Page::Library && !app.menu.groups.empty();
    if (!library)
        queue.fade = {};
    service(app);
    if (library) {
        const auto& path = app.songs[app.menu.selected()].background;
        int slot = queue.find(path);
        bool ready = slot >= 0 && slots[slot].ready;
        queue.fade.advance(ready ? slot : -1, !settled(path));
    }
}

void Backgrounds::service(const Application& app)
{
    const auto& menu = app.menu;
    bool home = menu.page == Page::Home && !menu.groups.empty();
    bool idle = home && !menu.pulse && (app.controls.menuMusicPaused || !app.audio.available() ||
                                       (app.menuPlaying() && !app.music.clock.underruns));
    idleFrames = idle ? std::min(idleFrames + 1, 120) : 0;
    if (app.loading)
        queue.select(app.selected.background);
    else if (home && menu.age < 20)
        queue.select({});
    else
        queue.plan(menu, app.songs);
    if (worker) {
        bool finished = threadJoin(worker, 0) == 0;
        if (decoded && !slots[pending].ready) {
            C3D_TexFlush(&slots[pending].texture);
            slots[pending].ready = true;
        }
        if (!finished) {
            if (warming && idle && !queue.next())
                return;
            if (queue.obsolete(pending) && (!decoded || queue.next()))
                cancel = true;
            return;
        }
        threadFree(worker);
        worker = nullptr;
        if (skipped || (!decoded && cancel))
            queue.discard(pending);
    }
    if (auto path = queue.next()) {
        load(*path);
    } else if (idleFrames >= 120 && idleIndex < app.songs.size()) {
        const auto& path = app.songs[idleIndex++].background;
        if (!path.empty() && queue.find(path) < 0) {
            idleFrames = 60;
            load(path, true);
        }
    }
}

bool Backgrounds::settled(const std::string& path) const
{
    int index = queue.find(path);
    return path.empty() || (index >= 0 && (slots[index].ready || !worker || pending != index));
}

C2D_Image Backgrounds::preview(bool previous)
{
    int slot = previous ? queue.fade.previous : queue.fade.current;
    if (slot < 0)
        return {};
    queue.touch(slot);
    return {&slots[slot].texture, &region};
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
