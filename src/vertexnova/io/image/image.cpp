/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   June 2025
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file image.cpp
 * @brief 2D image class and stb_image based load/save/resize helpers.
 */

#include "vertexnova/io/image/image.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <memory>

// stb implementations are compiled once, in deps/external/stb_image/src/*.cpp (merged into vneio_image).
#include "stb_image.h"
#include "stb_image_resize2.h"
#include "stb_image_write.h"

namespace {

constexpr int kDefaultJpegQuality = 90;

}  // namespace

namespace vne {
namespace image {

Image::Image() = default;

Image::Image(const std::string& file_path) {
    (void)loadFromFile(file_path);
}

Image::Image(const uint8_t* data, int width, int height, int channels) {
    // Leave the image empty unless the description is usable, so getWidth() never disagrees with getData().
    if (data == nullptr || width <= 0 || height <= 0 || channels <= 0 || channels > 4) {
        return;
    }
    const size_t data_size = static_cast<size_t>(width) * static_cast<size_t>(height) * static_cast<size_t>(channels);
    data_.assign(data, data + data_size);
    width_ = width;
    height_ = height;
    channels_ = channels;
}

bool Image::loadFromFile(const std::string& file_path, bool flip_vertically, int desired_channels) {
    clear();
    if (desired_channels < 0 || desired_channels > 4) {
        return false;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    // The decoder's buffer is released on every path, including an allocation failure while copying it below.
    const std::unique_ptr<uint8_t, void (*)(uint8_t*)> data(
        image_utils::loadImage(file_path, &width, &height, &channels, desired_channels, flip_vertically),
        &image_utils::freeImage);
    if (!data) {
        return false;
    }
    if (desired_channels != 0) {
        channels = desired_channels;  // stb reports the file's count, but the buffer holds the requested one
    }

    const size_t data_size = static_cast<size_t>(width) * static_cast<size_t>(height) * static_cast<size_t>(channels);
    data_.assign(data.get(), data.get() + data_size);  // may throw: the size fields stay zero until it succeeds
    width_ = width;
    height_ = height;
    channels_ = channels;
    return true;
}

bool Image::convertChannels(int new_channels) {
    if (isEmpty() || new_channels < 1 || new_channels > 4) {
        return false;
    }
    if (new_channels == channels_) {
        return true;
    }
    const size_t pixels = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    std::vector<uint8_t> out(pixels * static_cast<size_t>(new_channels));
    const int in_ch = channels_;
    const bool in_has_alpha = in_ch == 2 || in_ch == 4;
    const bool in_is_gray = in_ch <= 2;

    for (size_t i = 0; i < pixels; ++i) {
        const uint8_t* src = data_.data() + i * static_cast<size_t>(in_ch);
        uint8_t* dst = out.data() + i * static_cast<size_t>(new_channels);
        uint8_t rgb[3];
        if (in_is_gray) {
            rgb[0] = rgb[1] = rgb[2] = src[0];
        } else {
            rgb[0] = src[0];
            rgb[1] = src[1];
            rgb[2] = src[2];
        }
        const uint8_t alpha = in_has_alpha ? src[in_ch - 1] : 255;
        // Rec. 601 luma in integer arithmetic (weights sum to 256).
        const auto luma = static_cast<uint8_t>((77U * rgb[0] + 150U * rgb[1] + 29U * rgb[2] + 128U) >> 8U);
        switch (new_channels) {
            case 1:
                dst[0] = in_is_gray ? src[0] : luma;
                break;
            case 2:
                dst[0] = in_is_gray ? src[0] : luma;
                dst[1] = alpha;
                break;
            case 3:
                dst[0] = rgb[0];
                dst[1] = rgb[1];
                dst[2] = rgb[2];
                break;
            default:
                dst[0] = rgb[0];
                dst[1] = rgb[1];
                dst[2] = rgb[2];
                dst[3] = alpha;
                break;
        }
    }
    data_ = std::move(out);
    channels_ = new_channels;
    return true;
}

bool Image::saveToFile(const std::string& file_path, const std::string& format) {
    if (isEmpty()) {
        return false;
    }

    return image_utils::saveImage(file_path, data_.data(), width_, height_, channels_, format);
}

const uint8_t* Image::getData() const noexcept {
    return isEmpty() ? nullptr : data_.data();
}

int Image::getWidth() const noexcept {
    return width_;
}

int Image::getHeight() const noexcept {
    return height_;
}

int Image::getChannels() const noexcept {
    return channels_;
}

bool Image::resize(int new_width, int new_height) {
    if (isEmpty() || new_width <= 0 || new_height <= 0) {
        return false;
    }

    const size_t new_size =
        static_cast<size_t>(new_width) * static_cast<size_t>(new_height) * static_cast<size_t>(channels_);
    std::vector<uint8_t> resized_data(new_size);

    stbir_pixel_layout layout = STBIR_1CHANNEL;
    switch (channels_) {
        case 1:
            layout = STBIR_1CHANNEL;
            break;
        case 2:
            layout = STBIR_RA;  // gray + straight (not premultiplied) alpha
            break;
        case 3:
            layout = STBIR_RGB;
            break;
        case 4:
            layout = STBIR_RGBA;  // straight alpha: colour is weighted by alpha while filtering
            break;
        default:
            return false;
    }
    if (stbir_resize_uint8_linear(data_.data(),
                                  width_,
                                  height_,
                                  0,
                                  resized_data.data(),
                                  new_width,
                                  new_height,
                                  0,
                                  layout)
        == nullptr) {
        return false;
    }

    data_ = std::move(resized_data);
    width_ = new_width;
    height_ = new_height;
    return true;
}

void Image::flipVertically() {
    if (isEmpty()) {
        return;
    }

    const size_t stride = static_cast<size_t>(width_) * static_cast<size_t>(channels_);
    std::vector<uint8_t> row_buffer(stride);

    for (int y = 0; y < height_ / 2; ++y) {
        const size_t top_offset = static_cast<size_t>(y) * stride;
        const size_t bottom_offset = static_cast<size_t>(height_ - 1 - y) * stride;

        uint8_t* top_row = data_.data() + top_offset;
        uint8_t* bottom_row = data_.data() + bottom_offset;

        std::memcpy(row_buffer.data(), top_row, stride);
        std::memcpy(top_row, bottom_row, stride);
        std::memcpy(bottom_row, row_buffer.data(), stride);
    }
}

bool Image::isEmpty() const noexcept {
    return data_.empty() || width_ <= 0 || height_ <= 0 || channels_ <= 0;
}

void Image::clear() {
    data_.clear();
    width_ = 0;
    height_ = 0;
    channels_ = 0;
}

namespace image_utils {

uint8_t* loadImage(
    const std::string& file_path, int* width, int* height, int* channels, int desired_channels, bool flip_vertically) {
    // The flip flag is thread-local, so concurrent loads with different flags never interfere.
    stbi_set_flip_vertically_on_load_thread(flip_vertically ? 1 : 0);
    return stbi_load(file_path.c_str(), width, height, channels, desired_channels);
}

void freeImage(uint8_t* data) {
    if (data) {
        stbi_image_free(data);
    }
}

bool saveImage(
    const std::string& file_path, const uint8_t* data, int width, int height, int channels, const std::string& format) {
    if (!data || width <= 0 || height <= 0 || channels < 1 || channels > 4 || width > INT_MAX / channels) {
        return false;
    }

    int result = 0;
    const int stride = width * channels;  // cannot overflow: checked above

    if (format == "png") {
        result = stbi_write_png(file_path.c_str(), width, height, channels, data, stride);
    } else if (format == "jpg" || format == "jpeg") {
        result = stbi_write_jpg(file_path.c_str(), width, height, channels, data, kDefaultJpegQuality);
    } else if (format == "bmp") {
        result = stbi_write_bmp(file_path.c_str(), width, height, channels, data);
    } else if (format == "tga") {
        result = stbi_write_tga(file_path.c_str(), width, height, channels, data);
    } else {
        return false;  // unknown format: do not silently write something else
    }

    return result != 0;
}

}  // namespace image_utils

}  // namespace image
}  // namespace vne
