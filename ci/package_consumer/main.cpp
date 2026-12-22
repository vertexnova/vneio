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
 * @file main.cpp
 * @brief find_package(VneIo) smoke test: loads one mesh, one image and one volume through AssetIO.
 */

#include "probes.h"
#include "vertexnova/io/asset_io.h"
#include "vertexnova/io/volume/volume_loader_dispatch.h"
#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/version.h"

#include <iostream>
#include <memory>
#include <string>

int main() {
    const std::string root = VNEIO_TESTDATA_DIR;
    vne::io::AssetIO io;
    io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>());
    io.registerImageLoader(std::make_unique<vne::io::image::StbImageLoader>());
    io.registerVolumeLoader(std::make_unique<vne::io::volume::VolumeFileLoader>());

    vne::io::LoadRequest mesh_req;
    mesh_req.asset_type = vne::io::AssetType::eMesh;
    mesh_req.uri = root + "/meshes/minimal.stl";
    const auto mesh = io.loadMesh(mesh_req);

    vne::io::LoadRequest image_req;
    image_req.asset_type = vne::io::AssetType::eImage;
    image_req.uri = root + "/textures/sample.png";
    const auto image = io.loadImage(image_req);

    vne::io::LoadRequest volume_req;
    volume_req.asset_type = vne::io::AssetType::eVolume;
    volume_req.uri = root + "/volumes/small3d.nrrd";
    const auto volume = io.loadVolume(volume_req);

    std::cout << "vneio " << vne::io::kVersionString << ": mesh " << (mesh.ok() ? "ok" : mesh.status.message)
              << ", image " << (image.ok() ? "ok" : image.status.message) << ", volume "
              << (volume.ok() ? "ok" : volume.status.message) << "\n";
    std::string font_report;
    std::string video_report;
    const bool font_ok = probeFont(root, font_report);
    const bool video_ok = probeVideo(root, video_report);
    std::cout << font_report << "\n" << video_report << "\n";
    return (mesh.ok() && image.ok() && volume.ok() && font_ok && video_ok) ? 0 : 1;
}
