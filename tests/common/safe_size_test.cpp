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
 * @file safe_size_test.cpp
 * @brief volumeByteCount() and toSizeT(): overflow-checked buffer sizes against an independent reference.
 */

#include "test_support.h"
#include "vertexnova/io/common/safe_size.h"

#include <cstdint>
#include <limits>

#include <gtest/gtest.h>

using vne::io::kMaxVolumeBytes;
using vne::io::volumeByteCount;

namespace {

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
        // volumeByteCount also refuses a size that does not fit in size_t (the cap does not, on 32-bit targets).
        if (hi != 0U || lo > vne::io::kMaxVolumeBytes || lo > std::numeric_limits<std::size_t>::max()) {
            return false;
        }
        total = lo;
    }
    out = total;
    return true;
}

}  // namespace

TEST(SafeSizeTest, NormalVolume) {
    std::uint64_t out = 0;
    EXPECT_TRUE(volumeByteCount(512, 512, 300, 2, out));
    EXPECT_EQ(out, 512ULL * 512ULL * 300ULL * 2ULL);
}

TEST(SafeSizeTest, RejectsNonPositive) {
    std::uint64_t out = 0;
    EXPECT_FALSE(volumeByteCount(0, 4, 4, 1, out));
    EXPECT_FALSE(volumeByteCount(4, -1, 4, 1, out));
    EXPECT_FALSE(volumeByteCount(4, 4, 0, 1, out));
    EXPECT_FALSE(volumeByteCount(4, 4, 4, 0, out));
}

TEST(SafeSizeTest, RejectsProductThatWouldWrapAround) {
    // 2^32 * 2^32 wraps to 0 in plain 64-bit arithmetic; it must be refused, not reported as 0 bytes.
    std::uint64_t out = 7;
    EXPECT_FALSE(volumeByteCount(1LL << 32, 1LL << 32, 2, 1, out));
    EXPECT_EQ(out, 7U) << "out is left unchanged on failure";
}

TEST(SafeSizeTest, CapIsInclusive) {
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

TEST(SafeSizeTest, MatchesAnIndependentReferenceOnRandomAndBoundaryInputs) {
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

TEST(SafeSizeTest, TheCapIsExactlyInclusive) {
    std::uint64_t out = 0;
    // 65536^2 bytes is exactly the cap, which only fits in size_t on 64-bit targets.
    if (kMaxVolumeBytes <= std::numeric_limits<std::size_t>::max()) {
        EXPECT_TRUE(vne::io::volumeByteCount(65536, 65536, 1, 1, out));
        EXPECT_EQ(out, vne::io::kMaxVolumeBytes);
    } else {
        EXPECT_FALSE(vne::io::volumeByteCount(65536, 65536, 1, 1, out));
    }
    EXPECT_FALSE(vne::io::volumeByteCount(65536, 65536, 1, 2, out));
    EXPECT_FALSE(vne::io::volumeByteCount(65537, 65536, 1, 1, out));
    EXPECT_TRUE(vne::io::volumeByteCount(1, 1, 1, 1, out));
    EXPECT_EQ(out, 1U);
}
