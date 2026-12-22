/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   June 2025
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file assimp_loader.cpp
 * @brief loadMesh(), isSupportedMeshPath() and the AssimpLoader adapter for AssetIO.
 */

#include "vertexnova/io/mesh/assimp_loader.h"

#include "assimp_reader.h"

#include "vertexnova/io/common/paths.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/load_request.h"

#include <assimp/Importer.hpp>

#include <algorithm>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace {

/** Extensions (lower case, with the dot) of every importer this Assimp build contains; built once. */
const std::vector<std::string>& supportedExtensions() {
    static const std::vector<std::string> kExtensions = [] {
        std::string list;  // "*.obj;*.stl;*.ply"
        Assimp::Importer importer;
        importer.GetExtensionList(list);
        std::vector<std::string> out;
        std::size_t start = 0;
        while (start <= list.size()) {
            std::size_t end = list.find(';', start);
            if (end == std::string::npos) {
                end = list.size();
            }
            std::string token = list.substr(start, end - start);
            if (token.size() > 1U && token.front() == '*') {
                token.erase(0, 1);
                out.push_back(vne::io::toLower(token));
            }
            start = end + 1U;
        }
        return out;
    }();
    return kExtensions;
}

}  // namespace

namespace vne::io::mesh {

vne::io::Result<Mesh> loadMesh(const std::string& path, const MeshLoadOptions& options) {
    try {
        AssimpReader reader;
        Mesh mesh;
        if (!reader.loadFile(path, mesh, options)) {
            return vne::io::Result<Mesh>::failure(
                vne::io::Status::create(vne::io::failureCode(reader.getLastErrorCode()),
                                        reader.getLastError(),
                                        path,
                                        "AssimpLoader"));
        }
        return vne::io::Result<Mesh>::success(std::move(mesh));
    } catch (const std::bad_alloc&) {
        // Building the error report itself can run out of memory; the code-only status cannot.
        return vne::io::Result<Mesh>::failure(vne::io::Status::createOutOfMemory(path, "AssimpLoader"));
    }
}

bool isSupportedMeshPath(const std::string& path) {
    const std::string ext = vne::io::extensionLower(path);
    const auto& supported = supportedExtensions();
    return !ext.empty() && std::find(supported.begin(), supported.end(), ext) != supported.end();
}

bool AssimpLoader::canLoad(const vne::io::LoadRequest& request) const {
    return request.asset_type == vne::io::AssetType::eMesh && isSupportedMeshPath(request.uri);
}

vne::io::LoadResult<Mesh> AssimpLoader::loadMesh(const vne::io::LoadRequest& request) {
    return vne::io::mesh::loadMesh(request.uri, options_);
}

}  // namespace vne::io::mesh
