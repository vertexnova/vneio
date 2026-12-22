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
 * @file gzip_null.cpp
 * @brief Gzip stubs for builds without zlib (CMake compiles this instead of gzip_zlib.cpp).
 */

#include "vertexnova/io/archive/gzip.h"

#include <cstdint>
#include <span>
#include <vector>

namespace {

using BytesResult = vne::io::Result<std::vector<std::uint8_t>>;

BytesResult notAvailable() {
    return BytesResult::failure(
        vne::io::Status::create(vne::io::ErrorCode::eNotImplemented,
                                "this vneio build has no zlib: gzip/zlib data cannot be decompressed",
                                {},
                                "Gzip"));
}

}  // namespace

namespace vne::io::archive {

bool gzipSupported() noexcept {
    return false;
}

BytesResult decompressGzip(std::span<const std::uint8_t> /*compressed*/, std::uint64_t /*max_output_bytes*/) {
    return notAvailable();
}

BytesResult inflateExact(std::span<const std::uint8_t> /*compressed*/, std::size_t /*expected_bytes*/) {
    return notAvailable();
}

}  // namespace vne::io::archive
