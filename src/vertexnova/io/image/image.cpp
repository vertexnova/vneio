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
#include <mutex>

// stb implementations are compiled once, in deps/external/stb_image/src/*.cpp (merged into vneio_image).
#include "stb_image.h"
#include "stb_image_resize2.h"
#include "stb_image_write.h"

namespace {

constexpr int kDefaultJpegQuality = 90;

}  // namespace

namespace vne {
namespace image {

Image::Image()
    : width_(0)
    , height_(0)
    , channels_(0) {}

Image::Image(const std::string& file_path)
    : width_(0)
    , height_(0)
    , channels_(0) {
    (void)loadFromFile(file_path);
}

Image::Image(const uint8_t* data, int width, int height, int channels)
    : width_(0)
    , height_(0)
    , channels_(0) {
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

Image::~Image() {
    clear();
}

bool Image::loadFromFile(const std::string& file_path, bool flip_vertically) {
    clear();

    int width = 0;
    int height = 0;
    int channels = 0;
    uint8_t* data = image_utils::loadImage(file_path, &width, &height, &channels, 0, flip_vertically);

    if (!data) {
        return false;
    }

    width_ = width;
    height_ = height;
    channels_ = channels;

    const size_t data_size =
        static_cast<size_t>(width_) * static_cast<size_t>(height_) * static_cast<size_t>(channels_);
    data_.assign(data, data + data_size);

    image_utils::freeImage(data);
    return true;
}

bool Image::saveToFile(const std::string& file_path, const std::string& format) {
    if (isEmpty()) {
        return false;
    }

    return image_utils::saveImage(file_path, data_.data(), width_, height_, channels_, format);
}

const uint8_t* Image::getData() const {
    return isEmpty() ? nullptr : data_.data();
}

int Image::getWidth() const {
    return width_;
}

int Image::getHeight() const {
    return height_;
}

int Image::getChannels() const {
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

bool Image::isEmpty() const {
    return data_.empty() || width_ <= 0 || height_ <= 0 || channels_ <= 0;
}

void Image::clear() {
    data_.clear();
    width_ = 0;
    height_ = 0;
    channels_ = 0;
}

namespace image_utils {

namespace {
// stb_image uses global state (e.g. stbi_set_flip_vertically_on_load).
// Guard it for thread-safe asset loading.
std::mutex g_stbi_mutex;
}  // namespace

uint8_t* loadImage(
    const std::string& file_path, int* width, int* height, int* channels, int desired_channels, bool flip_vertically) {
    std::lock_guard<std::mutex> lock(g_stbi_mutex);
    stbi_set_flip_vertically_on_load(flip_vertically);
    uint8_t* data = stbi_load(file_path.c_str(), width, height, channels, desired_channels);
    // Reset to default (false) so callers that don't request flipping are unaffected.
    stbi_set_flip_vertically_on_load(false);
    return data;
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
