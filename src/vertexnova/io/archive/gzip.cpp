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
 * @file gzip.cpp
 * @brief The parts of gzip.h that need no zlib: decompressGzipFile() and readGzipDeclaredSize().
 */

#include "vertexnova/io/archive/gzip.h"

#include "vertexnova/io/common/binary_io.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <ios>
#include <system_error>

namespace vne::io::archive {

Result<std::vector<std::uint8_t>> decompressGzipFile(const std::string& path, const std::uint64_t max_output_bytes) {
    std::vector<std::uint8_t> file_bytes;
    Status read_status = binaryio::readFile(path, file_bytes);
    if (!read_status.ok()) {
        read_status.subsystem = "Gzip";
        return Result<std::vector<std::uint8_t>>::failure(std::move(read_status));
    }
    Result<std::vector<std::uint8_t>> result = decompressGzip(file_bytes, max_output_bytes);
    if (!result.ok()) {
        result.status.path = path;
    }
    return result;
}

Result<std::uint64_t> readGzipDeclaredSize(const std::string& path) {
    auto fail = [&path](const ErrorCode code, const char* message) {
        return Result<std::uint64_t>::failure(Status::create(code, message, path, "Gzip"));
    };
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        std::error_code ec;
        const bool does_exist = std::filesystem::exists(path, ec);
        if (!does_exist && !ec) {
            return fail(ErrorCode::eFileNotFound, "file not found");
        }
        return fail(ErrorCode::eFileOpenFailed, "cannot open file");
    }
    if (file.tellg() < 4) {
        return fail(ErrorCode::eDataTruncated, "too short for a gzip size trailer");
    }
    file.seekg(-4, std::ios::end);
    std::array<unsigned char, 4> trailer{};
    file.read(reinterpret_cast<char*>(trailer.data()), static_cast<std::streamsize>(trailer.size()));
    if (!file) {
        return fail(ErrorCode::eFileReadFailed, "failed to read the gzip size trailer");
    }
    // RFC 1952: ISIZE is little-endian whatever the host's byte order.
    const std::uint64_t declared =
        static_cast<std::uint64_t>(trailer[0]) | (static_cast<std::uint64_t>(trailer[1]) << 8U)
        | (static_cast<std::uint64_t>(trailer[2]) << 16U) | (static_cast<std::uint64_t>(trailer[3]) << 24U);
    return Result<std::uint64_t>::success(declared);
}

}  // namespace vne::io::archive
