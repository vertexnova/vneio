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
 * @file tar_slice_volume_loader.h
 * @brief Loader for volumes stored as one tar member per slice (.tar, .tar.gz, .tgz).
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/export.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_loader.h"
#include "vertexnova/io/load_request.h"

#include <string>

namespace vne::io::volume {

/**
 * @brief Layout for a tar/tar.gz archive of numbered 2D slice files stacked into a 3D volume.
 *
 * Slice members are resolved as @c member_subdirectory + member_prefix + index, where @p index
 * runs from @c first_slice_index for @c depth slices. Unspecified fields (0, empty, or a negative
 * @c first_slice_index) can be inferred with detectTarSliceLayout(); fields that are set are kept.
 *
 * @note Changed in 1.9: @c first_slice_index defaults to -1 (detect from the archive) instead of 1. Set it
 *       explicitly to keep a fixed numbering; 0 is a real slice number ("s0", "s1", ...), not "unset".
 */
struct TarSliceVolumeLayout {
    int width = 0;
    int height = 0;
    int depth = 0;
    std::string member_prefix;
    std::string member_subdirectory;
    int first_slice_index = -1;  //!< Number of the first slice member; negative = detect from the archive.
    VolumePixelType pixel_type = VolumePixelType::eUint16;
    bool big_endian = true;
    float spacing[3] = {1.0f, 1.0f, 1.0f};
};

/**
 * @brief Loads a slice-stack volume from a ".tar" / ".tar.gz" / ".tgz" archive, detecting the layout.
 *
 * Detection looks for the longest run of consecutively numbered members with one prefix and one size, and takes
 * the slice dimensions from that size assuming a square slice of the layout's pixel type (16-bit by default). Use the
 * overload with a layout for archives that do not match (non-square slices, other pixel types, gaps in the numbering).
 * Stateless and exception-free: failures come back in the status.
 */
[[nodiscard]] VNEIO_API vne::io::Result<Volume> loadTarSliceVolume(const std::string& path);

/** @brief Loads a slice-stack archive with an explicit @p layout (a negative first_slice_index is detected). */
[[nodiscard]] VNEIO_API vne::io::Result<Volume> loadTarSliceVolume(const std::string& path,
                                                                   const TarSliceVolumeLayout& layout);

/**
 * @brief Completes a partial @p layout from the archive's member index.
 *
 * Only unset fields are filled in. A width or height that is set is kept: when just one of them is set the other
 * is derived from the slice size, and when neither is set the slice is assumed square.
 * @return The completed layout, or eInvalidDimensions when the archive does not describe a slice stack, or its
 *         slice size does not fit the dimensions that were given.
 */
[[nodiscard]] VNEIO_API vne::io::Result<TarSliceVolumeLayout> detectTarSliceLayout(const std::string& path,
                                                                                   TarSliceVolumeLayout layout = {});

}  // namespace vne::io::volume
