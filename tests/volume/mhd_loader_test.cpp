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
 * @file mhd_loader_test.cpp
 * @brief loadMhd(): .mhd/.mha files, compressed data, geometry validation and hostile headers.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/mhd_loader.h"
#include "vertexnova/io/volume/nrrd_loader.h"
#include "vertexnova/io/volume/volume.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
using vne::io::test::inlineMhaWithGeometry;
using vne::io::test::kCheckerMhd;
using vne::io::test::kCheckerNrrd;
using vne::io::test::kIdentityGeometry;
using vne::io::test::kRamp;
using vne::io::test::loadInto;
using vne::io::test::metaImageHeader;
using vne::io::test::nearEqual;
using vne::io::test::TempDirTest;
namespace fs = std::filesystem;

namespace {

class MhdLoaderTest : public TempDirTest {};

}  // namespace

TEST_F(MhdLoaderTest, ExtensionSupport) {
    EXPECT_TRUE(isMhdPath("test.mhd"));
    EXPECT_TRUE(isMhdPath("x.mha"));
    EXPECT_FALSE(isMhdPath("x.nrrd"));
}

TEST_F(MhdLoaderTest, LoadSmall3dMhd) {
    // Detached MetaImage in testdata (small3d.mhd + small3d.raw), same 4x4x4 uchar ramp as small3d.nrrd
    std::string path = getTestdataPath("volumes/small3d.mhd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    Volume vol;
    EXPECT_TRUE(loadInto(loadMhd(path), vol));
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_EQ(vol.width(), 4);
    EXPECT_EQ(vol.height(), 4);
    EXPECT_EQ(vol.depth(), 4);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eUint8);
    EXPECT_EQ(vol.voxelCount(), 64u);
    EXPECT_EQ(vol.getData()[0], 0);
    EXPECT_EQ(vol.getData()[63], 63);
}

TEST_F(MhdLoaderTest, LoadSmall3dMha) {
    std::string path = getTestdataPath("volumes/small3d.mha");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    Volume vol;
    EXPECT_TRUE(loadInto(loadMhd(path), vol));
    EXPECT_EQ(vol.width(), 4);
    EXPECT_EQ(vol.height(), 4);
    EXPECT_EQ(vol.depth(), 4);
    EXPECT_EQ(vol.getData()[0], 0);
    EXPECT_EQ(vol.getData()[63], 63);
}

TEST_F(MhdLoaderTest, DetachedMinimal) {
    const std::string base = "test_mhd_detached";
    const std::string mhd_path = base + ".mhd";
    const std::string raw_path = base + ".raw";
    {
        std::ofstream mh(mhd_path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 2 2 2\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementDataFile = " << base << ".raw\n";
        mh << "\n";
    }
    {
        std::ofstream rf(raw_path, std::ios::binary);
        ASSERT_TRUE(rf);
        uint8_t d[8] = {10, 11, 12, 13, 14, 15, 16, 17};
        rf.write(reinterpret_cast<const char*>(d), 8);
    }
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(mhd_path), vol));
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.getData()[0], 10);
    EXPECT_EQ(vol.getData()[7], 17);
    std::filesystem::remove(mhd_path);
    std::filesystem::remove(raw_path);
}

TEST_F(MhdLoaderTest, MhaInline) {
    const std::string path = "test_inline.mha";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "ObjectType = Image\n";
        f << "NDims = 3\n";
        f << "DimSize = 1 1 1\n";
        f << "ElementType = MET_UCHAR\n";
        f << "ElementSpacing = 1 1 1\n";
        f << "ElementDataFile = LOCAL\n";
        f << "\n";
        uint8_t v = 42;
        f.write(reinterpret_cast<const char*>(&v), 1);
    }
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path), vol));
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.getData()[0], 42);
    std::filesystem::remove(path);
}

TEST_F(MhdLoaderTest, MsbUshortInline) {
    const std::string path = "test_msb.mha";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "ObjectType = Image\n";
        f << "NDims = 3\n";
        f << "DimSize = 1 1 1\n";
        f << "ElementType = MET_USHORT\n";
        f << "ElementSpacing = 1 1 1\n";
        f << "ElementByteOrderMSB = True\n";
        f << "ElementDataFile = LOCAL\n";
        f << "\n";
        uint8_t be[2] = {0x01, 0x02};
        f.write(reinterpret_cast<const char*>(be), 2);
    }
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path), vol));
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eUint16);
    ASSERT_GE(vol.data.size(), sizeof(uint16_t));
    uint16_t value = 0;
    std::memcpy(&value, vol.getData(), sizeof(value));
    EXPECT_EQ(value, 258u);
    std::filesystem::remove(path);
}

TEST_F(MhdLoaderTest, PositionTransformMatrix) {
    const std::string base = "test_mhd_meta";
    const std::string mhd_path = base + ".mhd";
    const std::string raw_path = base + ".raw";
    {
        std::ofstream mh(mhd_path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 1 1 1\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 2 2 2\n";
        mh << "Position = 10 20 30\n";
        mh << "TransformMatrix = 0 -1 0 1 0 0 0 0 1\n";
        mh << "ElementDataFile = " << base << ".raw\n";
        mh << "\n";
    }
    {
        std::ofstream rf(raw_path, std::ios::binary);
        ASSERT_TRUE(rf);
        uint8_t z = 9;
        rf.write(reinterpret_cast<const char*>(&z), 1);
    }
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(mhd_path), vol));
    EXPECT_TRUE(nearEqual(vol.origin[0], 10.0f));
    EXPECT_TRUE(nearEqual(vol.origin[1], 20.0f));
    EXPECT_TRUE(nearEqual(vol.origin[2], 30.0f));
    EXPECT_TRUE(nearEqual(vol.direction[0], 0.0f));
    EXPECT_TRUE(nearEqual(vol.direction[1], -1.0f));
    EXPECT_TRUE(nearEqual(vol.direction[3], 1.0f));
    EXPECT_TRUE(nearEqual(vol.direction[4], 0.0f));
    EXPECT_TRUE(nearEqual(vol.direction[8], 1.0f));
    std::filesystem::remove(mhd_path);
    std::filesystem::remove(raw_path);
}

TEST_F(MhdLoaderTest, MissingRawFile) {
    vne::io::Status last;
    const std::string mhd_path = "test_mhd_missing_raw.mhd";
    {
        std::ofstream mh(mhd_path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 1 1 1\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementDataFile = does_not_exist.raw\n";
    }
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(mhd_path), vol, &last));
    EXPECT_FALSE(last.message.empty());
    std::filesystem::remove(mhd_path);
}

TEST_F(MhdLoaderTest, ShortRawFile) {
    const std::string base = "test_mhd_short";
    const std::string mhd_path = base + ".mhd";
    const std::string raw_path = base + ".raw";
    {
        std::ofstream mh(mhd_path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 2 2 2\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementDataFile = " << base << ".raw\n";
    }
    {
        std::ofstream rf(raw_path, std::ios::binary);
        ASSERT_TRUE(rf);
        uint8_t one = 1;
        rf.write(reinterpret_cast<const char*>(&one), 1);
    }
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(mhd_path), vol));
    std::filesystem::remove(mhd_path);
    std::filesystem::remove(raw_path);
}

TEST_F(MhdLoaderTest, InvalidElementNumberOfChannels) {
    vne::io::Status last;
    const std::string path = "test_mhd_bad_channels.mhd";
    {
        std::ofstream mh(path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 1 1 1\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementNumberOfChannels = not_an_int\n";
        mh << "ElementDataFile = LOCAL\n\n";
        mh << static_cast<char>(0);
    }
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path), vol, &last));
    EXPECT_NE(last.message.find("ElementNumberOfChannels"), std::string::npos);
    std::filesystem::remove(path);
}

TEST_F(MhdLoaderTest, RejectMultiChannel) {
    vne::io::Status last;
    const std::string path = "test_mhd_channels.mhd";
    {
        std::ofstream mh(path);
        ASSERT_TRUE(mh);
        mh << "ObjectType = Image\n";
        mh << "NDims = 3\n";
        mh << "DimSize = 1 1 1\n";
        mh << "ElementType = MET_UCHAR\n";
        mh << "ElementSpacing = 1 1 1\n";
        mh << "ElementNumberOfChannels = 3\n";
        mh << "ElementDataFile = unused.raw\n";
    }
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path), vol, &last));
    EXPECT_FALSE(last.message.empty());
    std::filesystem::remove(path);
}

TEST_F(MhdLoaderTest, StandardInlineMhaLoads) {
    write("std.mha", metaImageHeader("2 2 2", "MET_UCHAR", "LOCAL") + kRamp);
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("std.mha")), vol));
    ASSERT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(MhdLoaderTest, StandardDetachedMhdLoads) {
    write("std.mhd", metaImageHeader("2 2 2", "MET_UCHAR", "std.raw"));
    write("std.raw", kRamp);
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("std.mhd")), vol));
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(MhdLoaderTest, StandardMhdWithoutTrailingNewlineLoads) {
    std::string h = metaImageHeader("2 2 2", "MET_UCHAR", "std.raw");
    h.pop_back();  // header file ends right after the file name
    write("std.mhd", h);
    write("std.raw", kRamp);
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("std.mhd")), vol));
}

TEST_F(MhdLoaderTest, InlinePayloadStartingWithNewlinesIsNotSkipped) {
    // A payload whose first bytes are 0x0A 0x0A must not be mistaken for a blank header line.
    const std::string payload("\x0a\x0a\x63\x63\x63\x63\x63\x63", 8);
    write("nl.mha", metaImageHeader("2 2 2", "MET_UCHAR", "LOCAL") + payload);
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("nl.mha")), vol));
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[1], 0x0a);
    EXPECT_EQ(vol.getData()[2], 0x63);
}

TEST_F(MhdLoaderTest, CrLfHeaderLoads) {
    std::string h = metaImageHeader("2 2 2", "MET_UCHAR", "LOCAL");
    std::string crlf;
    for (char c : h) {
        if (c == '\n') {
            crlf += '\r';
        }
        crlf += c;
    }
    write("crlf.mha", crlf + kRamp);
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("crlf.mha")), vol));
    EXPECT_EQ(vol.getData()[0], 0x0a);
}

TEST_F(MhdLoaderTest, LegacyBlankLineAfterElementDataFileStillLoads) {
    // Files written by earlier vneio versions carry a blank line before the payload.
    write("legacy.mha", metaImageHeader("2 2 2", "MET_UCHAR", "LOCAL") + "\n" + kRamp);
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("legacy.mha")), vol));
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(MhdLoaderTest, HugeDimSizeIsRejectedWithoutThrowing) {
    vne::io::Status last;
    write("huge.mha", metaImageHeader("2000000000 2000000000 2000000000", "MET_DOUBLE", "LOCAL"));
    Volume vol;
    bool ok = true;
    EXPECT_NO_THROW(ok = loadInto(loadMhd(path("huge.mha")), vol, &last));
    EXPECT_FALSE(ok);
    EXPECT_EQ(last.code, ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(vol.data.empty());
}

TEST_F(MhdLoaderTest, SizeProductOverflowIsRejected) {
    vne::io::Status last;
    // 2^32 * 2^32 would wrap to 0 with unchecked 64-bit math.
    write("wrap.mha", metaImageHeader("2147483647 2147483647 8", "MET_DOUBLE", "LOCAL"));
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("wrap.mha")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eInvalidDimensions);
}

TEST_F(MhdLoaderTest, SmallFileDeclaringLargeVolumeFailsAsTruncated) {
    vne::io::Status last;
    write("lie.mha", metaImageHeader("1024 1024 512", "MET_UCHAR", "LOCAL") + "x");
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("lie.mha")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataTruncated);
    EXPECT_EQ(vol.data.capacity(), 0U) << "no voxel buffer may be allocated for a truncated file";
}

TEST_F(MhdLoaderTest, DetachedFileTooSmallFailsAsTruncatedBeforeAllocating) {
    vne::io::Status last;
    write("lie.mhd", metaImageHeader("1024 1024 512", "MET_UCHAR", "lie.raw"));
    write("lie.raw", "x");
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("lie.mhd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataTruncated);
    EXPECT_EQ(vol.data.capacity(), 0U);
}

TEST_F(MhdLoaderTest, HeaderWithoutNewlinesIsBoundedNotSlurped) {
    vne::io::Status last;
    write("blob.mha", std::string(3 * 1024 * 1024, 'A'));  // 3 MiB, no newline anywhere
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("blob.mha")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataCorrupt);
}

TEST_F(MhdLoaderTest, ParentTraversalIsRejected) {
    vne::io::Status last;
    fs::create_directories(dir_ / "scans");
    write("secret.raw", kRamp);
    write("scans/a.mhd", metaImageHeader("2 2 2", "MET_UCHAR", "../secret.raw"));
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("scans/a.mhd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::ePathInvalid);
}

TEST_F(MhdLoaderTest, AbsoluteDataFileIsRejected) {
    vne::io::Status last;
    write("secret.raw", kRamp);
    write("abs.mhd", metaImageHeader("2 2 2", "MET_UCHAR", path("secret.raw")));
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("abs.mhd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::ePathInvalid);
}

TEST_F(MhdLoaderTest, ByteOrderMsbIsCaseInsensitive) {
    const std::string payload("\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f\x10", 16);
    write("msb.mha", metaImageHeader("2 2 2", "MET_USHORT", "LOCAL", "ElementByteOrderMSB = true\n") + payload);
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("msb.mha")), vol));
    EXPECT_EQ(vol.getData()[0], 0x02);  // first uint16 was 0x0102 big-endian
    EXPECT_EQ(vol.getData()[1], 0x01);
}

TEST_F(MhdLoaderTest, NonPositiveSpacingIsRejected) {
    std::string h = metaImageHeader("2 2 2", "MET_UCHAR", "LOCAL");
    const auto pos = h.find("ElementSpacing = 1 1 1");
    h.replace(pos, std::string("ElementSpacing = 1 1 1").size(), "ElementSpacing = 1 0 1");
    write("sp.mha", h + kRamp);
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("sp.mha")), vol));
}

TEST_F(MhdLoaderTest, MultiFileElementDataFileIsRefused) {
    vne::io::Status last;
    write("list.mhd", metaImageHeader("2 2 2", "MET_UCHAR", "LIST"));
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("list.mhd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eUnsupportedFeature);
}

TEST_F(MhdLoaderTest, MhdWithoutAnatomicalOrientationLeavesItEmpty) {
    std::string h = metaImageHeader("2 2 2", "MET_UCHAR", "LOCAL");
    const std::string line = "AnatomicalOrientation = RAI\n";
    h.erase(h.find(line), line.size());
    write("noori.mha", h + kRamp);
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(path("noori.mha")), vol));
    EXPECT_TRUE(vol.anatomical_orientation.empty());
}

TEST_F(MhdLoaderTest, CheckerboardCompressedMhdLoads) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(kCheckerMhd), vol));
    EXPECT_EQ(vol.dims[0], 32);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eInt16);
    EXPECT_FLOAT_EQ(vol.spacing[1], 0.03125f);
    EXPECT_EQ(vol.data.size(), 32U * 32U * 32U * 2U);
}

TEST_F(MhdLoaderTest, CheckerboardNrrdAndMhdHoldTheSameVoxels) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Two independent files (different container, different compression) describe one volume.
    Volume a, b;
    ASSERT_TRUE(loadInto(loadNrrd(kCheckerNrrd), a));
    ASSERT_TRUE(loadInto(loadMhd(kCheckerMhd), b));
    EXPECT_EQ(a.data, b.data);
}

TEST_F(MhdLoaderTest, CheckerboardHasTwoValuesAndAlternatesAlongX) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    Volume vol;
    ASSERT_TRUE(loadInto(loadMhd(kCheckerMhd), vol));
    auto voxel = [&](std::size_t index) {
        std::int16_t v = 0;
        std::memcpy(&v, &vol.data[index * 2], 2);
        return v;
    };
    std::set<std::int16_t> all_values;
    for (std::size_t i = 0; i < vol.data.size() / 2; ++i) {
        all_values.insert(voxel(i));
    }
    EXPECT_EQ(all_values.size(), 2U) << "a checkerboard has exactly two distinct values";

    std::set<std::int16_t> first_row;  // the 32 voxels along x at y = 0, z = 0
    for (std::size_t x = 0; x < 32; ++x) {
        first_row.insert(voxel(x));
    }
    EXPECT_EQ(first_row.size(), 2U) << "a row crosses from one square to the next";
}

TEST_F(MhdLoaderTest, CompressedMhdWithTruncatedDataFileIsRejected) {
    vne::io::Status last;
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::ifstream in(kCheckerMhd, std::ios::binary);
    const std::string header_text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::ifstream zin(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), std::ios::binary);
    const std::string packed((std::istreambuf_iterator<char>(zin)), std::istreambuf_iterator<char>());
    ASSERT_GT(packed.size(), 100U);
    write("t.mhd", header_text);
    write("checkerboard.zraw", packed.substr(0, packed.size() / 2));
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("t.mhd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataTruncated);
}

TEST_F(MhdLoaderTest, CompressedMhdWithOversizedDataFileIsRejectedBeforeReadingIt) {
    vne::io::Status last;
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // The header_text declares 32^3 int16 (64 KiB). A compressed stream far larger than that is not a valid payload.
    std::ifstream in(kCheckerMhd, std::ios::binary);
    const std::string header_text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    write("big.mhd", header_text);
    write("checkerboard.zraw", std::string(1U << 20U, 'x'));
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("big.mhd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataCorrupt);
    EXPECT_NE(last.message.find("larger than any valid stream"), std::string::npos);
    EXPECT_TRUE(vol.data.empty());
}

TEST_F(MhdLoaderTest, CompressedMhdWithCorruptedDataIsRejected) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::ifstream in(kCheckerMhd, std::ios::binary);
    const std::string header_text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::ifstream zin(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), std::ios::binary);
    std::string packed((std::istreambuf_iterator<char>(zin)), std::istreambuf_iterator<char>());
    packed[packed.size() / 2] = static_cast<char>(packed[packed.size() / 2] ^ 0xFF);
    write("c.mhd", header_text);
    write("checkerboard.zraw", packed);
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("c.mhd")), vol));
}

TEST_F(MhdLoaderTest, CompressedMhdDeclaringMoreVoxelsThanItHoldsIsRejected) {
    vne::io::Status last;
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Same compressed data, header_text claims 64^3 instead of 32^3.
    std::ifstream in(kCheckerMhd, std::ios::binary);
    std::string header_text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    header_text.replace(header_text.find("DimSize = 32 32 32"),
                        std::string("DimSize = 32 32 32").size(),
                        "DimSize = 64 64 64");
    write("more.mhd", header_text);
    std::filesystem::copy_file(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), path("checkerboard.zraw"));
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("more.mhd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataTruncated);
}

TEST_F(MhdLoaderTest, CompressedMhdDeclaringFewerVoxelsThanItHoldsIsRejected) {
    vne::io::Status last;
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Header claims 16^3: the stream would keep going past the declared size, which must not be written anywhere.
    std::ifstream in(kCheckerMhd, std::ios::binary);
    std::string header_text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    header_text.replace(header_text.find("DimSize = 32 32 32"),
                        std::string("DimSize = 32 32 32").size(),
                        "DimSize = 16 16 16");
    write("less.mhd", header_text);
    std::filesystem::copy_file(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), path("checkerboard.zraw"));
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("less.mhd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eDataCorrupt);
}

TEST_F(MhdLoaderTest, LargeCompressedVolumeWithEmptyDataFileFailsWithoutAllocating) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // Like testdata/volumes/sphere: a 512x512x275 volume whose data file is empty (72 MB would be needed).
    write("sphere.mhd",
          "NDims = 3\nDimSize = 512 512 275\nElementSpacing = 0.5 0.5 0.5\nElementByteOrderMSB = False\n"
          "ElementType = MET_UCHAR\nCompressedData = True\nElementDataFile = sphere.zraw\n");
    write("sphere.zraw", "");
    Volume vol;
    EXPECT_FALSE(loadInto(loadMhd(path("sphere.mhd")), vol));
    EXPECT_EQ(vol.data.capacity(), 0U);
}

TEST_F(MhdLoaderTest, ReferenceFileLoadsAndIsValid) {
    Volume v;
    ASSERT_TRUE(loadInto(loadMhd(write("ok.mha", inlineMhaWithGeometry(kIdentityGeometry))), v));
    EXPECT_TRUE(v.isMetadataValid());
}

TEST_F(MhdLoaderTest, MetaImageRejectsUnusableGeometry) {
    vne::io::Status last;
    struct Case {
        const char* what;
        std::string geometry;
    };
    const std::vector<Case> cases = {
        {"zero spacing", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 0 1 1\n"},
        {"negative spacing", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 -1 1\n"},
        {"NaN spacing", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 nan 1\n"},
        {"infinite spacing", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\nElementSpacing = inf 1 1\n"},
        {"NaN offset", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = nan 0 0\nElementSpacing = 1 1 1\n"},
        {"infinite offset", "TransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 inf 0\nElementSpacing = 1 1 1\n"},
        {"zero direction", "TransformMatrix = 0 0 0 0 0 0 0 0 0\nOffset = 0 0 0\nElementSpacing = 1 1 1\n"},
        {"singular direction", "TransformMatrix = 1 0 0 1 0 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 1 1\n"},
        {"NaN direction", "TransformMatrix = 1 0 0 0 nan 0 0 0 1\nOffset = 0 0 0\nElementSpacing = 1 1 1\n"},
    };
    for (const Case& c : cases) {
        Volume v;
        EXPECT_FALSE(loadInto(loadMhd(write("bad.mha", inlineMhaWithGeometry(c.geometry))), v, &last))
            << c.what << " was accepted";
        EXPECT_NE(last.code, ErrorCode::eOk) << c.what;
        EXPECT_TRUE(v.data.empty()) << c.what << ": a failed load must not return voxels";
    }
}

TEST_F(MhdLoaderTest, MetaImageAcceptsScaledAndMirroredDirections) {
    // Rows that are not unit length are normalised (the scale belongs in the spacing), and a mirrored (negative
    // determinant) basis is legitimate: flipping an axis is how many scanners store data.
    for (const char* geometry :
         {"TransformMatrix = 2 0 0 0 2 0 0 0 2\nOffset = 0 0 0\nElementSpacing = 1 1 1\n",
          "TransformMatrix = 1 0 0 0 1 0 0 0 -1\nOffset = 0 0 0\nElementSpacing = 1 1 1\n",
          "TransformMatrix = 0 1 0 1 0 0 0 0 1\nOffset = 5 -3 2.5\nElementSpacing = 0.5 0.5 3\n"}) {
        Volume v;
        ASSERT_TRUE(loadInto(loadMhd(write("odd.mha", inlineMhaWithGeometry(geometry))), v)) << geometry;
        EXPECT_TRUE(v.isMetadataValid()) << geometry;
    }
}
