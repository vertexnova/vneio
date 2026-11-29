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
 * @file common_test.cpp
 * @brief Shared building blocks: safe size products, referenced paths, gzip/zlib decompression, error codes.
 */

#include "test_support.h"

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/referenced_path.h"
#include "vertexnova/io/common/safe_size.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/io/image/gzip_flat_volume_loader.h"
#include "vertexnova/io/image/image.h"
#include "vertexnova/io/image/tar_slice_volume_loader.h"
#include "vertexnova/io/image/volume.h"
#include "vertexnova/io/mesh/mesh.h"
#include "vertexnova/io/mesh/mesh_exporter.h"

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

using vne::io::ErrorCode;
using vne::io::kMaxVolumeBytes;
using vne::io::resolveReferencedPath;
using vne::io::volumeByteCount;
namespace fs = std::filesystem;
using namespace vne::image;
using vne::io::test::getTestdataPath;
using vne::io::test::TempDirTest;

TEST(SafeSize, NormalVolume) {
    std::uint64_t out = 0;
    EXPECT_TRUE(volumeByteCount(512, 512, 300, 2, out));
    EXPECT_EQ(out, 512ULL * 512ULL * 300ULL * 2ULL);
}

TEST(SafeSize, RejectsNonPositive) {
    std::uint64_t out = 0;
    EXPECT_FALSE(volumeByteCount(0, 4, 4, 1, out));
    EXPECT_FALSE(volumeByteCount(4, -1, 4, 1, out));
    EXPECT_FALSE(volumeByteCount(4, 4, 0, 1, out));
    EXPECT_FALSE(volumeByteCount(4, 4, 4, 0, out));
}

TEST(SafeSize, RejectsProductThatWouldWrapAround) {
    // 2^32 * 2^32 wraps to 0 in plain 64-bit arithmetic; it must be refused, not reported as 0 bytes.
    std::uint64_t out = 7;
    EXPECT_FALSE(volumeByteCount(1LL << 32, 1LL << 32, 2, 1, out));
    EXPECT_EQ(out, 7U) << "out is left unchanged on failure";
}

TEST(SafeSize, CapIsInclusive) {
    std::uint64_t out = 0;
    EXPECT_TRUE(volumeByteCount(static_cast<std::int64_t>(kMaxVolumeBytes), 1, 1, 1, out));
    EXPECT_EQ(out, kMaxVolumeBytes);
    EXPECT_FALSE(volumeByteCount(static_cast<std::int64_t>(kMaxVolumeBytes) + 1, 1, 1, 1, out));
    EXPECT_FALSE(volumeByteCount(2048, 2048, 2048, 1, out)) << "8 GiB is over the cap";
}

TEST(ReferencedPath, SiblingFile) {
    const auto r = resolveReferencedPath("data/scan.mhd", "scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value), fs::path("data/scan.raw"));
}

TEST(ReferencedPath, FileInSubfolder) {
    const auto r = resolveReferencedPath("data/scan.mhd", "raw/scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value), fs::path("data/raw/scan.raw"));
}

TEST(ReferencedPath, SourceWithoutFolder) {
    const auto r = resolveReferencedPath("scan.mhd", "scan.raw");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(fs::path(r.value).filename(), fs::path("scan.raw"));
}

TEST(ReferencedPath, RefusesParentFolder) {
    for (const char* name : {"../secret.raw", "a/../../secret.raw", "../../../../../etc/hosts", "a/../b.raw"}) {
        const auto r = resolveReferencedPath("data/scan.mhd", name);
        EXPECT_FALSE(r.ok()) << name;
        EXPECT_EQ(r.status.code, ErrorCode::ePathInvalid) << name;
    }
}

TEST(ReferencedPath, RefusesAbsolutePath) {
    const auto r = resolveReferencedPath("data/scan.mhd", "/etc/hosts");
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::ePathInvalid);
}

TEST(ReferencedPath, RefusesEmptyAndNul) {
    EXPECT_FALSE(resolveReferencedPath("data/scan.mhd", "").ok());
    EXPECT_FALSE(resolveReferencedPath("data/scan.mhd", std::string("a\0b", 3)).ok());
}

TEST(ReferencedPath, DotsInsideNamesAreFine) {
    EXPECT_TRUE(resolveReferencedPath("data/scan.mhd", "scan..v2.raw").ok());
    EXPECT_TRUE(resolveReferencedPath("data/scan.mhd", "./scan.raw").ok());
}

namespace {

const std::string kFlat = getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz");
const std::string kBomb = getTestdataPath("volumes/archives/bomb_4x4x4_uint8.bin-gz");

std::vector<std::uint8_t> readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

}  // namespace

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
