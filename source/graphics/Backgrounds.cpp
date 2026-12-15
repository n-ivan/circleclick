#include "graphics/Backgrounds.hpp"
#include "graphics/Image.hpp"
#include "core/Application.hpp"
#include <cstring>

namespace practice {

Backgrounds::~Backgrounds()
{
    if (worker) {
        threadJoin(worker, UINT64_MAX);
        threadFree(worker);
    }
    for (auto& slot : slots)
        if (slot.texture.data)
            C3D_TexDelete(&slot.texture);
}

void Backgrounds::load(Slot& slot, const std::string& path)
{
    slot.ready = false;
    slot.path = path;
    if (!slot.texture.data && !C3D_TexInit(&slot.texture, Image::textureWidth, Image::textureHeight, GPU_RGB565))
        return;
    C3D_TexSetFilter(&slot.texture, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&slot.texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    pending = &slot;
    worker = threadCreate([](void* context) {
        auto& cache = *static_cast<Backgrounds*>(context);
        auto& slot = *cache.pending;
        auto pixels = static_cast<std::uint16_t*>(slot.texture.data);
        std::memset(pixels, 0, Image::textureWidth * Image::textureHeight * sizeof(*pixels));
        cache.decoded = Image::decode(slot.path.c_str(), pixels);
    }, this, 128 * 1024, 0x32, -1, false);
}

void Backgrounds::update(const Application& app)
{
    if (worker) {
        if (threadJoin(worker, 0) != 0)
            return;
        threadFree(worker);
        worker = nullptr;
        if (decoded) {
            C3D_TexFlush(&pending->texture);
            pending->ready = true;
        }
    }
    const auto& menu = app.menu;
    if (menu.page != Page::Library || menu.groups.empty() || menu.pulse > 4)
        return;
    const std::string* visible[3]{};
    int count = 0;
    auto add = [&](int index) {
        const auto& group = menu.groups[index];
        const auto& path = app.songs[group.first + group.difficulty].background;
        if (!path.empty())
            visible[count++] = &path;
    };
    add(menu.song);
    for (int index = menu.firstRow(); index < menu.firstRow() + 3 && index < int(menu.groups.size()); ++index)
        if (index != menu.song)
            add(index);
    for (int index = 0; index < count; ++index) {
        const auto& path = *visible[index];
        if (std::any_of(std::begin(slots), std::end(slots), [&](const Slot& slot) { return slot.path == path; }))
            continue;
        for (auto& slot : slots) {
            if (std::none_of(visible, visible + count, [&](const auto* name) { return *name == slot.path; })) {
                load(slot, path);
                return;
            }
        }
    }
}

C2D_Image Backgrounds::get(const std::string& path)
{
    for (auto& slot : slots)
        if (slot.ready && slot.path == path)
            return {&slot.texture, &region};
    return {};
}

}
