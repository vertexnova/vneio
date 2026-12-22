#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   June 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file gzip_flat_volume_loader.h
 * @brief Loader for gzip-wrapped dense volume grids (.bin-gz) with dimensions from the file name or a hint.
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/export.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_loader.h"
#include "vertexnova/io/load_request.h"

#include <string>

namespace vne::io::volume {

/** @brief Layout metadata for a dense voxel buffer stored as a single gzip stream. */
struct FlatVolumeLayout {
    int width = 0;
    int height = 0;
    int depth = 0;
    VolumePixelType pixel_type = VolumePixelType::eUint8;
    float spacing[3] = {1.0f, 1.0f, 1.0f};
};

/**
 * @brief Loads a gzip-compressed dense grid (".bin-gz"), detecting the layout.
 *
 * Detection reads the dimensions from the file name ("..._180x216x180_..."), then infers the voxel type (uint8,
 * uint16 or float32) from the uncompressed size stored in the gzip trailer. Without dimensions in the name it
 * accepts a cube of one of those types. Stateless and exception-free.
 */
[[nodiscard]] VNEIO_API vne::io::Result<Volume> loadGzipFlatVolume(const std::string& path);

/** @brief Loads a gzip-compressed dense grid with an explicit @p layout. */
[[nodiscard]] VNEIO_API vne::io::Result<Volume> loadGzipFlatVolume(const std::string& path,
                                                                   const FlatVolumeLayout& layout);

/**
 * @brief Fills in a layout from the file name and the gzip trailer (see loadGzipFlatVolume).
 *
 * What the file says wins: dimensions found in the file name, and the voxel type implied by the trailer's size,
 * replace the matching fields of @p layout. Fields the file says nothing about (the spacing, and the dimensions when
 * the name has none and the size is not a cube) are kept from @p layout.
 * @return The completed layout; eFileNotFound when @p path does not exist, eInvalidDimensions when the
 *         dimensions cannot be determined.
 */
[[nodiscard]] VNEIO_API vne::io::Result<FlatVolumeLayout> detectFlatLayout(const std::string& path,
                                                                           FlatVolumeLayout layout = {});

/**
 * @brief Parses a layout hint such as "180x216x180" or "uint16:64x64x32" (types: uint8/uchar, uint16/ushort,
 *        float32/float) into @p layout.
 * @return false when the text is not a valid hint; @p layout may be partly changed in that case.
 */
[[nodiscard]] VNEIO_API bool parseFlatLayoutHint(const std::string& hint, FlatVolumeLayout& layout);

}  // namespace vne::io::volume
