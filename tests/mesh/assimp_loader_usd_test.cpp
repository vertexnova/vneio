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
 * @file assimp_loader_usd_test.cpp
 * @brief USD import through Assimp + tinyusdz. tests/CMakeLists.txt compiles this file only when
 *        VNEIO_BUILD_USD=ON and Assimp is built in-tree.
 */

#include "vertexnova/io/mesh/assimp_loader.h"
#include "vertexnova/io/mesh/mesh.h"
#include "test_support.h"

#include <filesystem>
#include <string>

#include <gtest/gtest.h>

using namespace vne::io::mesh;
using vne::io::test::getTestdataPath;
using vne::io::test::loadInto;

namespace {
const std::string kUsdMeshPath = getTestdataPath("meshes/minimal.usd");
}  // namespace

TEST(AssimpLoaderUsdTest, UsdExtensionsAreSupported) {
    EXPECT_TRUE(isSupportedMeshPath("robot.usd"));
    EXPECT_TRUE(isSupportedMeshPath("robot.usda"));
    EXPECT_TRUE(isSupportedMeshPath("robot.usdc"));
    EXPECT_TRUE(isSupportedMeshPath("robot.usdz"));
}

TEST(AssimpLoaderUsdTest, LoadMinimalUsdaTriangle) {
    ASSERT_TRUE(std::filesystem::exists(kUsdMeshPath)) << "missing fixture " << kUsdMeshPath;
    Mesh mesh;

    // minimal.usd has no normals or UVs; leave the defaults on so Assimp generates them,
    // and keep the raw coordinates so the three known points can be checked directly.
    MeshLoadOptions opts;
    opts.normalize_to_unit_sphere = false;

    ASSERT_TRUE(loadInto(loadMesh(kUsdMeshPath, opts), mesh));
    EXPECT_EQ(mesh.getVertexCount(), 3u);
    EXPECT_EQ(mesh.getIndexCount(), 3u);
}
