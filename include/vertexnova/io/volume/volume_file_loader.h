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
 * @file volume_file_loader.h
 * @brief loadVolume() and VolumeFileLoader: load any supported volume file (NRRD, MetaImage, tar slices, gzip flat).
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/export.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_format.h"
#include "vertexnova/io/volume/volume_loader.h"

#include <string>

namespace vne::io::volume {

/**
 * @brief Optional overrides merged with auto-detected layout metadata.
 *
 * Leave dimensions at 0 and strings empty to fully auto-detect. Non-zero / non-empty fields
 * override the detected values (useful for spacing or known dataset presets in applications).
 */
struct VolumeLoadHints {
    VolumeLoadRoute format = VolumeLoadRoute::eUnknown;  //!< Forced route; must agree with the path when set.
    /**
     * Layout for a .bin-gz dense grid. Width, height and depth that are set (> 0) and positive spacings override
     * what is detected. @c pixel_type is used only when all three dimensions are set; with a partial layout the
     * voxel type is inferred from the file size and @c pixel_type is ignored.
     */
    FlatVolumeLayout flat{};
    /**
     * Layout for a tar slice stack. Fields that are set override detection. @c pixel_type and @c big_endian are
     * used only when width, height and depth are all set; with a partial layout they are ignored.
     */
    TarSliceVolumeLayout tar_slice{};
};

/**
 * @brief Loads a volume, routing by path classification (@ref parseVolumePath).
 *
 * - Semantic: @c .nrrd / @c .mhd (self-describing headers)
 * - Wrappers: @c .tar / @c .tar.gz -> slice-stack layout in tar
 * - Wrappers: @c .bin-gz -> dense grid in gzip (not bare @c .gz)
 *
 * Stateless and exception-free, so it is safe to call from several threads. A failure comes back in the status
 * with the path and the reason; the returned volume is empty then.
 */
[[nodiscard]] VNEIO_API vne::io::Result<Volume> loadVolume(const std::string& path, const VolumeLoadHints& hints = {});

/**
 * @brief IVolumeLoader that serves every format loadVolume() knows, for registration with AssetIO.
 *
 * LoadRequest::hint_format selects a route ("tar", "tar.gz", "tar-slice", "tgz", "bin-gz", "gzip-flat") or gives a
 * dense-grid layout ("180x216x180", "uint16:64x64x32").
 */
class VNEIO_API VolumeFileLoader final : public IVolumeLoader {
   public:
    [[nodiscard]] bool canLoad(const vne::io::LoadRequest& request) const override;
    [[nodiscard]] vne::io::LoadResult<Volume> loadVolume(const vne::io::LoadRequest& request) override;
};

}  // namespace vne::io::volume
