// Encode one canvas frame directly in PICA200 ETC1 texture order. Individual
// mode gives each half-block its own RGB444 base and intensity table.
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <initializer_list>

namespace {
using namespace std;
uint8_t rgba[512 * 256 * 4];
uint64_t blocks[512 * 256 / 16];
constexpr int levels[8][2] = {{2,8}, {5,17}, {9,29}, {13,42}, {18,60}, {24,80}, {33,106}, {47,183}};

uint64_t encode(int x, int y, int width)
{
    int best = numeric_limits<int>::max();
    uint64_t result = 0;
    for (int flip = 0; flip < 2; ++flip) {
        uint64_t bits = uint64_t(flip) << 32;
        int error = 0;
        for (int half = 0; half < 2; ++half) {
            int sum[3]{};
            int light[8], index[8];
            for (int i = 0; i < 8; ++i) {
                int a = half * 2 + i / 4, b = i % 4;
                int dx = flip ? b : a, dy = flip ? a : b;
                const auto* p = rgba + 4 * ((y + dy) * width + x + dx);
                for (int c = 0; c < 3; ++c)
                    sum[c] += p[c];
                index[i] = dx * 4 + dy;
                light[i] = p[0] + p[1] + p[2];
            }
            int base = 0;
            for (int c = 0; c < 3; ++c) {
                int value = (sum[c] + 68) / 136;
                bits |= uint64_t(value) << (60 - 8 * c - 4 * half);
                int channel = value * 17;
                base += channel;
                error += 3 * channel * (8 * channel - 2 * sum[c]);
            }
            // A modifier offsets all three channels equally. Select the nearest
            // offset to the mean residual, then minimize squared RGB error.
            int minimum = numeric_limits<int>::max();
            uint64_t selectors = 0;
            for (int t = 0; t < 8; ++t) {
                int cost = 0;
                uint32_t mask = 0;
                for (int i = 0; i < 8; ++i) {
                    int delta = light[i] - base;
                    int large = 2 * abs(delta) > 3 * (levels[t][0] + levels[t][1]);
                    int diff = abs(delta) - 3 * levels[t][large];
                    cost += diff * diff;
                    mask |= (uint32_t(large) | (uint32_t(delta < 0) << 16)) << index[i];
                }
                if (cost < minimum) {
                    minimum = cost;
                    selectors = mask | (uint64_t(t) << (37 - half * 3));
                }
            }
            bits |= selectors;
            // Account for chroma variance when comparing the two partitions.
            error += minimum - base * (8 * base - 2 * (sum[0] + sum[1] + sum[2]));
        }
        if (error < best) {
            best = error;
            result = bits;
        }
    }
    return result;
}
}

extern "C" void* cc_pixels() { return rgba; }

extern "C" void* cc_encode(int layout)
{
    int width = layout == 2 ? 400 : layout == 1 ? 512 : 256;
    int height = width == 400 ? 240 : width / 2;
    auto out = blocks;
    for (int y = 0; y < height; y += 8)
        for (int x = 0; x < width; x += 8)
            for (int dy : {0, 4})
                for (int dx : {0, 4})
                    *out++ = encode(x + dx, y + dy, width);
    return blocks;
}
