#pragma once

#include <array>
#include <cstdint>

namespace practice::home {

// Columns follow the train face and the two overhead wire supports.
inline constexpr std::array columns{0, 14, 27, 39, 47, 55, 63, 69, 73, 82, 91, 104, 120,
                                    140, 164, 190, 220, 250, 280, 310, 340, 370, 400};
inline constexpr std::array rows{0, 25, 43, 65, 85, 104, 114, 120, 130, 141, 150, 160,
                                168, 174, 179, 182, 186, 190, 195, 200, 206, 214, 240};
inline constexpr float recordDepth = .55f;
inline constexpr float faceDepth = -1.5f;
inline constexpr float margin = 6;

float disparity(float column, float row);
int letterAlpha(int column, int row, std::uint32_t rgba);

}
