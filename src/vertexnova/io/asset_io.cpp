/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   January 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file asset_io.cpp
 * @brief AssetIO: registry that routes load requests to the registered image, mesh and volume loaders.
 */

#include "vertexnova/io/asset_io.h"
#include "vertexnova/io/common/status.h"

namespace vne {
namespace io {

void AssetIO::registerImageLoader(std::unique_ptr<vne::io::image::IImageLoader> loader) {
    if (loader) {
        image_loaders_.push_back(std::move(loader));
    }
}

void AssetIO::registerMeshLoader(std::unique_ptr<vne::io::mesh::IMeshLoader> loader) {
    if (loader) {
        mesh_loaders_.push_back(std::move(loader));
    }
}

void AssetIO::registerVolumeLoader(std::unique_ptr<vne::io::volume::IVolumeLoader> loader) {
    if (loader) {
        volume_loaders_.push_back(std::move(loader));
    }
}

LoadResult<vne::io::image::Image> AssetIO::loadImage(const LoadRequest& request) {
    LoadResult<vne::io::image::Image> result;
    for (const auto& loader : image_loaders_) {
        if (loader->canLoad(request)) {
            result = loader->loadImage(request);
            if (result.ok()) {
                return result;
            }
        }
    }
    if (!result.status.ok()) {
        return result;
    }
    result.status = Status::create(ErrorCode::eUnsupportedFormat,
                                   "No image loader could load: " + request.uri,
                                   request.uri,
                                   "AssetIO");
    return result;
}

LoadResult<vne::io::mesh::Mesh> AssetIO::loadMesh(const LoadRequest& request) {
    LoadResult<vne::io::mesh::Mesh> result;
    for (const auto& loader : mesh_loaders_) {
        if (loader->canLoad(request)) {
            result = loader->loadMesh(request);
            if (result.ok()) {
                return result;
            }
        }
    }
    if (!result.status.ok()) {
        return result;
    }
    result.status = Status::create(ErrorCode::eUnsupportedFormat,
                                   "No mesh loader could load: " + request.uri,
                                   request.uri,
                                   "AssetIO");
    return result;
}

LoadResult<vne::io::volume::Volume> AssetIO::loadVolume(const LoadRequest& request) {
    LoadResult<vne::io::volume::Volume> result;
    for (const auto& loader : volume_loaders_) {
        if (loader->canLoad(request)) {
            result = loader->loadVolume(request);
            if (result.ok()) {
                return result;
            }
        }
    }
    if (!result.status.ok()) {
        return result;
    }
    result.status = Status::create(ErrorCode::eUnsupportedFormat,
                                   "No volume loader could load: " + request.uri,
                                   request.uri,
                                   "AssetIO");
    return result;
}

}  // namespace io
}  // namespace vne
