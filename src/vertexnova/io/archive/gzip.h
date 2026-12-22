#pragma once
/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   December 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file gzip.h
 * @brief Gzip and zlib decompression (zlib inside gzip_zlib.cpp or, in a build without zlib, gzip_null.cpp).
 *
 * Internal to vneio (not installed): today only the volume readers use it. VNEIO_API exports it from a shared build
 * so the tests can call it.
 */

#include "vertexnova/io/common/status.h"
#include "vertexnova/io/export.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace vne::io::archive {

/** Default output cap for decompressGzip / decompressGzipFile when the caller does not know the size (16 GiB). */
inline constexpr std::uint64_t kDefaultMaxDecompressedBytes = 16ULL * 1024ULL * 1024ULL * 1024ULL;

/**
 * @brief Decompress a gzip stream of unknown output size.
 *
 * Prefer @ref inflateExact when the output size is known. Output beyond @p max_output_bytes is refused with
 * eDataCorrupt before it is stored, so a small "zip bomb" cannot make this allocate more than that.
 * @return The decompressed bytes, or eNotImplemented (no zlib), eInvalidArgument (empty or oversized input),
 *         eDataCorrupt (bad stream or over the cap) or eThirdPartyError (zlib failed to start).
 */
[[nodiscard]] VNEIO_API Result<std::vector<std::uint8_t>> decompressGzip(
    std::span<const std::uint8_t> compressed, std::uint64_t max_output_bytes = kDefaultMaxDecompressedBytes);

/**
 * @brief Read a file and gzip-decompress its contents (see @ref decompressGzip for @p max_output_bytes).
 *
 * The file is read before anything is decompressed, so a missing or unreadable file reports its read error even in
 * a build without zlib.
 */
[[nodiscard]] VNEIO_API Result<std::vector<std::uint8_t>> decompressGzipFile(
    const std::string& path, std::uint64_t max_output_bytes = kDefaultMaxDecompressedBytes);

/**
 * @brief Inflate a zlib or gzip stream into exactly @p expected_bytes bytes.
 *
 * The output buffer is sized from @p expected_bytes (which the caller has already checked), so a "zip bomb" cannot
 * make this allocate or write more. The stream must end exactly there: fewer bytes give eDataTruncated, more give
 * eDataCorrupt. Without zlib support this returns eNotImplemented.
 */
[[nodiscard]] VNEIO_API Result<std::vector<std::uint8_t>> inflateExact(std::span<const std::uint8_t> compressed,
                                                                       std::size_t expected_bytes);

/**
 * @brief The uncompressed size a gzip file declares in its trailer (ISIZE, the last four bytes, little-endian).
 *
 * ISIZE is the size modulo 2^32 and is written by whoever made the file, so treat it as a hint only: it is read
 * without checking or decompressing the stream. Works in a build without zlib.
 * @return The declared size, or eFileNotFound / eFileOpenFailed / eDataTruncated (shorter than 4 bytes) /
 *         eFileReadFailed.
 */
[[nodiscard]] VNEIO_API Result<std::uint64_t> readGzipDeclaredSize(const std::string& path);

/** @brief True when this build can decompress gzip and zlib data (it was built with zlib). */
[[nodiscard]] VNEIO_API bool gzipSupported() noexcept;

}  // namespace vne::io::archive
