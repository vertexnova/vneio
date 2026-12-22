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
 * @file nrrd_loader_test.cpp
 * @brief loadNrrd(): synthetic and reference files, geometry, hostile headers, concurrency.
 */

#include "test_support.h"
#include "volume_test_support.h"

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/volume/nrrd_loader.h"
#include "vertexnova/io/volume/volume.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::io::volume;
using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;
using vne::io::test::kCheckerNrrd;
using vne::io::test::kRamp;
using vne::io::test::loadInto;
using vne::io::test::nearEqual;
using vne::io::test::TempDirTest;
namespace fs = std::filesystem;

namespace {

class NrrdLoaderTest : public TempDirTest {};

}  // namespace

TEST_F(NrrdLoaderTest, ExtensionSupport) {
    EXPECT_TRUE(isNrrdPath("test.nrrd"));
    EXPECT_TRUE(isNrrdPath("x.nhdr"));
    EXPECT_FALSE(isNrrdPath("x.raw"));
    EXPECT_FALSE(isNrrdPath("x.mhd"));
}

TEST_F(NrrdLoaderTest, LoadMinimalSynthetic) {
    Volume vol;

    std::string path = "test_minimal.nrrd";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "NRRD0005\n";
        f << "type: uchar\n";
        f << "dimension: 3\n";
        f << "sizes: 2 2 2\n";
        f << "encoding: raw\n";
        f << "\n";
        uint8_t data[8] = {0, 1, 2, 3, 4, 5, 6, 7};
        f.write(reinterpret_cast<const char*>(data), 8);
    }

    EXPECT_TRUE(loadInto(loadNrrd(path), vol));
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_EQ(vol.width(), 2);
    EXPECT_EQ(vol.height(), 2);
    EXPECT_EQ(vol.depth(), 2);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eUint8);
    EXPECT_EQ(vol.voxelCount(), 8u);
    EXPECT_EQ(vol.data.size(), 8u);
    EXPECT_EQ(vol.getData()[0], 0);
    EXPECT_EQ(vol.getData()[7], 7);

    std::filesystem::remove(path);
}

TEST_F(NrrdLoaderTest, GeometrySynthetic) {
    Volume vol;
    const std::string path = "test_nrrd_geometry.nrrd";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "NRRD0005\n";
        f << "type: uchar\n";
        f << "dimension: 3\n";
        f << "sizes: 2 2 2\n";
        f << "space dimension: 3\n";
        f << "space origin: (1,2,3)\n";
        f << "space directions: (2,0,0) (0,3,0) (0,0,4)\n";
        f << "encoding: raw\n";
        f << "endian: little\n";
        f << "\n";
        uint8_t data[8] = {0};
        f.write(reinterpret_cast<const char*>(data), 8);
    }
    ASSERT_TRUE(loadInto(loadNrrd(path), vol));
    EXPECT_TRUE(vol.hasExactBufferSize());
    EXPECT_TRUE(nearEqual(vol.spacing[0], 2.0f));
    EXPECT_TRUE(nearEqual(vol.spacing[1], 3.0f));
    EXPECT_TRUE(nearEqual(vol.spacing[2], 4.0f));
    EXPECT_TRUE(nearEqual(vol.origin[0], 1.0f));
    EXPECT_TRUE(nearEqual(vol.origin[1], 2.0f));
    EXPECT_TRUE(nearEqual(vol.origin[2], 3.0f));
    EXPECT_TRUE(nearEqual(vol.direction[0], 1.0f));
    EXPECT_TRUE(nearEqual(vol.direction[4], 1.0f));
    EXPECT_TRUE(nearEqual(vol.direction[8], 1.0f));
    EXPECT_TRUE(vol.isMetadataValid());
    std::filesystem::remove(path);
}

TEST_F(NrrdLoaderTest, RejectDimension4) {
    vne::io::Status last;
    Volume vol;
    const std::string path = "test_nrrd_dim4.nrrd";
    {
        std::ofstream f(path, std::ios::binary);
        ASSERT_TRUE(f);
        f << "NRRD0005\n";
        f << "type: uchar\n";
        f << "dimension: 4\n";
        f << "sizes: 2 2 2 2\n";
        f << "encoding: raw\n";
        f << "\n";
        char buf[16] = {};
        f.write(buf, 16);
    }
    EXPECT_FALSE(loadInto(loadNrrd(path), vol, &last));
    EXPECT_FALSE(last.message.empty());
    std::filesystem::remove(path);
}

TEST_F(NrrdLoaderTest, LoadNonexistent) {
    vne::io::Status last;
    Volume vol;
    EXPECT_FALSE(loadInto(loadNrrd("/nonexistent/path.nrrd"), vol, &last));
    EXPECT_TRUE(vol.isEmpty());
    EXPECT_FALSE(last.message.empty());
}

TEST_F(NrrdLoaderTest, LoadTestdataVolume) {
    // Use a small 1D NRRD from testdata (loader supports 1D, 2D, 3D)
    std::string path = getTestdataPath("volumes/an-hist.nrrd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    Volume vol;
    EXPECT_TRUE(loadInto(loadNrrd(path), vol));
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_GT(vol.width(), 0);
    EXPECT_GT(vol.height(), 0);
    EXPECT_GT(vol.depth(), 0);
    EXPECT_GT(vol.voxelCount(), 0u);
    EXPECT_GT(vol.byteCount(), 0u);
    EXPECT_NE(vol.getData(), nullptr);
}

TEST_F(NrrdLoaderTest, LoadFoolNrrd) {
    // 2D NRRD from testdata (fool.nrrd), loaded as 3D with depth padded to 1
    std::string path = getTestdataPath("volumes/fool.nrrd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    Volume vol;
    EXPECT_TRUE(loadInto(loadNrrd(path), vol));
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_GT(vol.width(), 0);
    EXPECT_GT(vol.height(), 0);
    EXPECT_EQ(vol.depth(), 1) << "fool.nrrd is 2D, depth should be padded to 1";
    EXPECT_GT(vol.voxelCount(), 0u);
    EXPECT_GT(vol.byteCount(), 0u);
    EXPECT_NE(vol.getData(), nullptr);
    EXPECT_EQ(vol.voxelCount(),
              static_cast<size_t>(vol.width()) * static_cast<size_t>(vol.height()) * static_cast<size_t>(vol.depth()));
    EXPECT_EQ(vol.byteCount(), vol.voxelCount() * static_cast<size_t>(bytesPerVoxel(vol.pixel_type)));
}

TEST_F(NrrdLoaderTest, LoadSmall3dNrrd) {
    // 3D NRRD from testdata (small3d.nrrd), Teem-style: 4x4x4 uchar raw
    std::string path = getTestdataPath("volumes/small3d.nrrd");
    if (!std::filesystem::exists(path)) {
        FAIL() << "Missing test fixture (volume): " << path << " (testdata/volumes is committed to the repository)";
    }

    Volume vol;
    EXPECT_TRUE(loadInto(loadNrrd(path), vol));
    EXPECT_FALSE(vol.isEmpty());
    EXPECT_EQ(vol.width(), 4);
    EXPECT_EQ(vol.height(), 4);
    EXPECT_EQ(vol.depth(), 4);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eUint8);
    EXPECT_EQ(vol.voxelCount(), 64u);
    EXPECT_EQ(vol.byteCount(), 64u);
    EXPECT_NE(vol.getData(), nullptr);
    EXPECT_EQ(vol.getData()[0], 0);
    EXPECT_EQ(vol.getData()[63], 63);
}

TEST_F(NrrdLoaderTest, DeclaringMoreThanTheCapIsRejectedBeforeLoading) {
    vne::io::Status last;
    write("big.nrrd", "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 100000 100000 100000\nencoding: raw\n\nx");
    Volume vol;
    EXPECT_FALSE(loadInto(loadNrrd(path("big.nrrd")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::eInvalidDimensions);
}

TEST_F(NrrdLoaderTest, DetachedDataFileTraversalIsRejected) {
    vne::io::Status last;
    fs::create_directories(dir_ / "scans");
    write("secret.raw", kRamp);
    write("scans/a.nhdr",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n"
          "data file: ../secret.raw\n\n");
    Volume vol;
    EXPECT_FALSE(loadInto(loadNrrd(path("scans/a.nhdr")), vol, &last));
    EXPECT_EQ(last.code, ErrorCode::ePathInvalid);
}

TEST_F(NrrdLoaderTest, DetachedDataFileInsideFolderLoads) {
    write("a.nhdr",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n"
          "data file: a.raw\n\n");
    write("a.raw", kRamp);
    Volume vol;
    EXPECT_TRUE(loadInto(loadNrrd(path("a.nhdr")), vol));
    EXPECT_EQ(vol.getData()[7], 0x11);
}

TEST_F(NrrdLoaderTest, SpaceIsReadFromHeader) {
    write("lps.nrrd",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspace: left-posterior-superior\n"
          "space directions: (1,0,0) (0,1,0) (0,0,1)\nspace origin: (0,0,0)\n\n"
              + kRamp);
    write("ras.nrrd",
          "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspace: right-anterior-superior\n"
          "space directions: (1,0,0) (0,1,0) (0,0,1)\nspace origin: (0,0,0)\n\n"
              + kRamp);
    write("none.nrrd", "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspacings: 1 1 1\n\n" + kRamp);
    Volume vol;
    ASSERT_TRUE(loadInto(loadNrrd(path("lps.nrrd")), vol));
    EXPECT_EQ(vol.space, AnatomicalSpace::eLPS);
    ASSERT_TRUE(loadInto(loadNrrd(path("ras.nrrd")), vol));
    EXPECT_EQ(vol.space, AnatomicalSpace::eRAS);
    ASSERT_TRUE(loadInto(loadNrrd(path("none.nrrd")), vol));
    EXPECT_EQ(vol.space, AnatomicalSpace::eUnknown);
}

TEST_F(NrrdLoaderTest, CheckerboardNrrdLoads) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    Volume vol;
    ASSERT_TRUE(loadInto(loadNrrd(kCheckerNrrd), vol));
    EXPECT_EQ(vol.dims[0], 32);
    EXPECT_EQ(vol.dims[1], 32);
    EXPECT_EQ(vol.dims[2], 32);
    EXPECT_EQ(vol.pixel_type, VolumePixelType::eInt16);
    EXPECT_FLOAT_EQ(vol.spacing[0], 0.03125f);
    EXPECT_EQ(vol.data.size(), 32U * 32U * 32U * 2U);
}

TEST_F(NrrdLoaderTest, ParallelLoadsAreIndependent) {
    const std::string path = getTestdataPath("volumes/small3d.nrrd");
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&] {
            vne::io::Status last;  // one per worker: the loads run concurrently, their reports must not share state
            for (int i = 0; i < 20; ++i) {
                Volume v;
                if (!loadInto(loadNrrd(path), v, &last) || v.data.empty()) {
                    ++failures;
                }
                // A failing load must report its own error, never another thread's.
                Volume none;
                if (loadInto(loadNrrd(path + ".missing"), none, &last) || last.code != ErrorCode::eFileNotFound) {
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

TEST_F(NrrdLoaderTest, RejectsNonFiniteOrDegenerateGeometry) {
    vne::io::Status last;
    auto nrrd = [](const std::string& geometry) {
        return "NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: raw\nspace: right-anterior-superior\n"
               + geometry + "\n" + std::string("\x01\x02\x03\x04\x05\x06\x07\x08", 8);
    };
    const std::vector<std::pair<const char*, std::string>> bad = {
        {"zero direction vector", "space directions: (0,0,0) (0,1,0) (0,0,1)\nspace origin: (0,0,0)\n"},
        {"singular directions", "space directions: (1,0,0) (1,0,0) (0,0,1)\nspace origin: (0,0,0)\n"},
        {"NaN origin", "space directions: (1,0,0) (0,1,0) (0,0,1)\nspace origin: (nan,0,0)\n"},
        {"NaN direction", "space directions: (1,0,0) (0,nan,0) (0,0,1)\nspace origin: (0,0,0)\n"},
        {"infinite direction", "space directions: (1,0,0) (0,inf,0) (0,0,1)\nspace origin: (0,0,0)\n"},
    };
    for (const auto& [what, geometry] : bad) {
        Volume v;
        EXPECT_FALSE(loadInto(loadNrrd(write("bad.nrrd", nrrd(geometry))), v, &last)) << what << " was accepted";
        EXPECT_NE(last.code, ErrorCode::eOk) << what;
        EXPECT_TRUE(v.data.empty()) << what;
    }
    Volume v;
    ASSERT_TRUE(
        loadInto(loadNrrd(write("ok.nrrd", nrrd("space directions: (2,0,0) (0,3,0) (0,0,4)\nspace origin: (1,2,3)\n"))),
                 v,
                 &last));
    EXPECT_TRUE(v.isMetadataValid());
    EXPECT_EQ(v.spacing[0], 2.0f);
    EXPECT_EQ(v.spacing[1], 3.0f);
    EXPECT_EQ(v.spacing[2], 4.0f);
    EXPECT_EQ(v.origin[2], 3.0f);
}
