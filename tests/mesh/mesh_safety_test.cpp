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
 * @file mesh_safety_test.cpp
 * @brief Mesh safety tests: out-of-range indices and material indices are rejected.
 */

// Regression tests: malformed meshes must be rejected, never produce indices outside the vertex buffer.

#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

using namespace vne::mesh;
using vne::io::ErrorCode;
namespace fs = std::filesystem;

namespace {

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

}  // namespace

TEST_F(MeshSafetyTest, ValidObjLoadsWithInRangeIndices) {
    const std::string p = write("tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    AssimpLoader loader;
    Mesh mesh;
    ASSERT_TRUE(loader.loadFile(p, mesh)) << loader.getLastError();
    EXPECT_EQ(mesh.indices.size(), 3U);
    expectAllIndicesInRange(mesh);
}

TEST_F(MeshSafetyTest, ObjFaceReferencingMissingVertexIsRejected) {
    const std::string p = write("bad.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n");
    AssimpLoader loader;
    Mesh mesh;
    EXPECT_FALSE(loader.loadFile(p, mesh));
    EXPECT_NE(loader.getLastErrorCode(), ErrorCode::eOk);
    EXPECT_TRUE(mesh.indices.empty()) << "no half-filled mesh may be left behind";
}

TEST_F(MeshSafetyTest, ObjNegativeIndexBeyondStartIsRejected) {
    const std::string p = write("neg.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf -1 -2 -7\n");
    AssimpLoader loader;
    Mesh mesh;
    EXPECT_FALSE(loader.loadFile(p, mesh));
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
    AssimpLoader loader;
    Mesh mesh;
    EXPECT_FALSE(loader.loadFile(p, mesh));
}

TEST_F(MeshSafetyTest, FileWithOnlyVerticesAndNoFacesIsRejected) {
    const std::string p = write("points.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\n");
    AssimpLoader loader;
    Mesh mesh;
    EXPECT_FALSE(loader.loadFile(p, mesh));
}
