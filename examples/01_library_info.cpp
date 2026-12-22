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
 * @file 01_library_info.cpp
 * @brief Example 01: print the vneio version and which file types each module accepts. Touches no files.
 *
 * Usage: 01_LibraryInfo [path...]   (classifies the given paths instead of the built-in list)
 */

#include "example_utils.h"

#include "vertexnova/io/image/image.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/version.h"
#include "vertexnova/io/volume/volume_format.h"

#include <string>
#include <vector>

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;

    VNE_LOG_INFO << "vneio " << kVersionString;

    std::vector<std::string> paths = {"photo.png",
                                      "photo.JPG",
                                      "hdr.hdr",
                                      "anim.gif",
                                      "scan.nrrd",
                                      "scan.nhdr",
                                      "scan.mha",
                                      "CThead.tar.gz",
                                      "brain.bin-gz",
                                      "brain.gz",
                                      "model.obj",
                                      "model.glb",
                                      "part.stl",
                                      "scene.usd",
                                      "notes.txt"};
    if (argc > 1) {
        paths.assign(argv + 1, argv + argc);
    }

    examples::printSection("Who handles which path");
    for (const std::string& path : paths) {
        std::string handlers;
        if (image::isSupportedImagePath(path)) {
            handlers += " image";
        }
        if (mesh::isSupportedMeshPath(path)) {
            handlers += " mesh";
        }
        const volume::VolumeLoadRoute route = volume::volumeLoadRouteFromPath(path);
        if (route != volume::VolumeLoadRoute::eUnknown) {
            handlers += std::string(" volume(") + volume::volumeLoadRouteName(route) + ")";
        }
        VNE_LOG_INFO << "  " << path << " ->" << (handlers.empty() ? " nothing" : handlers);
    }

    examples::printSection("Error codes");
    for (int code = 0; code <= static_cast<int>(ErrorCode::eThirdPartyError); ++code) {
        VNE_LOG_INFO << "  " << code << "  " << errorCodeName(static_cast<ErrorCode>(code));
    }
    return 0;
}
