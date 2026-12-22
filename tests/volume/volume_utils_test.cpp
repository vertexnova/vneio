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
 * @file volume_utils_test.cpp
 * @brief computeValueRange(), windowing, archive variant lookup and dataset presets.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/gzip_flat_volume_loader.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume.h"
#include "vertexnova/io/volume/volume_utils.h"

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;
using vne::io::test::createVolume;
using vne::io::test::getTestdataPath;
using vne::io::test::loadInto;
using vne::io::test::TempDirTest;

namespace {

class VolumeUtilsTest : public TempDirTest {
   protected:
    /** Creates an empty-looking file so archive lookups have something to find. */
    std::string touch(const std::string& name) const { return write(name, std::string("x")); }
};

}  // namespace

TEST_F(VolumeUtilsTest, CoversEveryScalarType) {
    {
        const std::int16_t d[] = {-300, 5, 1200};
        const auto r = computeValueRange(createVolume(VolumePixelType::eInt16, 3, d, sizeof d));
        ASSERT_TRUE(r);
        EXPECT_EQ(r->min, -300.0);
        EXPECT_EQ(r->max, 1200.0);
    }
    {
        const std::uint16_t d[] = {40000, 3, 65535};
        const auto r = computeValueRange(createVolume(VolumePixelType::eUint16, 3, d, sizeof d));
        ASSERT_TRUE(r);
        EXPECT_EQ(r->min, 3.0);
        EXPECT_EQ(r->max, 65535.0);
    }
    {
        const float d[] = {0.5f, std::numeric_limits<float>::quiet_NaN(), -2.5f};
        const auto r = computeValueRange(createVolume(VolumePixelType::eFloat32, 3, d, sizeof d));
        ASSERT_TRUE(r);  // NaN ignored
        EXPECT_EQ(r->min, -2.5);
        EXPECT_EQ(r->max, 0.5);
    }
    {
        const double d[] = {1e300, -1e300};
        const auto r = computeValueRange(createVolume(VolumePixelType::eFloat64, 2, d, sizeof d));
        ASSERT_TRUE(r);
        EXPECT_EQ(r->max, 1e300);
    }
}

TEST_F(VolumeUtilsTest, RejectsUnusableVolumes) {
    EXPECT_FALSE(computeValueRange(Volume{}));
    const std::uint8_t d[] = {1, 2, 3};
    Volume short_buffer = createVolume(VolumePixelType::eUint8, 4, d, sizeof d);  // claims 4 voxels, holds 3
    EXPECT_FALSE(computeValueRange(short_buffer));
    Volume two_components = createVolume(VolumePixelType::eUint8, 3, d, sizeof d);
    two_components.components = 2;
    EXPECT_FALSE(computeValueRange(two_components));
    Volume unknown = createVolume(VolumePixelType::eUnknown, 3, d, sizeof d);
    EXPECT_FALSE(computeValueRange(unknown));
}

TEST_F(VolumeUtilsTest, MapsLinearlyAndClamps) {
    const std::uint16_t d[] = {0, 100, 200, 300, 400};
    const Volume v = createVolume(VolumePixelType::eUint16, 5, d, sizeof d);
    // Window [100, 300]: below -> 0, 100 -> 0, 200 -> 127 (127.5 truncated), 300 -> 255, above -> 255.
    EXPECT_EQ(windowToUint8(v, 100.0, 300.0), (std::vector<std::uint8_t>{0, 0, 127, 255, 255}));
    EXPECT_TRUE(windowToUint8(v, 300.0, 100.0).empty());  // inverted window
    EXPECT_TRUE(windowToUint8(v, 5.0, 5.0).empty());
    EXPECT_TRUE(windowToUint8(Volume{}, 0.0, 1.0).empty());
}

TEST_F(VolumeUtilsTest, AutoWindowUsesOwnRangeAndHandlesConstant) {
    const std::int16_t d[] = {-1000, 0, 1000};
    EXPECT_EQ(autoWindowToUint8(createVolume(VolumePixelType::eInt16, 3, d, sizeof d)),
              (std::vector<std::uint8_t>{0, 127, 255}));
    const std::uint8_t flat[] = {9, 9, 9, 9};
    EXPECT_EQ(autoWindowToUint8(createVolume(VolumePixelType::eUint8, 4, flat, sizeof flat)),
              (std::vector<std::uint8_t>{0, 0, 0, 0}));
}

TEST_F(VolumeUtilsTest, ExistingPathWins) {
    const std::string gz = touch("a.tar.gz");
    touch("a.tar");
    EXPECT_EQ(resolveVolumeArchiveVariant(gz), gz);
}

TEST_F(VolumeUtilsTest, FallsBackBetweenTarAndTarGz) {
    const std::string tar = touch("b.tar");
    EXPECT_EQ(resolveVolumeArchiveVariant((dir_ / "b.tar.gz").string()), tar);
    const std::string gz = touch("c.tar.gz");
    EXPECT_EQ(resolveVolumeArchiveVariant((dir_ / "c.tar").string()), gz);
    EXPECT_EQ(resolveVolumeArchiveVariant((dir_ / "Z.TAR.GZ").string()),
              (dir_ / "Z.TAR.GZ").string());  // no such file, any case
}

TEST_F(VolumeUtilsTest, ReturnsInputWhenNothingExists) {
    const std::string missing = (dir_ / "none.tar.gz").string();
    EXPECT_EQ(resolveVolumeArchiveVariant(missing), missing);
    const std::string other = (dir_ / "volume.nrrd").string();
    EXPECT_EQ(resolveVolumeArchiveVariant(other), other);
}

TEST_F(VolumeUtilsTest, StanfordAndBrainWebLayouts) {
    const TarSliceVolumeLayout ct = volume_presets::stanfordCTHead();
    EXPECT_EQ(ct.member_prefix, "CThead.");
    EXPECT_EQ(ct.width, 256);
    EXPECT_EQ(ct.height, 256);
    EXPECT_EQ(ct.depth, 113);
    EXPECT_EQ(ct.pixel_type, VolumePixelType::eUint16);
    EXPECT_TRUE(ct.big_endian);
    EXPECT_EQ(ct.spacing[2], 2.0f);
    const TarSliceVolumeLayout mr = volume_presets::stanfordMRBrain();
    EXPECT_EQ(mr.member_prefix, "MRbrain.");
    EXPECT_EQ(mr.depth, 109);
    const FlatVolumeLayout bw = volume_presets::brainWebT1();
    EXPECT_EQ(bw.width, 180);
    EXPECT_EQ(bw.height, 216);
    EXPECT_EQ(bw.depth, 180);
    EXPECT_EQ(bw.pixel_type, VolumePixelType::eUint8);
}

TEST_F(VolumeUtilsTest, PresetWithOverriddenSizeLoadsAnArchive) {
    // The preset's field set is a valid, complete tar layout: only the numbers change for a smaller archive.
    TarSliceVolumeLayout layout = volume_presets::stanfordCTHead();
    layout.member_prefix = "s";
    layout.member_subdirectory = "slices/";
    layout.width = 4;
    layout.height = 4;
    layout.depth = 4;
    Volume v;
    ASSERT_TRUE(loadInto(loadTarSliceVolume(getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar"), layout), v));
    EXPECT_EQ(v.spacing[2], 2.0f);  // preset spacing carried through
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint16);
}
