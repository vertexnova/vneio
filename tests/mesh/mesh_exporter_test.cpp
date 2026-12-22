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
 * @file mesh_exporter_test.cpp
 * @brief exportObj(): rejected input leaves no file behind.
 */

#include "test_support.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_exporter.h"

#include <filesystem>

#include <gtest/gtest.h>

using namespace vne::io::mesh;
using vne::io::ErrorCode;
using vne::io::test::TempDirTest;
namespace fs = std::filesystem;

namespace {

class MeshExporterTest : public TempDirTest {};

}  // namespace

TEST_F(MeshExporterTest, ExportObjRejectsOutOfRangeSubmeshAndIndices) {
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
