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
 * @file 07_volume_windowing.cpp
 * @brief Example 07: window a volume to 8 bits and save three mid-slices and a maximum-intensity projection as PNG.
 *
 * Usage: 07_VolumeWindowing [volume]   (default: testdata/volumes/checkerboard/checkerboard.nrrd)
 */

#include "example_utils.h"

#include "vertexnova/io/image/image.h"
#include "vertexnova/io/volume/volume_file_loader.h"
#include "vertexnova/io/volume/volume_utils.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace {

/** Single-channel 8-bit plane, saved enlarged so that tiny volumes are still visible. */
struct Plane {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;

    Plane(int w, int h)
        : width(w)
        , height(h)
        , pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0) {}

    std::uint8_t& at(int x, int y) {
        return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
    }
};

bool savePlane(const Plane& plane, const std::string& name) {
    using namespace vne::io;
    image::Image img(plane.pixels.data(), plane.width, plane.height, 1);
    const int scale = std::max(1, 256 / std::max(plane.width, plane.height));
    if (scale > 1 && !img.resize(plane.width * scale, plane.height * scale)) {
        return false;
    }
    return examples::succeeded(image::saveImage(examples::outputPath(name), img), "saveImage " + name);
}

}  // namespace

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;
    const std::string path = examples::inputPath(argc, argv, "volumes/checkerboard/checkerboard.nrrd");

    const auto loaded = volume::loadVolume(path);
    if (!examples::succeeded(loaded.status, "loadVolume " + path)) {
        return 1;
    }
    const volume::Volume& vol = *loaded;
    examples::printVolumeInfo(vol, "volume");

    examples::printSection("Window to 8 bits");
    const auto range = volume::computeValueRange(vol);
    if (!examples::check(range.has_value(), "the volume has a value range (single-component, known type)")) {
        return 1;
    }
    VNE_LOG_INFO << "  value range " << range->min << " .. " << range->max;
    // autoWindowToUint8 uses that full range; windowToUint8(vol, low, high) takes a custom window instead.
    const std::vector<std::uint8_t> voxels = volume::autoWindowToUint8(vol);
    if (!examples::check(voxels.size() == vol.voxelCount(), "one byte per voxel")) {
        return 1;
    }

    const int w = vol.width();
    const int h = vol.height();
    const int d = vol.depth();
    auto voxel = [&](int x, int y, int z) {
        return voxels[(static_cast<std::size_t>(z) * static_cast<std::size_t>(h) + static_cast<std::size_t>(y))
                          * static_cast<std::size_t>(w)
                      + static_cast<std::size_t>(x)];
    };

    examples::printSection("Mid-slices and maximum-intensity projection");
    Plane axial(w, h);
    Plane coronal(w, d);
    Plane sagittal(h, d);
    Plane mip(w, h);
    for (int z = 0; z < d; ++z) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const std::uint8_t v = voxel(x, y, z);
                mip.at(x, y) = std::max(mip.at(x, y), v);
                if (z == d / 2) {
                    axial.at(x, y) = v;
                }
                if (y == h / 2) {
                    coronal.at(x, z) = v;
                }
                if (x == w / 2) {
                    sagittal.at(y, z) = v;
                }
            }
        }
    }
    const bool ok = savePlane(axial, "volume_axial.png") && savePlane(coronal, "volume_coronal.png")
                    && savePlane(sagittal, "volume_sagittal.png") && savePlane(mip, "volume_mip.png");
    return ok ? 0 : 1;
}
