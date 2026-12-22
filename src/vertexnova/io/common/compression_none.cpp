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
 * @file compression_none.cpp
 * @brief Compression stubs for builds without zlib (CMake compiles this instead of compression_zlib.cpp).
 */

#include "vertexnova/io/common/compression.h"

#include <cstdint>
#include <span>
#include <vector>

namespace {

using vne::io::ErrorCode;
using vne::io::LoadResult;
using vne::io::Status;

LoadResult<std::vector<std::uint8_t>> notAvailable() {
    LoadResult<std::vector<std::uint8_t>> result;
    result.status = Status::create(ErrorCode::eNotImplemented,
                                   "this vneio build has no zlib: gzip/zlib data cannot be decompressed",
                                   {},
                                   "Compression");
    return result;
}

}  // namespace

namespace vne {
namespace io {
namespace compression {

bool gzipSupported() noexcept {
    return false;
}

LoadResult<std::vector<std::uint8_t>> decompressGzip(std::span<const std::uint8_t> /*compressed*/,
                                                     std::uint64_t /*max_output_bytes*/) {
    return notAvailable();
}

LoadResult<std::vector<std::uint8_t>> inflateExact(std::span<const std::uint8_t> /*compressed*/,
                                                   std::size_t /*expected_bytes*/) {
    return notAvailable();
}

}  // namespace compression
}  // namespace io
}  // namespace vne
