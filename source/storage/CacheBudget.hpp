#pragma once

namespace practice {

inline constexpr int defaultCacheMiB = 64;

constexpr bool validCacheMiB(int limit)
{
    return limit == 0 || limit == 16 || limit == 32 || limit == 64 || limit == 128 || limit == 256;
}

}
