#pragma once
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
 * @file volume_utils.h
 * @brief Helpers around loaded volumes: value range, windowing to 8 bits, archive-variant lookup and the layouts
 *        of the well-known Stanford / BrainWeb sample datasets.
 */

#include "vertexnova/io/export.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vne::io::volume {

/** @brief Smallest and largest voxel value of a volume. */
struct ValueRange {
    double min = 0.0;
    double max = 0.0;
};

/**
 * @brief Scans every voxel of a single-component volume.
 * @return nullopt for an empty volume, an unknown pixel type, more than one component, or a buffer that is not
 *         exactly @ref Volume::byteCount() long. NaNs in float volumes are ignored.
 */
[[nodiscard]] VNEIO_API std::optional<ValueRange> computeValueRange(const Volume& volume);

/**
 * @brief Maps voxel values linearly from [@p low, @p high] to 0..255 (values outside are clamped; fractions
 *        are truncated, so the window start maps to 0 and its end to 255).
 * @return One byte per voxel in x-fastest order; empty when the volume is invalid or @p high <= @p low.
 */
[[nodiscard]] VNEIO_API std::vector<std::uint8_t> windowToUint8(const Volume& volume, double low, double high);

/** @brief windowToUint8 over the volume's own value range (a constant volume becomes all zeros). */
[[nodiscard]] VNEIO_API std::vector<std::uint8_t> autoWindowToUint8(const Volume& volume);

/**
 * @brief Finds the archive variant that exists on disk.
 *
 * Returns @p path when it exists. Otherwise a ".tar.gz" path falls back to the same name ending in ".tar" (an
 * archive that was already decompressed) and a ".tar" path to ".tar.gz". If neither exists, @p path is returned
 * unchanged so the caller's load reports the error for the path it asked for.
 */
[[nodiscard]] VNEIO_API std::string resolveVolumeArchiveVariant(const std::string& path);

/** Layouts of widely used teaching datasets, so applications do not repeat their dimensions. */
namespace volume_presets {

/** @brief Stanford "CThead": 256 x 256 x 113 slices named "CThead.N", big-endian uint16, spacing 1 x 1 x 2. */
[[nodiscard]] VNEIO_API TarSliceVolumeLayout stanfordCTHead();

/** @brief Stanford "MRbrain": 256 x 256 x 109 slices named "MRbrain.N", big-endian uint16, spacing 1 x 1 x 2. */
[[nodiscard]] VNEIO_API TarSliceVolumeLayout stanfordMRBrain();

/** @brief BrainWeb T1 phantom: 180 x 216 x 180 uint8 dense grid. */
[[nodiscard]] VNEIO_API FlatVolumeLayout brainWebT1();

}  // namespace volume_presets

}  // namespace vne::io::volume
