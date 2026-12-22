/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   April 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file 06_asset_io.cpp
 * @brief Example 06: one AssetIO registry that loads images, meshes and volumes from a LoadRequest.
 *
 * Usage: 06_AssetIO [path...]   (default: one file of each kind from testdata)
 */

#include "example_utils.h"

#include "vertexnova/io/asset_io.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/volume/volume_format.h"
#include "vertexnova/io/volume/volume_file_loader.h"

#include <memory>
#include <string>
#include <vector>

namespace {

/** Picks the asset type from the extension: the registry needs it to know which loaders to ask. */
vne::io::AssetType assetTypeFor(const std::string& path) {
    if (vne::io::image::isSupportedImagePath(path)) {
        return vne::io::AssetType::eImage;
    }
    if (vne::io::volume::volumeLoadRouteFromPath(path) != vne::io::volume::VolumeLoadRoute::eUnknown) {
        return vne::io::AssetType::eVolume;
    }
    return vne::io::AssetType::eMesh;
}

bool loadOne(vne::io::AssetIO& io, const std::string& path) {
    using namespace vne::io;
    LoadRequest request;
    request.uri = path;
    request.asset_type = assetTypeFor(path);
    switch (request.asset_type) {
        case AssetType::eImage: {
            const auto r = io.loadImage(request);
            if (r.ok()) {
                VNE_LOG_INFO << "image " << path << ": " << r->getWidth() << " x " << r->getHeight() << " x "
                             << r->getChannels();
            }
            return examples::succeeded(r.status, "  loadImage");
        }
        case AssetType::eVolume: {
            const auto r = io.loadVolume(request);
            if (r.ok()) {
                examples::printVolumeInfo(*r, "volume " + path);
            }
            return examples::succeeded(r.status, "  loadVolume");
        }
        case AssetType::eMesh: {
            const auto r = io.loadMesh(request);
            if (r.ok()) {
                examples::printMeshInfo(*r, "mesh " + path);
            }
            return examples::succeeded(r.status, "  loadMesh");
        }
    }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;

    // Register during setup; afterwards loads may run from several threads (the bundled loaders are stateless).
    AssetIO io;
    io.registerImageLoader(std::make_unique<image::StbImageLoader>());
    io.registerVolumeLoader(std::make_unique<volume::VolumeFileLoader>());
    io.registerMeshLoader(std::make_unique<mesh::AssimpLoader>());

    std::vector<std::string> paths;
    if (argc > 1) {
        paths.assign(argv + 1, argv + argc);
    } else {
        paths = {examples::testdataPath("textures/sample.jpg"),
                 examples::testdataPath("meshes/minimal.stl"),
                 examples::testdataPath("volumes/small3d.nrrd")};
    }

    examples::printSection("Load through the registry");
    bool ok = true;
    for (const std::string& path : paths) {
        ok = loadOne(io, path) && ok;
    }

    examples::printSection("A type with no registered loader is reported, not guessed");
    AssetIO empty;
    LoadRequest request;
    request.uri = paths.front();
    request.asset_type = AssetType::eImage;
    const auto none = empty.loadImage(request);
    VNE_LOG_INFO << "  " << none.status.toString();
    return ok && !none.ok() ? 0 : 1;
}
