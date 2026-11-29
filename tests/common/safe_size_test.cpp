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
 * @brief Tests for volumeByteCount (overflow and size-cap checks).
 */

#include "vertexnova/io/common/safe_size.h"

#include <cstdint>

#include <gtest/gtest.h>

using vne::io::kMaxVolumeBytes;
using vne::io::volumeByteCount;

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
