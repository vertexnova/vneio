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
 * @file volume_safety_test.cpp
 * @brief MetaImage and NRRD safety tests: standard layout, hostile headers, path traversal, real checkerboard data.
 */

// Regression tests for loader safety: standard MetaImage layout, overflowing / oversized headers,
// path traversal through data-file names, and limits applied before allocation.

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/image/mhd_loader.h"
#include "vertexnova/io/image/nrrd_loader.h"
#include "vertexnova/io/image/volume.h"
#include "vertexnova/io/image/volume_exporter.h"
#include "vertexnova/io/load_request.h"
#include "common/test_paths.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

#include <gtest/gtest.h>

using namespace vne::image;
using vne::io::ErrorCode;
using vne::io::LoadRequest;
using vne::io::test::getTestdataPath;
namespace fs = std::filesystem;

namespace {

/** Per-test scratch folder, removed afterwards. */
class VolumeSafetyTest : public ::testing::Test {
   protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        dir_ = fs::temp_directory_path() / (std::string("vneio_safety_") + info->name());
        fs::remove_all(dir_);
        fs::create_directories(dir_);
    }
    void TearDown() override { fs::remove_all(dir_); }

    std::string path(const std::string& name) const { return (dir_ / name).string(); }

    /** Standard MetaImage header: the ElementDataFile line is the last line, no blank line after it. */
    static std::string header(const std::string& dim,
                              const std::string& type,
                              const std::string& data_file,
                              const std::string& extra = "") {
        return "ObjectType = Image\nNDims = 3\nBinaryData = True\nBinaryDataByteOrderMSB = False\n"
               "CompressedData = False\nTransformMatrix = 1 0 0 0 1 0 0 0 1\nOffset = 0 0 0\n"
               "CenterOfRotation = 0 0 0\nAnatomicalOrientation = RAI\nElementSpacing = 1 1 1\n"
               "DimSize = "
               + dim + "\nElementType = " + type + "\n" + extra + "ElementDataFile = " + data_file + "\n";
    }

    void write(const std::string& name, const std::string& bytes) const {
        std::ofstream f(path(name), std::ios::binary);
        ASSERT_TRUE(f.good());
        f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }

    fs::path dir_;
};

const std::string kRamp("\x0a\x0b\x0c\x0d\x0e\x0f\x10\x11", 8);

}  // namespace

// ---- D1: standard MetaImage layout (no blank line after ElementDataFile) ----

TEST_F(VolumeSafetyTest, StandardInlineMhaLoads) {
    write("std.mha", header("2 2 2", "MET_UCHAR", "LOCAL") + kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("std.mha"), vol)) << loader.getLastError();
    ASSERT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(VolumeSafetyTest, StandardDetachedMhdLoads) {
    write("std.mhd", header("2 2 2", "MET_UCHAR", "std.raw"));
    write("std.raw", kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("std.mhd"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(VolumeSafetyTest, StandardMhdWithoutTrailingNewlineLoads) {
    std::string h = header("2 2 2", "MET_UCHAR", "std.raw");
    h.pop_back();  // header file ends right after the file name
    write("std.mhd", h);
    write("std.raw", kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("std.mhd"), vol)) << loader.getLastError();
}

TEST_F(VolumeSafetyTest, InlinePayloadStartingWithNewlinesIsNotSkipped) {
    // A payload whose first bytes are 0x0A 0x0A must not be mistaken for a blank header line.
    const std::string payload("\x0a\x0a\x63\x63\x63\x63\x63\x63", 8);
    write("nl.mha", header("2 2 2", "MET_UCHAR", "LOCAL") + payload);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("nl.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[1], 0x0a);
    EXPECT_EQ(vol.getData()[2], 0x63);
}

TEST_F(VolumeSafetyTest, CrLfHeaderLoads) {
    std::string h = header("2 2 2", "MET_UCHAR", "LOCAL");
    std::string crlf;
    for (char c : h) {
        if (c == '\n') {
            crlf += '\r';
        }
        crlf += c;
    }
    write("crlf.mha", crlf + kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("crlf.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x0a);
}

TEST_F(VolumeSafetyTest, LegacyBlankLineAfterElementDataFileStillLoads) {
    // Files written by earlier vneio versions carry a blank line before the payload.
    write("legacy.mha", header("2 2 2", "MET_UCHAR", "LOCAL") + "\n" + kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("legacy.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x0a);
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(VolumeSafetyTest, ExportedMhaIsStandardAndRoundTrips) {
    Volume src;
    src.dims[0] = src.dims[1] = src.dims[2] = 2;
    src.pixel_type = VolumePixelType::eUint8;
    src.data.assign(kRamp.begin(), kRamp.end());
    ASSERT_TRUE(src.hasExactBufferSize());
    std::string err;
    ASSERT_TRUE(exportMhd(path("out.mha"), src, {}, &err)) << err;

    std::ifstream f(path("out.mha"), std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const auto pos = bytes.find("ElementDataFile = LOCAL\n");
    ASSERT_NE(pos, std::string::npos);
    EXPECT_EQ(bytes.size() - (pos + std::string("ElementDataFile = LOCAL\n").size()), 8U)
        << "payload must follow the ElementDataFile line directly";

    MhdLoader loader;
    Volume back;
    ASSERT_TRUE(loader.load(path("out.mha"), back)) << loader.getLastError();
    EXPECT_EQ(back.data, src.data);
}

TEST_F(VolumeSafetyTest, ExportedMhdDetachedRoundTrips) {
    Volume src;
    src.dims[0] = src.dims[1] = src.dims[2] = 2;
    src.pixel_type = VolumePixelType::eUint8;
    src.data.assign(kRamp.begin(), kRamp.end());
    std::string err;
    ASSERT_TRUE(exportMhd(path("out.mhd"), src, {}, &err)) << err;
    MhdLoader loader;
    Volume back;
    ASSERT_TRUE(loader.load(path("out.mhd"), back)) << loader.getLastError();
    EXPECT_EQ(back.data, src.data);
}

// ---- D2 / D3: declared size is checked before anything is allocated ----

TEST_F(VolumeSafetyTest, HugeDimSizeIsRejectedWithoutThrowing) {
    write("huge.mha", header("2000000000 2000000000 2000000000", "MET_DOUBLE", "LOCAL"));
    MhdLoader loader;
    Volume vol;
    bool ok = true;
    EXPECT_NO_THROW(ok = loader.load(path("huge.mha"), vol));
    EXPECT_FALSE(ok);
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(vol.data.empty());
}

TEST_F(VolumeSafetyTest, SizeProductOverflowIsRejected) {
    // 2^32 * 2^32 would wrap to 0 with unchecked 64-bit math.
    write("wrap.mha", header("2147483647 2147483647 8", "MET_DOUBLE", "LOCAL"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("wrap.mha"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
}

TEST_F(VolumeSafetyTest, SmallFileDeclaringLargeVolumeFailsAsTruncated) {
    write("lie.mha", header("1024 1024 512", "MET_UCHAR", "LOCAL") + "x");
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("lie.mha"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
    EXPECT_EQ(vol.data.capacity(), 0U) << "no voxel buffer may be allocated for a truncated file";
}

TEST_F(VolumeSafetyTest, DetachedFileTooSmallFailsAsTruncatedBeforeAllocating) {
    write("lie.mhd", header("1024 1024 512", "MET_UCHAR", "lie.raw"));
    write("lie.raw", "x");
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("lie.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
    EXPECT_EQ(vol.data.capacity(), 0U);
}

TEST_F(VolumeSafetyTest, HeaderWithoutNewlinesIsBoundedNotSlurped) {
    write("blob.mha", std::string(3 * 1024 * 1024, 'A'));  // 3 MiB, no newline anywhere
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("blob.mha"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
}

// ---- D4: ElementDataFile cannot escape the folder ----

TEST_F(VolumeSafetyTest, ParentTraversalIsRejected) {
    fs::create_directories(dir_ / "scans");
    write("secret.raw", kRamp);
    write("scans/a.mhd", header("2 2 2", "MET_UCHAR", "../secret.raw"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("scans/a.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::ePathInvalid);
}

TEST_F(VolumeSafetyTest, AbsoluteDataFileIsRejected) {
    write("secret.raw", kRamp);
    write("abs.mhd", header("2 2 2", "MET_UCHAR", path("secret.raw")));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("abs.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::ePathInvalid);
}

// ---- Other MetaImage header handling ----

TEST_F(VolumeSafetyTest, ByteOrderMsbIsCaseInsensitive) {
    const std::string payload("\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f\x10", 16);
    write("msb.mha", header("2 2 2", "MET_USHORT", "LOCAL", "ElementByteOrderMSB = true\n") + payload);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("msb.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[0], 0x02);  // first uint16 was 0x0102 big-endian
    EXPECT_EQ(vol.getData()[1], 0x01);
}

TEST_F(VolumeSafetyTest, NonPositiveSpacingIsRejected) {
    std::string h = header("2 2 2", "MET_UCHAR", "LOCAL");
    const auto pos = h.find("ElementSpacing = 1 1 1");
    h.replace(pos, std::string("ElementSpacing = 1 1 1").size(), "ElementSpacing = 1 0 1");
    write("sp.mha", h + kRamp);
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("sp.mha"), vol));
}

TEST_F(VolumeSafetyTest, MultiFileElementDataFileIsRefused) {
    write("list.mhd", header("2 2 2", "MET_UCHAR", "LIST"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("list.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eUnsupportedFeature);
}

// ---- NRRD: declared size and detached data file names ----

TEST_F(VolumeSafetyTest, NrrdDeclaringMoreThanTheCapIsRejectedBeforeLoading) {
    write("big.nrrd", "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 100000 100000 100000\nencoding: raw\n\nx");
    NrrdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("big.nrrd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
}

TEST_F(VolumeSafetyTest, NrrdDetachedDataFileTraversalIsRejected) {
    fs::create_directories(dir_ / "scans");
    write("secret.raw", kRamp);
    write("scans/a.nhdr",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n"
          "data file: ../secret.raw\n\n");
    NrrdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("scans/a.nhdr"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::ePathInvalid);
}

TEST_F(VolumeSafetyTest, NrrdDetachedDataFileInsideFolderLoads) {
    write("a.nhdr",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n"
          "data file: a.raw\n\n");
    write("a.raw", kRamp);
    NrrdLoader loader;
    Volume vol;
    EXPECT_TRUE(loader.load(path("a.nhdr"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.getData()[7], 0x11);
}

// ---- Anatomical coordinate system is carried through load and export ----

TEST_F(VolumeSafetyTest, NrrdSpaceIsReadFromHeader) {
    write("lps.nrrd",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspace: left-posterior-superior\n"
          "space directions: (1,0,0) (0,1,0) (0,0,1)\nspace origin: (0,0,0)\n\n"
              + kRamp);
    write("ras.nrrd",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspace: right-anterior-superior\n"
          "space directions: (1,0,0) (0,1,0) (0,0,1)\nspace origin: (0,0,0)\n\n"
              + kRamp);
    write("none.nrrd", "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n\n" + kRamp);
    NrrdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("lps.nrrd"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.space, AnatomicalSpace::eLPS);
    ASSERT_TRUE(loader.load(path("ras.nrrd"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.space, AnatomicalSpace::eRAS);
    ASSERT_TRUE(loader.load(path("none.nrrd"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.space, AnatomicalSpace::eUnknown);
}

TEST_F(VolumeSafetyTest, NrrdSpaceSurvivesExportAndReload) {
    for (const AnatomicalSpace space : {AnatomicalSpace::eRAS,
                                        AnatomicalSpace::eLAS,
                                        AnatomicalSpace::eLPS,
                                        AnatomicalSpace::eScannerXYZ,
                                        AnatomicalSpace::eUnknown}) {
        Volume src;
        src.dims[0] = src.dims[1] = src.dims[2] = 2;
        src.pixel_type = VolumePixelType::eUint8;
        src.data.assign(kRamp.begin(), kRamp.end());
        src.space = space;
        src.origin[0] = 10.0f;
        const std::string out = path(std::string("rt_") + anatomicalSpaceName(space) + ".nrrd");
        std::string err;
        ASSERT_TRUE(exportNrrd(out, src, {}, &err)) << err;
        NrrdLoader loader;
        Volume back;
        ASSERT_TRUE(loader.load(out, back)) << loader.getLastError();
        EXPECT_EQ(back.space, space) << anatomicalSpaceName(space);
        EXPECT_FLOAT_EQ(back.origin[0], 10.0f);
        EXPECT_EQ(back.data, src.data);
    }
}

TEST_F(VolumeSafetyTest, MhdAnatomicalOrientationIsReadAndRoundTrips) {
    write("ori.mha", header("2 2 2", "MET_UCHAR", "LOCAL") + kRamp);  // header() writes AnatomicalOrientation = RAI
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("ori.mha"), vol)) << loader.getLastError();
    EXPECT_EQ(vol.anatomical_orientation, "RAI");

    std::string err;
    ASSERT_TRUE(exportMhd(path("ori_out.mha"), vol, {}, &err)) << err;
    Volume back;
    ASSERT_TRUE(loader.load(path("ori_out.mha"), back)) << loader.getLastError();
    EXPECT_EQ(back.anatomical_orientation, "RAI");
}

TEST_F(VolumeSafetyTest, MhdWithoutAnatomicalOrientationLeavesItEmpty) {
    std::string h = header("2 2 2", "MET_UCHAR", "LOCAL");
    const std::string line = "AnatomicalOrientation = RAI\n";
    h.erase(h.find(line), line.size());
    write("noori.mha", h + kRamp);
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(path("noori.mha"), vol)) << loader.getLastError();
    EXPECT_TRUE(vol.anatomical_orientation.empty());
}

// ---- Real data: testdata/volumes/checkerboard (32^3 shorts, stored as gzip NRRD and as zlib-compressed MetaImage)
// ----

namespace {
const std::string kCheckerNrrd = getTestdataPath("volumes/checkerboard/checkerboard.nrrd");
const std::string kCheckerMhd = getTestdataPath("volumes/checkerboard/checkerboard.mhd");
}  // namespace

TEST_F(VolumeSafetyTest, CheckerboardNrrdLoads) {
    NrrdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(kCheckerNrrd, vol)) << loader.getLastError();
    EXPECT_EQ(vol.dims[0], 32);
    EXPECT_EQ(vol.dims[1], 32);
    EXPECT_EQ(vol.dims[2], 32);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eInt16);
    EXPECT_FLOAT_EQ(vol.spacing[0], 0.03125f);
    EXPECT_EQ(vol.data.size(), 32U * 32U * 32U * 2U);
}

TEST_F(VolumeSafetyTest, CheckerboardCompressedMhdLoads) {
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(kCheckerMhd, vol)) << loader.getLastError();
    EXPECT_EQ(vol.dims[0], 32);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eInt16);
    EXPECT_FLOAT_EQ(vol.spacing[1], 0.03125f);
    EXPECT_EQ(vol.data.size(), 32U * 32U * 32U * 2U);
}

TEST_F(VolumeSafetyTest, CheckerboardNrrdAndMhdHoldTheSameVoxels) {
    // Two independent files (different container, different compression) describe one volume.
    NrrdLoader nrrd;
    MhdLoader mhd;
    Volume a, b;
    ASSERT_TRUE(nrrd.load(kCheckerNrrd, a)) << nrrd.getLastError();
    ASSERT_TRUE(mhd.load(kCheckerMhd, b)) << mhd.getLastError();
    EXPECT_EQ(a.data, b.data);
}

TEST_F(VolumeSafetyTest, CheckerboardHasTwoValuesAndAlternatesAlongX) {
    MhdLoader loader;
    Volume vol;
    ASSERT_TRUE(loader.load(kCheckerMhd, vol)) << loader.getLastError();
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

TEST_F(VolumeSafetyTest, CheckerboardSurvivesExportAndReloadInBothFormats) {
    NrrdLoader nrrd;
    MhdLoader mhd;
    Volume src;
    ASSERT_TRUE(nrrd.load(kCheckerNrrd, src)) << nrrd.getLastError();
    std::string err;

    ASSERT_TRUE(exportMhd(path("rt.mha"), src, {}, &err)) << err;
    Volume from_mha;
    ASSERT_TRUE(mhd.load(path("rt.mha"), from_mha)) << mhd.getLastError();
    EXPECT_EQ(from_mha.data, src.data);

    ASSERT_TRUE(exportNrrd(path("rt.nrrd"), src, {}, &err)) << err;
    Volume from_nrrd;
    ASSERT_TRUE(nrrd.load(path("rt.nrrd"), from_nrrd)) << nrrd.getLastError();
    EXPECT_EQ(from_nrrd.data, src.data);
}

TEST_F(VolumeSafetyTest, CompressedMhdWithTruncatedDataFileIsRejected) {
    std::ifstream in(kCheckerMhd, std::ios::binary);
    const std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::ifstream zin(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), std::ios::binary);
    const std::string packed((std::istreambuf_iterator<char>(zin)), std::istreambuf_iterator<char>());
    ASSERT_GT(packed.size(), 100U);
    write("t.mhd", header);
    write("checkerboard.zraw", packed.substr(0, packed.size() / 2));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("t.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
}

TEST_F(VolumeSafetyTest, CompressedMhdWithCorruptedDataIsRejected) {
    std::ifstream in(kCheckerMhd, std::ios::binary);
    const std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::ifstream zin(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), std::ios::binary);
    std::string packed((std::istreambuf_iterator<char>(zin)), std::istreambuf_iterator<char>());
    packed[packed.size() / 2] = static_cast<char>(packed[packed.size() / 2] ^ 0xFF);
    write("c.mhd", header);
    write("checkerboard.zraw", packed);
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("c.mhd"), vol));
}

TEST_F(VolumeSafetyTest, CompressedMhdDeclaringMoreVoxelsThanItHoldsIsRejected) {
    // Same compressed data, header claims 64^3 instead of 32^3.
    std::ifstream in(kCheckerMhd, std::ios::binary);
    std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    header.replace(header.find("DimSize = 32 32 32"), std::string("DimSize = 32 32 32").size(), "DimSize = 64 64 64");
    write("more.mhd", header);
    std::filesystem::copy_file(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), path("checkerboard.zraw"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("more.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
}

TEST_F(VolumeSafetyTest, CompressedMhdDeclaringFewerVoxelsThanItHoldsIsRejected) {
    // Header claims 16^3: the stream would keep going past the declared size, which must not be written anywhere.
    std::ifstream in(kCheckerMhd, std::ios::binary);
    std::string header((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    header.replace(header.find("DimSize = 32 32 32"), std::string("DimSize = 32 32 32").size(), "DimSize = 16 16 16");
    write("less.mhd", header);
    std::filesystem::copy_file(getTestdataPath("volumes/checkerboard/checkerboard.zraw"), path("checkerboard.zraw"));
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("less.mhd"), vol));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
}

TEST_F(VolumeSafetyTest, LargeCompressedVolumeWithEmptyDataFileFailsWithoutAllocating) {
    // Like testdata/volumes/sphere: a 512x512x275 volume whose data file is empty (72 MB would be needed).
    write("sphere.mhd",
          "NDims = 3\nDimSize = 512 512 275\nElementSpacing = 0.5 0.5 0.5\nElementByteOrderMSB = False\n"
          "ElementType = MET_UCHAR\nCompressedData = True\nElementDataFile = sphere.zraw\n");
    write("sphere.zraw", "");
    MhdLoader loader;
    Volume vol;
    EXPECT_FALSE(loader.load(path("sphere.mhd"), vol));
    EXPECT_EQ(vol.data.capacity(), 0U);
}
