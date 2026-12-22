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
 * @file gzip_flat_volume_loader_test.cpp
 * @brief loadGzipFlatVolume(): dense grids in .bin-gz files, including gzip bombs and truncation.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/volume/volume.h"

#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
using vne::io::test::gzipStored;
using vne::io::test::kBomb;
using vne::io::test::kFlat;
using vne::io::test::loadInto;
using vne::io::test::readAll;
using vne::io::test::Rng;
using vne::io::test::TempDirTest;
namespace fs = std::filesystem;

namespace {

class GzipFlatVolumeLoaderTest : public TempDirTest {};

}  // namespace

TEST_F(GzipFlatVolumeLoaderTest, LoadsFlatGrid) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    Volume v;
    ASSERT_TRUE(loadInto(loadGzipFlatVolume(kFlat), v));
    EXPECT_EQ(v.dims[0], 4);
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint8);
    ASSERT_EQ(v.data.size(), 64U);
    for (std::size_t i = 0; i < v.data.size(); ++i) {
        EXPECT_EQ(v.data[i], static_cast<std::uint8_t>(i));
    }
}

TEST_F(GzipFlatVolumeLoaderTest, HugeFileNameDimensionsAreRefused) {
    vne::io::Status last;
    // 2^21 x 2^21 x 2^22 bytes = 2^64: the unchecked product used to wrap to 0 and "load" an empty volume.
    const std::string p = write("v_2097152x2097152x4194304_uint8.bin-gz", readAll(kFlat));
    Volume v;
    EXPECT_FALSE(loadInto(loadGzipFlatVolume(p), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(v.data.empty());
}

TEST_F(GzipFlatVolumeLoaderTest, BombIsRefusedWithoutInflatingIt) {
    vne::io::Status last;
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Declares 64 bytes, inflates to 1 MiB.
    FlatVolumeLayout layout;
    layout.width = 4;
    layout.height = 4;
    layout.depth = 4;
    Volume v;
    EXPECT_FALSE(loadInto(loadGzipFlatVolume(kBomb, layout), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataCorrupt);
}

TEST_F(GzipFlatVolumeLoaderTest, MissingTrailerIsTruncated) {
    vne::io::Status last;
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::vector<std::uint8_t> bytes = readAll(kFlat);
    ASSERT_GT(bytes.size(), 8U);
    bytes.resize(bytes.size() - 8U);  // drop CRC32 + ISIZE
    const std::string p = write("cut_4x4x4_uint8.bin-gz", bytes);
    FlatVolumeLayout layout;
    layout.width = 4;
    layout.height = 4;
    layout.depth = 4;
    Volume v;
    EXPECT_FALSE(loadInto(loadGzipFlatVolume(p, layout), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataTruncated);
}

TEST_F(GzipFlatVolumeLoaderTest, MissingFileReportsNotFound) {
    vne::io::Status last;
    Volume v;
    EXPECT_FALSE(
        loadInto(loadGzipFlatVolume(getTestdataPath("volumes/archives/missing_4x4x4_uint8.bin-gz")), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eFileNotFound);
    // Layout detection alone reports the same, with or without dimensions in the name.
    EXPECT_EQ(detectFlatLayout(path("missing.bin-gz")).status.code, ErrorCode::eFileNotFound);
    EXPECT_EQ(detectFlatLayout(path("missing_4x4x4_uint8.bin-gz")).status.code, ErrorCode::eFileNotFound);
}

TEST_F(GzipFlatVolumeLoaderTest, AnUnreadableFolderIsNotReportedAsMissing) {
    // A folder without search permission: the file system cannot say whether the file exists.
    fs::create_directories(dir_ / "locked");
    write("locked/v_4x4x4_uint8.bin-gz", "x");
    fs::permissions(dir_ / "locked", fs::perms::none);
    std::error_code probe;
    const bool can_still_see = fs::exists(dir_ / "locked" / "v_4x4x4_uint8.bin-gz", probe) || !probe;
    if (can_still_see) {
        fs::permissions(dir_ / "locked", fs::perms::owner_all);
        GTEST_SKIP() << "permissions are not enforced here (running as root, or on this file system)";
    }
    const auto result = detectFlatLayout(path("locked/v_4x4x4_uint8.bin-gz"));
    fs::permissions(dir_ / "locked", fs::perms::owner_all);  // let the fixture clean up
    EXPECT_EQ(result.status.code, ErrorCode::eFileOpenFailed) << result.status.toString();
}

TEST_F(GzipFlatVolumeLoaderTest, RejectsBadSpacingFromTheCaller) {
    for (const float bad :
         {0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        FlatVolumeLayout flat;
        flat.width = 4;
        flat.height = 4;
        flat.depth = 4;
        flat.spacing[2] = bad;
        Volume w;
        EXPECT_FALSE(loadInto(loadGzipFlatVolume(getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz"), flat), w))
            << bad;
        EXPECT_TRUE(w.data.empty());
    }
}

TEST_F(GzipFlatVolumeLoaderTest, LoadingMatchesAnIndependentConstruction) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    Rng rng(0xF1A7);
    struct TypeName {
        VolumePixelType type;
        const char* name;
    };
    const TypeName types[] = {{VolumePixelType::eUint8, "uint8"},
                              {VolumePixelType::eUint16, "uint16"},
                              {VolumePixelType::eFloat32, "float32"}};
    for (int round = 0; round < 40; ++round) {
        const TypeName type = types[rng.below(3)];
        const int w = static_cast<int>(rng.between(1, 9)), h = static_cast<int>(rng.between(1, 9)),
                  d = static_cast<int>(rng.between(1, 9));
        const std::vector<std::uint8_t> raw =
            rng.bytes(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * static_cast<std::size_t>(d)
                      * static_cast<std::size_t>(bytesPerVoxel(type.type)));
        const std::string file = write(
            "v_" + std::to_string(w) + "x" + std::to_string(h) + "x" + std::to_string(d) + "_" + type.name + ".bin-gz",
            vne::io::test::gzipStored(raw));
        Volume got;
        ASSERT_TRUE(loadInto(loadGzipFlatVolume(file), got)) << "round " << round << ": ";
        ASSERT_EQ(got.dims[0], w);
        ASSERT_EQ(got.dims[1], h);
        ASSERT_EQ(got.dims[2], d);
        ASSERT_EQ(got.pixel_type, type.type);
        ASSERT_EQ(got.data, raw) << "round " << round;
    }
}
