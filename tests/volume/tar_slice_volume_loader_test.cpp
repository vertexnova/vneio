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
 * @file tar_slice_volume_loader_test.cpp
 * @brief loadTarSliceVolume() and detectTarSliceLayout(): slice stacks in .tar and .tar.gz archives.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/archive/gzip.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume.h"

#include <climits>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;
using vne::io::test::appendTarMember;
using vne::io::test::expectedFromSlices;
using vne::io::test::getTestdataPath;
using vne::io::test::gzipStored;
using vne::io::test::kTar;
using vne::io::test::kTarFrom3;
using vne::io::test::kTarGz;
using vne::io::test::loadInto;
using vne::io::test::Rng;
using vne::io::test::TempDirTest;
using vne::io::test::u16At;

namespace {

class TarSliceVolumeLoaderTest : public TempDirTest {};

}  // namespace

TEST_F(TarSliceVolumeLoaderTest, LoadsTarWithBigEndianSwapAndSliceOrder) {
    vne::io::Status last;
    Volume v;
    ASSERT_TRUE(loadInto(loadTarSliceVolume(kTar), v, &last));
    EXPECT_EQ(v.dims[0], 4);
    EXPECT_EQ(v.dims[1], 4);
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint16);
    ASSERT_EQ(v.data.size(), 4U * 4U * 4U * 2U);
    EXPECT_EQ(u16At(v, 0, 0, 0), 0);
    EXPECT_EQ(u16At(v, 3, 2, 1), 100 + 8 + 3);
    EXPECT_EQ(u16At(v, 3, 3, 3), 300 + 12 + 3);
    EXPECT_EQ(last.code, ErrorCode::eOk);
}

TEST_F(TarSliceVolumeLoaderTest, GzMatchesTar) {
    if (!vne::io::archive::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    Volume plain;
    Volume gz;
    ASSERT_TRUE(loadInto(loadTarSliceVolume(kTar), plain));
    ASSERT_TRUE(loadInto(loadTarSliceVolume(kTarGz), gz));
    EXPECT_EQ(plain.data, gz.data);
}

TEST_F(TarSliceVolumeLoaderTest, DetectsFirstSliceNumber) {
    // Slices are numbered s3..s6; the default layout used to assume they start at 1.
    Volume v;
    ASSERT_TRUE(loadInto(loadTarSliceVolume(kTarFrom3), v));
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(u16At(v, 1, 0, 0), 1);
    EXPECT_EQ(u16At(v, 0, 0, 3), 300);
}

TEST_F(TarSliceVolumeLoaderTest, DetectedLayoutStartsAtTheArchivesFirstSlice) {
    // The default layout leaves the first slice number unset, so an archive numbered from 0 or 3 is detected as such.
    std::string tar;
    for (int z = 0; z < 3; ++z) {
        appendTarMember(tar, "s" + std::to_string(z), std::string(8, static_cast<char>(z)));
    }
    tar.append(1024, '\0');
    const auto from_zero = detectTarSliceLayout(write("zero.tar", tar));
    ASSERT_TRUE(from_zero.ok()) << from_zero.status.toString();
    EXPECT_EQ(from_zero->first_slice_index, 0);
    EXPECT_EQ(from_zero->depth, 3);

    const auto from_three = detectTarSliceLayout(kTarFrom3);
    ASSERT_TRUE(from_three.ok()) << from_three.status.toString();
    EXPECT_EQ(from_three->first_slice_index, 3);
}

TEST_F(TarSliceVolumeLoaderTest, DetectionKeepsAGivenWidthAndDerivesTheHeight) {
    // 4x4 uint16 slices are 32 bytes. With width 8 given, the height must be 2, not the square guess of 4x4.
    TarSliceVolumeLayout given;
    given.width = 8;
    const auto wide = detectTarSliceLayout(kTar, given);
    ASSERT_TRUE(wide.ok()) << wide.status.toString();
    EXPECT_EQ(wide->width, 8);
    EXPECT_EQ(wide->height, 2);

    TarSliceVolumeLayout tall;
    tall.height = 16;
    const auto derived = detectTarSliceLayout(kTar, tall);
    ASSERT_TRUE(derived.ok()) << derived.status.toString();
    EXPECT_EQ(derived->width, 1);
    EXPECT_EQ(derived->height, 16);

    TarSliceVolumeLayout impossible;
    impossible.width = 3;  // 16 voxels per slice is not a multiple of 3
    EXPECT_FALSE(detectTarSliceLayout(kTar, impossible).ok());

    const auto square = detectTarSliceLayout(kTar);
    ASSERT_TRUE(square.ok());
    EXPECT_EQ(square->width, 4);
    EXPECT_EQ(square->height, 4);
}

TEST_F(TarSliceVolumeLoaderTest, DetectionHonoursAGivenPrefixAndReportsReadErrors) {
    // Two runs: "a1".."a4" (the longest) and "b1".."b2". A caller asking for "b" gets the b run, not the longest.
    std::string tar;
    for (int z = 1; z <= 4; ++z) {
        appendTarMember(tar, "a" + std::to_string(z), std::string(4, static_cast<char>(z)));
    }
    for (int z = 1; z <= 2; ++z) {
        appendTarMember(tar, "b" + std::to_string(z), std::string(4, static_cast<char>(z)));
    }
    tar.append(1024, '\0');
    const std::string p = write("two_runs.tar", tar);
    TarSliceVolumeLayout wants_b;
    wants_b.member_prefix = "b";
    wants_b.pixel_type = VolumePixelType::eUint8;
    const auto b = detectTarSliceLayout(p, wants_b);
    ASSERT_TRUE(b.ok()) << b.status.toString();
    EXPECT_EQ(b->member_prefix, "b");
    EXPECT_EQ(b->depth, 2);

    TarSliceVolumeLayout wants_c;
    wants_c.member_prefix = "c";
    EXPECT_EQ(detectTarSliceLayout(p, wants_c).status.code, ErrorCode::eInvalidDimensions);

    // A missing archive is a read failure, not a dimension problem.
    EXPECT_EQ(detectTarSliceLayout(path("missing.tar")).status.code, ErrorCode::eFileNotFound);
}

TEST_F(TarSliceVolumeLoaderTest, AnExplicitPrefixEndingInADigitStillMatches) {
    // Members "s01", "s02": with the prefix "s0" the indices are 1 and 2, so the stack loads without a depth.
    std::string tar;
    appendTarMember(tar, "s01", std::string(4, '\x01'));
    appendTarMember(tar, "s02", std::string(4, '\x02'));
    appendTarMember(tar, "t01", std::string(4, '\x09'));  // unrelated prefix: must be ignored
    tar.append(1024, '\0');
    const std::string p = write("s0.tar", tar);
    TarSliceVolumeLayout layout;
    layout.member_prefix = "s0";
    layout.pixel_type = VolumePixelType::eUint8;
    layout.width = 2;
    layout.height = 2;
    Volume v;
    ASSERT_TRUE(loadInto(loadTarSliceVolume(p, layout), v));
    EXPECT_EQ(v.dims[2], 2);
    ASSERT_EQ(v.data.size(), 8U);
    EXPECT_EQ(v.data[0], 1);
    EXPECT_EQ(v.data[4], 2);
}

TEST_F(TarSliceVolumeLoaderTest, ASignedSuffixIsNotASliceNumber) {
    // "s-0" and "s+3" parse as numbers but are not slice suffixes: only s1 and s2 form the run.
    std::string tar;
    appendTarMember(tar, "s1", std::string(4, '\x01'));
    appendTarMember(tar, "s2", std::string(4, '\x02'));
    appendTarMember(tar, "s-0", std::string(4, '\x09'));
    appendTarMember(tar, "s+3", std::string(4, '\x09'));
    tar.append(1024, '\0');
    const std::string p = write("signed.tar", tar);
    TarSliceVolumeLayout layout;
    layout.member_prefix = "s";
    layout.pixel_type = VolumePixelType::eUint8;
    layout.width = 2;
    layout.height = 2;
    Volume v;
    ASSERT_TRUE(loadInto(loadTarSliceVolume(p, layout), v));
    EXPECT_EQ(v.dims[2], 2);
    EXPECT_EQ(v.data[0], 1);
    EXPECT_EQ(v.data[4], 2);
}

TEST_F(TarSliceVolumeLoaderTest, MissingFileReportsNotFound) {
    vne::io::Status last;
    Volume v;
    EXPECT_FALSE(loadInto(loadTarSliceVolume(getTestdataPath("volumes/archives/does_not_exist.tar")), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eFileNotFound);
    EXPECT_TRUE(v.data.empty());
}

TEST_F(TarSliceVolumeLoaderTest, WithHugeSliceNumberGapIsRefusedQuickly) {
    vne::io::Status last;
    // Two real members and one numbered two billion: auto-detect used to take depth = 2e9 and allocate it.
    std::string tar;
    appendTarMember(tar, "s1", std::string(1, '\x01'));
    appendTarMember(tar, "s2", std::string(1, '\x02'));
    appendTarMember(tar, "s2000000000", std::string(1, '\x03'));
    tar.append(1024, '\0');
    const std::string p = write("gap.tar", tar);

    Volume v;
    EXPECT_FALSE(loadInto(loadTarSliceVolume(p), v, &last));
    EXPECT_NE(last.code, ErrorCode::eOutOfMemory);
    EXPECT_TRUE(v.data.empty());
}

TEST_F(TarSliceVolumeLoaderTest, LayoutDeeperThanMemberCountIsRefusedBeforeAllocation) {
    vne::io::Status last;
    std::string tar;
    appendTarMember(tar, "s1", std::string(1, '\x01'));
    tar.append(1024, '\0');
    const std::string p = write("short.tar", tar);

    TarSliceVolumeLayout layout;
    layout.width = 1;
    layout.height = 1;
    layout.depth = 2000000000;  // 2 GB of uint8 slices: under the 4 GiB cap, but only one member exists
    layout.member_prefix = "s";
    layout.pixel_type = VolumePixelType::eUint8;
    Volume v;
    EXPECT_FALSE(loadInto(loadTarSliceVolume(p, layout), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataTruncated);
}

TEST_F(TarSliceVolumeLoaderTest, LayoutOverflowIsRefused) {
    vne::io::Status last;
    TarSliceVolumeLayout layout;
    layout.width = INT_MAX;
    layout.height = INT_MAX;
    layout.depth = 4;
    layout.member_prefix = "slices/s";
    Volume v;
    EXPECT_FALSE(loadInto(loadTarSliceVolume(kTar, layout), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eInvalidDimensions);
}

TEST_F(TarSliceVolumeLoaderTest, MemberRunningPastEndIsCorrupt) {
    vne::io::Status last;
    std::string tar;
    appendTarMember(tar, "s1", std::string(600, '\x01'));
    tar.resize(512 + 100);  // cut inside the member's data
    const std::string p = write("cut.tar", tar);
    Volume v;
    EXPECT_FALSE(loadInto(loadTarSliceVolume(p), v, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataCorrupt);
}

TEST_F(TarSliceVolumeLoaderTest, RejectsBadSpacingFromTheCaller) {
    for (const float bad :
         {0.0f, -1.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        TarSliceVolumeLayout tar;
        tar.member_prefix = "s";
        tar.member_subdirectory = "slices/";
        tar.width = 4;
        tar.height = 4;
        tar.depth = 4;
        tar.spacing[1] = bad;
        Volume v;
        EXPECT_FALSE(loadInto(loadTarSliceVolume(getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar"), tar), v))
            << bad;
        EXPECT_TRUE(v.data.empty());
    }
}

TEST_F(TarSliceVolumeLoaderTest, SliceLoadingMatchesAnIndependentConstruction) {
    Rng rng(0x7A12);
    const VolumePixelType types[] = {VolumePixelType::eUint8,
                                     VolumePixelType::eInt16,
                                     VolumePixelType::eUint16,
                                     VolumePixelType::eInt32,
                                     VolumePixelType::eUint32,
                                     VolumePixelType::eFloat32};
    for (int round = 0; round < 60; ++round) {
        TarSliceVolumeLayout layout;
        layout.pixel_type = types[rng.below(6)];
        layout.big_endian = rng.chance(2);
        layout.width = static_cast<int>(rng.between(1, 7));
        layout.height = static_cast<int>(rng.between(1, 7));
        layout.depth = static_cast<int>(rng.between(1, 6));
        layout.first_slice_index = static_cast<int>(rng.between(0, 9));
        layout.member_prefix = rng.chance(2) ? "s" : "CThead.";
        layout.member_subdirectory = rng.chance(2) ? "" : "slices/";
        layout.spacing[2] = static_cast<float>(rng.between(1, 40)) / 10.0f;
        const int bpv = bytesPerVoxel(layout.pixel_type);
        const std::size_t slice_bytes = static_cast<std::size_t>(layout.width) * static_cast<std::size_t>(layout.height)
                                        * static_cast<std::size_t>(bpv);
        std::vector<std::vector<std::uint8_t>> slices;
        for (int z = 0; z < layout.depth; ++z) {
            slices.push_back(rng.bytes(slice_bytes));
        }
        // Members in a shuffled order, plus unrelated members that must be ignored.
        std::vector<int> order(static_cast<std::size_t>(layout.depth));
        for (int z = 0; z < layout.depth; ++z) {
            order[static_cast<std::size_t>(z)] = z;
        }
        for (std::size_t i = order.size(); i > 1; --i) {
            std::swap(order[i - 1], order[rng.below(i)]);
        }
        std::string tar;
        appendTarMember(tar, "README", "not a slice");
        for (const int z : order) {
            appendTarMember(
                tar,
                layout.member_subdirectory + layout.member_prefix + std::to_string(layout.first_slice_index + z),
                std::string(slices[static_cast<std::size_t>(z)].begin(), slices[static_cast<std::size_t>(z)].end()));
        }
        tar.append(1024, '\0');
        const std::string plain = write("t.tar", tar);
        const std::vector<std::uint8_t> tar_bytes(tar.begin(), tar.end());
        const std::string zipped = write("t.tar.gz", vne::io::test::gzipStored(tar_bytes));

        const std::vector<std::uint8_t> want = expectedFromSlices(slices, bpv, layout.big_endian);
        for (const std::string& file : {plain, zipped}) {
            if (file == zipped && !vne::io::archive::gzipSupported()) {
                continue;
            }
            Volume got;
            ASSERT_TRUE(loadInto(loadTarSliceVolume(file, layout), got)) << "round " << round << " " << file << ": ";
            ASSERT_EQ(got.dims[0], layout.width) << round;
            ASSERT_EQ(got.dims[2], layout.depth) << round;
            ASSERT_EQ(got.data, want) << "round " << round << " " << file << " voxel order or byte order is wrong";
            ASSERT_EQ(got.spacing[2], layout.spacing[2]);
        }
    }
}

TEST_F(TarSliceVolumeLoaderTest, ACompleteLayoutReportsAMissingSlice) {
    std::string tar;
    for (const int z : {1, 2, 4}) {  // s3 is missing
        appendTarMember(tar, "s" + std::to_string(z), std::string(8, static_cast<char>(z)));
    }
    tar.append(1024, '\0');
    TarSliceVolumeLayout layout;
    layout.member_prefix = "s";
    layout.first_slice_index = 1;
    layout.width = 2;
    layout.height = 2;
    layout.depth = 3;
    layout.pixel_type = VolumePixelType::eUint16;
    const auto r = loadTarSliceVolume(write("gap.tar", tar), layout);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eDataTruncated);
}

TEST_F(TarSliceVolumeLoaderTest, ACompleteLayoutReportsASliceThatIsTooSmall) {
    // kTar's slices are 32 bytes; an 8 x 4 uint16 layout needs 64.
    TarSliceVolumeLayout layout;
    layout.member_prefix = "s";
    layout.member_subdirectory = "slices/";
    layout.first_slice_index = 1;
    layout.width = 8;
    layout.height = 4;
    layout.depth = 4;
    layout.pixel_type = VolumePixelType::eUint16;
    const auto r = loadTarSliceVolume(kTar, layout);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eDataTruncated);
}

TEST_F(TarSliceVolumeLoaderTest, RejectsAPathThatIsNotATar) {
    EXPECT_EQ(detectTarSliceLayout(path("volume.nrrd")).status.code, ErrorCode::eUnsupportedFormat);
    EXPECT_EQ(loadTarSliceVolume(path("volume.bin-gz")).status.code, ErrorCode::eUnsupportedFormat);
}
