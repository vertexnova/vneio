/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 * ---------------------------------------------------------------------- */

#include "vertexnova/io/common/compression.h"

#include "vertexnova/io/common/binary_io.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#if defined(VNEIO_HAS_ZLIB)
#include <limits>
#include <zlib.h>
#endif

namespace {
constexpr std::size_t kDecompressChunkBytes = 65536U;
}  // namespace

namespace vne {
namespace io {
namespace compression {

bool gzipSupported() noexcept {
#if defined(VNEIO_HAS_ZLIB)
    return true;
#else
    return false;
#endif
}

LoadResult<std::vector<std::uint8_t>> decompressGzip(std::span<const std::uint8_t> compressed,
                                                     std::uint64_t max_output_bytes) {
    LoadResult<std::vector<std::uint8_t>> result;
#if !defined(VNEIO_HAS_ZLIB)
    result.status = Status::make(ErrorCode::eNotImplemented,
                                 "gzip decompression requires ZLIB (VNEIO_HAS_ZLIB)",
                                 {},
                                 "Compression");
    return result;
#else
    if (compressed.empty()) {
        result.status = Status::make(ErrorCode::eInvalidArgument, "empty gzip input", {}, "Compression");
        return result;
    }

    z_stream stream{};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) {
        result.status = Status::make(ErrorCode::eThirdPartyError, "inflateInit2 failed", {}, "Compression");
        return result;
    }

    if (compressed.size() > static_cast<std::size_t>(std::numeric_limits<uInt>::max())) {
        inflateEnd(&stream);
        result.status = Status::make(ErrorCode::eInvalidArgument,
                                     "gzip input exceeds 4 GB zlib single-call limit",
                                     {},
                                     "Compression");
        return result;
    }
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(compressed.data()));
    stream.avail_in = static_cast<uInt>(compressed.size());

    std::vector<std::uint8_t> out;
    out.reserve(static_cast<std::size_t>(
        std::min<std::uint64_t>(static_cast<std::uint64_t>(compressed.size()) * 4U, max_output_bytes)));
    std::vector<std::uint8_t> chunk(kDecompressChunkBytes);
    int zret = Z_OK;
    while (zret != Z_STREAM_END) {
        stream.next_out = chunk.data();
        stream.avail_out = static_cast<uInt>(chunk.size());
        zret = inflate(&stream, Z_NO_FLUSH);
        if (zret != Z_OK && zret != Z_STREAM_END && zret != Z_BUF_ERROR) {
            inflateEnd(&stream);
            result.status = Status::make(ErrorCode::eDataCorrupt,
                                         "gzip inflate failed (code " + std::to_string(zret) + ")",
                                         {},
                                         "Compression");
            return result;
        }
        const std::size_t produced = chunk.size() - stream.avail_out;
        if (produced > 0) {
            const std::uint64_t next_size =
                static_cast<std::uint64_t>(out.size()) + static_cast<std::uint64_t>(produced);
            // uint64_t math: on wasm32, size_t is 32-bit.
            if (next_size > max_output_bytes
                || next_size > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
                inflateEnd(&stream);
                result.status =
                    Status::make(ErrorCode::eDataCorrupt,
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
    inflateEnd(&stream);

    if (zret != Z_STREAM_END) {
        result.status = Status::make(ErrorCode::eDataCorrupt, "gzip stream truncated or corrupt", {}, "Compression");
        return result;
    }

    result.value = std::move(out);
    result.status = Status::okStatus();
    return result;
#endif
}

LoadResult<std::vector<std::uint8_t>> inflateExact(std::span<const std::uint8_t> compressed,
                                                   std::size_t expected_bytes) {
    LoadResult<std::vector<std::uint8_t>> result;
#if !defined(VNEIO_HAS_ZLIB)
    (void)compressed;
    (void)expected_bytes;
    result.status =
        Status::make(ErrorCode::eNotImplemented, "decompression requires ZLIB (VNEIO_HAS_ZLIB)", {}, "Compression");
    return result;
#else
    if (compressed.empty() || compressed.size() > static_cast<std::size_t>(std::numeric_limits<uInt>::max())) {
        result.status =
            Status::make(ErrorCode::eInvalidArgument, "compressed input empty or too large", {}, "Compression");
        return result;
    }
    z_stream stream{};
    // 32 + MAX_WBITS: accept either a zlib or a gzip header.
    if (inflateInit2(&stream, 32 + MAX_WBITS) != Z_OK) {
        result.status = Status::make(ErrorCode::eThirdPartyError, "inflateInit2 failed", {}, "Compression");
        return result;
    }
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(compressed.data()));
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
            inflateEnd(&stream);
            result.status = Status::make(zret == Z_BUF_ERROR ? ErrorCode::eDataTruncated : ErrorCode::eDataCorrupt,
                                         "inflate failed (code " + std::to_string(zret) + ")",
                                         {},
                                         "Compression");
            return result;
        }
    }
    if (produced < expected_bytes) {
        inflateEnd(&stream);
        result.status = Status::make(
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
            inflateEnd(&stream);
            result.status = Status::make(
                ErrorCode::eDataCorrupt,
                "compressed stream holds more than the declared " + std::to_string(expected_bytes) + " bytes",
                {},
                "Compression");
            return result;
        }
        if (zret == Z_BUF_ERROR) {
            inflateEnd(&stream);
            result.status = Status::make(ErrorCode::eDataTruncated,
                                         "compressed stream ends before its end marker and checksum",
                                         {},
                                         "Compression");
            return result;
        }
        if (zret != Z_OK && zret != Z_STREAM_END) {
            inflateEnd(&stream);
            result.status = Status::make(ErrorCode::eDataCorrupt,
                                         "inflate failed (code " + std::to_string(zret) + ")",
                                         {},
                                         "Compression");
            return result;
        }
    }
    inflateEnd(&stream);
    result.value = std::move(out);
    result.status = Status::okStatus();
    return result;
#endif
}

LoadResult<std::vector<std::uint8_t>> decompressGzipFile(const std::string& path, std::uint64_t max_output_bytes) {
    LoadResult<std::vector<std::uint8_t>> result;
    std::vector<std::uint8_t> file_bytes;
    const Status read_st = binaryio::readFile(path, file_bytes);
    if (!read_st.ok()) {
        result.status = read_st;
        result.status.subsystem = "Compression";
        return result;
    }
    result = decompressGzip(file_bytes, max_output_bytes);
    if (!result.ok()) {
        result.status.path = path;
    }
    return result;
}

}  // namespace compression
}  // namespace io
}  // namespace vne
