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
 * @file compression_common.cpp
 * @brief Compression helpers shared by every build (file reading around the zlib / no-zlib implementations).
 */

#include "vertexnova/io/common/compression.h"

#include "vertexnova/io/common/binary_io.h"

#include <cstdint>
#include <string>
#include <vector>

namespace vne {
namespace io {
namespace compression {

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
