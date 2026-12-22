#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   December 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file sample_volume_datasets.h
 * @brief Layouts of public sample volumes (Stanford CThead and MRbrain, BrainWeb T1) for the examples.
 *
 * These datasets are raw voxels with no header, so the loader needs their layout. The layouts belong to the data,
 * not to vneio: an application keeps them next to its own datasets, as these examples do.
 */

#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_file_loader.h"
#include "vertexnova/io/volume/volume_format.h"

#include <optional>
#include <string>

namespace vne::io::examples {

/** @brief Stanford "CThead": 256 x 256 x 113 slices "CThead.1" .. "CThead.113", big-endian uint16, spacing 1x1x2. */
[[nodiscard]] inline volume::TarSliceVolumeLayout stanfordCtHeadLayout() {
    volume::TarSliceVolumeLayout layout;
    layout.member_prefix = "CThead.";
    layout.first_slice_index = 1;
    layout.width = 256;
    layout.height = 256;
    layout.depth = 113;
    layout.pixel_type = volume::VolumePixelType::eUint16;
    layout.big_endian = true;
    layout.spacing[0] = 1.0f;
    layout.spacing[1] = 1.0f;
    layout.spacing[2] = 2.0f;
    return layout;
}

/** @brief Stanford "MRbrain": like CThead, with 109 slices "MRbrain.1" to "MRbrain.109". */
[[nodiscard]] inline volume::TarSliceVolumeLayout stanfordMrBrainLayout() {
    volume::TarSliceVolumeLayout layout = stanfordCtHeadLayout();
    layout.member_prefix = "MRbrain.";
    layout.depth = 109;
    return layout;
}

/** @brief BrainWeb T1 phantom: one 180 x 216 x 180 uint8 dense grid. */
[[nodiscard]] inline volume::FlatVolumeLayout brainWebT1Layout() {
    volume::FlatVolumeLayout layout;
    layout.width = 180;
    layout.height = 216;
    layout.depth = 180;
    layout.pixel_type = volume::VolumePixelType::eUint8;
    return layout;
}

/**
 * @brief Load hints for the dataset named @p name ("ct-head", "mr-brain" or "brainweb-t1"); nullopt otherwise.
 *
 * The hints also force the dataset's route, so loadVolume rejects a file of the other kind (eInvalidArgument)
 * instead of ignoring the layout.
 */
[[nodiscard]] inline std::optional<volume::VolumeLoadHints> sampleDatasetHints(const std::string& name) {
    volume::VolumeLoadHints hints;
    if (name == "ct-head") {
        hints.format = volume::VolumeLoadRoute::eSliceStackArchive;
        hints.tar_slice = stanfordCtHeadLayout();
    } else if (name == "mr-brain") {
        hints.format = volume::VolumeLoadRoute::eSliceStackArchive;
        hints.tar_slice = stanfordMrBrainLayout();
    } else if (name == "brainweb-t1") {
        hints.format = volume::VolumeLoadRoute::eDenseGridGzip;
        hints.flat = brainWebT1Layout();
    } else {
        return std::nullopt;
    }
    return hints;
}

}  // namespace vne::io::examples
