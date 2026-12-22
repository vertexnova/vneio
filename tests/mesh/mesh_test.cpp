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
 * @file mesh_test.cpp
 * @brief Meshes: Assimp loading, malformed meshes, normal smoothing, material filtering, bounds and OBJ export.
 */

#include "test_support.h"

#include "vertexnova/io/asset_io.h"
#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/volume/mhd_loader.h"
#include "vertexnova/io/volume/nrrd_loader.h"
#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_exporter.h"
#include "vertexnova/io/volume/volume_loader_dispatch.h"
#include "vertexnova/io/volume/volume_utils.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_exporter.h"
#include "vertexnova/io/mesh/mesh_loader.h"
#include "vertexnova/io/mesh/mesh_utils.h"

#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using namespace vne::io::mesh;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
using vne::io::test::loadInto;
using vne::io::test::succeeded;
namespace fs = std::filesystem;
using namespace vne::io::image;
using namespace vne::io::volume;
using vne::io::test::TempDirTest;

namespace {

const std::string kMeshPath = getTestdataPath("meshes/minimal.stl");
const std::string kNonExistentPath = getTestdataPath("meshes/does_not_exist.stl");
const std::string kInvalidMeshPath = getTestdataPath("meshes/invalid_mesh.stl");

class MeshSafetyTest : public ::testing::Test {
   protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        dir_ = fs::temp_directory_path() / (std::string("vneio_mesh_safety_") + info->name());
        fs::remove_all(dir_);
        fs::create_directories(dir_);
    }
    void TearDown() override { fs::remove_all(dir_); }

    std::string write(const std::string& name, const std::string& text) const {
        const std::string p = (dir_ / name).string();
        std::ofstream f(p, std::ios::binary);
        f << text;
        return p;
    }

    fs::path dir_;
};

/** Every index in a loaded mesh must address an existing vertex. */
void expectAllIndicesInRange(const Mesh& mesh) {
    const std::size_t vertex_count = mesh.vertices.size();
    for (const std::uint32_t index : mesh.indices) {
        ASSERT_LT(index, vertex_count);
    }
}

/** Two triangles sharing an edge at the given dihedral angle; vertices are duplicated per face (flat shading). */
Mesh makeFoldedQuad(float fold_degrees) {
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

float dot(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/** Two separate triangles, one per material ("body" and "Glass"). */
Mesh makeTwoMaterialMesh() {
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

class MeshLoaderTest : public ::testing::Test {
   protected:
    void SetUp() override {
        if (!std::filesystem::exists(kMeshPath)) {
            FAIL() << "Missing test fixture (mesh): " << kMeshPath << " (testdata is committed to the repository)";
        }
    }
    void TearDown() override {}
};

TEST_F(MeshLoaderTest, DefaultConstructor) {
    Mesh mesh;
    EXPECT_TRUE(mesh.isEmpty());
    EXPECT_EQ(mesh.getVertexCount(), 0u);
    EXPECT_EQ(mesh.getIndexCount(), 0u);
    EXPECT_EQ(mesh.getSubmeshCount(), 0u);
    EXPECT_EQ(mesh.getMaterialCount(), 0u);
    EXPECT_TRUE(mesh.vertices.empty());
    EXPECT_TRUE(mesh.indices.empty());
    EXPECT_TRUE(mesh.parts.empty());
    EXPECT_TRUE(mesh.materials.empty());
}

TEST_F(MeshLoaderTest, AssimpLoaderAdapterAcceptsOnlyMeshRequestsForKnownFormats) {
    const AssimpLoader loader;
    vne::io::LoadRequest request;
    request.asset_type = vne::io::AssetType::eMesh;
    request.uri = "model.OBJ";
    EXPECT_TRUE(loader.canLoad(request));
    request.uri = "model.xyz_unknown";
    EXPECT_FALSE(loader.canLoad(request));
    request.uri = "model.obj";
    request.asset_type = vne::io::AssetType::eImage;
    EXPECT_FALSE(loader.canLoad(request));
}

TEST_F(MeshLoaderTest, LoadTeapotSTL) {
    Mesh mesh;

    MeshLoadOptions opts;
    opts.triangulate = true;
    opts.calc_normals_if_missing = true;
    opts.pre_transform_vertices = false;
    opts.flip_uvs = false;
    opts.gen_tangents = false;

    EXPECT_TRUE(loadInto(loadMesh(kMeshPath, opts), mesh));
    EXPECT_FALSE(mesh.isEmpty());

    EXPECT_GT(mesh.getVertexCount(), 0u);
    EXPECT_GT(mesh.getIndexCount(), 0u);
    EXPECT_GT(mesh.getSubmeshCount(), 0u);
    EXPECT_FALSE(mesh.vertices.empty());
    EXPECT_FALSE(mesh.indices.empty());
    EXPECT_FALSE(mesh.parts.empty());

    for (size_t i = 0; i < mesh.indices.size(); ++i) {
        EXPECT_LT(mesh.indices[i], mesh.getVertexCount());
    }
    EXPECT_EQ(mesh.getIndexCount() % 3, 0u);

    for (const auto& part : mesh.parts) {
        EXPECT_LE(part.first_index + part.index_count, mesh.getIndexCount());
        EXPECT_GT(part.index_count, 0u);
        EXPECT_EQ(part.index_count % 3, 0u);
    }
}

TEST_F(MeshLoaderTest, LoadWithOptions) {
    Mesh mesh;

    MeshLoadOptions safe_opts;
    safe_opts.triangulate = true;
    safe_opts.calc_normals_if_missing = true;
    safe_opts.pre_transform_vertices = false;
    safe_opts.flip_uvs = false;
    safe_opts.gen_tangents = false;

    EXPECT_TRUE(loadInto(loadMesh(kMeshPath, safe_opts), mesh));
    EXPECT_FALSE(mesh.isEmpty());

    Mesh mesh_custom;
    MeshLoadOptions custom_opts;
    custom_opts.flip_uvs = false;
    custom_opts.gen_tangents = false;
    custom_opts.triangulate = true;
    custom_opts.calc_normals_if_missing = true;
    custom_opts.pre_transform_vertices = false;

    EXPECT_TRUE(loadInto(loadMesh(kMeshPath, custom_opts), mesh_custom));
    EXPECT_FALSE(mesh_custom.isEmpty());
    EXPECT_GT(mesh_custom.getVertexCount(), 0u);
    EXPECT_GT(mesh_custom.getIndexCount(), 0u);
    EXPECT_GT(mesh_custom.getSubmeshCount(), 0u);
}

TEST_F(MeshLoaderTest, LoadNonExistentFile) {
    const auto result = loadMesh(kNonExistentPath);

    EXPECT_FALSE(result.ok());
    EXPECT_TRUE(result->isEmpty());
    EXPECT_FALSE(result.status.message.empty());
    EXPECT_EQ(result.status.path, kNonExistentPath);
    EXPECT_EQ(result.status.code, ErrorCode::eFileNotFound) << "a missing file is not a parse error";
}

TEST_F(MeshLoaderTest, FormatSupport) {
    EXPECT_TRUE(isSupportedMeshPath("test.stl"));
    EXPECT_TRUE(isSupportedMeshPath("test.obj"));
    EXPECT_FALSE(isSupportedMeshPath("test.xyz"));
    EXPECT_FALSE(isSupportedMeshPath("test.unknown"));
}

TEST_F(MeshLoaderTest, VertexAttributes) {
    Mesh mesh;

    MeshLoadOptions opts;
    opts.triangulate = true;
    opts.calc_normals_if_missing = true;
    opts.pre_transform_vertices = false;
    opts.flip_uvs = false;
    opts.gen_tangents = false;

    EXPECT_TRUE(loadInto(loadMesh(kMeshPath, opts), mesh));
    EXPECT_FALSE(mesh.isEmpty());

    for (const auto& vertex : mesh.vertices) {
        float pos_magnitude = vertex.position[0] * vertex.position[0] + vertex.position[1] * vertex.position[1]
                              + vertex.position[2] * vertex.position[2];
        EXPECT_GE(pos_magnitude, 0.0f);

        float normal_magnitude = vertex.normal[0] * vertex.normal[0] + vertex.normal[1] * vertex.normal[1]
                                 + vertex.normal[2] * vertex.normal[2];
        EXPECT_NEAR(normal_magnitude, 1.0f, 0.01f);

        EXPECT_GE(vertex.texcoord0[0], 0.0f);
        EXPECT_LE(vertex.texcoord0[0], 1.0f);
        EXPECT_GE(vertex.texcoord0[1], 0.0f);
        EXPECT_LE(vertex.texcoord0[1], 1.0f);
    }
}

TEST_F(MeshLoaderTest, MeshProperties) {
    Mesh mesh;

    MeshLoadOptions opts;
    opts.triangulate = true;
    opts.calc_normals_if_missing = true;
    opts.pre_transform_vertices = false;
    opts.flip_uvs = false;
    opts.gen_tangents = false;

    EXPECT_TRUE(loadInto(loadMesh(kMeshPath, opts), mesh));
    EXPECT_FALSE(mesh.isEmpty());

    EXPECT_EQ(mesh.name, kMeshPath);
    EXPECT_GE(mesh.getMaterialCount(), 0u);

    for (const auto& part : mesh.parts) {
        if (mesh.getMaterialCount() > 0) {
            EXPECT_LT(part.material_index, mesh.getMaterialCount());
        }
    }
}

TEST_F(MeshLoaderTest, ErrorHandling) {
    const auto empty_path = loadMesh("");
    EXPECT_FALSE(empty_path.ok());
    EXPECT_TRUE(empty_path->isEmpty());
    EXPECT_FALSE(empty_path.status.message.empty());

    if (std::filesystem::exists(kInvalidMeshPath)) {
        const auto invalid = loadMesh(kInvalidMeshPath);
        EXPECT_FALSE(invalid.ok());
        EXPECT_TRUE(invalid->isEmpty());
        EXPECT_FALSE(invalid.status.message.empty());
    }
}

TEST_F(MeshLoaderTest, MultipleLoads) {
    Mesh mesh1, mesh2;

    MeshLoadOptions opts;
    opts.triangulate = true;
    opts.calc_normals_if_missing = true;
    opts.pre_transform_vertices = false;
    opts.flip_uvs = false;
    opts.gen_tangents = false;

    EXPECT_TRUE(loadInto(loadMesh(kMeshPath, opts), mesh1));
    EXPECT_TRUE(loadInto(loadMesh(kMeshPath, opts), mesh2));

    EXPECT_FALSE(mesh1.isEmpty());
    EXPECT_FALSE(mesh2.isEmpty());
    EXPECT_EQ(mesh1.getVertexCount(), mesh2.getVertexCount());
    EXPECT_EQ(mesh1.getIndexCount(), mesh2.getIndexCount());
    EXPECT_EQ(mesh1.getSubmeshCount(), mesh2.getSubmeshCount());
}

TEST_F(MeshLoaderTest, LoadViaAssetIO) {
    vne::io::AssetIO io;
    io.registerMeshLoader(std::make_unique<AssimpLoader>());

    vne::io::LoadRequest request;
    request.asset_type = vne::io::AssetType::eMesh;
    request.uri = kMeshPath;

    auto result = io.loadMesh(request);
    ASSERT_TRUE(result.ok()) << result.status.message;
    EXPECT_FALSE(result.value.isEmpty());
    EXPECT_GT(result.value.getVertexCount(), 0u);
}

TEST_F(MeshLoaderTest, LoadViaAssetIOWithOptions) {
    MeshLoadOptions opts;
    opts.generate_barycentrics = true;

    vne::io::AssetIO io;
    io.registerMeshLoader(std::make_unique<AssimpLoader>(opts));

    vne::io::LoadRequest request;
    request.asset_type = vne::io::AssetType::eMesh;
    request.uri = kMeshPath;

    auto result = io.loadMesh(request);
    ASSERT_TRUE(result.ok()) << result.status.message;
    EXPECT_FALSE(result.value.isEmpty());
    EXPECT_GT(result.value.getVertexCount(), 0u);
    EXPECT_GT(result.value.getIndexCount(), 0u);

    size_t non_zero_bary = 0;
    for (const auto& v : result.value.vertices) {
        if (v.barycentric[0] != 0.0f || v.barycentric[1] != 0.0f || v.barycentric[2] != 0.0f) {
            ++non_zero_bary;
        }
    }
    EXPECT_GT(non_zero_bary, 0u) << "generate_barycentrics should populate VertexAttributes::barycentric";
}

TEST_F(MeshLoaderTest, AssetIOUnsupportedFormatReturnsError) {
    vne::io::AssetIO io;
    io.registerMeshLoader(std::make_unique<AssimpLoader>());

    vne::io::LoadRequest request;
    request.asset_type = vne::io::AssetType::eMesh;
    request.uri = "model.xyz_unknown";

    auto result = io.loadMesh(request);
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(result.status.code, vne::io::ErrorCode::eUnsupportedFormat);
}

// Regression tests: malformed meshes must be rejected, never produce indices outside the vertex buffer.

TEST_F(MeshSafetyTest, ValidObjLoadsWithInRangeIndices) {
    const std::string p = write("tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    Mesh mesh;
    ASSERT_TRUE(loadInto(loadMesh(p), mesh));
    EXPECT_EQ(mesh.indices.size(), 3U);
    expectAllIndicesInRange(mesh);
}

TEST_F(MeshSafetyTest, ObjFaceReferencingMissingVertexIsRejected) {
    const std::string p = write("bad.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n");
    const auto result = loadMesh(p);
    EXPECT_FALSE(result.ok());
    EXPECT_NE(result.status.code, ErrorCode::eOk);
    EXPECT_TRUE(result->indices.empty()) << "no half-filled mesh may be left behind";
}

TEST_F(MeshSafetyTest, ObjNegativeIndexBeyondStartIsRejected) {
    const std::string p = write("neg.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf -1 -2 -7\n");
    Mesh mesh;
    EXPECT_FALSE(loadInto(loadMesh(p), mesh));
}

TEST_F(MeshSafetyTest, ErrorCodeIsReportedThroughLoadRequest) {
    const std::string p = write("bad2.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n");
    AssimpLoader loader;
    vne::io::LoadRequest request;
    request.asset_type = vne::io::AssetType::eMesh;
    request.uri = p;
    const auto result = loader.loadMesh(request);
    EXPECT_FALSE(result.ok());
    EXPECT_NE(result.status.code, ErrorCode::eOk);
}

TEST_F(MeshSafetyTest, EmptyFileIsRejected) {
    const std::string p = write("empty.obj", "");
    Mesh mesh;
    EXPECT_FALSE(loadInto(loadMesh(p), mesh));
}

TEST_F(MeshSafetyTest, FileWithOnlyVerticesAndNoFacesIsRejected) {
    const std::string p = write("points.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\n");
    Mesh mesh;
    EXPECT_FALSE(loadInto(loadMesh(p), mesh));
}

TEST(AssimpExtensions, CaseInsensitiveAndRejectsUnknown) {
    EXPECT_TRUE(isSupportedMeshPath("a.stl"));
    EXPECT_TRUE(isSupportedMeshPath("A.STL"));
    EXPECT_TRUE(isSupportedMeshPath("dir.with.dots/model.Obj"));
    EXPECT_FALSE(isSupportedMeshPath("model.xyz_unknown"));
    EXPECT_FALSE(isSupportedMeshPath("no_extension"));
    EXPECT_FALSE(isSupportedMeshPath("dir.stl/no_extension"));  // the dot belongs to a folder
}

// ---- Mesh helpers ----

TEST(MeshSmooth, GentleFoldIsAveragedAcrossTheSharedEdge) {
    Mesh m = makeFoldedQuad(20.0f);  // normals differ by 20 degrees
    smoothNormals(m, 30.0f);
    // The shared-edge vertices 0 (face 1) and 3 (face 2) sit at the same position: they now agree.
    EXPECT_NEAR(dot(m.vertices[0].normal, m.vertices[3].normal), 1.0f, 1e-5f);
    // Vertex 1 touches only face 1, so it keeps that face's normal (0,0,1).
    EXPECT_NEAR(m.vertices[1].normal[2], 1.0f, 1e-5f);
}

TEST(MeshSmooth, SharpCreaseStaysHard) {
    Mesh m = makeFoldedQuad(80.0f);  // 80 degrees apart, above the 30 degree limit
    const float before0[3] = {m.vertices[0].normal[0], m.vertices[0].normal[1], m.vertices[0].normal[2]};
    smoothNormals(m, 30.0f);
    EXPECT_NEAR(dot(m.vertices[0].normal, before0), 1.0f, 1e-5f);
    EXPECT_LT(dot(m.vertices[0].normal, m.vertices[3].normal), 0.9f);  // still different
}

TEST(MeshSmooth, InvalidAngleLeavesMeshUntouched) {
    Mesh m = makeFoldedQuad(20.0f);
    const Mesh copy = m;
    smoothNormals(m, 0.0f);
    smoothNormals(m, -5.0f);
    smoothNormals(m, 181.0f);
    smoothNormals(m, std::numeric_limits<float>::quiet_NaN());
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        EXPECT_EQ(std::memcmp(m.vertices[i].normal, copy.vertices[i].normal, sizeof(float) * 3), 0);
    }
}

TEST(MeshFilter, ExtractMaterialCompactsVerticesAndIgnoresCase) {
    const Mesh m = makeTwoMaterialMesh();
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

TEST(MeshFilter, ExcludeMaterialsKeepsTheRestAndNothingKeptGivesEmpty) {
    const Mesh m = makeTwoMaterialMesh();
    const Mesh rest = excludeMaterials(m, {"GLASS"});
    ASSERT_EQ(rest.parts.size(), 1U);
    EXPECT_EQ(rest.parts[0].material_index, 0U);
    EXPECT_EQ(rest.vertices.size(), 3U);
    EXPECT_TRUE(excludeMaterials(m, {"body", "glass"}).isEmpty());
    EXPECT_TRUE(extractMaterial(m, "nope").isEmpty());
    EXPECT_TRUE(filterByMaterial(m, nullptr).isEmpty());
}

TEST(MeshFilter, SharedVerticesAreKeptOnceAndBadIndicesSkipped) {
    Mesh m = makeTwoMaterialMesh();
    m.indices = {0, 1, 2, 2, 1, 99};  // second submesh reuses vertices 1,2 and has an out-of-range index
    const Mesh glass = extractMaterial(m, "Glass");
    EXPECT_EQ(glass.vertices.size(), 2U);
    EXPECT_EQ(glass.indices.size(), 2U);  // index 99 skipped
}

TEST(MeshBounds, RecomputeHandlesEmptyAndFilled) {
    Mesh m = makeTwoMaterialMesh();
    recomputeBounds(m);
    EXPECT_EQ(m.aabb_min[0], 0.0f);
    EXPECT_EQ(m.aabb_max[0], 5.0f);
    Mesh empty;
    empty.aabb_min[0] = 7.0f;
    recomputeBounds(empty);
    EXPECT_EQ(empty.aabb_min[0], 0.0f);
}

TEST(MeshSmooth, LoaderOptionSmoothsCubeOnLoad) {
    const std::string path = getTestdataPath("meshes/minimal.stl");
    MeshLoadOptions flat;
    MeshLoadOptions smooth;
    smooth.smooth_normals_max_angle_deg = 60.0f;
    Mesh a;
    Mesh b;
    ASSERT_TRUE(loadInto(loadMesh(path, flat), a));
    ASSERT_TRUE(loadInto(loadMesh(path, smooth), b));
    EXPECT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_TRUE(b.has_normals);
}

class MeshExportTest : public TempDirTest {};

TEST_F(MeshExportTest, ObjExportRejectsOutOfRangeSubmeshAndIndices) {
    vne::io::mesh::Mesh mesh;
    mesh.vertices.resize(3);
    mesh.indices = {0, 1, 2};
    mesh.parts.push_back(vne::io::mesh::Submesh{0, 6, 0});  // claims six indices, buffer has three
    const vne::io::Status bad_part = vne::io::mesh::exportObj((dir_ / "bad_part.obj").string(), mesh, {});
    EXPECT_EQ(bad_part.code, vne::io::ErrorCode::eInvalidArgument);
    EXPECT_FALSE(bad_part.message.empty());
    EXPECT_FALSE(fs::exists(dir_ / "bad_part.obj"));

    mesh.parts.clear();
    mesh.indices = {0, 1, 7};  // vertex 7 does not exist
    const vne::io::Status bad_index = vne::io::mesh::exportObj((dir_ / "bad_index.obj").string(), mesh, {});
    EXPECT_EQ(bad_index.code, vne::io::ErrorCode::eInvalidArgument);
    EXPECT_FALSE(bad_index.message.empty());
}
