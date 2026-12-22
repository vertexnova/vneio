#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   June 2025
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/export.h"

#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <optional>

namespace vne::io::image {

/**
 * @file image.h
 * @brief Image class and utilities for loading, manipulating and saving 2D images.
 */

/**
 * @class Image
 * @brief Image class for loading, manipulating and saving images.
 *
 * Simple interface for 2D images; supports various formats through stb_image
 * across desktop and mobile platforms.
 *
 * @warning Not thread-safe for mutation: const members may be called concurrently; anything that changes the image
 *       (resize, convertChannels, flipVertically) needs exclusive access. Loading from several
 *       threads into separate Image objects is safe.
 */
class VNEIO_API Image {
   public:
    /**
     * @brief Default constructor creates an empty image
     */
    Image();

    /**
     * @brief Constructor that creates an image from raw data
     * @param data Raw pixel data
     * @param width Image width
     * @param height Image height
     * @param channels Number of color channels
     */
    Image(const uint8_t* data, int width, int height, int channels);

    /**
     * @brief Converts the pixels to @p new_channels channels in place.
     *
     * 1 = gray, 2 = gray + alpha, 3 = RGB, 4 = RGBA. Adding alpha makes it opaque (255); adding colour channels
     * to gray replicates it; removing colour channels uses Rec. 601 luma; removing alpha drops it.
     * Converting to the current channel count is a no-op that succeeds.
     * @return false (image unchanged) for an empty image or a count outside 1-4.
     */
    [[nodiscard]] bool convertChannels(int new_channels);

    /**
     * @brief Get the raw pixel data
     * @return Pointer to the pixel data
     */
    [[nodiscard]] const uint8_t* getData() const noexcept;

    /**
     * @brief Get the width of the image
     * @return Image width in pixels
     */
    [[nodiscard]] int getWidth() const noexcept;

    /**
     * @brief Get the height of the image
     * @return Image height in pixels
     */
    [[nodiscard]] int getHeight() const noexcept;

    /**
     * @brief Get the number of color channels
     * @return Number of channels (1=grayscale, 3=RGB, 4=RGBA)
     */
    [[nodiscard]] int getChannels() const noexcept;

    /**
     * @brief Resize the image
     * @param new_width New width in pixels
     * @param new_height New height in pixels
     * @return True if resizing succeeded, false otherwise
     */
    [[nodiscard]] bool resize(int new_width, int new_height);

    /**
     * @brief Flip the image vertically
     */
    void flipVertically();

    /**
     * @brief Check if the image is empty
     * @return True if the image has no data
     */
    [[nodiscard]] bool isEmpty() const noexcept;

   private:
    /**
     * @brief Clear the image data
     */
    void clear();

   private:
    std::vector<uint8_t> data_;  //!< Raw pixel data
    int width_ = 0;              //!< Image width in pixels
    int height_ = 0;             //!< Image height in pixels
    int channels_ = 0;           //!< Image channels (1=grayscale, 3=RGB, 4=RGBA)
};

/** @brief Image file formats vneio can write. */
enum class ImageFormat : uint8_t {
    ePng = 0,  //!< Lossless, all channel counts.
    eJpg,      //!< Lossy (quality 90).
    eBmp,
    eTga,
};

/** @brief Options for loadImage(). */
struct ImageLoadOptions {
    /** Flip rows so the first row is the bottom of the picture (OpenGL-style). Graphics APIs with a top-left
     *  origin (Vulkan, Metal, WebGPU) want false. */
    bool flip_vertically = false;
    /** 0 keeps the file's channel count; 1-4 converts while decoding (4 expands RGB to RGBA, alpha 255). */
    int desired_channels = 0;
};

/**
 * @brief Decodes a PNG, JPEG, BMP, TGA or HDR file (8 bits per channel; HDR is tone-mapped by stb_image).
 *
 * Stateless, exception-free and safe to call from several threads. Failures come back in the status:
 * eInvalidArgument (bad options), eFileNotFound, eParseError (not a decodable image), eOutOfMemory.
 */
[[nodiscard]] VNEIO_API vne::io::Result<Image> loadImage(const std::string& path, const ImageLoadOptions& options = {});

/** @brief loadImage() converted to 4 channels, the layout GPU uploads usually want. */
[[nodiscard]] VNEIO_API vne::io::Result<Image> loadImageRgba8(const std::string& path, bool flip_vertically = false);

/**
 * @brief Writes @p image to @p path in @p format.
 * @return eInvalidArgument for an empty image or a value outside ImageFormat (nothing is written then),
 *         eFileWriteFailed when the file cannot be written.
 */
[[nodiscard]] VNEIO_API vne::io::Status saveImage(const std::string& path,
                                                  const Image& image,
                                                  ImageFormat format = ImageFormat::ePng);

/** @brief Maps "png", "jpg"/"jpeg", "bmp", "tga" (case-insensitive) to a format; nullopt for anything else. */
[[nodiscard]] VNEIO_API std::optional<ImageFormat> imageFormatFromName(std::string_view name);

/** @brief True when stb_image can decode the file type of @p path by its extension (png, jpg, jpeg, bmp, tga, hdr). */
[[nodiscard]] VNEIO_API bool isSupportedImagePath(const std::string& path);

}  // namespace vne::io::image
