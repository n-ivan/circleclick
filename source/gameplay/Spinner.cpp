#include "gameplay/Spinner.hpp"
#include <cmath>

namespace practice {

static constexpr float revolution = 6.283185307f;

void Spinner::begin(int duration, float difficulty)
{
    *this = Spinner{};
    float level = std::clamp(difficulty, 0.f, 10.f);
    float clearRpm = level < 5 ? 90 + 12 * level : 150 + 15 * (level - 5);
    float fullRpm = level < 5 ? 250 + 26 * level : 380 + 10 * (level - 5);
    required = std::max(1, int(clearRpm * duration / 60000.0 + .0001));
    maxBonus = std::max(0, int(fullRpm * duration / 60000.0 + .0001) - required - 2);
}

bool Spinner::sample(int time, Point cursor, bool engaged)
{
    if (!engaged || distanceSquared(cursor, center) < 24.f * 24.f) {
        tracking = false;
        return false;
    }
    float angle = std::atan2(cursor.vertical - center.vertical, cursor.horizontal - center.horizontal);
    int elapsed = time - lastTime;
    if (tracking && elapsed > 0 && elapsed <= 100) {
        float delta = std::remainder(angle - previous, revolution);
        float limit = revolution * .008f * elapsed;
        partial += std::clamp(delta, -limit, limit);
    }
    previous = angle;
    lastTime = time;
    tracking = true;
    if (std::abs(partial) < revolution - .00001f)
        return false;
    partial -= std::copysign(revolution, partial);
    ++turns;
    return true;
}

float Spinner::progress() const
{
    return std::min(1.f, (turns + std::abs(partial) / revolution) / required);
}

int Spinner::bonus() const
{
    return std::clamp(turns - required - 2, 0, maxBonus) * 1000;
}

}
