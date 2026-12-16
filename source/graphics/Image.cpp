#include "graphics/Image.hpp"
#include <algorithm>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <jpeglib.h>
#include <png.h>

namespace practice {

int Image::offset(int column, int row, int stride)
{
    constexpr int spread[] = {0, 1, 4, 5, 16, 17, 20, 21};
    return (row & ~7) * stride + (column & ~7) * 8 + spread[column & 7] + 2 * spread[row & 7];
}

namespace {

struct Scaler {
    std::uint16_t* pixels;
    const std::atomic<bool>* cancel;
    bool cancelled() const { return cancel && cancel->load(); }
    int columns[Image::width];
    int rows[Image::height];
    int next;

    void setup(int width, int height)
    {
        float ratio = std::min(float(width) / Image::width, float(height) / Image::height);
        for (int column = 0; column < Image::width; ++column)
            columns[column] = 3 * std::clamp(int(width * .5f + (column - 199.5f) * ratio), 0, width - 1);
        for (int row = 0; row < Image::height; ++row)
            rows[row] = std::clamp(int(height * .5f + (row - 119.5f) * ratio), 0, height - 1);
        next = 0;
    }

    void write(int row, const unsigned char* data)
    {
        while (next < Image::height && rows[next] == row) {
            for (int column = 0; column < Image::width; ++column) {
                const auto* rgb = data + columns[column];
                pixels[Image::offset(column, next)] = (rgb[0] >> 3) << 11 | (rgb[1] >> 2) << 5 | (rgb[2] >> 3);
            }
            ++next;
        }
    }
};

struct JpegError {
    jpeg_error_mgr manager;
    std::jmp_buf jump;
};

bool jpeg(FILE* file, Scaler& scaler)
{
    jpeg_decompress_struct decoder{};
    JpegError error{};
    decoder.err = jpeg_std_error(&error.manager);
    error.manager.error_exit = [](j_common_ptr common) {
        std::longjmp(reinterpret_cast<JpegError*>(common->err)->jump, 1);
    };
    if (setjmp(error.jump)) {
        jpeg_destroy_decompress(&decoder);
        return false;
    }
    jpeg_create_decompress(&decoder);
    jpeg_stdio_src(&decoder, file);
    jpeg_read_header(&decoder, TRUE);
    if (decoder.image_width > 8192 || decoder.image_height > 8192 ||
        (jpeg_has_multiple_scans(&decoder) && decoder.image_width * decoder.image_height > 3000000)) {
        jpeg_destroy_decompress(&decoder);
        return false;
    }
    decoder.out_color_space = JCS_RGB;
    decoder.do_fancy_upsampling = FALSE;
    decoder.scale_num = 1;
    decoder.scale_denom = 1;
    while (decoder.scale_denom < 8 && decoder.image_width >= Image::width * decoder.scale_denom * 2 &&
           decoder.image_height >= Image::height * decoder.scale_denom * 2)
        decoder.scale_denom *= 2;
    jpeg_start_decompress(&decoder);
    scaler.setup(decoder.output_width, decoder.output_height);
    auto buffer = decoder.mem->alloc_sarray(reinterpret_cast<j_common_ptr>(&decoder), JPOOL_IMAGE,
                                             decoder.output_width * 3, 1);
    while (!scaler.cancelled() && decoder.output_scanline < decoder.output_height) {
        if (!jpeg_read_scanlines(&decoder, buffer, 1))
            break;
        scaler.write(decoder.output_scanline - 1, buffer[0]);
    }
    jpeg_destroy_decompress(&decoder);
    return scaler.next == Image::height;
}

bool png(FILE* file, Scaler& scaler)
{
    auto decoder = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!decoder)
        return false;
    auto info = png_create_info_struct(decoder);
    if (!info || setjmp(png_jmpbuf(decoder))) {
        png_destroy_read_struct(&decoder, &info, nullptr);
        return false;
    }
    png_init_io(decoder, file);
    png_set_user_limits(decoder, 8192, 8192);
    png_read_info(decoder, info);
    int width = png_get_image_width(decoder, info);
    int height = png_get_image_height(decoder, info);
    if (png_get_interlace_type(decoder, info) != PNG_INTERLACE_NONE) {
        png_destroy_read_struct(&decoder, &info, nullptr);
        return false;
    }
    png_set_expand(decoder);
    png_set_strip_16(decoder);
    png_set_gray_to_rgb(decoder);
    png_set_strip_alpha(decoder);
    png_read_update_info(decoder, info);
    if (png_get_rowbytes(decoder, info) != size_t(width * 3))
        png_error(decoder, "Invalid RGB stride");
    unsigned char buffer[8192 * 3];
    scaler.setup(width, height);
    for (int row = 0; row < height && !scaler.cancelled(); ++row) {
        png_read_row(decoder, buffer, nullptr);
        scaler.write(row, buffer);
    }
    png_destroy_read_struct(&decoder, &info, nullptr);
    return scaler.next == Image::height;
}

}

bool Image::decode(const char* path, std::uint16_t* pixels, const std::atomic<bool>* cancel)
{
    if (cancel && cancel->load())
        return false;
    auto file = std::fopen(path, "rb");
    if (!file)
        return false;
    unsigned char header[8]{};
    size_t size = std::fread(header, 1, sizeof(header), file);
    std::rewind(file);
    Scaler scaler{};
    scaler.pixels = pixels;
    scaler.cancel = cancel;
    bool success = false;
    if (size == sizeof(header)) {
        if (header[0] == 0xff && header[1] == 0xd8)
            success = jpeg(file, scaler);
        else if (!png_sig_cmp(header, 0, sizeof(header)))
            success = png(file, scaler);
    }
    std::fclose(file);
    return success;
}

}
