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
 * @file gzip_zlib.cpp
 * @brief Gzip/zlib decompression with zlib (compiled when CMake finds zlib; see gzip_null.cpp otherwise).
 */

#include "vertexnova/io/archive/gzip.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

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

using Bytes = std::vector<std::uint8_t>;
using BytesResult = vne::io::Result<Bytes>;
using vne::io::ErrorCode;

[[nodiscard]] BytesResult fail(const ErrorCode code, std::string message) {
    return BytesResult::failure(vne::io::Status::create(code, std::move(message), {}, "Gzip"));
}

}  // namespace

namespace vne::io::archive {

bool gzipSupported() noexcept {
    return true;
}

BytesResult decompressGzip(std::span<const std::uint8_t> compressed, std::uint64_t max_output_bytes) {
    if (compressed.empty()) {
        return fail(ErrorCode::eInvalidArgument, "empty gzip input");
    }

    z_stream stream{};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) {
        return fail(ErrorCode::eThirdPartyError, "inflateInit2 failed");
    }
    const InflateGuard guard(stream);

    if (compressed.size() > static_cast<std::size_t>(std::numeric_limits<uInt>::max())) {
        return fail(ErrorCode::eInvalidArgument, "gzip input exceeds 4 GB zlib single-call limit");
    }
    stream.next_in = zlibInput(compressed);
    stream.avail_in = static_cast<uInt>(compressed.size());

    Bytes out;
    const std::uint64_t compressed_bytes = compressed.size();
    const std::uint64_t reserve_bytes = std::min(compressed_bytes * 4U, max_output_bytes);
    if (reserve_bytes <= std::numeric_limits<std::size_t>::max()) {
        out.reserve(static_cast<std::size_t>(reserve_bytes));
    }
    std::vector<std::uint8_t> chunk(kDecompressChunkBytes);
    int zret = Z_OK;
    while (zret != Z_STREAM_END) {
        stream.next_out = chunk.data();
        stream.avail_out = static_cast<uInt>(chunk.size());
        zret = inflate(&stream, Z_NO_FLUSH);
        if (zret != Z_OK && zret != Z_STREAM_END && zret != Z_BUF_ERROR) {
            return fail(ErrorCode::eDataCorrupt, "gzip inflate failed (code " + std::to_string(zret) + ")");
        }
        const std::size_t produced = chunk.size() - stream.avail_out;
        if (produced > 0) {
            const std::uint64_t out_bytes = out.size();
            const std::uint64_t produced_bytes = produced;
            const std::uint64_t next_size = out_bytes + produced_bytes;
            // uint64_t math: on wasm32, size_t is 32-bit.
            if (next_size > max_output_bytes || next_size > std::numeric_limits<std::size_t>::max()) {
                return fail(ErrorCode::eDataCorrupt,
                            "decompressed output exceeds the " + std::to_string(max_output_bytes) + "-byte limit");
            }
            out.insert(out.end(), chunk.data(), chunk.data() + produced);
        }
        if (zret == Z_BUF_ERROR && stream.avail_out == chunk.size()) {
            break;
        }
    }

    if (zret != Z_STREAM_END) {
        return fail(ErrorCode::eDataCorrupt, "gzip stream truncated or corrupt");
    }

    return BytesResult::success(std::move(out));
}

BytesResult inflateExact(std::span<const std::uint8_t> compressed, std::size_t expected_bytes) {
    if (compressed.empty() || compressed.size() > static_cast<std::size_t>(std::numeric_limits<uInt>::max())) {
        return fail(ErrorCode::eInvalidArgument, "compressed input empty or too large");
    }
    z_stream stream{};
    // 32 + MAX_WBITS: accept either a zlib or a gzip header.
    if (inflateInit2(&stream, 32 + MAX_WBITS) != Z_OK) {
        return fail(ErrorCode::eThirdPartyError, "inflateInit2 failed");
    }
    const InflateGuard guard(stream);
    stream.next_in = zlibInput(compressed);
    stream.avail_in = static_cast<uInt>(compressed.size());

    Bytes out(expected_bytes);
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
            return fail(zret == Z_BUF_ERROR ? ErrorCode::eDataTruncated : ErrorCode::eDataCorrupt,
                        "inflate failed (code " + std::to_string(zret) + ")");
        }
    }
    if (produced < expected_bytes) {
        return fail(
            ErrorCode::eDataTruncated,
            "compressed stream holds " + std::to_string(produced) + " of " + std::to_string(expected_bytes) + " bytes");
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
            return fail(ErrorCode::eDataCorrupt,
                        "compressed stream holds more than the declared " + std::to_string(expected_bytes) + " bytes");
        }
        if (zret == Z_BUF_ERROR) {
            return fail(ErrorCode::eDataTruncated, "compressed stream ends before its end marker and checksum");
        }
        if (zret != Z_OK && zret != Z_STREAM_END) {
            return fail(ErrorCode::eDataCorrupt, "inflate failed (code " + std::to_string(zret) + ")");
        }
    }
    return BytesResult::success(std::move(out));
}

}  // namespace vne::io::archive
