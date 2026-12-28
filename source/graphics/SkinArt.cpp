#include "graphics/SkinArt.hpp"
#include "graphics/HitArt.hpp"
#include "graphics/Image.hpp"
#include "storage/Files.hpp"
#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <cstdlib>
#include <memory>
#include <png.h>

namespace practice {
namespace {

struct Pixel {
    float red = 0, green = 0, blue = 0, alpha = 0; // Colour is multiplied by alpha.
};

struct Picture {
    struct Free { void operator()(unsigned char* bytes) const { std::free(bytes); } };
    std::unique_ptr<unsigned char, Free> bytes;
    int columns = 0, rows = 0;
    float density = 1;

    explicit operator bool() const { return bytes != nullptr; }
    float width() const { return columns / density; }
    float height() const { return rows / density; }
};

// Plenty for "@2x" art. Anything larger would need more memory than an original 3DS can spare.
constexpr unsigned largest = 1024;

unsigned char* readPng(FILE* file, int& columns, int& rows)
{
    auto decoder = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!decoder)
        return nullptr;
    auto info = png_create_info_struct(decoder);
    // Set after setjmp and read after a longjmp, so they must stay out of registers.
    unsigned char* volatile bytes = nullptr;
    png_bytep* volatile lines = nullptr;
    if (!info || setjmp(png_jmpbuf(decoder))) {
        png_destroy_read_struct(&decoder, &info, nullptr);
        std::free(bytes);
        std::free(lines);
        return nullptr;
    }
    png_init_io(decoder, file);
    png_set_user_limits(decoder, largest, largest);
    png_read_info(decoder, info);
    const auto width = png_get_image_width(decoder, info), height = png_get_image_height(decoder, info);
    png_set_expand(decoder);
    png_set_strip_16(decoder);
    png_set_gray_to_rgb(decoder);
    png_set_filler(decoder, 255, PNG_FILLER_AFTER);
    png_set_interlace_handling(decoder);
    png_read_update_info(decoder, info);
    if (png_get_rowbytes(decoder, info) != width * 4)
        png_error(decoder, "Invalid RGBA stride");
    bytes = static_cast<unsigned char*>(std::malloc(std::size_t(width) * height * 4));
    lines = static_cast<png_bytep*>(std::malloc(height * sizeof(png_bytep)));
    if (!bytes || !lines)
        png_error(decoder, "Out of memory");
    for (png_uint_32 row = 0; row < height; ++row)
        lines[row] = bytes + std::size_t(row) * width * 4;
    png_read_image(decoder, lines);
    png_destroy_read_struct(&decoder, &info, nullptr);
    std::free(lines);
    columns = width;
    rows = height;
    return bytes;
}

Picture open(const SkinImage& image)
{
    Picture picture;
    files::File file(image.path.empty() ? nullptr : std::fopen(image.path.c_str(), "rb"));
    if (file)
        picture.bytes.reset(readPng(file.get(), picture.columns, picture.rows));
    picture.density = image.density;
    return picture;
}

struct Canvas {
    int columns, rows;
    std::vector<Pixel> pixels;
    Canvas(int columns, int rows) : columns(columns), rows(rows), pixels(columns * rows) {}
    Pixel& at(int x, int y) { return pixels[y * columns + x]; }
};

// Averages the area under each pixel, since most skin art shrinks to a third of its size.
// The picture's top left corner lands at (left, top), and one skin pixel covers scale pixels.
Canvas sample(const Picture& picture, int columns, int rows, float left, float top, float scale)
{
    Canvas canvas(columns, rows);
    const float step = picture.density / scale;
    for (int y = 0; y < rows; ++y) {
        const float y0 = std::max(0.f, (y - top) * step), y1 = std::min(float(picture.rows), (y + 1 - top) * step);
        for (int x = 0; x < columns; ++x) {
            const float x0 = std::max(0.f, (x - left) * step), x1 = std::min(float(picture.columns), (x + 1 - left) * step);
            Pixel sum;
            for (int row = int(y0); row < y1; ++row) {
                const float high = std::min(y1, row + 1.f) - std::max(y0, float(row));
                for (int column = int(x0); column < x1; ++column) {
                    const auto* rgba = picture.bytes.get() + (std::size_t(row) * picture.columns + column) * 4;
                    const float weight = high * (std::min(x1, column + 1.f) - std::max(x0, float(column))) * rgba[3] / 255.f;
                    sum.red += rgba[0] * weight;
                    sum.green += rgba[1] * weight;
                    sum.blue += rgba[2] * weight;
                    sum.alpha += weight;
                }
            }
            const float area = step * step;
            canvas.at(x, y) = {sum.red / area, sum.green / area, sum.blue / area, std::min(1.f, sum.alpha / area)};
        }
    }
    return canvas;
}

// Centres the picture on a square tile whose radius matches the built-in art.
Canvas centred(const Picture& picture, int size, float span, bool corner = false)
{
    const float scale = size / (2 * span);
    const float left = size * .5f - (corner ? 0 : picture.width() * .5f * scale);
    const float top = size * .5f - (corner ? 0 : picture.height() * .5f * scale);
    return sample(picture, size, size, left, top, scale);
}

float light(const Pixel& pixel)
{
    return pixel.alpha > 0 ? std::min(1.f, (.299f * pixel.red + .587f * pixel.green + .114f * pixel.blue) / (255 * pixel.alpha)) : 0;
}

Pixel over(const Pixel& front, const Pixel& back)
{
    const float rest = 1 - front.alpha;
    return {front.red + back.red * rest, front.green + back.green * rest, front.blue + back.blue * rest,
            front.alpha + back.alpha * rest};
}

std::uint32_t packed(const Pixel& pixel)
{
    const auto channel = [&](float value) {
        return std::uint32_t(std::clamp(std::lround(value / std::max(pixel.alpha, 1e-6f)), 0L, 255L));
    };
    return channel(pixel.red) << 24 | channel(pixel.green) << 16 | channel(pixel.blue) << 8 |
           std::uint32_t(std::lround(pixel.alpha * 255));
}

// Leaves a clear edge for linear filtering. Clear pixels borrow a neighbour's colour, or the
// filter would blend outlines towards black.
void store(std::vector<std::uint32_t>& pixels, int left, int top, Canvas& canvas)
{
    for (int y = 0; y < canvas.rows; ++y) {
        for (int x = 0; x < canvas.columns; ++x) {
            auto pixel = canvas.at(x, y);
            const bool edge = !x || !y || x == canvas.columns - 1 || y == canvas.rows - 1;
            if (edge || pixel.alpha < .5f / 255) {
                Pixel near;
                for (int row = std::max(0, y - 1); row <= std::min(canvas.rows - 1, y + 1); ++row)
                    for (int column = std::max(0, x - 1); column <= std::min(canvas.columns - 1, x + 1); ++column) {
                        const auto& other = canvas.at(column, row);
                        near.red += other.red;
                        near.green += other.green;
                        near.blue += other.blue;
                        near.alpha += other.alpha;
                    }
                pixels[Image::offset(left + x, top + y, SkinArt::width)] = near.alpha > 0 ? packed(near) & 0xffffff00 : 0;
                continue;
            }
            pixels[Image::offset(left + x, top + y, SkinArt::width)] = packed(pixel);
        }
    }
}

std::optional<Color> readable(const std::optional<Color>& color)
{
    return color ? std::optional(menuAccent(*color)) : std::nullopt;
}

// Half the width of a tile, in skin pixels, for art drawn against the hit circle.
constexpr float circleSpan = 64 / hit::radiusRatio;
// The follow circle reaches 2.4 times as far.
constexpr float followSpan = circleSpan * 2.4f;

}

bool SkinArt::any() const
{
    return numbers || !combo.empty() || border || track || accent ||
           std::any_of(has.begin(), has.end(), [](bool piece) { return piece; });
}

std::uint32_t SkinArt::pixel(Piece piece, int x, int y) const
{
    return pixels[Image::offset(tiles[piece].left + x, tiles[piece].top + y, width)];
}

bool SkinArt::load(const std::string& folder, const std::atomic<bool>* cancel)
{
    *this = {};
    Skin skin;
    if (!skin.load(folder))
        return false;
    name = skin.config.name;
    author = skin.config.author;
    combo = skin.config.combo;
    border = skin.config.border;
    track = skin.config.track;
    accent = readable(skin.config.accent);
    pixels.assign(width * height, 0);

    const auto stopped = [&] { return cancel && cancel->load(); };
    const auto put = [&](Piece piece, Canvas& canvas) {
        store(pixels, tiles[piece].left, tiles[piece].top, canvas);
        has[piece] = true;
    };
    const auto place = [&](Piece piece, SkinPart part, float span) {
        if (stopped())
            return;
        if (auto picture = open(skin.image(part))) {
            auto canvas = centred(picture, tiles[piece].size, span);
            put(piece, canvas);
        }
    };

    if (auto circle = open(skin.image(SkinPart::Circle))) {
        const auto base = centred(circle, 64, circleSpan);
        const auto overlay = open(skin.image(SkinPart::Overlay));
        auto rim = overlay ? centred(overlay, 64, circleSpan) : Canvas(64, 64);
        Canvas shape(64, 64), dim(64, 64);
        for (std::size_t i = 0; i < base.pixels.size(); ++i) {
            const auto& pixel = base.pixels[i];
            const float white = 255 * pixel.alpha;
            shape.pixels[i] = {white, white, white, pixel.alpha};
            // osu! multiplies the circle by its combo colour. Darkening the tinted shape gives the
            // same result without switching tint modes, which would split the sprite batch.
            auto& next = rim.pixels[i];
            next = over(next, {0, 0, 0, pixel.alpha * (1 - light(pixel))});
            // Later circles are dimmer, so the next target stands out as it does without a skin.
            dim.pixels[i] = {next.red * .78f, next.green * .78f, next.blue * .78f, next.alpha};
        }
        put(Circle, shape);
        put(Head, dim);
        put(NextHead, rim);
    }

    if (auto approach = stopped() ? Picture{} : open(skin.image(SkinPart::Approach))) {
        for (auto piece : {Approach, SmallApproach}) {
            auto canvas = centred(approach, tiles[piece].size, circleSpan);
            for (auto& pixel : canvas.pixels) {
                const float alpha = pixel.alpha * light(pixel);
                pixel = {255 * alpha, 255 * alpha, 255 * alpha, alpha};
            }
            put(piece, canvas);
            if (piece == Approach) {
                hollowApproach = true;
                for (int y = holeStart; y < holeStart + holeSize; ++y)
                    for (int x = holeStart; x < holeStart + holeSize; ++x)
                        hollowApproach &= canvas.at(x, y).alpha < 1.f / 255;
            }
        }
    }
    place(Ball, SkinPart::Ball, circleSpan);
    place(Follow, SkinPart::Follow, followSpan);
    place(Reverse, SkinPart::Reverse, circleSpan);
    place(Tick, SkinPart::Tick, circleSpan);

    const auto spanFor = [](const Picture& picture, bool corner) {
        const float half = std::max(picture.width(), picture.height()) * (corner ? 1 : .5f);
        return std::clamp(half * 32 / 31, 32.f, 160.f);
    };
    if (auto cursor = stopped() ? Picture{} : open(skin.image(SkinPart::Cursor))) {
        const bool corner = !skin.config.centredCursor;
        const auto middle = open(skin.image(SkinPart::CursorMiddle));
        cursorSpan = std::max(spanFor(cursor, corner), middle ? spanFor(middle, corner) : 0);
        auto canvas = centred(cursor, 64, cursorSpan, corner);
        if (middle) {
            const auto front = centred(middle, 64, cursorSpan, corner);
            for (std::size_t i = 0; i < canvas.pixels.size(); ++i)
                canvas.pixels[i] = over(front.pixels[i], canvas.pixels[i]);
        }
        // Some skins hide the cursor because osu! can show the system one. Here it is the only
        // way to see where the stylus points, so keep the built-in cursor instead.
        const bool visible = std::any_of(canvas.pixels.begin(), canvas.pixels.end(),
                                         [](const Pixel& pixel) { return pixel.alpha > .25f; });
        if (visible) {
            put(Cursor, canvas);
            if (auto trail = open(skin.image(SkinPart::Trail))) {
                trailSpan = spanFor(trail, false);
                auto dot = centred(trail, 64, trailSpan);
                put(Trail, dot);
            }
        }
    }

    numbers = true;
    overlap = skin.config.overlap;
    for (int digit = 0; digit < 10 && numbers && !stopped(); ++digit) {
        const auto picture = open(skin.image(SkinPart::Digit, digit));
        numbers = bool(picture);
        if (!numbers)
            break;
        // Numbers cover about a third of their pixels on screen. Keep twice that, so they
        // stay sharp without the shimmer of a much larger texture.
        const float scale = std::min({.7f, (glyphCell - 2) / picture.width(), (glyphCell - 2) / picture.height()});
        const int columns = std::max(1, int(std::ceil(picture.width() * scale))) + 2;
        const int rows = std::max(1, int(std::ceil(picture.height() * scale))) + 2;
        auto canvas = sample(picture, columns, rows, 1, 1, scale);
        const int left = 256 + digit % 4 * glyphCell, top = digit / 4 * glyphCell;
        store(pixels, left, top, canvas);
        digits[digit] = {left, top, columns, rows, picture.width(), picture.height(), scale};
    }
    return !stopped() && any();
}

}
