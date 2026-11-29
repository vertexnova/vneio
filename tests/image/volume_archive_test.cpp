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
 * @file volume_archive_test.cpp
 * @brief Tar-slice and gzip-flat loaders: real fixtures, and hostile inputs refused before allocation.
 *
 * Fixtures come from scripts/make_volume_archive_fixtures.py: a 4x4x4 uint16 big-endian grid whose voxel
 * value is 100 * z + 4 * y + x, and a 4x4x4 uint8 dense grid whose value is the voxel index.
 */

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/image/gzip_flat_volume_loader.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/image/tar_slice_volume_loader.h"
#include "vertexnova/io/image/volume.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_exporter.h"
#include "vertexnova/io/utils/path_utils.h"

#include <chrono>
#include <climits>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace vne::image;
using vne::io::ErrorCode;
using vne::io::utils::getTestdataPath;
namespace fs = std::filesystem;

namespace {

const std::string kTar = getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar");
const std::string kTarGz = getTestdataPath("volumes/archives/slices_4x4x4_u16be.tar.gz");
const std::string kTarFrom3 = getTestdataPath("volumes/archives/slices_from3_4x4x4_u16be.tar");
const std::string kFlat = getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz");
const std::string kBomb = getTestdataPath("volumes/archives/bomb_4x4x4_uint8.bin-gz");

std::vector<std::uint8_t> readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

std::uint16_t u16At(const Volume& v, int x, int y, int z) {
    const std::size_t i =
        (static_cast<std::size_t>(z) * 16U + static_cast<std::size_t>(y) * 4U + static_cast<std::size_t>(x)) * 2U;
    std::uint16_t value = 0;
    std::memcpy(&value, v.data.data() + i, sizeof(value));
    return value;
}

/** Minimal ustar member: only the fields the loader reads (name, size, type) need to be right. */
void appendTarMember(std::string& tar, const std::string& name, const std::string& data) {
    std::string header(512, '\0');
    std::memcpy(header.data(), name.data(), std::min<std::size_t>(name.size(), 100U));
    char size_field[12];
    std::snprintf(size_field, sizeof(size_field), "%011o", static_cast<unsigned>(data.size()));
    std::memcpy(header.data() + 124, size_field, 12);
    header[156] = '0';
    std::memcpy(header.data() + 257, "ustar", 5);
    tar += header;
    tar += data;
    tar.append((512U - data.size() % 512U) % 512U, '\0');
}

class ArchiveTest : public ::testing::Test {
   protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        dir_ = fs::temp_directory_path() / (std::string("vneio_archive_") + info->name());
        fs::remove_all(dir_);
        fs::create_directories(dir_);
    }
    void TearDown() override { fs::remove_all(dir_); }

    std::string write(const std::string& name, const std::string& bytes) const {
        const std::string p = (dir_ / name).string();
        std::ofstream f(p, std::ios::binary);
        f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return p;
    }
    std::string write(const std::string& name, const std::vector<std::uint8_t>& bytes) const {
        return write(name, std::string(bytes.begin(), bytes.end()));
    }

    fs::path dir_;
};

}  // namespace

// ---- Tar slices: real data ----

TEST(TarSliceVolume, LoadsTarWithBigEndianSwapAndSliceOrder) {
    TarSliceVolumeLoader loader;
    Volume v;
    ASSERT_TRUE(loader.load(kTar, v)) << loader.getLastError();
    EXPECT_EQ(v.dims[0], 4);
    EXPECT_EQ(v.dims[1], 4);
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint16);
    ASSERT_EQ(v.data.size(), 4U * 4U * 4U * 2U);
    EXPECT_EQ(u16At(v, 0, 0, 0), 0);
    EXPECT_EQ(u16At(v, 3, 2, 1), 100 + 8 + 3);
    EXPECT_EQ(u16At(v, 3, 3, 3), 300 + 12 + 3);
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eOk);
}

TEST(TarSliceVolume, TarGzMatchesTar) {
    TarSliceVolumeLoader loader;
    Volume plain;
    Volume gz;
    ASSERT_TRUE(loader.load(kTar, plain)) << loader.getLastError();
    ASSERT_TRUE(loader.load(kTarGz, gz)) << loader.getLastError();
    EXPECT_EQ(plain.data, gz.data);
}

TEST(TarSliceVolume, DetectsFirstSliceNumber) {
    // Slices are numbered s3..s6; the default layout used to assume they start at 1.
    TarSliceVolumeLoader loader;
    Volume v;
    ASSERT_TRUE(loader.load(kTarFrom3, v)) << loader.getLastError();
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(u16At(v, 1, 0, 0), 1);
    EXPECT_EQ(u16At(v, 0, 0, 3), 300);
}

TEST(TarSliceVolume, MissingFileReportsNotFound) {
    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(getTestdataPath("volumes/archives/does_not_exist.tar"), v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eFileNotFound);
    EXPECT_TRUE(v.data.empty());
}

// ---- Tar slices: hostile inputs ----

TEST_F(ArchiveTest, TarWithHugeSliceNumberGapIsRefusedQuickly) {
    // Two real members and one numbered two billion: auto-detect used to take depth = 2e9 and allocate it.
    std::string tar;
    appendTarMember(tar, "s1", std::string(1, '\x01'));
    appendTarMember(tar, "s2", std::string(1, '\x02'));
    appendTarMember(tar, "s2000000000", std::string(1, '\x03'));
    tar.append(1024, '\0');
    const std::string p = write("gap.tar", tar);

    TarSliceVolumeLoader loader;
    Volume v;
    const auto start = std::chrono::steady_clock::now();
    EXPECT_FALSE(loader.load(p, v));
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(2));
    EXPECT_NE(loader.getLastErrorCode(), ErrorCode::eOutOfMemory);
    EXPECT_TRUE(v.data.empty());
}

TEST_F(ArchiveTest, TarLayoutDeeperThanMemberCountIsRefusedBeforeAllocation) {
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
    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, layout, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
}

TEST_F(ArchiveTest, TarLayoutOverflowIsRefused) {
    TarSliceVolumeLayout layout;
    layout.width = INT_MAX;
    layout.height = INT_MAX;
    layout.depth = 4;
    layout.member_prefix = "slices/s";
    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(kTar, layout, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
}

TEST_F(ArchiveTest, TarMemberRunningPastEndIsCorrupt) {
    std::string tar;
    appendTarMember(tar, "s1", std::string(600, '\x01'));
    tar.resize(512 + 100);  // cut inside the member's data
    const std::string p = write("cut.tar", tar);
    TarSliceVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
}

// ---- Gzip flat: real data ----

TEST(GzipFlatVolume, LoadsFlatGrid) {
    GzipFlatVolumeLoader loader;
    Volume v;
    ASSERT_TRUE(loader.load(kFlat, v)) << loader.getLastError();
    EXPECT_EQ(v.dims[0], 4);
    EXPECT_EQ(v.dims[2], 4);
    EXPECT_EQ(v.pixel_type, VolumePixelType::eUint8);
    ASSERT_EQ(v.data.size(), 64U);
    for (std::size_t i = 0; i < v.data.size(); ++i) {
        EXPECT_EQ(v.data[i], static_cast<std::uint8_t>(i));
    }
}

// ---- Gzip flat: hostile inputs ----

TEST_F(ArchiveTest, GzipFlatHugeFileNameDimensionsAreRefused) {
    // 2^21 x 2^21 x 2^22 bytes = 2^64: the unchecked product used to wrap to 0 and "load" an empty volume.
    const std::string p = write("v_2097152x2097152x4194304_uint8.bin-gz", readAll(kFlat));
    GzipFlatVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eInvalidDimensions);
    EXPECT_TRUE(v.data.empty());
}

TEST(GzipFlatVolume, BombIsRefusedWithoutInflatingIt) {
    // Declares 64 bytes, inflates to 1 MiB.
    FlatVolumeLayout layout;
    layout.width = 4;
    layout.height = 4;
    layout.depth = 4;
    GzipFlatVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(kBomb, layout, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataCorrupt);
}

TEST_F(ArchiveTest, GzipFlatMissingTrailerIsTruncated) {
    std::vector<std::uint8_t> bytes = readAll(kFlat);
    ASSERT_GT(bytes.size(), 8U);
    bytes.resize(bytes.size() - 8U);  // drop CRC32 + ISIZE
    const std::string p = write("cut_4x4x4_uint8.bin-gz", bytes);
    FlatVolumeLayout layout;
    layout.width = 4;
    layout.height = 4;
    layout.depth = 4;
    GzipFlatVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(p, layout, v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eDataTruncated);
}

TEST(GzipFlatVolume, MissingFileReportsNotFound) {
    GzipFlatVolumeLoader loader;
    Volume v;
    EXPECT_FALSE(loader.load(getTestdataPath("volumes/archives/missing_4x4x4_uint8.bin-gz"), v));
    EXPECT_EQ(loader.getLastErrorCode(), ErrorCode::eFileNotFound);
}

// ---- Compression ----

TEST(Compression, InflateExactRejectsCutTrailer) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::vector<std::uint8_t> bytes = readAll(kFlat);
    bytes.resize(bytes.size() - 8U);
    const auto r = vne::io::compression::inflateExact(bytes, 64U);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eDataTruncated);
}

TEST(Compression, DecompressGzipHonorsOutputCap) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    const std::vector<std::uint8_t> bomb = readAll(kBomb);
    const auto capped = vne::io::compression::decompressGzip(bomb, 4096U);
    EXPECT_FALSE(capped.ok());
    EXPECT_EQ(capped.status.code, ErrorCode::eDataCorrupt);
    const auto full = vne::io::compression::decompressGzip(bomb);
    ASSERT_TRUE(full.ok()) << full.status.message;
    EXPECT_EQ(full.value.size(), 1024U * 1024U);
}

// ---- Image and OBJ export bounds ----

TEST(ImageBounds, RawConstructorWithNullDataStaysEmpty) {
    const Image img(nullptr, 4, 4, 4);
    EXPECT_TRUE(img.isEmpty());
    EXPECT_EQ(img.getWidth(), 0);
    EXPECT_EQ(img.getData(), nullptr);
}

TEST_F(ArchiveTest, ImageSaveRejectsUnknownFormat) {
    const std::vector<std::uint8_t> px(4 * 4 * 3, 128);
    Image img(px.data(), 4, 4, 3);
    EXPECT_FALSE(img.saveToFile((dir_ / "out.xyz").string(), "xyz"));
    EXPECT_FALSE(fs::exists(dir_ / "out.xyz"));
}

TEST_F(ArchiveTest, ObjExportRejectsOutOfRangeSubmeshAndIndices) {
    vne::mesh::Mesh mesh;
    mesh.vertices.resize(3);
    mesh.indices = {0, 1, 2};
    mesh.parts.push_back(vne::mesh::Submesh{0, 6, 0});  // claims six indices, buffer has three
    std::string err;
    EXPECT_FALSE(vne::mesh::exportObj((dir_ / "bad_part.obj").string(), mesh, {}, &err));
    EXPECT_FALSE(err.empty());
    EXPECT_FALSE(fs::exists(dir_ / "bad_part.obj"));

    mesh.parts.clear();
    mesh.indices = {0, 1, 7};  // vertex 7 does not exist
    err.clear();
    EXPECT_FALSE(vne::mesh::exportObj((dir_ / "bad_index.obj").string(), mesh, {}, &err));
    EXPECT_FALSE(err.empty());
}
