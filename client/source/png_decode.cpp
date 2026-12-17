#include "png_decode.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <png.h>

bool decodePng(const uint8_t* data, size_t size, std::vector<uint8_t>* rgba, uint32_t* width, uint32_t* height, std::string* err) {
    if (!data || !rgba || !width || !height) {
        if (err) *err = "invalid PNG decode arguments";
        return false;
    }
    if (size < 8) {
        if (err) *err = "PNG is too small";
        return false;
    }

    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_memory(&image, data, size)) {
        if (err) *err = std::string("PNG header error: ") + image.message;
        return false;
    }
    if (image.width == 0 || image.height == 0 || image.width > 2048 || image.height > 2048) {
        if (err) *err = "PNG dimensions must be between 1x1 and 2048x2048";
        png_image_free(&image);
        return false;
    }
    if (image.width != image.height) {
        if (err) *err = "PNG must be square";
        png_image_free(&image);
        return false;
    }

    image.format = PNG_FORMAT_RGBA;
    size_t byteSize = PNG_IMAGE_SIZE(image);
    rgba->resize(byteSize);
    if (!png_image_finish_read(&image, nullptr, rgba->data(), 0, nullptr)) {
        if (err) *err = std::string("PNG decode error: ") + image.message;
        png_image_free(&image);
        rgba->clear();
        return false;
    }
    *width = image.width;
    *height = image.height;
    return true;
}

bool loadPngFile(const char* path, std::vector<uint8_t>* rgba, uint32_t* width, uint32_t* height, std::string* err) {
    if (!path) {
        if (err) *err = "missing PNG path";
        return false;
    }
    FILE* f = fopen(path, "rb");
    if (!f) {
        if (err) *err = std::string("could not open ") + path;
        return false;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    rewind(f);
    if (sz <= 0 || sz > 8 * 1024 * 1024) {
        fclose(f);
        if (err) *err = std::string("bad PNG file size: ") + path;
        return false;
    }
    std::vector<uint8_t> data(static_cast<size_t>(sz));
    size_t got = fread(data.data(), 1, data.size(), f);
    fclose(f);
    if (got != data.size()) {
        if (err) *err = std::string("short read: ") + path;
        return false;
    }
    return decodePng(data.data(), data.size(), rgba, width, height, err);
}

void resizeRgba(const std::vector<uint8_t>& src, uint32_t sw, uint32_t sh, std::vector<uint8_t>* dst, uint32_t dw, uint32_t dh) {
    dst->assign(static_cast<size_t>(dw) * dh * 4, 0);
    if (src.size() < static_cast<size_t>(sw) * sh * 4 || sw == 0 || sh == 0 || dw == 0 || dh == 0) {
        return;
    }

    for (uint32_t y = 0; y < dh; ++y) {
        float fy = (static_cast<float>(y) + 0.5f) * static_cast<float>(sh) / static_cast<float>(dh) - 0.5f;
        int y0 = static_cast<int>(floorf(fy));
        float ty = fy - static_cast<float>(y0);
        int y1 = y0 + 1;
        if (y0 < 0) y0 = 0;
        if (y1 < 0) y1 = 0;
        if (y0 >= static_cast<int>(sh)) y0 = static_cast<int>(sh) - 1;
        if (y1 >= static_cast<int>(sh)) y1 = static_cast<int>(sh) - 1;

        for (uint32_t x = 0; x < dw; ++x) {
            float fx = (static_cast<float>(x) + 0.5f) * static_cast<float>(sw) / static_cast<float>(dw) - 0.5f;
            int x0 = static_cast<int>(floorf(fx));
            float tx = fx - static_cast<float>(x0);
            int x1 = x0 + 1;
            if (x0 < 0) x0 = 0;
            if (x1 < 0) x1 = 0;
            if (x0 >= static_cast<int>(sw)) x0 = static_cast<int>(sw) - 1;
            if (x1 >= static_cast<int>(sw)) x1 = static_cast<int>(sw) - 1;

            const uint8_t* p00 = &src[(static_cast<size_t>(y0) * sw + x0) * 4];
            const uint8_t* p10 = &src[(static_cast<size_t>(y0) * sw + x1) * 4];
            const uint8_t* p01 = &src[(static_cast<size_t>(y1) * sw + x0) * 4];
            const uint8_t* p11 = &src[(static_cast<size_t>(y1) * sw + x1) * 4];
            uint8_t* out = &(*dst)[(static_cast<size_t>(y) * dw + x) * 4];

            for (int c = 0; c < 4; ++c) {
                float top = static_cast<float>(p00[c]) * (1.0f - tx) + static_cast<float>(p10[c]) * tx;
                float bot = static_cast<float>(p01[c]) * (1.0f - tx) + static_cast<float>(p11[c]) * tx;
                float value = top * (1.0f - ty) + bot * ty;
                int iv = static_cast<int>(value + 0.5f);
                if (iv < 0) iv = 0;
                if (iv > 255) iv = 255;
                out[c] = static_cast<uint8_t>(iv);
            }
        }
    }
}
