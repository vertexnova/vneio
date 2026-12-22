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
 * @file mesh_utils_test.cpp
 * @brief mesh_utils: normal smoothing, material filtering and bounds.
 */

#include "test_support.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_utils.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::mesh;

namespace {

/** Two triangles sharing an edge at the given dihedral angle; vertices are duplicated per face (flat shading). */
Mesh createFoldedQuad(float fold_degrees) {
    const float a = fold_degrees * 3.14159265358979F / 180.0F;
    // Face 1 lies in the XY plane (z=0); face 2 is rotated about the shared edge x=0 (the Y axis).
    const float bx = std::cos(a);
    const float bz = std::sin(a);
    Mesh m;
    m.vertices.resize(6);
    const float pos[6][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, 1, 0}, {-bx, 0, bz}};
    for (int i = 0; i < 6; ++i) {
        for (int k = 0; k < 3; ++k) {
            m.vertices[static_cast<std::size_t>(i)].position[k] = pos[i][k];
        }
    }
    m.indices = {0, 1, 2, 3, 4, 5};
    Material mat;
    mat.name = "m";
    m.materials.push_back(mat);
    m.parts.push_back(Submesh{0, 6, 0});
    // Flat per-face normals.
    for (std::size_t f = 0; f < 2; ++f) {
        const auto& p0 = m.vertices[f * 3].position;
        const auto& p1 = m.vertices[f * 3 + 1].position;
        const auto& p2 = m.vertices[f * 3 + 2].position;
        const float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
        const float e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
        float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (std::size_t k = 0; k < 3; ++k) {
            for (int c = 0; c < 3; ++c) {
                m.vertices[f * 3 + k].normal[c] = n[c] / len;
            }
        }
    }
    m.has_normals = true;
    return m;
}

float dotProduct(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/** Two separate triangles, one per material ("body" and "Glass"). */
Mesh createTwoMaterialMesh() {
    Mesh m;
    m.vertices.resize(6);
    for (std::size_t i = 0; i < 6; ++i) {
        m.vertices[i].position[0] = static_cast<float>(i);
        m.vertices[i].position[1] = static_cast<float>(i) * 2.0f;
    }
    m.indices = {0, 1, 2, 3, 4, 5};
    Material body;
    body.name = "body";
    Material glass;
    glass.name = "Glass";
    m.materials = {body, glass};
    m.parts = {Submesh{0, 3, 0}, Submesh{3, 3, 1}};
    m.has_normals = true;
    return m;
}

}  // namespace

TEST(MeshUtilsTest, SmoothNormalsGentleFoldIsAveragedAcrossTheSharedEdge) {
    Mesh m = createFoldedQuad(20.0f);  // normals differ by 20 degrees
    smoothNormals(m, 30.0f);
    // The shared-edge vertices 0 (face 1) and 3 (face 2) sit at the same position: they now agree.
    EXPECT_NEAR(dotProduct(m.vertices[0].normal, m.vertices[3].normal), 1.0f, 1e-5f);
    // Vertex 1 touches only face 1, so it keeps that face's normal (0,0,1).
    EXPECT_NEAR(m.vertices[1].normal[2], 1.0f, 1e-5f);
}

TEST(MeshUtilsTest, SmoothNormalsSharpCreaseStaysHard) {
    Mesh m = createFoldedQuad(80.0f);  // 80 degrees apart, above the 30 degree limit
    const float before0[3] = {m.vertices[0].normal[0], m.vertices[0].normal[1], m.vertices[0].normal[2]};
    smoothNormals(m, 30.0f);
    EXPECT_NEAR(dotProduct(m.vertices[0].normal, before0), 1.0f, 1e-5f);
    EXPECT_LT(dotProduct(m.vertices[0].normal, m.vertices[3].normal), 0.9f);  // still different
}

TEST(MeshUtilsTest, SmoothNormalsInvalidAngleLeavesMeshUntouched) {
    Mesh m = createFoldedQuad(20.0f);
    const Mesh copy = m;
    smoothNormals(m, 0.0f);
    smoothNormals(m, -5.0f);
    smoothNormals(m, 181.0f);
    smoothNormals(m, std::numeric_limits<float>::quiet_NaN());
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        EXPECT_EQ(std::memcmp(m.vertices[i].normal, copy.vertices[i].normal, sizeof(float) * 3), 0);
    }
}

TEST(MeshUtilsTest, ExtractMaterialCompactsVerticesAndIgnoresCase) {
    const Mesh m = createTwoMaterialMesh();
    const Mesh glass = extractMaterial(m, "glass");
    ASSERT_EQ(glass.vertices.size(), 3U);
    EXPECT_EQ(glass.indices, (std::vector<std::uint32_t>{0, 1, 2}));
    ASSERT_EQ(glass.parts.size(), 1U);
    EXPECT_EQ(glass.parts[0].first_index, 0U);
    EXPECT_EQ(glass.parts[0].index_count, 3U);
    EXPECT_EQ(glass.parts[0].material_index, 1U);  // still indexes the (unchanged) material table
    EXPECT_EQ(glass.materials.size(), 2U);
    EXPECT_EQ(glass.vertices[0].position[0], 3.0f);  // came from source vertex 3
    EXPECT_EQ(glass.aabb_min[0], 3.0f);
    EXPECT_EQ(glass.aabb_max[0], 5.0f);
    EXPECT_EQ(glass.aabb_max[1], 10.0f);
}

TEST(MeshUtilsTest, ExcludeMaterialsKeepsTheRestAndNothingKeptGivesEmpty) {
    const Mesh m = createTwoMaterialMesh();
    const Mesh rest = excludeMaterials(m, {"GLASS"});
    ASSERT_EQ(rest.parts.size(), 1U);
    EXPECT_EQ(rest.parts[0].material_index, 0U);
    EXPECT_EQ(rest.vertices.size(), 3U);
    EXPECT_TRUE(excludeMaterials(m, {"body", "glass"}).isEmpty());
    EXPECT_TRUE(extractMaterial(m, "nope").isEmpty());
    EXPECT_TRUE(filterByMaterial(m, nullptr).isEmpty());
}

TEST(MeshUtilsTest, FilterKeepsSharedVerticesOnceAndSkipsBadIndices) {
    Mesh m = createTwoMaterialMesh();
    m.indices = {0, 1, 2, 2, 1, 99};  // second submesh reuses vertices 1,2 and has an out-of-range index
    const Mesh glass = extractMaterial(m, "Glass");
    EXPECT_EQ(glass.vertices.size(), 2U);
    EXPECT_EQ(glass.indices.size(), 2U);  // index 99 skipped
}

TEST(MeshUtilsTest, RecomputeBoundsHandlesEmptyAndFilled) {
    Mesh m = createTwoMaterialMesh();
    recomputeBounds(m);
    EXPECT_EQ(m.aabb_min[0], 0.0f);
    EXPECT_EQ(m.aabb_max[0], 5.0f);
    Mesh empty;
    empty.aabb_min[0] = 7.0f;
    recomputeBounds(empty);
    EXPECT_EQ(empty.aabb_min[0], 0.0f);
}
