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
#include <limits>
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

namespace {

const std::string kFlat = getTestdataPath("volumes/archives/flat_4x4x4_uint8.bin-gz");
const std::string kBomb = getTestdataPath("volumes/archives/bomb_4x4x4_uint8.bin-gz");

std::vector<std::uint8_t> readAll(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

/** Independent reference for volumeByteCount: exact limb arithmetic with early exit, no division. */
bool referenceVolumeBytes(std::int64_t w, std::int64_t h, std::int64_t d, std::int64_t bpv, std::uint64_t& out) {
    if (w <= 0 || h <= 0 || d <= 0 || bpv <= 0) {
        return false;
    }
    std::uint64_t total = static_cast<std::uint64_t>(bpv);
    for (const std::int64_t factor : {w, h, d}) {
        std::uint64_t hi = 0;
        std::uint64_t lo = 0;
        vne::io::test::mulFull(total, static_cast<std::uint64_t>(factor), hi, lo);
        if (hi != 0U || lo > vne::io::kMaxVolumeBytes) {
            return false;
        }
        total = lo;
    }
    out = total;
    return true;
}

}  // namespace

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
    // On a 32-bit target (wasm32) the cap itself does not fit in size_t, so even the exact cap is refused there.
    if (kMaxVolumeBytes <= std::numeric_limits<std::size_t>::max()) {
        EXPECT_TRUE(volumeByteCount(static_cast<std::int64_t>(kMaxVolumeBytes), 1, 1, 1, out));
        EXPECT_EQ(out, kMaxVolumeBytes);
    } else {
        EXPECT_FALSE(volumeByteCount(static_cast<std::int64_t>(kMaxVolumeBytes), 1, 1, 1, out));
    }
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

// ---- Property tests (deterministic seeds) ----

TEST(VolumeByteCountProperty, MatchesAnIndependentReferenceOnRandomAndBoundaryInputs) {
    vne::io::test::Rng rng(0xB17E5);
    auto pick = [&]() -> std::int64_t {
        switch (rng.below(6)) {
            case 0:
                return rng.between(-3, 5);
            case 1:
                return rng.between(1, 4096);
            case 2:
                return rng.between(1, 1LL << 20);
            case 3:
                return rng.between(1LL << 30, 1LL << 33);
            case 4:
                return std::numeric_limits<std::int64_t>::max() - rng.between(0, 3);
            default:
                return 65536 + rng.between(-1, 1);
        }
    };
    for (int i = 0; i < 20000; ++i) {
        const std::int64_t w = pick(), h = pick(), d = pick(), bpv = rng.between(-1, 8);
        std::uint64_t want = 0;
        std::uint64_t got = 0;
        const bool want_ok = referenceVolumeBytes(w, h, d, bpv, want);
        const bool got_ok = vne::io::volumeByteCount(w, h, d, bpv, got);
        ASSERT_EQ(got_ok, want_ok) << w << " x " << h << " x " << d << " x " << bpv;
        if (want_ok) {
            ASSERT_EQ(got, want) << w << " x " << h << " x " << d << " x " << bpv;
        }
    }
}

TEST(VolumeByteCountProperty, TheCapIsExactlyInclusive) {
    std::uint64_t out = 0;
    EXPECT_TRUE(vne::io::volumeByteCount(65536, 65536, 1, 1, out));
    EXPECT_EQ(out, vne::io::kMaxVolumeBytes);
    EXPECT_FALSE(vne::io::volumeByteCount(65536, 65536, 1, 2, out));
    EXPECT_FALSE(vne::io::volumeByteCount(65537, 65536, 1, 1, out));
    EXPECT_TRUE(vne::io::volumeByteCount(1, 1, 1, 1, out));
    EXPECT_EQ(out, 1U);
}

TEST(GzipProperty, StoredStreamsRoundTripAtEveryBlockBoundary) {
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

TEST(GzipProperty, CorruptionNeverProducesWrongDataSilently) {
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
                bad[static_cast<std::size_t>(rng.below(bad.size()))] ^= static_cast<std::uint8_t>(1U << rng.below(8));
                break;
            case 1:
                bad.resize(static_cast<std::size_t>(rng.below(bad.size())));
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

TEST(ReferencedPathProperty, AcceptsExactlyThePlainRelativeNames) {
    vne::io::test::Rng rng(0x9A7);
    const char alphabet[] = {'a', 'b', '.', '/', '.'};
    int accepted = 0;
    for (int i = 0; i < 20000; ++i) {
        std::string name;
        const std::size_t length = static_cast<std::size_t>(rng.below(9));
        for (std::size_t k = 0; k < length; ++k) {
            name.push_back(alphabet[rng.below(sizeof alphabet)]);
        }
        // Reference rule: non-empty, not absolute, and no ".." component.
        bool expect_ok = !name.empty() && name.front() != '/';
        std::size_t start = 0;
        while (expect_ok && start <= name.size()) {
            const std::size_t end = name.find('/', start);
            const std::string part = name.substr(start, end == std::string::npos ? std::string::npos : end - start);
            expect_ok = part != "..";
            start = end == std::string::npos ? name.size() + 1U : end + 1U;
        }
        const auto r = vne::io::resolveReferencedPath("dir/sub/file.mhd", name);
        ASSERT_EQ(r.ok(), expect_ok) << "name '" << name << "'";
        if (r.ok()) {
            ++accepted;
            // Whatever is accepted stays inside the source file's folder.
            const std::filesystem::path normal = std::filesystem::path(r.value).lexically_normal();
            const std::string text = normal.generic_string();
            ASSERT_EQ(text.rfind("dir/sub/", 0), 0U) << "name '" << name << "' escaped to " << text;
        }
    }
    EXPECT_GT(accepted, 500) << "the generator should produce plenty of acceptable names";
    EXPECT_FALSE(vne::io::resolveReferencedPath("a/b.mhd", std::string("x\0y", 3)).ok());
}
