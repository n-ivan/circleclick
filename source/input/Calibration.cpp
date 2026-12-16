#include "input/Calibration.hpp"
#include <algorithm>

namespace practice {

void Calibration::start(std::uint64_t now)
{
    *this = {};
    active = true;
    startTime = now;
}

bool Calibration::update(std::uint64_t now, bool tap)
{
    if (!active || ready())
        return false;
    int elapsed = int(now - startTime);
    bool click = elapsed / interval != beat;
    beat = elapsed / interval;
    phase = elapsed % interval;
    int nearest = (elapsed + interval / 2) / interval;
    // Give two lead-in beats and count only one tap per beat.
    if (tap && nearest >= 3 && nearest != lastTap) {
        lastTap = nearest;
        samples[count++] = elapsed - nearest * interval;
        if (ready()) {
            std::sort(samples.begin(), samples.end());
            offset = (samples[required / 2 - 1] + samples[required / 2]) / 2;
        }
    }
    return click;
}

}
