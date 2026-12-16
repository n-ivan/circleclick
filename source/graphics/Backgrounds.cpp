#include "graphics/Backgrounds.hpp"
#include "core/Application.hpp"
#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

namespace practice {

Backgrounds::~Backgrounds()
{
    suspend();
    for (auto& slot : slots)
        if (slot.texture.data)
            C3D_TexDelete(&slot.texture);
}

void Backgrounds::suspend()
{
    if (worker) {
        cancel = true;
        threadJoin(worker, UINT64_MAX);
        threadFree(worker);
        worker = nullptr;
    }
    pending = -1;
    queue = {};
    for (auto& slot : slots)
        slot.ready = false;
    idleIndex = 0;
    idleFrames = 0;
}

bool Backgrounds::manageCache(const std::vector<Beatmap>& songs, int limitMiB, bool clear)
{
    suspend();
    std::vector<std::string_view> sources;
    if (limitMiB && !clear) {
        sources.reserve(songs.size());
        for (const auto& song : songs)
            if (!song.background.empty())
                sources.push_back(song.background);
    }
    return disk.manage(limitMiB, clear, sources);
}

void Backgrounds::load(const std::string& path)
{
    int index = queue.reserve(path);
    if (index < 0)
        return;
    auto& slot = slots[index];
    slot.ready = false;
    if (!slot.texture.data && !C3D_TexInit(&slot.texture, Image::textureWidth, Image::textureHeight, GPU_RGB565))
        return;
    C3D_TexSetFilter(&slot.texture, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&slot.texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    startWorker(path, index);
}

void Backgrounds::startWorker(const std::string& path, int slot)
{
    source = path;
    pending = slot;
    cancel = false;
    decoded = false;
    worker = threadCreate([](void* context) {
        static_cast<Backgrounds*>(context)->decode();
    }, this, 128 * 1024, 0x32, -1, false);
}

void Backgrounds::decode()
{
    if (pending < 0) {
        if (cancel || !disk.canWarm(source))
            return;
        std::unique_ptr<std::uint16_t[]> scratch(new (std::nothrow) std::uint16_t[TextureStore::pixelCount]{});
        if (scratch && Image::decode(source.c_str(), scratch.get(), &cancel))
            disk.write(source, scratch.get(), cancel, true);
        return;
    }

    auto pixels = static_cast<std::uint16_t*>(slots[pending].texture.data);
    if (disk.read(source, pixels, cancel)) {
        decoded = true;
        return;
    }
    if (cancel)
        return;
    std::memset(pixels, 0, TextureStore::pixelCount * sizeof(*pixels));
    if (Image::decode(source.c_str(), pixels, &cancel)) {
        // The worker only reads the texture after publishing it for drawing.
        decoded = true;
        disk.write(source, pixels, cancel, false);
    }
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
        if (pending >= 0 && decoded && !slots[pending].ready) {
            C3D_TexFlush(&slots[pending].texture);
            slots[pending].ready = true;
        }
        if (!finished) {
            if (pending < 0 ? !idle || queue.next() : queue.obsolete(pending))
                cancel = true;
            return;
        }
        threadFree(worker);
        worker = nullptr;
        if (pending >= 0 && !decoded && cancel)
            queue.discard(pending);
        pending = -1;
    }
    if (auto path = queue.next()) {
        load(*path);
    } else if (idleFrames >= 120 && idleIndex < app.songs.size() && disk.hasWarmSpace()) {
        const auto& path = app.songs[idleIndex++].background;
        idleFrames = 60;
        if (!path.empty())
            startWorker(path, -1);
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
