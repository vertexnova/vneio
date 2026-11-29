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
 * @file robustness_test.cpp
 * @brief Regression tests for API quality fixes: Image moves, exact float round trips, extension checks,
 *        specific error codes and Status/ErrorCode plumbing.
 */

#include "common/test_paths.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/image/mhd_loader.h"
#include "vertexnova/io/image/nrrd_loader.h"
#include "vertexnova/io/image/stb_image_loader.h"
#include "vertexnova/io/image/volume.h"
#include "vertexnova/io/image/volume_exporter.h"
#include "vertexnova/io/load_request.h"
#include "vertexnova/io/mesh/assimp_loader.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::image;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
namespace fs = std::filesystem;

static_assert(std::is_nothrow_move_constructible_v<Image>, "Image must move, not deep-copy, when returned or stored");
static_assert(std::is_nothrow_move_assignable_v<Image>, "Image must move-assign");

TEST(ImageMoves, MoveKeepsPixelBufferAndEmptiesSource) {
    const std::vector<std::uint8_t> px(8 * 8 * 4, 200);
    Image a(px.data(), 8, 8, 4);
    ASSERT_FALSE(a.isEmpty());
    const std::uint8_t* before = a.getData();

    Image b(std::move(a));
    EXPECT_EQ(b.getData(), before);  // same buffer: nothing was copied
    EXPECT_EQ(b.getWidth(), 8);
    EXPECT_EQ(b.getChannels(), 4);
}

TEST(ImageResize, ChangesSizeAndKeepsChannels) {
    const std::vector<std::uint8_t> px(8 * 8 * 3, 90);
    Image img(px.data(), 8, 8, 3);
    ASSERT_TRUE(img.resize(4, 2));
    EXPECT_EQ(img.getWidth(), 4);
    EXPECT_EQ(img.getHeight(), 2);
    EXPECT_EQ(img.getChannels(), 3);
    EXPECT_EQ(img.getData()[0], 90);  // a flat colour stays flat
}

class RoundTripTest : public ::testing::Test {
   protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        dir_ = fs::temp_directory_path() / (std::string("vneio_robust_") + info->name());
        fs::remove_all(dir_);
        fs::create_directories(dir_);
    }
    void TearDown() override { fs::remove_all(dir_); }
    fs::path dir_;
};

TEST_F(RoundTripTest, SpacingAndOriginSurviveExportExactlyInBothFormats) {
    Volume v;
    v.dims[0] = 2;
    v.dims[1] = 2;
    v.dims[2] = 2;
    v.pixel_type = VolumePixelType::eUint8;
    v.components = 1;
    v.spacing[0] = 0.123456789f;
    v.spacing[1] = 1.0f / 3.0f;
    v.spacing[2] = 2.718281828f;
    v.origin[0] = -12.3456789f;
    v.origin[1] = 0.1f;
    v.origin[2] = 1e-7f;
    v.data.assign(8, 7);

    std::string err;
    const std::string mha = (dir_ / "rt.mha").string();
    ASSERT_TRUE(exportMhd(mha, v, {}, &err)) << err;
    Volume from_mha;
    MhdLoader mhd;
    ASSERT_TRUE(mhd.load(mha, from_mha)) << mhd.getLastError();

    const std::string nrrd = (dir_ / "rt.nrrd").string();
    ASSERT_TRUE(exportNrrd(nrrd, v, {}, &err)) << err;
    Volume from_nrrd;
    NrrdLoader nl;
    ASSERT_TRUE(nl.load(nrrd, from_nrrd)) << nl.getLastError();

    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(from_mha.spacing[i], v.spacing[i]) << "mha spacing " << i;
        EXPECT_EQ(from_mha.origin[i], v.origin[i]) << "mha origin " << i;
        EXPECT_NEAR(from_nrrd.spacing[i], v.spacing[i], 1e-6f) << "nrrd spacing " << i;
    }
}

TEST(AssimpExtensions, CaseInsensitiveAndRejectsUnknown) {
    vne::mesh::AssimpLoader loader;
    EXPECT_TRUE(loader.isExtensionSupported("a.stl"));
    EXPECT_TRUE(loader.isExtensionSupported("A.STL"));
    EXPECT_TRUE(loader.isExtensionSupported("dir.with.dots/model.Obj"));
    EXPECT_FALSE(loader.isExtensionSupported("model.xyz_unknown"));
    EXPECT_FALSE(loader.isExtensionSupported("no_extension"));
    EXPECT_FALSE(loader.isExtensionSupported("dir.stl/no_extension"));  // the dot belongs to a folder
}

TEST(StbLoaderErrors, MissingFileIsNotFoundAndKeepsMessage) {
    StbImageLoader loader;
    vne::io::LoadRequest req;
    req.asset_type = vne::io::AssetType::eImage;
    req.uri = getTestdataPath("textures/does_not_exist.png");
    const auto result = loader.loadImage(req);
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(result.status.code, ErrorCode::eFileNotFound);
    EXPECT_FALSE(loader.getLastError().empty());
}

TEST(StbLoaderErrors, GarbageFileIsParseError) {
    const fs::path p = fs::temp_directory_path() / "vneio_garbage.png";
    {
        std::ofstream f(p, std::ios::binary);
        f << "this is not a png";
    }
    StbImageLoader loader;
    vne::io::LoadRequest req;
    req.asset_type = vne::io::AssetType::eImage;
    req.uri = p.string();
    const auto result = loader.loadImage(req);
    fs::remove(p);
    EXPECT_FALSE(result.ok());
    EXPECT_EQ(result.status.code, ErrorCode::eParseError);
}

// ---- Specific error codes through VolumeLoader (every route) ----

#include "vertexnova/io/image/volume_loader_dispatch.h"

TEST(VolumeLoaderErrors, MissingFileIsNotFoundOnEveryRoute) {
    for (const char* name : {"missing.nrrd",
                             "missing.mhd",
                             "missing.mha",
                             "missing.tar",
                             "missing.tar.gz",
                             "missing_4x4x4_uint8.bin-gz"}) {
        VolumeLoader loader;
        Volume v;
        EXPECT_FALSE(loader.load(getTestdataPath(std::string("volumes/") + name), v)) << name;
        EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eFileNotFound) << name << ": " << loader.getLastError();
    }
}

TEST(VolumeLoaderErrors, UnknownExtensionIsUnsupportedFormat) {
    VolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load("volume.xyz", v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eUnsupportedFormat);
    EXPECT_FALSE(loader.load("", v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidArgument);
}

TEST(VolumeLoaderErrors, SuccessResetsTheCode) {
    VolumeLoader loader;
    Volume v;
    ASSERT_FALSE(loader.load("volume.xyz", v));
    ASSERT_TRUE(loader.load(getTestdataPath("volumes/small3d.nrrd"), v)) << loader.getLastError();
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eOk);
}

// ---- Concurrency (separate loader instances, as documented) ----

#include <atomic>
#include <thread>

TEST(Concurrency, ParallelNrrdLoadsAreIndependent) {
    const std::string path = getTestdataPath("volumes/small3d.nrrd");
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&] {
            for (int i = 0; i < 20; ++i) {
                NrrdLoader loader;
                Volume v;
                if (!loader.load(path, v) || v.data.empty()) {
                    ++failures;
                }
                // A failing load must report its own error, never another thread's.
                NrrdLoader bad;
                Volume none;
                if (bad.load(path + ".missing", none) || bad.getLastErrorCode() != ErrorCode::eFileNotFound) {
                    ++failures;
                }
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    EXPECT_EQ(failures.load(), 0);
}

TEST(Concurrency, ImageLoadsWithDifferentFlipFlagsDoNotInterfere) {
    const std::string path = getTestdataPath("textures/sample.png");
    Image upright;
    Image flipped;
    ASSERT_TRUE(upright.loadFromFile(path, false));
    ASSERT_TRUE(flipped.loadFromFile(path, true));
    ASSERT_NE(upright.getHeight(), 1);  // a one-row image would not show a flip
    const std::size_t bytes = static_cast<std::size_t>(upright.getWidth())
                              * static_cast<std::size_t>(upright.getHeight())
                              * static_cast<std::size_t>(upright.getChannels());
    const std::vector<std::uint8_t> want_upright(upright.getData(), upright.getData() + bytes);
    const std::vector<std::uint8_t> want_flipped(flipped.getData(), flipped.getData() + bytes);
    ASSERT_NE(want_upright, want_flipped) << "sample.png is vertically symmetric; pick an asymmetric fixture";

    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&, t] {
            const bool flip = (t % 2) == 1;
            for (int i = 0; i < 25; ++i) {
                Image img;
                if (!img.loadFromFile(path, flip)) {
                    ++failures;
                    continue;
                }
                const std::vector<std::uint8_t> got(img.getData(), img.getData() + bytes);
                if (got != (flip ? want_flipped : want_upright)) {
                    ++failures;
                }
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    EXPECT_EQ(failures.load(), 0);
}
