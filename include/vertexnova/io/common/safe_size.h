#pragma once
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
 * @file safe_size.h
 * @brief One checked answer to "how many bytes does this volume need?".
 *
 * A volume file declares its own dimensions, so the byte count is untrusted input. Plain
 * multiplication can wrap around (2^32 * 2^32 == 0) and a tiny file can ask for terabytes.
 * Loaders call volumeByteCount() once, before allocating, and refuse the file if it says no.
 */

#include <cstddef>
#include <cstdint>
#include <limits>

namespace vne {
namespace io {

/** Largest volume a loader will allocate (4 GiB). Larger declared sizes are treated as corrupt. */
inline constexpr std::uint64_t kMaxVolumeBytes = 4ULL * 1024ULL * 1024ULL * 1024ULL;

/**
 * @brief Bytes needed by a dense width x height x depth grid of @p bytes_per_voxel-byte voxels.
 * @return false (and leaves @p out unchanged) if any value is not positive, the product overflows,
 *         exceeds kMaxVolumeBytes, or does not fit in std::size_t on this platform.
 */
[[nodiscard]] constexpr bool volumeByteCount(std::int64_t width,
                                             std::int64_t height,
                                             std::int64_t depth,
                                             std::int64_t bytes_per_voxel,
                                             std::uint64_t& out) noexcept {
    if (width <= 0 || height <= 0 || depth <= 0 || bytes_per_voxel <= 0) {
        return false;
    }
    auto total = static_cast<std::uint64_t>(bytes_per_voxel);
    const std::uint64_t factors[3] = {static_cast<std::uint64_t>(width),
                                      static_cast<std::uint64_t>(height),
                                      static_cast<std::uint64_t>(depth)};
    for (const std::uint64_t factor : factors) {
        if (total > kMaxVolumeBytes / factor) {  // also catches 64-bit overflow, since kMax < 2^64
            return false;
        }
        total *= factor;
    }
    if (total > std::numeric_limits<std::size_t>::max()) {
        return false;
    }
    out = total;
    return true;
}

/**
 * @brief Convert a byte count to std::size_t when it fits on this platform.
 * @return false (and leaves @p out unchanged) if @p value does not fit in std::size_t.
 */
[[nodiscard]] constexpr bool toSizeT(std::uint64_t value, std::size_t& out) noexcept {
    if constexpr (sizeof(std::size_t) < sizeof(std::uint64_t)) {
        if (value > std::numeric_limits<std::size_t>::max()) {
            return false;
        }
        out = static_cast<std::size_t>(value);
    } else {
        out = value;
    }
    return true;
}

}  // namespace io
}  // namespace vne
