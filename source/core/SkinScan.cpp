#include "core/SkinScan.hpp"
#include "storage/Paths.hpp"
#include "storage/Skins.hpp"
#include <utility>

namespace practice {

void SkinScan::start()
{
    stop();
    cancel = false;
    worker = threadCreate([](void* context) {
        auto& scan = *static_cast<SkinScan*>(context);
        scan.names = usableSkins(paths::skins, &scan.cancel);
    }, this, 64 * 1024, 0x32, -1, false);
}

void SkinScan::stop()
{
    if (!worker)
        return;
    cancel = true;
    threadJoin(worker, UINT64_MAX);
    threadFree(worker);
    worker = nullptr;
}

std::optional<std::vector<std::string>> SkinScan::take()
{
    // A timeout is a positive result code, so compare with zero.
    if (!worker || threadJoin(worker, 0) != 0)
        return {};
    threadFree(worker);
    worker = nullptr;
    return std::exchange(names, {});
}

}
