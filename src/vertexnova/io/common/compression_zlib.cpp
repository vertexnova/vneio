/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   January 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file compression_zlib.cpp
 * @brief zlib/gzip decompression (compiled when CMake finds zlib; see compression_none.cpp otherwise).
 */

#include "vertexnova/io/common/compression.h"
#include "vertexnova/io/common/safe_size.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include <limits>

#include <zlib.h>

namespace {

constexpr std::size_t kDecompressChunkBytes = 65536U;

/** zlib writes through next_in, so the pointer is non-const even though the input bytes are not modified. */
[[nodiscard]] Bytef* zlibInput(std::span<const std::uint8_t> compressed) noexcept {
    const void* bytes = compressed.data();
    return const_cast<Bytef*>(static_cast<const Bytef*>(bytes));
}

/** Ends an initialised inflate stream on every exit path, including an allocation failure after the init. */
class InflateGuard {
   public:
    explicit InflateGuard(z_stream& stream) noexcept
        : stream_(stream) {}
    ~InflateGuard() { inflateEnd(&stream_); }
    InflateGuard(const InflateGuard&) = delete;
    InflateGuard& operator=(const InflateGuard&) = delete;

   private:
    z_stream& stream_;
};

}  // namespace

namespace vne {
namespace io {
namespace compression {

bool gzipSupported() noexcept {
    return true;
}

LoadResult<std::vector<std::uint8_t>> decompressGzip(std::span<const std::uint8_t> compressed,
                                                     std::uint64_t max_output_bytes) {
    LoadResult<std::vector<std::uint8_t>> result;
    if (compressed.empty()) {
        result.status = Status::create(ErrorCode::eInvalidArgument, "empty gzip input", {}, "Compression");
        return result;
    }

    z_stream stream{};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) {
        result.status = Status::create(ErrorCode::eThirdPartyError, "inflateInit2 failed", {}, "Compression");
        return result;
    }
    const InflateGuard guard(stream);

    if (compressed.size() > static_cast<std::size_t>(std::numeric_limits<uInt>::max())) {
        result.status = Status::create(ErrorCode::eInvalidArgument,
                                     "gzip input exceeds 4 GB zlib single-call limit",
                                     {},
                                     "Compression");
        return result;
    }
    stream.next_in = zlibInput(compressed);
    stream.avail_in = static_cast<uInt>(compressed.size());

    std::vector<std::uint8_t> out;
    const std::uint64_t compressed_bytes = compressed.size();
    const std::uint64_t reserve_bytes = std::min(compressed_bytes * 4U, max_output_bytes);
    std::size_t reserve_count = 0;
    if (vne::io::toSizeT(reserve_bytes, reserve_count)) {
        out.reserve(reserve_count);
    }
    std::vector<std::uint8_t> chunk(kDecompressChunkBytes);
    int zret = Z_OK;
    while (zret != Z_STREAM_END) {
        stream.next_out = chunk.data();
        stream.avail_out = static_cast<uInt>(chunk.size());
        zret = inflate(&stream, Z_NO_FLUSH);
        if (zret != Z_OK && zret != Z_STREAM_END && zret != Z_BUF_ERROR) {
            result.status = Status::create(ErrorCode::eDataCorrupt,
                                         "gzip inflate failed (code " + std::to_string(zret) + ")",
                                         {},
                                         "Compression");
            return result;
        }
        const std::size_t produced = chunk.size() - stream.avail_out;
        if (produced > 0) {
            const std::uint64_t out_bytes = out.size();
            const std::uint64_t produced_bytes = produced;
            const std::uint64_t next_size = out_bytes + produced_bytes;
            // uint64_t math: on wasm32, size_t is 32-bit.
            if (next_size > max_output_bytes || next_size > std::numeric_limits<std::size_t>::max()) {
                result.status =
                    Status::create(ErrorCode::eDataCorrupt,
                                 "decompressed output exceeds the " + std::to_string(max_output_bytes) + "-byte limit",
                                 {},
                                 "Compression");
                return result;
            }
            out.insert(out.end(), chunk.data(), chunk.data() + produced);
        }
        if (zret == Z_BUF_ERROR && stream.avail_out == chunk.size()) {
            break;
        }
    }

    if (zret != Z_STREAM_END) {
        result.status = Status::create(ErrorCode::eDataCorrupt, "gzip stream truncated or corrupt", {}, "Compression");
        return result;
    }

    result.value = std::move(out);
    result.status = Status::okStatus();
    return result;
}

LoadResult<std::vector<std::uint8_t>> inflateExact(std::span<const std::uint8_t> compressed,
                                                   std::size_t expected_bytes) {
    LoadResult<std::vector<std::uint8_t>> result;
    if (compressed.empty() || compressed.size() > static_cast<std::size_t>(std::numeric_limits<uInt>::max())) {
        result.status =
            Status::create(ErrorCode::eInvalidArgument, "compressed input empty or too large", {}, "Compression");
        return result;
    }
    z_stream stream{};
    // 32 + MAX_WBITS: accept either a zlib or a gzip header.
    if (inflateInit2(&stream, 32 + MAX_WBITS) != Z_OK) {
        result.status = Status::create(ErrorCode::eThirdPartyError, "inflateInit2 failed", {}, "Compression");
        return result;
    }
    const InflateGuard guard(stream);
    stream.next_in = zlibInput(compressed);
    stream.avail_in = static_cast<uInt>(compressed.size());

    std::vector<std::uint8_t> out(expected_bytes);
    constexpr std::size_t kMaxStep = 1U << 30U;  // uInt-safe slice of the output per call
    std::size_t produced = 0;
    int zret = Z_OK;
    while (produced < expected_bytes && zret != Z_STREAM_END) {
        const std::size_t step = std::min(expected_bytes - produced, kMaxStep);
        stream.next_out = out.data() + produced;
        stream.avail_out = static_cast<uInt>(step);
        zret = inflate(&stream, Z_NO_FLUSH);
        produced += step - stream.avail_out;
        if (zret != Z_OK && zret != Z_STREAM_END) {
            result.status = Status::create(zret == Z_BUF_ERROR ? ErrorCode::eDataTruncated : ErrorCode::eDataCorrupt,
                                         "inflate failed (code " + std::to_string(zret) + ")",
                                         {},
                                         "Compression");
            return result;
        }
    }
    if (produced < expected_bytes) {
        result.status = Status::create(
            ErrorCode::eDataTruncated,
            "compressed stream holds " + std::to_string(produced) + " of " + std::to_string(expected_bytes) + " bytes",
            {},
            "Compression");
        return result;
    }
    // The buffer is full. Keep inflating one byte at a time until the stream reports its end, so the
    // zlib/gzip checksum trailer is verified: any further output means the file lied about its size, and
    // running out of input first means the trailer was cut off.
    while (zret != Z_STREAM_END) {
        std::uint8_t extra = 0;
        stream.next_out = &extra;
        stream.avail_out = 1;
        zret = inflate(&stream, Z_NO_FLUSH);
        if (stream.avail_out == 0) {
            result.status = Status::create(
                ErrorCode::eDataCorrupt,
                "compressed stream holds more than the declared " + std::to_string(expected_bytes) + " bytes",
                {},
                "Compression");
            return result;
        }
        if (zret == Z_BUF_ERROR) {
            result.status = Status::create(ErrorCode::eDataTruncated,
                                         "compressed stream ends before its end marker and checksum",
                                         {},
                                         "Compression");
            return result;
        }
        if (zret != Z_OK && zret != Z_STREAM_END) {
            result.status = Status::create(ErrorCode::eDataCorrupt,
                                         "inflate failed (code " + std::to_string(zret) + ")",
                                         {},
                                         "Compression");
            return result;
        }
    }
    result.value = std::move(out);
    result.status = Status::okStatus();
    return result;
}

}  // namespace compression
}  // namespace io
}  // namespace vne
