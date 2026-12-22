/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   November 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file 08_volume_preview.cpp
 * @brief Example 08: load a volume, window it to 8 bits and write slice and projection previews as PNG.
 */

#include "example_utils.h"

#include "vertexnova/io/image/image.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume_loader_dispatch.h"
#include "vertexnova/io/volume/volume_utils.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace {

using vne::io::examples::tmpPath;

/** Saves @p gray (w x h, 1 byte per pixel) enlarged by @p scale so small volumes are visible. */
bool saveGray(const std::string& name, const std::vector<std::uint8_t>& gray, int w, int h, int scale) {
    vne::io::image::Image img(gray.data(), w, h, 1);
    if (scale > 1 && !img.resize(w * scale, h * scale)) {
        return false;
    }
    const std::string path = tmpPath(name);
    const bool ok = img.saveToFile(path, "png");
    VNE_LOG_INFO << "  wrote " << path << " (" << img.getWidth() << "x" << img.getHeight() << ")";
    return ok;
}

}  // namespace

namespace vne::io::examples {

int runVolumePreviewExample();

int runVolumePreviewExample() {
    LoggingGuard logging_guard;

    // The checkerboard is a 32^3 int16 volume shipped in two formats: gzip NRRD and zlib-compressed MetaImage.
    const std::string dir = std::string(VNEIO_TESTDATA_DIR) + "/volumes/checkerboard/";
    const std::string path = dir + "checkerboard.nrrd";
    const std::string mhd_path = dir + "checkerboard.mhd";

    printSection("Load the same volume from NRRD and from MetaImage");
    vne::io::volume::VolumeLoader loader;
    vne::io::volume::Volume volume;
    if (!check(loader.load(path, volume), ("VolumeLoader::load: " + path).c_str())) {
        VNE_LOG_ERROR << loader.getLastError();
        return 1;
    }
    printVolumeInfo(volume, "checkerboard.nrrd");
    vne::io::volume::Volume from_mhd;
    if (!check(loader.load(mhd_path, from_mhd), ("VolumeLoader::load: " + mhd_path).c_str())) {
        VNE_LOG_ERROR << loader.getLastError();
        return 1;
    }
    printVolumeInfo(from_mhd, "checkerboard.mhd");
    if (!check(from_mhd.data == volume.data && from_mhd.dims[0] == volume.dims[0] && from_mhd.dims[1] == volume.dims[1]
                   && from_mhd.dims[2] == volume.dims[2],
               "NRRD and MetaImage hold identical voxels")) {
        return 1;
    }

    printSection("Value range and window");
    const auto range = vne::io::volume::computeValueRange(volume);
    if (!check(range.has_value(), "computeValueRange")) {
        return 1;
    }
    VNE_LOG_INFO << "  range: [" << range->min << ", " << range->max << "]";
    const std::vector<std::uint8_t> voxels = vne::io::volume::autoWindowToUint8(volume);
    if (!check(voxels.size() == volume.voxelCount(), "autoWindowToUint8 covers every voxel")) {
        return 1;
    }

    const int w = volume.dims[0];
    const int h = volume.dims[1];
    const int d = volume.dims[2];
    auto at = [&](int x, int y, int z) {
        return voxels[(static_cast<std::size_t>(z) * static_cast<std::size_t>(h) + static_cast<std::size_t>(y))
                          * static_cast<std::size_t>(w)
                      + static_cast<std::size_t>(x)];
    };

    printSection("Write mid-slices and a maximum-intensity projection");
    std::vector<std::uint8_t> axial(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    std::vector<std::uint8_t> coronal(static_cast<std::size_t>(w) * static_cast<std::size_t>(d));
    std::vector<std::uint8_t> sagittal(static_cast<std::size_t>(h) * static_cast<std::size_t>(d));
    std::vector<std::uint8_t> mip(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            axial[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] =
                at(x, y, d / 2);
            for (int z = 0; z < d; ++z) {
                auto& m = mip[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
                m = std::max(m, at(x, y, z));
            }
        }
    }
    for (int z = 0; z < d; ++z) {
        for (int x = 0; x < w; ++x) {
            coronal[static_cast<std::size_t>(z) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] =
                at(x, h / 2, z);
        }
        for (int y = 0; y < h; ++y) {
            sagittal[static_cast<std::size_t>(z) * static_cast<std::size_t>(h) + static_cast<std::size_t>(y)] =
                at(w / 2, y, z);
        }
    }
    if (!check(saveGray("volume_axial.png", axial, w, h, 8), "axial slice written")
        || !check(saveGray("volume_coronal.png", coronal, w, d, 8), "coronal slice written")
        || !check(saveGray("volume_sagittal.png", sagittal, h, d, 8), "sagittal slice written")
        || !check(saveGray("volume_mip.png", mip, w, h, 8), "maximum-intensity projection written")) {
        return 1;
    }

    printSection("Sample dataset layouts and archive lookup");
    const auto ct = vne::io::volume::volume_presets::stanfordCTHead();
    VNE_LOG_INFO << "  stanfordCTHead: " << ct.width << "x" << ct.height << "x" << ct.depth << ", slices named \""
                 << ct.member_prefix << "N\"";
    // Works whether the dataset sits next to us as .tar or .tar.gz.
    const std::string archive = vne::io::volume::resolveVolumeArchiveVariant(
        std::string(VNEIO_TESTDATA_DIR) + "/volumes/archives/slices_4x4x4_u16be.tar.gz");
    VNE_LOG_INFO << "  resolved archive: " << archive;
    vne::io::volume::Volume slices;
    if (!check(loader.load(archive, slices), "load the slice archive")) {
        return 1;
    }
    printVolumeInfo(slices, "slice archive");
    return 0;
}

}  // namespace vne::io::examples

int main() {
    return vne::io::examples::runVolumePreviewExample();
}
