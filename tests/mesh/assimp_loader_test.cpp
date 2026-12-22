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

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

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

/** Half the diagonal of the vertex bounds, and the bounds centre, computed from the vertices (not the cached aabb). */
struct Extent {
    float half_diagonal = 0.0f;
    std::array<float, 3> centre{};
};

Extent measure(const Mesh& mesh) {
    std::array<float, 3> lo = {1e30f, 1e30f, 1e30f};
    std::array<float, 3> hi = {-1e30f, -1e30f, -1e30f};
    for (const auto& v : mesh.vertices) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            lo[axis] = std::min(lo[axis], v.position[axis]);
            hi[axis] = std::max(hi[axis], v.position[axis]);
        }
    }
    Extent e;
    float sum = 0.0f;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        e.centre[axis] = 0.5f * (lo[axis] + hi[axis]);
        sum += (hi[axis] - lo[axis]) * (hi[axis] - lo[axis]);
    }
    e.half_diagonal = 0.5f * std::sqrt(sum);
    return e;
}

const char* const kFarTriangleObj = "v 100 200 300\nv 120 200 300\nv 100 230 300\nf 1 2 3\n";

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

TEST_F(AssimpLoaderTest, SmoothNormalsOptionAveragesAcrossAFoldOnLoad) {
    // Two triangles sharing the edge (0,0,0)-(1,0,0), folded 90 degrees, each with its own face normal (+z, -y).
    // Distinct normals keep the shared corners apart (identical vertices would be merged and smoothed by Assimp).
    const std::string p = write("fold.obj",
                                "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 -1\nvn 0 0 1\nvn 0 -1 0\n"
                                "f 1//1 2//1 3//1\nf 2//2 1//2 4//2\n");
    MeshLoadOptions flat;
    flat.calc_normals_if_missing = true;
    flat.gen_tangents = false;
    MeshLoadOptions smooth = flat;
    smooth.smooth_normals_max_angle_deg = 120.0f;  // wider than the 90 degree fold
    MeshLoadOptions creased = flat;
    creased.smooth_normals_max_angle_deg = 45.0f;  // narrower: the fold stays a hard edge

    auto normalsAtOrigin = [&](const MeshLoadOptions& options) {
        Mesh mesh;
        EXPECT_TRUE(loadInto(loadMesh(p, options), mesh));
        std::vector<std::array<float, 3>> normals;
        for (const auto& v : mesh.vertices) {
            if (v.position[0] == 0.0f && v.position[1] == 0.0f && v.position[2] == 0.0f) {
                normals.push_back({v.normal[0], v.normal[1], v.normal[2]});
            }
        }
        return normals;
    };
    const auto face = normalsAtOrigin(flat);
    ASSERT_EQ(face.size(), 2U) << "each triangle keeps its own corner at the origin";
    ASSERT_GT(std::fabs(face[0][0] * face[1][0] + face[0][1] * face[1][1] + face[0][2] * face[1][2] - 1.0f), 0.5f)
        << "without smoothing the two corners carry different face normals";

    std::array<float, 3> want = {face[0][0] + face[1][0], face[0][1] + face[1][1], face[0][2] + face[1][2]};
    const float length = std::sqrt(want[0] * want[0] + want[1] * want[1] + want[2] * want[2]);
    for (float& c : want) {
        c /= length;
    }
    const auto smoothed = normalsAtOrigin(smooth);
    ASSERT_EQ(smoothed.size(), 2U) << "smoothing must keep both corners, so both are checked below";
    for (const auto& n : smoothed) {
        EXPECT_NEAR(n[0], want[0], 1e-4f);
        EXPECT_NEAR(n[1], want[1], 1e-4f);
        EXPECT_NEAR(n[2], want[2], 1e-4f);
    }
    const auto kept = normalsAtOrigin(creased);
    ASSERT_EQ(kept.size(), 2U);
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_NEAR(kept[i][0], face[i][0], 1e-4f);
        EXPECT_NEAR(kept[i][1], face[i][1], 1e-4f);
        EXPECT_NEAR(kept[i][2], face[i][2], 1e-4f);
    }
}

// ---- Normalisation, tangents and primitive types ----

TEST_F(AssimpLoaderTest, NormalizeToUnitSphereCentresAndScalesToTheTargetRadius) {
    const std::string file = write("far.obj", kFarTriangleObj);
    MeshLoadOptions options;
    options.normalize_to_unit_sphere = true;
    options.normalize_target_radius = 2.0f;
    options.normalize_fill = 0.5f;
    Mesh mesh;
    ASSERT_TRUE(loadInto(loadMesh(file, options), mesh));
    const Extent e = measure(mesh);
    constexpr float kExpectedRadius = 1.0f;  // target radius 2 x fill 0.5
    EXPECT_NEAR(e.half_diagonal, kExpectedRadius, 1e-3f) << "bounding-sphere radius = target radius x fill";
    for (const float c : e.centre) {
        EXPECT_NEAR(c, 0.0f, 1e-3f);
    }
    // The cached bounds follow the scaled vertices.
    // The triangle is 20 wide in x and 30 in y, so x takes 20 / |(20, 30)| of the bounding-sphere diameter.
    const float bounds_centre_x = 0.5f * (mesh.aabb_min[0] + mesh.aabb_max[0]);
    const float bounds_width_x = mesh.aabb_max[0] - mesh.aabb_min[0];
    const float expected_width_x = 2.0f * e.half_diagonal * (20.0f / std::sqrt(20.0f * 20.0f + 30.0f * 30.0f));
    EXPECT_NEAR(bounds_centre_x, 0.0f, 1e-3f);
    EXPECT_NEAR(bounds_width_x, expected_width_x, 1e-2f);
}

TEST_F(AssimpLoaderTest, ANormalizeFillOutsideZeroToOneFallsBackToTheDefault) {
    const std::string file = write("far.obj", kFarTriangleObj);
    for (const float bad_fill : {0.0f, -1.0f, 5.0f}) {
        MeshLoadOptions options;
        options.normalize_to_unit_sphere = true;
        options.normalize_fill = bad_fill;
        Mesh mesh;
        ASSERT_TRUE(loadInto(loadMesh(file, options), mesh)) << bad_fill;
        EXPECT_NEAR(measure(mesh).half_diagonal, 0.999f, 1e-3f) << "fill " << bad_fill;
    }
}

TEST_F(AssimpLoaderTest, ADegenerateMeshIsLeftAloneByNormalisation) {
    // Three identical points have no extent to scale: the mesh loads, and its vertices are not moved or scaled.
    const std::string file = write("point.obj", "v 5 5 5\nv 5 5 5\nv 5 5 5\nf 1 2 3\n");
    MeshLoadOptions options;
    options.normalize_to_unit_sphere = true;
    Mesh mesh;
    ASSERT_TRUE(loadInto(loadMesh(file, options), mesh));
    ASSERT_FALSE(mesh.vertices.empty());
    for (const auto& v : mesh.vertices) {
        EXPECT_FLOAT_EQ(v.position[0], 5.0f);
        EXPECT_FLOAT_EQ(v.position[1], 5.0f);
        EXPECT_FLOAT_EQ(v.position[2], 5.0f);
    }
}

TEST_F(AssimpLoaderTest, TangentsFollowTheTextureAxes) {
    // u runs along +y and v along +x, so the tangent (d position / d u) is +y and the bitangent +x.
    const std::string file = write("uv.obj",
                                   "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
                                   "vt 0 0\nvt 0 1\nvt 1 0\n"
                                   "vn 0 0 1\nvn 0 0 1\nvn 0 0 1\n"
                                   "f 1/1/1 2/2/2 3/3/3\n");
    MeshLoadOptions options;
    options.flip_uvs = false;
    options.gen_tangents = true;
    Mesh mesh;
    ASSERT_TRUE(loadInto(loadMesh(file, options), mesh));
    ASSERT_EQ(mesh.vertices.size(), 3U);
    for (const auto& v : mesh.vertices) {
        EXPECT_NEAR(std::fabs(v.tangent[1]), 1.0f, 1e-3f) << "tangent runs along y";
        EXPECT_NEAR(std::fabs(v.bitangent[0]), 1.0f, 1e-3f) << "bitangent runs along x";
    }

    // Without UVs there is nothing to derive them from: the fixed fallback frame is used.
    const std::string plain = write("nouv.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    Mesh bare;
    ASSERT_TRUE(loadInto(loadMesh(plain, options), bare));
    EXPECT_FLOAT_EQ(bare.vertices[0].tangent[0], 1.0f);
    EXPECT_FLOAT_EQ(bare.vertices[0].bitangent[2], 1.0f);
}

TEST_F(AssimpLoaderTest, PolygonsAreSkippedWhenTriangulationIsOff) {
    // One triangle and one quad. Without triangulation the quad stays a polygon mesh, which is skipped.
    const std::string file = write("mixed.obj",
                                   "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 5 0 0\nv 6 0 0\nv 6 1 0\nv 5 1 0\n"
                                   "f 1 2 3\nf 4 5 6 7\n");
    MeshLoadOptions options;
    options.triangulate = false;
    Mesh mesh;
    ASSERT_TRUE(loadInto(loadMesh(file, options), mesh));
    EXPECT_EQ(mesh.indices.size(), 3U);

    // A file with only a quad has no triangles at all.
    const std::string quad = write("quad.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
    const auto only_quad = loadMesh(quad, options);
    EXPECT_FALSE(only_quad.ok());
    EXPECT_EQ(only_quad.status.code, ErrorCode::eDataCorrupt);
    EXPECT_TRUE(only_quad->isEmpty());

    // With triangulation (the default) the quad becomes two triangles.
    Mesh split;
    ASSERT_TRUE(loadInto(loadMesh(quad), split));
    EXPECT_EQ(split.indices.size(), 6U);
}

TEST_F(AssimpLoaderTest, BarycentricsDeIndexTheMeshAndGiveEveryTriangleItsOwnCorners) {
    // Two triangles sharing an edge: four shared vertices become six, each triangle with (1,0,0)/(0,1,0)/(0,0,1).
    const std::string file = write("pair.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3\nf 1 3 4\n");
    MeshLoadOptions options;
    options.generate_barycentrics = true;
    Mesh mesh;
    ASSERT_TRUE(loadInto(loadMesh(file, options), mesh));
    ASSERT_EQ(mesh.vertices.size(), 6U);
    ASSERT_EQ(mesh.indices.size(), 6U);
    for (std::size_t i = 0; i < mesh.indices.size(); ++i) {
        EXPECT_EQ(mesh.indices[i], i) << "de-indexed meshes use sequential indices";
        const auto& b = mesh.vertices[i].barycentric;
        EXPECT_FLOAT_EQ(b[i % 3], 1.0f);
        EXPECT_FLOAT_EQ(b[0] + b[1] + b[2], 1.0f);
    }
    std::uint32_t covered = 0;
    for (const auto& part : mesh.parts) {
        covered += part.index_count;
    }
    EXPECT_EQ(covered, 6U) << "submesh ranges still cover every index";
}
