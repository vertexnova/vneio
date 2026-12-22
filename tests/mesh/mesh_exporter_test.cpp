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
#include <fstream>
#include <string>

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

TEST_F(MeshExporterTest, ExportsATriangleThatReadsBackAsTheSameGeometry) {
    Mesh mesh;
    mesh.vertices.resize(3);
    mesh.vertices[1].position[0] = 1.0f;
    mesh.vertices[2].position[1] = 2.5f;
    mesh.indices = {0, 1, 2};
    ObjExportOptions options;
    options.write_mtl = false;
    const vne::io::Status status = exportObj(path("tri.obj"), mesh, options);
    ASSERT_TRUE(status.ok()) << status.toString();

    std::ifstream in(path("tri.obj"));
    std::string line;
    std::vector<std::string> vertices;
    std::vector<std::string> faces;
    while (std::getline(in, line)) {
        if (line.rfind("v ", 0) == 0) {
            vertices.push_back(line);
        } else if (line.rfind("f ", 0) == 0) {
            faces.push_back(line);
        }
    }
    ASSERT_EQ(vertices.size(), 3U);
    EXPECT_EQ(vertices[0], "v 0 0 0");
    EXPECT_EQ(vertices[1], "v 1 0 0");
    EXPECT_EQ(vertices[2], "v 0 2.5 0");
    ASSERT_EQ(faces.size(), 1U);
    EXPECT_EQ(faces[0], "f 1 2 3") << "OBJ indices are 1-based";
    EXPECT_FALSE(fs::exists(dir_ / "tri.mtl")) << "write_mtl = false writes no material file";
}

TEST_F(MeshExporterTest, AnUnwritablePathIsAWriteFailure) {
    Mesh mesh;
    mesh.vertices.resize(3);
    mesh.indices = {0, 1, 2};
    const std::string target = (dir_ / "no_such_folder" / "tri.obj").string();
    const vne::io::Status status = exportObj(target, mesh, {});
    EXPECT_EQ(status.code, ErrorCode::eFileWriteFailed) << status.toString();
    EXPECT_EQ(status.path, target);
    EXPECT_FALSE(fs::exists(target));
}

TEST_F(MeshExporterTest, AnMtlPathThatCannotBeOpenedFailsAndRemovesTheObj) {
    Mesh mesh;
    mesh.vertices.resize(3);
    mesh.indices = {0, 1, 2};
    fs::create_directories(dir_ / "tri.mtl");  // a folder where the material file has to go
    ObjExportOptions options;
    options.write_mtl = true;
    const vne::io::Status status = exportObj(path("tri.obj"), mesh, options);
    EXPECT_EQ(status.code, ErrorCode::eFileWriteFailed) << status.toString();
    EXPECT_FALSE(fs::exists(dir_ / "tri.obj")) << "an OBJ pointing at a missing MTL is not left behind";
    EXPECT_TRUE(fs::is_directory(dir_ / "tri.mtl")) << "what already sat at the MTL path is not touched";
}
