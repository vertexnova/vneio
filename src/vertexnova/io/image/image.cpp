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
#include "vertexnova/io/common/paths.h"

#include <algorithm>
#include <string_view>
#include <optional>
#include <new>
#include <filesystem>
#include <climits>
#include <cstring>
#include <memory>

// stb implementations are compiled once, in deps/external/stb_image/src/*.cpp (merged into vneio_image).
#include "stb_image.h"
#include "stb_image_resize2.h"
#include "stb_image_write.h"

namespace {

using vne::io::image::Image;

constexpr int kDefaultJpegQuality = 90;

constexpr const char* kSubsystem = "ImageLoader";

[[nodiscard]] vne::io::Result<Image> failLoad(vne::io::ErrorCode code, std::string message, const std::string& path) {
    return vne::io::Result<Image>::failure(vne::io::Status::create(code, std::move(message), path, kSubsystem));
}

}  // namespace

namespace vne::io::image {

Image::Image() = default;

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

vne::io::Result<Image> loadImage(const std::string& path, const ImageLoadOptions& options) {
    try {
        if (options.desired_channels < 0 || options.desired_channels > 4) {
            return failLoad(vne::io::ErrorCode::eInvalidArgument, "desired_channels must be 0 to 4", path);
        }
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) {
            return failLoad(vne::io::ErrorCode::eFileNotFound, "file not found", path);
        }
        int width = 0;
        int height = 0;
        int channels = 0;
        // The flip flag is thread-local, so concurrent loads with different flags never interfere.
        stbi_set_flip_vertically_on_load_thread(options.flip_vertically ? 1 : 0);
        // The decoder's buffer is released on every path, including an allocation failure while copying it below.
        const std::unique_ptr<stbi_uc, void (*)(void*)> data(
            stbi_load(path.c_str(), &width, &height, &channels, options.desired_channels),
            &stbi_image_free);
        if (!data) {
            return failLoad(vne::io::ErrorCode::eParseError, "cannot decode the file as an image", path);
        }
        if (options.desired_channels != 0) {
            channels =
                options.desired_channels;  // stb reports the file's count, but the buffer holds the requested one
        }
        Image image(data.get(), width, height, channels);
        if (image.isEmpty()) {
            return failLoad(vne::io::ErrorCode::eInvalidDimensions, "decoded image has unusable dimensions", path);
        }
        return vne::io::Result<Image>::success(std::move(image));
    } catch (const std::bad_alloc&) {
        return vne::io::Result<Image>::failure(vne::io::Status::createOutOfMemory(path, kSubsystem));
    }
}

vne::io::Result<Image> loadImageRgba8(const std::string& path, bool flip_vertically) {
    return loadImage(path, ImageLoadOptions{flip_vertically, 4});
}

vne::io::Status saveImage(const std::string& path, const Image& image, ImageFormat format) {
    constexpr const char* kSaver = "ImageWriter";
    if (image.isEmpty()) {
        return vne::io::Status::create(vne::io::ErrorCode::eInvalidArgument,
                                       "cannot save an empty image",
                                       path,
                                       kSaver);
    }
    const int width = image.getWidth();
    const int channels = image.getChannels();
    if (channels < 1 || channels > 4 || width > INT_MAX / channels) {
        return vne::io::Status::create(vne::io::ErrorCode::eInvalidDimensions,
                                       "image is too wide to write",
                                       path,
                                       kSaver);
    }
    if (format != ImageFormat::ePng && format != ImageFormat::eJpg && format != ImageFormat::eBmp
        && format != ImageFormat::eTga) {
        return vne::io::Status::create(vne::io::ErrorCode::eInvalidArgument, "unknown image format", path, kSaver);
    }
    const int height = image.getHeight();
    const uint8_t* data = image.getData();
    int written = 0;
    switch (format) {
        case ImageFormat::ePng:
            written = stbi_write_png(path.c_str(), width, height, channels, data, width * channels);
            break;
        case ImageFormat::eJpg:
            written = stbi_write_jpg(path.c_str(), width, height, channels, data, kDefaultJpegQuality);
            break;
        case ImageFormat::eBmp:
            written = stbi_write_bmp(path.c_str(), width, height, channels, data);
            break;
        case ImageFormat::eTga:
            written = stbi_write_tga(path.c_str(), width, height, channels, data);
            break;
    }
    if (written == 0) {
        return vne::io::Status::create(vne::io::ErrorCode::eFileWriteFailed,
                                       "cannot write the image file",
                                       path,
                                       kSaver);
    }
    return vne::io::Status::okStatus();
}

std::optional<ImageFormat> imageFormatFromName(std::string_view name) {
    const std::string lower = vne::io::toLower(std::string(name));
    if (lower == "png") {
        return ImageFormat::ePng;
    }
    if (lower == "jpg" || lower == "jpeg") {
        return ImageFormat::eJpg;
    }
    if (lower == "bmp") {
        return ImageFormat::eBmp;
    }
    if (lower == "tga") {
        return ImageFormat::eTga;
    }
    return std::nullopt;
}

bool isSupportedImagePath(const std::string& path) {
    const std::string ext = vne::io::extensionLower(path);
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" || ext == ".hdr";
}

}  // namespace vne::io::image
