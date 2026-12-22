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
 * @file tar_slice_volume_loader.cpp
 * @brief The public tar slice-stack volume functions: each call uses a fresh TarSliceVolumeReader and reports failures
 * through Result.
 */

#include "vertexnova/io/volume/tar_slice_volume_loader.h"

#include "tar_slice_volume_reader.h"

#include "vertexnova/io/common/status.h"

#include <string>
#include <utility>

namespace vne::io::volume {

vne::io::Result<Volume> loadTarSliceVolume(const std::string& path) {
    TarSliceVolumeReader reader;
    Volume value;
    if (!reader.load(path, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                        reader.getLastError(),
                                                                        path,
                                                                        "TarSliceVolumeLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

vne::io::Result<Volume> loadTarSliceVolume(const std::string& path, const TarSliceVolumeLayout& layout) {
    TarSliceVolumeReader reader;
    Volume value;
    if (!reader.load(path, layout, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                        reader.getLastError(),
                                                                        path,
                                                                        "TarSliceVolumeLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

vne::io::Result<TarSliceVolumeLayout> detectTarSliceLayout(const std::string& path, TarSliceVolumeLayout layout) {
    const TarSliceVolumeReader reader;
    if (!reader.detectLayout(path, layout)) {
        return vne::io::Result<TarSliceVolumeLayout>::failure(
            vne::io::Status::create(vne::io::ErrorCode::eInvalidDimensions,
                                    "cannot detect a slice-stack layout from the archive",
                                    path,
                                    "TarSliceVolumeLoader"));
    }
    return vne::io::Result<TarSliceVolumeLayout>::success(std::move(layout));
}

}  // namespace vne::io::volume
