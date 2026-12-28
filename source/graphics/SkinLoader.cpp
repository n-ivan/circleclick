#include "graphics/SkinLoader.hpp"
#include "storage/Paths.hpp"
#include <utility>

namespace practice {

void SkinLoader::suspend()
{
    if (!worker)
        return;
    cancel = true;
    threadJoin(worker, UINT64_MAX);
    threadFree(worker);
    worker = nullptr;
}

std::optional<SkinArt> SkinLoader::take()
{
    return std::exchange(finished, std::nullopt);
}

void SkinLoader::update(const std::string& wanted)
{
    if (worker) {
        if (loading != wanted)
            cancel = true;
        // A timeout is a positive result code, so compare with zero.
        if (threadJoin(worker, 0) != 0)
            return;
        threadFree(worker);
        worker = nullptr;
        if (!cancel) {
            current = loading;
            known = true;
            failed = !loaded;
            finished = failed ? SkinArt{} : std::move(art);
            art = {};
        }
    }
    if (settled(wanted))
        return;
    cancel = false;
    loading = wanted;
    if (!wanted.empty()) {
        worker = threadCreate([](void* context) {
            auto& loader = *static_cast<SkinLoader*>(context);
            loader.loaded = loader.art.load(paths::skins + "/" + loader.loading, &loader.cancel);
        }, this, 64 * 1024, 0x32, -1, false);
        if (worker)
            return;
    }
    current = wanted;
    known = true;
    failed = !wanted.empty();
    finished = SkinArt{};
}

}
