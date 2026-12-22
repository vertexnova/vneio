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
 * @file gzip_flat_volume_loader.cpp
 * @brief The public gzip dense-grid volume functions: each call uses a fresh GzipFlatVolumeReader and reports failures
 * through Result.
 */

#include "vertexnova/io/volume/gzip_flat_volume_loader.h"

#include "gzip_flat_volume_reader.h"

#include "vertexnova/io/common/status.h"

#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

namespace vne::io::volume {

vne::io::Result<Volume> loadGzipFlatVolume(const std::string& path) {
    GzipFlatVolumeReader reader;
    Volume value;
    if (!reader.load(path, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                        reader.getLastError(),
                                                                        path,
                                                                        "GzipFlatVolumeLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

vne::io::Result<Volume> loadGzipFlatVolume(const std::string& path, const FlatVolumeLayout& layout) {
    GzipFlatVolumeReader reader;
    Volume value;
    if (!reader.load(path, layout, value)) {
        return vne::io::Result<Volume>::failure(vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                                                        reader.getLastError(),
                                                                        path,
                                                                        "GzipFlatVolumeLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

vne::io::Result<FlatVolumeLayout> detectFlatLayout(const std::string& path, FlatVolumeLayout layout) {
    const GzipFlatVolumeReader reader;
    if (!reader.detectLayout(path, layout)) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            return vne::io::Result<FlatVolumeLayout>::failure(vne::io::Status::create(vne::io::ErrorCode::eFileNotFound,
                                                                                      "file not found",
                                                                                      path,
                                                                                      "GzipFlatVolumeLoader"));
        }
        return vne::io::Result<FlatVolumeLayout>::failure(
            vne::io::Status::create(vne::io::ErrorCode::eInvalidDimensions,
                                    "cannot determine the dimensions of the gzip dense grid",
                                    path,
                                    "GzipFlatVolumeLoader"));
    }
    return vne::io::Result<FlatVolumeLayout>::success(layout);
}

bool parseFlatLayoutHint(const std::string& hint, FlatVolumeLayout& layout) {
    return GzipFlatVolumeReader::parseLayoutHint(hint, layout);
}

}  // namespace vne::io::volume
