/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   April 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file 02_load_image.cpp
 * @brief Example 02: load an image as RGBA8, edit it, and save it in another format.
 *
 * Usage: 02_LoadImage [image]   (default: testdata/textures/sample.png)
 */

#include "example_utils.h"

#include "vertexnova/io/image/image.h"

#include <algorithm>
#include <string>

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;
    const std::string path = examples::inputPath(argc, argv, "textures/sample.png");

    examples::printSection("Load");
    // loadImageRgba8 is what a GPU upload wants: four 8-bit channels, top row first (no flip).
    Result<image::Image> loaded = image::loadImageRgba8(path);
    if (!examples::succeeded(loaded.status, "loadImageRgba8 " + path)) {
        return 1;
    }
    image::Image img = std::move(loaded.value);
    VNE_LOG_INFO << "  " << img.getWidth() << " x " << img.getHeight() << ", " << img.getChannels() << " channels";

    // The same file decoded with its own channel count and flipped for an OpenGL-style bottom-left origin.
    image::ImageLoadOptions native;
    native.flip_vertically = true;
    if (const auto as_stored = image::loadImage(path, native); as_stored.ok()) {
        VNE_LOG_INFO << "  as stored: " << as_stored->getChannels() << " channels (flipped)";
    }

    examples::printSection("Edit");
    // Halve each side, but never below one pixel, so a 1-pixel-wide or -high input still resizes.
    const int half_width = std::max(1, img.getWidth() / 2);
    const int half_height = std::max(1, img.getHeight() / 2);
    if (!examples::check(img.resize(half_width, half_height), "resize to half size")
        || !examples::check(img.convertChannels(1), "convert to grayscale")) {
        return 1;
    }
    VNE_LOG_INFO << "  now " << img.getWidth() << " x " << img.getHeight() << ", " << img.getChannels() << " channel";

    examples::printSection("Save");
    for (const char* name : {"png", "jpg", "bmp", "tga"}) {
        const std::string out = examples::outputPath(std::string("load_image_half.") + name);
        if (!examples::succeeded(image::saveImage(out, img, *image::imageFormatFromName(name)), "saveImage " + out)) {
            return 1;
        }
    }

    examples::printSection("Errors come back in the status");
    const auto missing = image::loadImage(examples::testdataPath("textures/does_not_exist.png"));
    VNE_LOG_INFO << "  " << missing.status.toString();
    return missing.status.code == ErrorCode::eFileNotFound ? 0 : 1;
}
