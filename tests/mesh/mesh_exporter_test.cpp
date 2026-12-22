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

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::mesh;
using vne::io::ErrorCode;
using vne::io::test::TempDirTest;
namespace fs = std::filesystem;

namespace {

class MeshExporterTest : public TempDirTest {};

/** Reads a whole text file. */
std::string slurp(const std::string& file) {
    std::ifstream in(file);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

/** Two triangles with UVs and normals in two materials (one named, one not), as two submeshes. */
Mesh texturedTwoMaterialMesh() {
    Mesh mesh;
    mesh.vertices.resize(4);
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        mesh.vertices[i].position[0] = static_cast<float>(i);
        mesh.vertices[i].texcoord0[0] = 0.25f * static_cast<float>(i);
        mesh.vertices[i].texcoord0[1] = 0.25f;
        mesh.vertices[i].normal[2] = 1.0f;
    }
    mesh.indices = {0, 1, 2, 1, 2, 3};
    mesh.has_uv0 = true;
    mesh.has_normals = true;
    mesh.materials.resize(2);
    mesh.materials[0].name = "red";
    mesh.materials[0].base_color[0] = 1.0f;
    mesh.materials[0].base_color[1] = 0.0f;
    mesh.materials[0].base_color[2] = 0.0f;
    mesh.materials[0].base_color[3] = 0.5f;
    mesh.materials[0].base_color_tex = "red.png";
    mesh.parts = {Submesh{0, 3, 0}, Submesh{3, 3, 1}};  // the second material has no name
    return mesh;
}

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

TEST_F(MeshExporterTest, FaceRecordsFollowTheAttributesThatAreWritten) {
    const Mesh mesh = texturedTwoMaterialMesh();
    struct Case {
        bool texcoords;
        bool normals;
        const char* first_face;
    };
    for (const Case& c : {Case{true, true, "f 1/1/1 2/2/2 3/3/3"},
                          Case{true, false, "f 1/1 2/2 3/3"},
                          Case{false, true, "f 1//1 2//2 3//3"},
                          Case{false, false, "f 1 2 3"}}) {
        ObjExportOptions options;
        options.write_texcoords = c.texcoords;
        options.write_normals = c.normals;
        options.write_mtl = false;
        ASSERT_TRUE(exportObj(path("faces.obj"), mesh, options).ok());
        const std::string text = slurp(path("faces.obj"));
        EXPECT_NE(text.find(c.first_face), std::string::npos)
            << "texcoords=" << c.texcoords << " normals=" << c.normals;
        EXPECT_EQ(text.find("vt ") != std::string::npos, c.texcoords);
        EXPECT_EQ(text.find("vn ") != std::string::npos, c.normals);
    }
}

TEST_F(MeshExporterTest, TextureVFlipsOnRequest) {
    Mesh mesh = texturedTwoMaterialMesh();
    mesh.vertices[0].texcoord0[1] = 0.25f;
    ObjExportOptions options;
    options.write_mtl = false;
    ASSERT_TRUE(exportObj(path("plain.obj"), mesh, options).ok());
    options.flip_v = true;
    ASSERT_TRUE(exportObj(path("flipped.obj"), mesh, options).ok());
    EXPECT_NE(slurp(path("plain.obj")).find("vt 0 0.25"), std::string::npos);
    EXPECT_NE(slurp(path("flipped.obj")).find("vt 0 0.75"), std::string::npos);
}

TEST_F(MeshExporterTest, SubmeshesBecomeMaterialGroupsAndTheMtlListsEveryMaterial) {
    const Mesh mesh = texturedTwoMaterialMesh();
    ASSERT_TRUE(exportObj(path("two.obj"), mesh, {}).ok());
    const std::string obj = slurp(path("two.obj"));
    EXPECT_NE(obj.find("mtllib two.mtl"), std::string::npos);
    const std::size_t red = obj.find("usemtl red");
    const std::size_t unnamed = obj.find("usemtl mat_1");
    ASSERT_NE(red, std::string::npos);
    ASSERT_NE(unnamed, std::string::npos) << "a material without a name gets mat_<index>";
    EXPECT_LT(red, unnamed);

    const std::string mtl = slurp(path("two.mtl"));
    EXPECT_NE(mtl.find("newmtl red"), std::string::npos);
    EXPECT_NE(mtl.find("Kd 1 0 0"), std::string::npos);
    EXPECT_NE(mtl.find("d 0.5"), std::string::npos);
    EXPECT_NE(mtl.find("map_Kd red.png"), std::string::npos);
    EXPECT_NE(mtl.find("newmtl mat_1"), std::string::npos);
    EXPECT_EQ(mtl.find("map_Kd", mtl.find("newmtl mat_1")), std::string::npos) << "no texture, no map_Kd line";
}

TEST_F(MeshExporterTest, AMeshWithoutSubmeshesIsWrittenAsOneGroup) {
    Mesh mesh = texturedTwoMaterialMesh();
    mesh.parts.clear();
    ASSERT_TRUE(exportObj(path("flat.obj"), mesh, {}).ok());
    const std::string obj = slurp(path("flat.obj"));
    EXPECT_NE(obj.find("usemtl red"), std::string::npos);
    EXPECT_EQ(obj.find("usemtl mat_1"), std::string::npos);
    std::size_t faces = 0;
    for (std::size_t at = obj.find("\nf "); at != std::string::npos; at = obj.find("\nf ", at + 1)) {
        ++faces;
    }
    EXPECT_EQ(faces, 2U);
}

TEST_F(MeshExporterTest, TheObjIsNamedAfterTheMeshOrFallsBackToTheFileName) {
    Mesh mesh = texturedTwoMaterialMesh();
    mesh.name = "robot";
    ASSERT_TRUE(exportObj(path("a.obj"), mesh, {}).ok());
    EXPECT_NE(slurp(path("a.obj")).find("o robot"), std::string::npos);
    mesh.name.clear();
    ASSERT_TRUE(exportObj(path("b.obj"), mesh, {}).ok());
    EXPECT_NE(slurp(path("b.obj")).find("o b"), std::string::npos);
}
