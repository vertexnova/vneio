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
 * @file 05_load_mesh.cpp
 * @brief Example 05: load a mesh through Assimp with default and with tuned options.
 *
 * Usage: 05_LoadMesh [mesh]   (default: testdata/meshes/minimal.ply)
 */

#include "example_utils.h"

#include "vertexnova/io/mesh/assimp_loader.h"

#include <string>

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;
    const std::string path = examples::inputPath(argc, argv, "meshes/minimal.ply");

    examples::printSection("Default options");
    const Result<mesh::Mesh> plain = mesh::loadMesh(path);
    if (!examples::succeeded(plain.status, "loadMesh " + path)) {
        return 1;
    }
    examples::printMeshInfo(*plain, "mesh");
    for (const mesh::Submesh& part : plain->parts) {
        const std::string& name = part.material_index < plain->materials.size()
                                      ? plain->materials[part.material_index].name
                                      : std::string("<none>");
        VNE_LOG_INFO << "  submesh: " << part.index_count / 3 << " triangles, material \"" << name << "\"";
    }

    examples::printSection("Normalized to a unit sphere, with normals and barycentrics");
    mesh::MeshLoadOptions options;
    options.normalize_to_unit_sphere = true;
    options.calc_normals_if_missing = true;
    options.generate_barycentrics = true;
    const auto tuned = mesh::loadMesh(path, options);
    if (!examples::succeeded(tuned.status, "loadMesh with options")) {
        return 1;
    }
    examples::printMeshInfo(*tuned, "mesh");
    if (!examples::check(tuned->has_normals, "normals were generated")) {
        return 1;
    }

    examples::printSection("Errors come back in the status");
    const auto missing = mesh::loadMesh(examples::testdataPath("meshes/does_not_exist.obj"));
    VNE_LOG_INFO << "  " << missing.status.toString();
    return missing.ok() ? 1 : 0;
}
