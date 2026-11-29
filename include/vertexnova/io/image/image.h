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

#include "vertexnova/io/export.h"

#include <string>
#include <vector>
#include <cstdint>

namespace vne {
namespace image {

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
 *       (loadFromFile, resize, flipVertically, clear) needs exclusive access. Loading from several
 *       threads into separate Image objects is safe.
 */
class VNEIO_API Image {
   public:
    /**
     * @brief Default constructor creates an empty image
     */
    Image();

    /**
     * @brief Constructor that loads an image from a file
     * @param file_path Path to the image file
     */
    explicit Image(const std::string& file_path);

    /**
     * @brief Constructor that creates an image from raw data
     * @param data Raw pixel data
     * @param width Image width
     * @param height Image height
     * @param channels Number of color channels
     */
    Image(const uint8_t* data, int width, int height, int channels);

    /**
     * @brief Load an image from file
     * @param file_path Path to the image file
     * @param flip_vertically Whether to flip the image vertically after loading
     * (default = true)
     * @param desired_channels 0 keeps the file's channel count; 1-4 converts while decoding
     *        (for example 4 expands RGB to RGBA with opaque alpha)
     * @return True if loading succeeded, false otherwise
     */
    [[nodiscard]] bool loadFromFile(const std::string& file_path,
                                    bool flip_vertically = true,
                                    int desired_channels = 0);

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
     * @brief Save the image to a file
     * @param file_path Path where the image will be saved
     * @param format Format to save as (jpg, png, bmp, tga)
     * @return True if saving succeeded, false otherwise
     */
    [[nodiscard]] bool saveToFile(const std::string& file_path, const std::string& format = "png");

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

/** @brief Canonical CPU image type alias (for AssetIO / upload documentation). */
using ImageAsset = Image;

/**
 * @brief Utility functions for image loading/saving
 */
namespace image_utils {
/**
 * @brief Load an image file directly into raw data
 * @param file_path Path to the image file
 * @param width Output parameter for image width
 * @param height Output parameter for image height
 * @param channels Output parameter for image channels
 * @param desired_channels Desired number of channels (0 = keep original)
 * @param flip_vertically Whether to flip the image vertically after loading
 * (default = true)
 * @return Pointer to image data, or nullptr if loading failed
 */
[[nodiscard]] VNEIO_API uint8_t* loadImage(const std::string& file_path,
                                           int* width,
                                           int* height,
                                           int* channels,
                                           int desired_channels = 0,
                                           bool flip_vertically = true);

/**
 * @brief Free image data loaded by loadImage
 * @param data Pointer to the image data to free
 */
VNEIO_API void freeImage(uint8_t* data);

/**
 * @brief Save raw image data to a file
 * @param file_path Path where the image will be saved
 * @param data Raw pixel data
 * @param width Image width
 * @param height Image height
 * @param channels Number of color channels
 * @param format Format to save as (jpg, png, bmp, tga)
 * @return True if saving succeeded, false otherwise
 */
[[nodiscard]] VNEIO_API bool saveImage(const std::string& file_path,
                                       const uint8_t* data,
                                       int width,
                                       int height,
                                       int channels,
                                       const std::string& format = "png");
}  // namespace image_utils

}  // namespace image
}  // namespace vne
