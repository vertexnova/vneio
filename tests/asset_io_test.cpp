/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   January 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file asset_io_test.cpp
 * @brief AssetIO registry tests: image, volume and mesh loading through registered loaders.
 */

#include "vertexnova/io/asset_io.h"
#include "vertexnova/io/volume/nrrd_loader.h"
#include "vertexnova/io/volume/mhd_loader.h"
#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/mesh/assimp_loader.h"
#include "test_support.h"

#include <filesystem>

#include <gtest/gtest.h>

using namespace vne::io;
using vne::io::test::getTestdataPath;

TEST(AssetIOTest, LoadVolumeViaRegistry) {
    AssetIO io;
    io.registerVolumeLoader(std::make_unique<vne::io::volume::NrrdLoader>());
    io.registerVolumeLoader(std::make_unique<vne::io::volume::MhdLoader>());

    std::string path = getTestdataPath("volumes/small3d.nrrd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path;
    }

    LoadRequest request;
    request.asset_type = AssetType::eVolume;
    request.uri = path;

    LoadResult<vne::io::volume::Volume> result = io.loadVolume(request);
    ASSERT_TRUE(result.ok()) << result.status.message;
    EXPECT_FALSE(result.value.isEmpty());
    EXPECT_EQ(result.value.width(), 4);
    EXPECT_EQ(result.value.depth(), 4);
}

TEST(AssetIOTest, LoadImageViaRegistry) {
    AssetIO io;
    io.registerImageLoader(std::make_unique<vne::io::image::StbImageLoader>());

    std::string path = getTestdataPath("textures/sample.png");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (image): " << path;
    }

    LoadRequest request;
    request.asset_type = AssetType::eImage;
    request.uri = path;

    LoadResult<vne::io::image::Image> result = io.loadImage(request);
    ASSERT_TRUE(result.ok()) << result.status.message;
    EXPECT_FALSE(result.value.isEmpty());
}

TEST(AssetIOTest, LoadMeshViaRegistry) {
    AssetIO io;
    io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>());

    std::string path = getTestdataPath("meshes/minimal.stl");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (mesh): " << path;
    }

    LoadRequest request;
    request.asset_type = AssetType::eMesh;
    request.uri = path;

    LoadResult<vne::io::mesh::Mesh> result = io.loadMesh(request);
    ASSERT_TRUE(result.ok()) << result.status.message;
    EXPECT_FALSE(result.value.isEmpty());
}

TEST(AssetIOTest, LoadMeshViaRegistryWithOptions) {
    vne::io::mesh::AssimpLoaderOptions opts;
    opts.triangulate = true;
    opts.calc_normals_if_missing = true;
    opts.pre_transform_vertices = false;
    opts.flip_uvs = false;
    opts.gen_tangents = false;

    AssetIO io;
    io.registerMeshLoader(std::make_unique<vne::io::mesh::AssimpLoader>(opts));

    std::string path = getTestdataPath("meshes/minimal.stl");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (mesh): " << path;
    }

    LoadRequest request;
    request.asset_type = AssetType::eMesh;
    request.uri = path;

    LoadResult<vne::io::mesh::Mesh> result = io.loadMesh(request);
    ASSERT_TRUE(result.ok()) << result.status.message;
    EXPECT_FALSE(result.value.isEmpty());
    EXPECT_GT(result.value.getVertexCount(), 0u);
}

TEST(AssetIOTest, NoLoaderReturnsError) {
    AssetIO io;
    LoadRequest request;
    request.asset_type = AssetType::eVolume;
    request.uri = "/nonexistent.nrrd";

    LoadResult<vne::io::volume::Volume> result = io.loadVolume(request);
    EXPECT_FALSE(result.ok());
    EXPECT_FALSE(result.status.message.empty());
}
