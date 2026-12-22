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
 * @file compression_test.cpp
 * @brief decompressGzip() and inflateExact(): output caps, truncated trailers and corrupted streams.
 */

#include "test_support.h"
#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/status.h"

#include <cstdint>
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

}  // namespace

TEST(CompressionTest, InflateExactRejectsCutTrailer) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    std::vector<std::uint8_t> bytes = readFileBytes(kFlat);
    bytes.resize(bytes.size() - 8U);
    const auto r = vne::io::compression::inflateExact(bytes, 64U);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eDataTruncated);
}

TEST(CompressionTest, DecompressGzipHonorsOutputCap) {
    if (!vne::io::compression::gzipSupported()) {
        GTEST_SKIP() << "built without zlib";
    }
    const std::vector<std::uint8_t> bomb = readFileBytes(kBomb);
    const auto capped = vne::io::compression::decompressGzip(bomb, 4096U);
    EXPECT_FALSE(capped.ok());
    EXPECT_EQ(capped.status.code, ErrorCode::eDataCorrupt);
    const auto full = vne::io::compression::decompressGzip(bomb);
    ASSERT_TRUE(full.ok()) << full.status.message;
    EXPECT_EQ(full.value.size(), 1024U * 1024U);
}

// ---- Property tests (deterministic seeds) ----

TEST(CompressionTest, StoredStreamsRoundTripAtEveryBlockBoundary) {
    if (!vne::io::compression::gzipSupported()) {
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
        const auto all = vne::io::compression::decompressGzip(gz);
        if (size == 0U) {
            ASSERT_TRUE(all.ok()) << all.status.message;
        } else {
            ASSERT_TRUE(all.ok()) << size << ": " << all.status.message;
        }
        EXPECT_EQ(all.value, data) << size;
        const auto exact = vne::io::compression::inflateExact(gz, size);
        ASSERT_TRUE(exact.ok()) << size << ": " << exact.status.message;
        EXPECT_EQ(exact.value, data) << size;
        if (size > 0U) {
            const auto too_small = vne::io::compression::inflateExact(gz, size - 1U);
            EXPECT_FALSE(too_small.ok()) << size;
            EXPECT_EQ(too_small.status.code, vne::io::ErrorCode::eDataCorrupt) << size;
        }
        const auto too_big = vne::io::compression::inflateExact(gz, size + 1U);
        EXPECT_FALSE(too_big.ok()) << size;
        EXPECT_EQ(too_big.status.code, vne::io::ErrorCode::eDataTruncated) << size;
    }
}

TEST(CompressionTest, CorruptionNeverProducesWrongDataSilently) {
    if (!vne::io::compression::gzipSupported()) {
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
        const auto result = vne::io::compression::decompressGzip(bad);
        if (result.ok()) {
            // Header fields such as the modification time may change without harm; the content must not.
            ASSERT_EQ(result.value, data) << "iteration " << i << " returned different data as a success";
        } else {
            ++rejected;
            ASSERT_NE(result.status.code, vne::io::ErrorCode::eOk);
        }
    }
    EXPECT_GT(rejected, 3000) << "most corruptions should be detected";
}
