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
 * @file 09_mesh_processing.cpp
 * @brief Example 09: smooth normals, split a mesh by material and export OBJ.
 */

#include "example_utils.h"

#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_exporter.h"
#include "vertexnova/io/mesh/mesh_utils.h"

#include <cmath>
#include <string>

namespace {

/** Two quads sharing an edge: a 40-degree fold, with a different material on each half. */
vne::io::mesh::Mesh makeFoldedTwoMaterialMesh() {
    using vne::io::mesh::Material;
    using vne::io::mesh::Submesh;
    vne::io::mesh::Mesh m;
    const float a = 40.0f * 3.14159265f / 180.0f;
    const float bx = std::cos(a);
    const float bz = std::sin(a);
    const float pos[6][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, 1, 0}, {-bx, 0, bz}};
    m.vertices.resize(6);
    for (std::size_t i = 0; i < 6; ++i) {
        for (int k = 0; k < 3; ++k) {
            m.vertices[i].position[k] = pos[i][k];
        }
    }
    m.indices = {0, 1, 2, 3, 4, 5};
    Material left;
    left.name = "left";
    Material right;
    right.name = "right";
    m.materials = {left, right};
    m.parts = {Submesh{0, 3, 0}, Submesh{3, 3, 1}};
    // Flat shading: each triangle carries its own face normal.
    for (std::size_t f = 0; f < 2; ++f) {
        const auto& p0 = m.vertices[f * 3].position;
        const auto& p1 = m.vertices[f * 3 + 1].position;
        const auto& p2 = m.vertices[f * 3 + 2].position;
        const float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
        const float e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
        const float n[3] = {e1[1] * e2[2] - e1[2] * e2[1],
                            e1[2] * e2[0] - e1[0] * e2[2],
                            e1[0] * e2[1] - e1[1] * e2[0]};
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (std::size_t k = 0; k < 3; ++k) {
            for (int c = 0; c < 3; ++c) {
                m.vertices[f * 3 + k].normal[c] = n[c] / len;
            }
        }
    }
    m.has_normals = true;
    vne::io::mesh::recomputeBounds(m);
    return m;
}

float dot(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

}  // namespace

namespace vne::io::examples {

int runMeshProcessingExample();

int runMeshProcessingExample() {
    LoggingGuard logging_guard;

    printSection("Smooth normals across a gentle fold");
    vne::io::mesh::Mesh mesh = makeFoldedTwoMaterialMesh();
    // Vertices 0 and 3 share a position on the fold but belong to different faces.
    VNE_LOG_INFO << "  before: cos(angle between the two fold normals) = "
                 << dot(mesh.vertices[0].normal, mesh.vertices[3].normal);
    vne::io::mesh::smoothNormals(mesh, 60.0f);
    const float after = dot(mesh.vertices[0].normal, mesh.vertices[3].normal);
    VNE_LOG_INFO << "  after 60 degree smoothing: " << after;
    if (!check(after > 0.999f, "fold normals now agree")) {
        return 1;
    }
    vne::io::mesh::Mesh creased = makeFoldedTwoMaterialMesh();
    vne::io::mesh::smoothNormals(creased, 20.0f);  // the fold is 40 degrees, so it stays a crease
    if (!check(dot(creased.vertices[0].normal, creased.vertices[3].normal) < 0.9f,
               "a 20 degree limit keeps the crease")) {
        return 1;
    }

    printSection("Split by material");
    const vne::io::mesh::Mesh right = vne::io::mesh::extractMaterial(mesh, "RIGHT");
    const vne::io::mesh::Mesh rest = vne::io::mesh::excludeMaterials(mesh, {"right"});
    printMeshInfo(right, "extractMaterial(\"RIGHT\")");
    printMeshInfo(rest, "excludeMaterials({\"right\"})");
    if (!check(right.getVertexCount() == 3 && rest.getVertexCount() == 3, "each half has its own 3 vertices")) {
        return 1;
    }

    printSection("Export OBJ");
    const std::string out = tmpPath("mesh_processing_right.obj");
    std::string error;
    if (!check(vne::io::mesh::exportObj(out, right, {}, &error), ("exportObj: " + out).c_str())) {
        VNE_LOG_ERROR << error;
        return 1;
    }

    printSection("Smoothing while loading");
    vne::io::mesh::AssimpLoader loader;
    vne::io::mesh::AssimpLoaderOptions options;
    options.smooth_normals_max_angle_deg = 45.0f;
    vne::io::mesh::Mesh loaded;
    const std::string stl = std::string(VNEIO_TESTDATA_DIR) + "/meshes/minimal.stl";
    if (!check(loader.loadFile(stl, loaded, options), ("loadFile with smoothing: " + stl).c_str())) {
        VNE_LOG_ERROR << loader.getLastError();
        return 1;
    }
    printMeshInfo(loaded, "minimal.stl");
    return 0;
}

}  // namespace vne::io::examples

int main() {
    return vne::io::examples::runMeshProcessingExample();
}
