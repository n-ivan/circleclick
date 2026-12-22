#pragma once

namespace practice {

// The benchmark is for hardware checks. Build with `make BENCHMARK=1` to show it.
#ifdef CIRCLECLICK_BENCHMARK
inline constexpr bool benchmarkBuild = true;
#else
inline constexpr bool benchmarkBuild = false;
#endif

}
