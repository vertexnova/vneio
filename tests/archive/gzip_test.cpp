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
 * @file gzip_test.cpp
 * @brief vne::io::archive gzip: output caps, truncated trailers, corrupted streams and the declared-size trailer.
 */

#include "test_support.h"
#include "vertexnova/io/archive/gzip.h"
#include "vertexnova/io/common/status.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using vne::io::ErrorCode;
using vne::io::test::getTestdataPath;

namespace {

const std::string kFlat = getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz");
const std::string kBomb = getTestdataPath("volumes/archives/bomb_4x4x4_uint8.bin-gz");

std::vector<std::uint8_t> readFileBytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

class GzipTest : public vne::io::test::TempDirTest {};

}  // namespace

TEST_F(GzipTest, InflateExactRejectsCutTrailer) {
    if (!vne::io::archive::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::vector<std::uint8_t> bytes = readFileBytes(kFlat);
    bytes.resize(bytes.size() - 8U);
    const auto r = vne::io::archive::inflateExact(bytes, 64U);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eDataTruncated);
}

TEST_F(GzipTest, DecompressGzipHonorsOutputCap) {
    if (!vne::io::archive::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    const std::vector<std::uint8_t> bomb = readFileBytes(kBomb);
    const auto capped = vne::io::archive::decompressGzip(bomb, 4096U);
    EXPECT_FALSE(capped.ok());
    EXPECT_EQ(capped.status.code, ErrorCode::eDataCorrupt);
    const auto full = vne::io::archive::decompressGzip(bomb);
    ASSERT_TRUE(full.ok()) << full.status.message;
    EXPECT_EQ(full.value.size(), 1024U * 1024U);
}

// ---- Property tests (deterministic seeds) ----

TEST_F(GzipTest, StoredStreamsRoundTripAtEveryBlockBoundary) {
    if (!vne::io::archive::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    vne::io::test::Rng rng(0x6219);
    for (const std::size_t size : {std::size_t{0},
                                   std::size_t{1},
                                   std::size_t{255},
                                   std::size_t{65534},
                                   std::size_t{65535},
                                   std::size_t{65536},
                                   std::size_t{65537},
                                   std::size_t{131070},
                                   std::size_t{200001}}) {
        const std::vector<std::uint8_t> data = rng.bytes(size);
        const std::vector<std::uint8_t> gz = vne::io::test::gzipStored(data);
        const auto all = vne::io::archive::decompressGzip(gz);
        if (size == 0U) {
            ASSERT_TRUE(all.ok()) << all.status.message;
        } else {
            ASSERT_TRUE(all.ok()) << size << ": " << all.status.message;
        }
        EXPECT_EQ(all.value, data) << size;
        const auto exact = vne::io::archive::inflateExact(gz, size);
        ASSERT_TRUE(exact.ok()) << size << ": " << exact.status.message;
        EXPECT_EQ(exact.value, data) << size;
        if (size > 0U) {
            const auto too_small = vne::io::archive::inflateExact(gz, size - 1U);
            EXPECT_FALSE(too_small.ok()) << size;
            EXPECT_EQ(too_small.status.code, ErrorCode::eDataCorrupt) << size;
        }
        const auto too_big = vne::io::archive::inflateExact(gz, size + 1U);
        EXPECT_FALSE(too_big.ok()) << size;
        EXPECT_EQ(too_big.status.code, ErrorCode::eDataTruncated) << size;
    }
}

TEST_F(GzipTest, CorruptionNeverProducesWrongDataSilently) {
    if (!vne::io::archive::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    vne::io::test::Rng rng(0xC0DE);
    const std::vector<std::uint8_t> data = rng.bytes(3000);
    const std::vector<std::uint8_t> gz = vne::io::test::gzipStored(data);
    int rejected = 0;
    for (int i = 0; i < 4000; ++i) {
        std::vector<std::uint8_t> bad = gz;
        switch (rng.below(3)) {
            case 0:
                bad[rng.below(bad.size())] ^= static_cast<std::uint8_t>(1U << rng.below(8));
                break;
            case 1:
                bad.resize(rng.below(bad.size()));
                break;
            default:
                bad.insert(bad.begin() + static_cast<std::ptrdiff_t>(rng.below(bad.size())),
                           static_cast<std::uint8_t>(rng.next()));
                break;
        }
        const auto result = vne::io::archive::decompressGzip(bad);
        if (result.ok()) {
            // Header fields such as the modification time may change without harm; the content must not.
            ASSERT_EQ(result.value, data) << "iteration " << i << " returned different data as a success";
        } else {
            ++rejected;
            ASSERT_NE(result.status.code, ErrorCode::eOk);
        }
    }
    EXPECT_GT(rejected, 3000) << "most corruptions should be detected";
}

TEST_F(GzipTest, DecompressGzipFileReportsFileErrorsBeforeDecompressing) {
    // The file is read first, so these hold with or without zlib.
    const auto missing = vne::io::archive::decompressGzipFile(getTestdataPath("volumes/archives/no_such_file.tar.gz"));
    EXPECT_EQ(missing.status.code, ErrorCode::eFileNotFound);
    EXPECT_FALSE(missing.status.path.empty());
}

TEST_F(GzipTest, DecompressGzipFileReadsAFile) {
    if (!vne::io::archive::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    const auto flat = vne::io::archive::decompressGzipFile(kFlat);
    ASSERT_TRUE(flat.ok()) << flat.status.message;
    EXPECT_EQ(flat.value.size(), 64U);
    const auto capped = vne::io::archive::decompressGzipFile(kBomb, 4096U);
    EXPECT_EQ(capped.status.code, ErrorCode::eDataCorrupt);
    EXPECT_EQ(capped.status.path, kBomb);
}

TEST_F(GzipTest, ReadGzipDeclaredSizeReadsTheTrailerLittleEndian) {
    // Works without zlib: only the last four bytes are read.
    const auto flat = vne::io::archive::readGzipDeclaredSize(kFlat);
    ASSERT_TRUE(flat.ok()) << flat.status.message;
    EXPECT_EQ(flat.value, 64U);
    const auto bomb = vne::io::archive::readGzipDeclaredSize(kBomb);
    ASSERT_TRUE(bomb.ok()) << bomb.status.message;
    EXPECT_EQ(bomb.value, 1024U * 1024U);

    const std::string trailer = write("trailer.gz", std::vector<std::uint8_t>{0x1F, 0x8B, 0x04, 0x03, 0x02, 0x01});
    const auto le = vne::io::archive::readGzipDeclaredSize(trailer);
    ASSERT_TRUE(le.ok()) << le.status.message;
    EXPECT_EQ(le.value, 0x01020304U);
}

TEST_F(GzipTest, ReadGzipDeclaredSizeRejectsShortAndMissingFiles) {
    const std::string short_file = write("short.gz", std::vector<std::uint8_t>{0x1F, 0x8B, 0x08});
    EXPECT_EQ(vne::io::archive::readGzipDeclaredSize(short_file).status.code, ErrorCode::eDataTruncated);
    EXPECT_EQ(
        vne::io::archive::readGzipDeclaredSize(getTestdataPath("volumes/archives/no_such_file.bin-gz")).status.code,
        ErrorCode::eFileNotFound);
}

TEST_F(GzipTest, InflateExactRejectsABadChecksum) {
    if (!vne::io::archive::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    // The checksum is checked in the call that fills the buffer.
    vne::io::test::Rng rng(0xC5C);
    const std::vector<std::uint8_t> data = rng.bytes(100);
    std::vector<std::uint8_t> stored = vne::io::test::gzipStored(data);
    stored[stored.size() - 8U] ^= 0x01U;  // first CRC-32 byte
    EXPECT_EQ(vne::io::archive::inflateExact(stored, data.size()).status.code, ErrorCode::eDataCorrupt);

    // An empty stream: nothing fills the buffer, so the checksum is checked while looking for the end of the stream.
    std::vector<std::uint8_t> empty = vne::io::test::gzipStored({});
    empty[empty.size() - 8U] ^= 0x01U;
    EXPECT_EQ(vne::io::archive::inflateExact(empty, 0U).status.code, ErrorCode::eDataCorrupt);
}

TEST_F(GzipTest, ReadGzipDeclaredSizeReportsAnUnreadableFile) {
    const std::string locked = write("locked.gz", std::vector<std::uint8_t>{0x1F, 0x8B, 0x40, 0, 0, 0});
    std::filesystem::permissions(locked, std::filesystem::perms::none);
    if (std::ifstream(locked).is_open()) {
        std::filesystem::permissions(locked, std::filesystem::perms::owner_all);
        GTEST_SKIP() << "file permissions do not stop reading here (Windows or root)";
    }
    EXPECT_EQ(vne::io::archive::readGzipDeclaredSize(locked).status.code, ErrorCode::eFileOpenFailed);
    std::filesystem::permissions(locked, std::filesystem::perms::owner_all);
}
