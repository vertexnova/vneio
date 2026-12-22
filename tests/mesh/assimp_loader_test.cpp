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
 * @file assimp_loader_test.cpp
 * @brief loadMesh(), isSupportedMeshPath() and AssimpLoader: real files, options, AssetIO routing and malformed input.
 */

#include "test_support.h"
#include "vertexnova/io/asset_io.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

#include <gtest/gtest.h>

using namespace vne::io::mesh;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
using vne::io::test::loadInto;
using vne::io::test::TempDirTest;
namespace fs = std::filesystem;
using vne::io::AssetIO;
using vne::io::AssetType;
using vne::io::LoadRequest;

namespace {

const std::string kMeshPath = getTestdataPath("meshes/minimal.stl");
const std::string kNonExistentPath = getTestdataPath("meshes/does_not_exist.stl");
const std::string kInvalidMeshPath = getTestdataPath("meshes/invalid_mesh.stl");

/** Every index in a loaded mesh must address an existing vertex. */
void expectAllIndicesInRange(const Mesh& mesh) {
    const std::size_t vertex_count = mesh.vertices.size();
    for (const std::uint32_t index : mesh.indices) {
        ASSERT_LT(index, vertex_count);
    }
}

class AssimpLoaderTest : public TempDirTest {
   protected:
    void SetUp() override {
        TempDirTest::SetUp();
        ASSERT_TRUE(fs::exists(kMeshPath)) << "missing test fixture " << kMeshPath << " (testdata is committed)";
    }
};

}  // namespace

TEST_F(AssimpLoaderTest, AdapterAcceptsOnlyMeshRequestsForKnownFormats) {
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

TEST_F(AssimpLoaderTest, LoadsMinimalStl) {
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

TEST_F(AssimpLoaderTest, LoadWithOptions) {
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

TEST_F(AssimpLoaderTest, LoadNonExistentFile) {
    const auto result = loadMesh(kNonExistentPath);

    EXPECT_FALSE(result.ok());
    EXPECT_TRUE(result->isEmpty());
    EXPECT_FALSE(result.status.message.empty());
    EXPECT_EQ(result.status.path, kNonExistentPath);
    EXPECT_EQ(result.status.code, ErrorCode::eFileNotFound) << "a missing file is not a parse error";
}

TEST_F(AssimpLoaderTest, FormatSupport) {
    EXPECT_TRUE(isSupportedMeshPath("test.stl"));
    EXPECT_TRUE(isSupportedMeshPath("test.obj"));
    EXPECT_FALSE(isSupportedMeshPath("test.xyz"));
    EXPECT_FALSE(isSupportedMeshPath("test.unknown"));
}

TEST_F(AssimpLoaderTest, VertexAttributes) {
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

TEST_F(AssimpLoaderTest, MeshProperties) {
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

TEST_F(AssimpLoaderTest, ErrorHandling) {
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

TEST_F(AssimpLoaderTest, MultipleLoads) {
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

TEST_F(AssimpLoaderTest, LoadViaAssetIO) {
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

TEST_F(AssimpLoaderTest, LoadViaAssetIOWithOptions) {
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

TEST_F(AssimpLoaderTest, AssetIOUnsupportedFormatReturnsError) {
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

TEST_F(AssimpLoaderTest, ValidObjLoadsWithInRangeIndices) {
    const std::string p = write("tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    Mesh mesh;
    ASSERT_TRUE(loadInto(loadMesh(p), mesh));
    EXPECT_EQ(mesh.indices.size(), 3U);
    expectAllIndicesInRange(mesh);
}

TEST_F(AssimpLoaderTest, ObjFaceReferencingMissingVertexIsRejected) {
    const std::string p = write("bad.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n");
    const auto result = loadMesh(p);
    EXPECT_FALSE(result.ok());
    EXPECT_NE(result.status.code, ErrorCode::eOk);
    EXPECT_TRUE(result->indices.empty()) << "no half-filled mesh may be left behind";
}

TEST_F(AssimpLoaderTest, ObjNegativeIndexBeyondStartIsRejected) {
    const std::string p = write("neg.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf -1 -2 -7\n");
    Mesh mesh;
    EXPECT_FALSE(loadInto(loadMesh(p), mesh));
}

TEST_F(AssimpLoaderTest, ErrorCodeIsReportedThroughLoadRequest) {
    const std::string p = write("bad2.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n");
    AssimpLoader loader;
    vne::io::LoadRequest request;
    request.asset_type = vne::io::AssetType::eMesh;
    request.uri = p;
    const auto result = loader.loadMesh(request);
    EXPECT_FALSE(result.ok());
    EXPECT_NE(result.status.code, ErrorCode::eOk);
}

TEST_F(AssimpLoaderTest, EmptyFileIsRejected) {
    const std::string p = write("empty.obj", "");
    Mesh mesh;
    EXPECT_FALSE(loadInto(loadMesh(p), mesh));
}

TEST_F(AssimpLoaderTest, FileWithOnlyVerticesAndNoFacesIsRejected) {
    const std::string p = write("points.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\n");
    Mesh mesh;
    EXPECT_FALSE(loadInto(loadMesh(p), mesh));
}

TEST_F(AssimpLoaderTest, SupportedPathIsCaseInsensitiveAndRejectsUnknown) {
    EXPECT_TRUE(isSupportedMeshPath("a.stl"));
    EXPECT_TRUE(isSupportedMeshPath("A.STL"));
    EXPECT_TRUE(isSupportedMeshPath("dir.with.dots/model.Obj"));
    EXPECT_FALSE(isSupportedMeshPath("model.xyz_unknown"));
    EXPECT_FALSE(isSupportedMeshPath("no_extension"));
    EXPECT_FALSE(isSupportedMeshPath("dir.stl/no_extension"));  // the dot belongs to a folder
}

// ---- Mesh helpers ----

TEST_F(AssimpLoaderTest, SmoothNormalsOptionAppliesOnLoad) {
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
