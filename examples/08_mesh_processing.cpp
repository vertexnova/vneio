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
 * @file 08_mesh_processing.cpp
 * @brief Example 08: smooth normals with a crease angle, split a mesh by material, and export the parts as OBJ.
 *
 * Usage: 08_MeshProcessing [mesh]   (also smooths the given mesh on load; default: testdata/meshes/minimal.stl)
 */

#include "example_utils.h"

#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh_exporter.h"
#include "vertexnova/io/mesh/mesh_utils.h"

#include <cmath>
#include <cstddef>
#include <string>

namespace {

/** Two triangles that meet at a 40-degree fold, each with its own material and flat (per-face) normals. */
vne::io::mesh::Mesh createFoldedTwoMaterialMesh() {
    using namespace vne::io::mesh;
    constexpr float kFoldRadians = 40.0f * 3.14159265f / 180.0f;
    const float positions[6][3] =
        {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, 1, 0}, {-std::cos(kFoldRadians), 0, std::sin(kFoldRadians)}};
    const float normals[2][3] = {{0, 0, 1}, {std::sin(kFoldRadians), 0, std::cos(kFoldRadians)}};
    Mesh mesh;
    mesh.vertices.resize(6);
    for (std::size_t i = 0; i < 6; ++i) {
        for (int k = 0; k < 3; ++k) {
            mesh.vertices[i].position[k] = positions[i][k];
            mesh.vertices[i].normal[k] = normals[i / 3][k];
        }
    }
    mesh.indices = {0, 1, 2, 3, 4, 5};
    mesh.materials.resize(2);
    mesh.materials[0].name = "left";
    mesh.materials[1].name = "right";
    mesh.parts = {Submesh{0, 3, 0}, Submesh{3, 3, 1}};
    mesh.has_normals = true;
    recomputeBounds(mesh);
    return mesh;
}

/** Cosine of the angle between the normals of vertices @p a and @p b (1 = identical). */
float normalAgreement(const vne::io::mesh::Mesh& mesh, std::size_t a, std::size_t b) {
    const float* n0 = mesh.vertices[a].normal;
    const float* n1 = mesh.vertices[b].normal;
    return n0[0] * n1[0] + n0[1] * n1[1] + n0[2] * n1[2];
}

}  // namespace

int main(int argc, char** argv) {
    using namespace vne::io;
    examples::LoggingGuard logging;

    examples::printSection("Smooth normals with a crease angle");
    // Vertices 0 and 3 sit on the fold, one in each triangle.
    mesh::Mesh smooth = createFoldedTwoMaterialMesh();
    mesh::Mesh creased = createFoldedTwoMaterialMesh();
    VNE_LOG_INFO << "  before: normals on the fold agree by " << normalAgreement(smooth, 0, 3);
    mesh::smoothNormals(smooth, 60.0f);   // the 40-degree fold is below the limit: averaged
    mesh::smoothNormals(creased, 20.0f);  // above the limit: stays a hard edge
    VNE_LOG_INFO << "  60 degree limit: " << normalAgreement(smooth, 0, 3)
                 << ", 20 degree limit: " << normalAgreement(creased, 0, 3);
    if (!examples::check(normalAgreement(smooth, 0, 3) > 0.999f && normalAgreement(creased, 0, 3) < 0.9f,
                         "smoothing respects the crease angle")) {
        return 1;
    }

    examples::printSection("Split by material and export");
    const mesh::Mesh right = mesh::extractMaterial(smooth, "RIGHT");  // material names compare case-insensitively
    const mesh::Mesh rest = mesh::excludeMaterials(smooth, {"right"});
    examples::printMeshInfo(right, "material \"right\"");
    examples::printMeshInfo(rest, "everything else");
    const std::string right_obj = examples::outputPath("mesh_processing_right.obj");
    const std::string rest_obj = examples::outputPath("mesh_processing_rest.obj");
    if (!examples::succeeded(mesh::exportObj(right_obj, right), "exportObj " + right_obj)
        || !examples::succeeded(mesh::exportObj(rest_obj, rest), "exportObj " + rest_obj)) {
        return 1;
    }

    examples::printSection("Smooth while loading");
    const std::string path = examples::inputPath(argc, argv, "meshes/minimal.stl");
    mesh::MeshLoadOptions options;
    options.smooth_normals_max_angle_deg = 45.0f;
    const auto loaded = mesh::loadMesh(path, options);
    if (!examples::succeeded(loaded.status, "loadMesh " + path)) {
        return 1;
    }
    examples::printMeshInfo(*loaded, "smoothed on load");
    return 0;
}
