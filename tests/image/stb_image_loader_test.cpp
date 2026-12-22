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
 * @file stb_image_loader_test.cpp
 * @brief StbImageLoader: which requests it accepts and how it reports failures.
 */

#include "test_support.h"

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/load_request.h"

#include <string>

#include <gtest/gtest.h>

using vne::io::AssetType;
using vne::io::ErrorCode;
using vne::io::LoadRequest;
using vne::io::image::StbImageLoader;
using vne::io::test::getTestdataPath;
using vne::io::test::TempDirTest;

namespace {

class StbImageLoaderTest : public TempDirTest {
   protected:
    static LoadRequest imageRequest(const std::string& uri) {
        LoadRequest request;
        request.asset_type = AssetType::eImage;
        request.uri = uri;
        return request;
    }
};

}  // namespace

TEST_F(StbImageLoaderTest, AcceptsOnlyImageRequestsForKnownExtensions) {
    const StbImageLoader loader;
    EXPECT_TRUE(loader.canLoad(imageRequest("photo.PNG")));
    EXPECT_TRUE(loader.canLoad(imageRequest("photo.jpeg")));
    EXPECT_FALSE(loader.canLoad(imageRequest("scan.nrrd")));
    LoadRequest mesh_request = imageRequest("photo.png");
    mesh_request.asset_type = AssetType::eMesh;
    EXPECT_FALSE(loader.canLoad(mesh_request));
}

TEST_F(StbImageLoaderTest, LoadsTheRequestedFile) {
    StbImageLoader loader;
    const auto result = loader.loadImage(imageRequest(getTestdataPath("textures/sample.png")));
    ASSERT_TRUE(result.ok()) << result.status.toString();
    EXPECT_FALSE(result->isEmpty());
}

TEST_F(StbImageLoaderTest, MissingFileIsNotFoundAndKeepsMessage) {
    StbImageLoader loader;
    const auto result = loader.loadImage(imageRequest(getTestdataPath("textures/does_not_exist.png")));
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(result.status.code, ErrorCode::eFileNotFound);
    EXPECT_FALSE(result.status.message.empty());
}

TEST_F(StbImageLoaderTest, GarbageFileIsParseError) {
    StbImageLoader loader;
    const auto result = loader.loadImage(imageRequest(write("garbage.png", std::string("this is not a png"))));
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(result.status.code, ErrorCode::eParseError);
}
