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
 * @file volume_file_loader.cpp
 * @brief loadVolume() and the VolumeFileLoader adapter for AssetIO.
 */

#include "vertexnova/io/volume/volume_file_loader.h"

#include "volume_dispatcher.h"

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"

#include <string>
#include <utility>

namespace vne::io::volume {

vne::io::Result<Volume> loadVolume(const std::string& path, const VolumeLoadHints& hints) {
    VolumeDispatcher dispatcher;
    Volume value;
    if (!dispatcher.load(path, value, hints)) {
        return vne::io::Result<Volume>::failure(
            vne::io::Status::create(vne::io::failureCode(dispatcher.getLastErrorCode()),
                                    dispatcher.getLastError(),
                                    path,
                                    "VolumeLoader"));
    }
    return vne::io::Result<Volume>::success(std::move(value));
}

bool VolumeFileLoader::canLoad(const vne::io::LoadRequest& request) const {
    return request.asset_type == vne::io::AssetType::eVolume
           && volumeLoadRouteFromPath(request.uri) != VolumeLoadRoute::eUnknown;
}

vne::io::LoadResult<Volume> VolumeFileLoader::loadVolume(const vne::io::LoadRequest& request) {
    VolumeLoadHints hints;
    if (request.hint_format == "tar" || request.hint_format == "tar.gz" || request.hint_format == "tar-slice"
        || request.hint_format == "tgz") {
        hints.format = VolumeLoadRoute::eSliceStackArchive;
    } else if (request.hint_format == "bin-gz" || request.hint_format == "gzip-flat") {
        hints.format = VolumeLoadRoute::eDenseGridGzip;
    } else if (!request.hint_format.empty() && parseFlatLayoutHint(request.hint_format, hints.flat)) {
        hints.format = VolumeLoadRoute::eDenseGridGzip;
    }
    return vne::io::volume::loadVolume(request.uri, hints);
}

}  // namespace vne::io::volume
