#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   June 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file compression.h
 * @brief Gzip/zlib decompression API (implemented by compression_zlib.cpp or, without zlib, compression_none.cpp).
 */

#include "vertexnova/io/common/binary_io.h"
#include "vertexnova/io/export.h"
#include "vertexnova/io/load_request.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace vne {
namespace io {
namespace compression {

/** Default output cap for decompressGzip / decompressGzipFile when the caller does not know the size (16 GiB). */
inline constexpr std::uint64_t kDefaultMaxDecompressedBytes = 16ULL * 1024ULL * 1024ULL * 1024ULL;

/**
 * @brief Decompress a gzip stream (including .gz and .bin-gz payloads) of unknown output size.
 *
 * Prefer @ref inflateExact when the output size is known. Output beyond @p max_output_bytes is refused with
 * eDataCorrupt before it is stored, so a small "zip bomb" cannot make this allocate more than that.
 * @return Decompressed bytes or error status when ZLIB is unavailable or data is invalid.
 */
[[nodiscard]] VNEIO_API LoadResult<std::vector<std::uint8_t>> decompressGzip(
    std::span<const std::uint8_t> compressed, std::uint64_t max_output_bytes = kDefaultMaxDecompressedBytes);

/** @brief Read a file and gzip-decompress its contents (see @ref decompressGzip for @p max_output_bytes). */
[[nodiscard]] inline LoadResult<std::vector<std::uint8_t>> decompressGzipFile(
    const std::string& path, std::uint64_t max_output_bytes = kDefaultMaxDecompressedBytes) {
    LoadResult<std::vector<std::uint8_t>> result;
    std::vector<std::uint8_t> file_bytes;
    const Status read_status = binaryio::readFile(path, file_bytes);
    if (!read_status.ok()) {
        result.status = read_status;
        result.status.subsystem = "Compression";
        return result;
    }
    result = decompressGzip(file_bytes, max_output_bytes);
    if (!result.ok()) {
        result.status.path = path;
    }
    return result;
}

/**
 * @brief Inflates a zlib or gzip stream into exactly @p expected_bytes bytes.
 *
 * The output buffer is sized from @p expected_bytes (which the caller has already checked), so a "zip bomb" cannot
 * make this allocate or write more. The stream must end exactly there: fewer bytes give eDataTruncated, more give
 * eDataCorrupt. Without zlib support this returns eNotImplemented.
 */
[[nodiscard]] VNEIO_API LoadResult<std::vector<std::uint8_t>> inflateExact(std::span<const std::uint8_t> compressed,
                                                                           std::size_t expected_bytes);

/** @brief True when vneio was built with ZLIB gzip support. */
[[nodiscard]] VNEIO_API bool gzipSupported() noexcept;

}  // namespace compression
}  // namespace io
}  // namespace vne
